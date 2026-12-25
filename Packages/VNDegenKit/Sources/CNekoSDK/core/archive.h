// A game's files as the scripts name them: `bg\B300_000.bmp` means entry `B300_000.bmp` of `bg.pak`, unless a patch
// holds the same path outside its art folders. A patch's files also answer to its own name, as in `sys_5\cg\x.bmp`.
// Lookups ignore case, because scripts and archives disagree on it, as Windows lets them.
#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace neko {

using Bytes = std::shared_ptr<const std::vector<uint8_t>>;

class Files {
public:
    // Indexes every archive and patch folder in the game's folder. False when it holds no NEKOPACK4 archive.
    bool open(const std::string &root);
    // The file's bytes, or null when no archive or patch has it.
    Bytes read(const std::string &path) const;
    Bytes readBase(const std::string &path) const;
    bool exists(const std::string &path) const;
    // The path as the PC names it in a save: `sys_5\scr\x.txt` for a file a patch provides, as Test Game 92's PC saves
    // name its patched scripts, and the path as given otherwise.
    std::string savedName(const std::string &path) const;
    // Where a loose file lies on disk, for reading it in pieces, such as a movie; empty for one in an archive or missing.
    std::string loosePath(const std::string &path) const;
    // The size the archive stores for the file, or a loose file's size; -1 when no archive or patch has it.
    int64_t storedSize(const std::string &path) const;
    // Paths under a folder, such as `flow`, for tools. Lower case.
    std::vector<std::string> list(const std::string &folder) const;

private:
    struct Source {
        int priority = -1;
        int archive = -1;  // index into archives_; -1 for a loose file
        std::string loose;
        uint32_t offset = 0, size = 0;
        bool nested = false;
        std::string patch;  // the patch it comes from, such as sys_5, or empty
    };
    void add(const std::string &path, Source source);
    void addPatched(const std::string &patch, const std::string &path, const Source &source);
    // `patch` is the patch's name, such as `sys_5`, for an archive or folder of a patch, and empty for the base archives.
    void indexArchive(const std::string &file, const std::string &folder, int priority, const std::string &patch = {});
    void indexFolder(const std::string &dir, const std::string &prefix, int priority, const std::string &patch);
    std::vector<std::string> archives_;
    std::unordered_map<std::string, Source> index_, base_;
    Bytes readSource(const Source &s) const;
};

// Lower case with backslashes, the form the index uses.
std::string normalizedPath(std::string path);

// The container archive entries and save files share: the first 4 bytes XORed with a rolling key from the stored size,
// a zlib stream, and the unpacked size in the last 4 bytes. Empty when the data doesn't unpack.
std::vector<uint8_t> unpackEntry(const uint8_t *data, size_t size);

inline uint32_t rd32(const uint8_t *p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

}  // namespace neko
