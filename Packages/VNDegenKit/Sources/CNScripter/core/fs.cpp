#include "fs.h"

#include "casepath.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <climits>
#include <cstdlib>

#include <bzlib.h>

namespace vnns {

FileSystem::~FileSystem() {
    for (FILE *f : archives_)
        if (f) fclose(f);
}

// On-disk names are UTF-8 on Apple systems and when an archive tool converted them; other names are left as the
// Shift-JIS bytes a Windows zip stored. Both compare in Shift-JIS, as the script writes them.
static std::string diskNameToSjis(const std::string &name) { return looksUtf8(name) ? fromUtf8(name) : name; }

void FileSystem::indexDir(const std::string &dir, const std::string &prefix) {
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    while (dirent *e = readdir(d)) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        std::string full = dir + "/" + name;
        bool folder = e->d_type == DT_DIR;
        if (e->d_type != DT_DIR && e->d_type != DT_REG) {
            struct stat st;
            if (stat(full.c_str(), &st) != 0) continue;
            folder = S_ISDIR(st.st_mode);
        }
        std::string rel = prefix.empty() ? name : prefix + "/" + name;
        if (folder) {
            indexDir(full, rel);
        } else {
            std::string key = normalizePath(diskNameToSjis(rel));
            loose_.emplace(key, rel);
        }
    }
    closedir(d);
}

