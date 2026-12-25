#include "font.h"

#include "vnfont.h"
#include "../../../../../Engines/Shared/vnfontface.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace fs = std::filesystem;

namespace wolf {

namespace {

uint16_t be16(const std::vector<uint8_t> &d, size_t at) { return at + 2 <= d.size() ? uint16_t(d[at] << 8 | d[at + 1]) : 0; }
uint32_t be32(const std::vector<uint8_t> &d, size_t at) { return uint32_t(be16(d, at)) << 16 | be16(d, at + 2); }

void appendUtf8(std::string &out, uint32_t cp) {
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) {
        out += char(0xC0 | cp >> 6);
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | cp >> 12);
        out += char(0x80 | (cp >> 6 & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | cp >> 18);
        out += char(0x80 | (cp >> 12 & 0x3F));
        out += char(0x80 | (cp >> 6 & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

std::string normalized(const std::string &name) {
    std::string out(name.size() + 1, '\0');
    if (!vnfont_normalize(name.c_str(), out.data(), out.size())) return name;
    out.resize(std::strlen(out.c_str()));
    return out;
}

using FontSource = vnfont::FontSource;

// A font the game ships in its folder or its Data folder, matched by any of its family names.
bool findGameFont(const GameFiles &files, const std::string &want, FontSource &out) {
    if (want.empty()) return false;
    std::string key = normalized(want);
    for (const fs::path &dir : {files.root(), files.dataFolder()}) {
        std::error_code ec;
        for (auto &entry : fs::directory_iterator(dir, ec)) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (ext != ".ttf" && ext != ".otf" && ext != ".ttc") continue;
            auto data = readWholeFile(entry.path());
            int faces = data.size() >= 12 && be32(data, 0) == 0x74746366 ? int(be32(data, 8)) : 1;
            for (int face = 0; face < faces && face < 16; face++) {
                auto names = fontFamilyNames(data, face);
                names.push_back(entry.path().stem().string());
                for (auto &n : names) {
                    if (normalized(n) == key) {
                        out.data = std::move(data);
                        out.face = face;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool findPackFont(const std::string &name, FontSource &out) {
#ifdef WOLF_FONTS_DIR
    // The app reads the font pack's table at launch; the Linux test host reads it here.
    static std::once_flag once;
    std::call_once(once, [] {
        const char *dirs[] = {WOLF_FONTS_DIR};
        vnfont_init(WOLF_FONTS_DIR "/fonts.tsv", dirs, 1);
    });
#endif
    vnfont_match m;
    if (name.empty() || !vnfont_resolve(name.c_str(), 0, 0, &m)) return false;
    out.data = readWholeFile(m.path);
    out.face = m.face;
    return !out.data.empty();
}

#if __APPLE__

class CoreTextFont : public Font {
public:
    explicit CoreTextFont(const FontSource *src) : face_(src) {}
    bool glyph(uint32_t cp, int px, bool bold, GlyphImage &out) override { return face_.glyph(cp, px, bold, out); }
    int ascent(int px) override { return face_.ascent(px); }

private:
    vnfont::Face face_;
};

#else

class FreeTypeFont : public Font {
public:
    explicit FreeTypeFont(std::vector<FontSource> sources) {
        for (auto &s : sources) {
            auto f = std::make_unique<vnfont::Face>(std::move(s));
            if (f->ok()) faces_.push_back(std::move(f));
        }
    }
    bool glyph(uint32_t cp, int px, bool bold, GlyphImage &out) override {
        for (auto &f : faces_)
            if (f->glyph(cp, px, bold, out)) return true;
        return false;
    }
    int ascent(int px) override { return faces_.empty() ? px * 86 / 100 : faces_.front()->ascent(px); }

private:
    std::vector<std::unique_ptr<vnfont::Face>> faces_;
};

#endif

}  // namespace

std::vector<std::string> fontFamilyNames(const std::vector<uint8_t> &d, int face) {
    std::vector<std::string> names;
    size_t base = 0;
    if (be32(d, 0) == 0x74746366) {  // 'ttcf', a collection
        if (face >= int(be32(d, 8))) return names;
        base = be32(d, 12 + size_t(face) * 4);
    }
    uint16_t tables = be16(d, base + 4);
    size_t nameAt = 0;
    for (uint16_t i = 0; i < tables; i++) {
        size_t rec = base + 12 + size_t(i) * 16;
        if (be32(d, rec) == 0x6E616D65) nameAt = be32(d, rec + 8);  // 'name'
    }
    if (!nameAt) return names;
    uint16_t count = be16(d, nameAt + 2);
    size_t strings = nameAt + be16(d, nameAt + 4);
    for (uint16_t i = 0; i < count; i++) {
        size_t rec = nameAt + 6 + size_t(i) * 12;
        uint16_t platform = be16(d, rec), nameId = be16(d, rec + 6);
        uint16_t len = be16(d, rec + 8), off = be16(d, rec + 10);
        if (nameId != 1 && nameId != 4 && nameId != 16) continue;
        size_t at = strings + off;
        if (at + len > d.size()) continue;
        std::string s;
        if (platform == 3 || platform == 0) {  // UTF-16BE
            for (size_t k = 0; k + 1 < len; k += 2) {
                uint32_t cp = be16(d, at + k);
                if (cp >= 0xD800 && cp < 0xDC00 && k + 3 < len) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (be16(d, at + k + 2) - 0xDC00);
                    k += 2;
                }
                appendUtf8(s, cp);
            }
        } else {
            s.assign(reinterpret_cast<const char *>(d.data() + at), len);
        }
        if (!s.empty()) names.push_back(s);
    }
    return names;
}

std::unique_ptr<Font> openFont(const GameFiles &files, const std::string &faceName) {
    FontSource primary;
    bool found = findGameFont(files, faceName, primary) || findPackFont(faceName, primary);
#if __APPLE__
    return std::make_unique<CoreTextFont>(found ? &primary : nullptr);
#else
    std::vector<FontSource> sources;
    if (found) sources.push_back(std::move(primary));
    FontSource gothic;
    if (findPackFont("MS Gothic", gothic)) sources.push_back(std::move(gothic));
    if (const char *fallback = std::getenv("WOLF_FALLBACK_FONT")) {
        FontSource f;
        f.data = readWholeFile(fallback);
        if (!f.data.empty()) sources.push_back(std::move(f));
    }
    return std::make_unique<FreeTypeFont>(std::move(sources));
#endif
}

}  // namespace wolf