bool FileSystem::open(const std::string &root) {
    root_ = root;
    struct stat st;
    if (stat(root.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    indexDir(root, "");
    // .ns2 archives: the highest number is searched first, and numbers may have gaps.
    std::vector<std::pair<int, std::string>> ns2;
    for (auto &[key, rel] : loose_) {
        if (key.find('\\') != std::string::npos || key.size() < 5) continue;
        if (key.compare(key.size() - 4, 4, ".ns2") != 0) continue;
        std::string stem = key.substr(0, key.size() - 4);
        if (stem.empty() || !std::all_of(stem.begin(), stem.end(), ::isdigit)) continue;
        ns2.emplace_back(atoi(stem.c_str()), rel);
    }
    std::sort(ns2.begin(), ns2.end(), [](auto &a, auto &b) { return a.first > b.first; });
    for (auto &[n, rel] : ns2) addNs2(root_ + "/" + rel);
    return true;
}

void FileSystem::enableNsa() {
    if (nsaEnabled_) return;
    nsaEnabled_ = true;
    for (int i = 0; i < 10; i++) {
        std::string base = i == 0 ? "arc" : "arc" + std::to_string(i);
        if (auto it = loose_.find(base + ".nsa"); it != loose_.end()) addNsa(root_ + "/" + it->second, false);
        if (auto it = loose_.find(base + ".sar"); it != loose_.end()) addNsa(root_ + "/" + it->second, true);
    }
}

int FileSystem::openArchive(const std::string &path, uint64_t &size) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return -1;
    struct stat st;
    size = fstat(fileno(f), &st) == 0 ? uint64_t(st.st_size) : 0;
    archives_.push_back(f);
    return int(archives_.size() - 1);
}

// .nsa and .sar: big-endian entry count and data offset, then NUL-terminated names, each with (in .nsa only) a
// compression byte, then the offset from the data start, the stored size and (in .nsa only) the original size.
void FileSystem::addNsa(const std::string &path, bool sar) {
    uint64_t fileSize = 0;
    int idx = openArchive(path, fileSize);
    if (idx < 0) {
        logf("archive %s: could not open", path.c_str());
        return;
    }
    FILE *f = archives_[idx];
    uint8_t head[6];
    if (fread(head, 1, 6, f) != 6) {
        logf("archive %s: header too short", path.c_str());
        return;
    }
    uint32_t count = be16(head), base = be32(head + 2);
    if (base < 6 || base > fileSize) {
        logf("archive %s: bad index size %u", path.c_str(), base);
        return;
    }
    Bytes index(base - 6);
    if (fread(index.data(), 1, index.size(), f) != index.size()) {
        logf("archive %s: index truncated", path.c_str());
        return;
    }
    size_t p = 0;
    for (uint32_t i = 0; i < count; i++) {
        size_t end = p;
        while (end < index.size() && index[end]) end++;
        size_t need = sar ? 8 : 13;
        if (end + 1 + need > index.size()) {
            logf("archive %s: index ends early", path.c_str());
            return;
        }
        std::string name(reinterpret_cast<const char *>(&index[p]), end - p);
        p = end + 1;
        Entry e{idx, 0, 0, 0, 0};
        if (!sar) e.compression = index[p++];
        e.offset = base + uint64_t(be32(&index[p]));
        e.size = be32(&index[p + 4]);
        p += 8;
        e.originalSize = e.size;
        if (!sar) {
            e.originalSize = be32(&index[p]);
            p += 4;
        }
        // An entry that runs past the end of the file is skipped rather than read.
        if (e.offset + e.size <= fileSize) entries_.emplace(normalizePath(name), e);
    }
}

// .ns2: a little-endian header size, then entries of a quoted name and a little-endian size, then the data in the
// same order. The header ends with one byte ('e') after the last entry.
void FileSystem::addNs2(const std::string &path) {
    uint64_t fileSize = 0;
    int idx = openArchive(path, fileSize);
    if (idx < 0) {
        logf("archive %s: could not open", path.c_str());
        return;
    }
    FILE *f = archives_[idx];
    uint8_t head[4];
    if (fread(head, 1, 4, f) != 4) {
        logf("archive %s: header too short", path.c_str());
        return;
    }
    uint32_t base = le32(head);
    if (base < 5 || base > fileSize) {
        logf("archive %s: bad index size %u", path.c_str(), base);
        return;
    }
    Bytes index(base - 4);
    if (fread(index.data(), 1, index.size(), f) != index.size()) {
        logf("archive %s: index truncated", path.c_str());
        return;
    }
    uint64_t offset = base;
    size_t p = 0;
    while (p < index.size() && index[p] == '"') {
        size_t end = p + 1;
        while (end < index.size() && index[end] != '"') end++;
        if (end + 5 > index.size()) break;
        std::string name(reinterpret_cast<const char *>(&index[p + 1]), end - p - 1);
        uint32_t size = le32(&index[end + 1]);
        if (offset + size <= fileSize) entries_.emplace(normalizePath(name), Entry{idx, offset, size, size, 0});
        offset += size;
        p = end + 5;
    }
}

std::vector<std::string> FileSystem::topLevelFiles() const {
    std::vector<std::string> out;
    for (auto &[key, rel] : loose_)
        if (key.find('\\') == std::string::npos) out.push_back(rel);
    return out;
}

// Files the game wrote after the folder was indexed, such as save thumbnails, are found on disk.
bool FileSystem::onDisk(std::string_view name, std::string &path) const {
    path = hostPath(name);
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool FileSystem::exists(std::string_view name) const {
    std::string key = normalizePath(name), path;
    return loose_.count(key) || entries_.count(key) || onDisk(name, path);
}

bool FileSystem::read(std::string_view name, Bytes &out) {
    std::string key = normalizePath(name);
    if (auto it = loose_.find(key); it != loose_.end()) return readFile(root_ + "/" + it->second, out);
    auto it = entries_.find(key);
    if (it == entries_.end()) {
        std::string path;
        return onDisk(name, path) && readFile(path, out);
    }
    const Entry &e = it->second;
    Bytes raw(e.size);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        FILE *f = archives_[e.archive];
        if (fseeko(f, off_t(e.offset), SEEK_SET) != 0 || fread(raw.data(), 1, raw.size(), f) != raw.size()) return false;
    }
    switch (e.compression) {
    case 0:
        out = std::move(raw);
        return true;
    case 1:
        return decodeSpb(raw.data(), raw.size(), out);
    case 2:
        return decodeLzss(raw.data(), raw.size(), e.originalSize, out);
    case 4:
        // NBZ: the original size, big-endian, and a bzip2 stream. Ponscripter games store their BMPs so.
        return decodeNbz(raw, out) && out.size() == e.originalSize;
    default:
        logf("%s: archive compression %d is not supported", toUtf8(name).c_str(), e.compression);
        return false;
    }
}

std::string FileSystem::hostPath(std::string_view name) const {
    std::string key = normalizePath(name);
    if (auto it = loose_.find(key); it != loose_.end()) return root_ + "/" + it->second;
    // Other names, such as files the game writes, take each existing name's spelling on disk; the rest stays as the
    // script spells it, so a new file goes into the folder that exists.
    std::string utf8 = toUtf8(name);
    std::replace(utf8.begin(), utf8.end(), '\\', '/');
    std::string path = root_;
    size_t start = 0;
    while (start < utf8.size()) {
        size_t slash = utf8.find('/', start);
        std::string part = utf8.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        start = slash == std::string::npos ? utf8.size() : slash + 1;
        // ".." climbs, but never above the game folder: a script writes only inside its own game.
        if (part == "..") {
            if (path.size() > root_.size()) path.erase(path.rfind('/'));
        } else if (!part.empty() && part != ".") {
            path += "/" + part;
        }
    }
    std::vector<char> out(path.size() + 1024);
    return casepath_resolve(path.c_str(), out.data(), out.size()) >= 0 ? std::string(out.data()) : path;
}

bool FileSystem::write(const std::string &path, const void *data, size_t size) const {
    // The deepest folder of the path that exists, followed through links, must be the game folder or inside it.
    char real[PATH_MAX], realRoot[PATH_MAX];
    std::string dir = path.substr(0, path.rfind('/'));
    struct stat st;
    while (dir.size() > root_.size() && lstat(dir.c_str(), &st) != 0) dir.erase(dir.rfind('/'));
    if (!realpath(root_.c_str(), realRoot) || !realpath(dir.c_str(), real)) return false;
    std::string inside = real, top = realRoot;
    if (inside != top && inside.compare(0, top.size() + 1, top + "/") != 0) {
        logf("%s leads out of the game folder, so it isn't written", path.c_str());
        return false;
    }
    return writeFile(path, data, size);
}

static uint32_t readBits(const uint8_t *data, size_t &pos, size_t end, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++) {
        uint32_t bit = pos < end ? (data[pos >> 3] >> (7 - (pos & 7))) & 1 : 0;
        v = v << 1 | bit;
        pos++;
    }
    return v;
}

// SPB: big-endian width and height, then an MSB-first bit stream with the blue, green and red planes in turn. Each
// plane starts with the first pixel's 8-bit value, then codes groups of four pixels with a 3-bit code: 0 repeats the
// previous value, 1..5 give each pixel a delta of code+2 bits, 6 gives raw 8-bit values, and 7 is followed by one
// bit choosing 1- or 2-bit deltas. A delta with its low bit set adds (v >> 1) + 1, otherwise it subtracts v >> 1.
// Pixels run in serpentine order, top row first: even rows left to right, odd rows right to left.
bool decodeSpb(const uint8_t *data, size_t size, Bytes &bmp) {
    if (size < 4) return false;
    uint32_t w = be16(data), h = be16(data + 2);
    if (!w || !h) return false;
    // Each plane needs at least its 8-bit seed and a 3-bit code per group of four pixels, so the data bounds the size.
    uint64_t groups = (uint64_t(w) * h + 2) / 4;
    if (3 * (8 + 3 * groups) > (uint64_t(size) - 4) * 8) {
        logf("SPB image %ux%u is larger than its data allows", w, h);
        return false;
    }
    size_t bitPos = 32, bitEnd = size * 8;
    auto bits = [&](int n) { return readBits(data, bitPos, bitEnd, n); };
    uint32_t stride = (w * 3 + 3) & ~3u;
    uint32_t pixels = w * h;
    bmp.assign(54 + size_t(stride) * h, 0);
    uint8_t *hdr = bmp.data();
    auto put32 = [](uint8_t *p, uint32_t v) {
        p[0] = uint8_t(v);
        p[1] = uint8_t(v >> 8);
        p[2] = uint8_t(v >> 16);
        p[3] = uint8_t(v >> 24);
    };
    hdr[0] = 'B';
    hdr[1] = 'M';
    put32(hdr + 2, uint32_t(bmp.size()));
    put32(hdr + 10, 54);
    put32(hdr + 14, 40);
    put32(hdr + 18, w);
    put32(hdr + 22, h);
    hdr[26] = 1;
    hdr[28] = 24;
    put32(hdr + 34, uint32_t(stride * h));
    std::vector<uint8_t> plane(pixels + 4);
    for (int channel = 0; channel < 3; channel++) {
        int c = int(bits(8));
        plane[0] = uint8_t(c);
        for (uint32_t n = 1; n < pixels; n += 4) {
            uint32_t code = bits(3);
            int m = code == 7 ? int(bits(1)) + 1 : int(code) + 2;  // the delta width, once per group
            for (int k = 0; k < 4; k++) {
                if (code == 0) {
                } else if (code == 6) {
                    c = int(bits(8));
                } else {
                    uint32_t v = bits(m);
                    c = (v & 1) ? c + int(v >> 1) + 1 : c - int(v >> 1);
                }
                plane[n + k] = uint8_t(c);
            }
        }
        uint32_t i = 0;
        for (uint32_t y = 0; y < h; y++) {
            uint8_t *row = bmp.data() + 54 + size_t(h - 1 - y) * stride;  // BMP rows run bottom-up
            for (uint32_t k = 0; k < w; k++, i++) {
                uint32_t x = (y & 1) ? w - 1 - k : k;
                row[x * 3 + channel] = plane[i];
            }
        }
    }
    return true;
}

// LZSS (.nsa compression type 2): an MSB-first bit stream. A 1 bit is followed by a literal byte; a 0 bit by an 8-bit
// position in a 256-byte ring and a 4-bit length, the run being length + 2 bytes copied from that position. The ring
// starts zero-filled with its write pointer at 239, so a run may read bytes nothing has written yet, which are zero.
// Worked out from two games' entries and checked against NScripter's own cursor bitmaps, which they decode to exactly.
bool decodeLzss(const uint8_t *data, size_t size, uint32_t originalSize, Bytes &out) {
    if (originalSize > (64u << 20)) {
        logf("LZSS entry of %u bytes is larger than any game file", originalSize);
        return false;
    }
    out.clear();
    out.reserve(originalSize);
    uint8_t ring[256] = {0};
    unsigned wp = 239;
    size_t bitPos = 0, bitEnd = size * 8;
    auto bits = [&](int n) { return readBits(data, bitPos, bitEnd, n); };
    while (out.size() < originalSize && bitPos + 9 <= bitEnd) {
        if (bits(1)) {
            uint8_t c = uint8_t(bits(8));
            out.push_back(c);
            ring[wp++ & 255] = c;
            continue;
        }
        if (bitPos + 12 > bitEnd) break;
        unsigned pos = bits(8), len = bits(4) + 2;
        for (unsigned i = 0; i < len && out.size() < originalSize; i++) {
            uint8_t c = ring[(pos + i) & 255];
            out.push_back(c);
            ring[wp++ & 255] = c;
        }
    }
    if (out.size() != originalSize) {
        logf("LZSS entry ended after %zu of %u bytes", out.size(), originalSize);
        return false;
    }
    return true;
}

// NBZ, the sound format of NScripter's nbzplgin.dll: the original file's size, big-endian, then a bzip2 stream.
bool isNbz(const Bytes &data) { return data.size() > 8 && data[4] == 'B' && data[5] == 'Z' && data[6] == 'h'; }

bool decodeNbz(const Bytes &data, Bytes &out) {
    if (!isNbz(data)) return false;
    uint32_t originalSize = be32(data.data());
    if (originalSize > (256u << 20)) {
        logf("NBZ file of %u bytes is larger than any game sound", originalSize);
        return false;
    }
    out.assign(originalSize, 0);
    unsigned int written = originalSize;
    int r = BZ2_bzBuffToBuffDecompress(reinterpret_cast<char *>(out.data()), &written,
                                       reinterpret_cast<char *>(const_cast<uint8_t *>(data.data() + 4)),
                                       unsigned(data.size() - 4), 0, 0);
    if (r != BZ_OK) {
        logf("NBZ file could not be decompressed (bzip2 error %d)", r);
        return false;
    }
    out.resize(written);
    return true;
}

}  // namespace vnns
