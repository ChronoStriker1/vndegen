#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "engine.h"

namespace fs = std::filesystem;

struct TempDir {
    fs::path path;
    explicit TempDir(const char *prefix) {
        std::string tmpl = std::string("/tmp/") + prefix + "-XXXXXX";
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back(0);
        const char *root = mkdtemp(buf.data());
        assert(root);
        path = root;
    }
    ~TempDir() { fs::remove_all(path); }
};

static int stubGlyph(void *, uint32_t, int w, int h, int, uint8_t *cov) {
    std::memset(cov, 255, size_t(w) * size_t(h));
    return 1;
}

static bool hasColor(const vnns::Image &img, int x0, int y0, int x1, int y1, uint32_t color) {
    for (int y = std::max(0, y0); y < std::min(img.h, y1); y++) {
        const uint32_t *row = img.row(y);
        for (int x = std::max(0, x0); x < std::min(img.w, x1); x++)
            if ((row[x] & 0x00FFFFFFu) == (color & 0x00FFFFFFu)) return true;
    }
    return false;
}

static void testCselBtnColors() {
    vnns_set_glyph_function(stubGlyph, nullptr);
    TempDir dir("vnns-cselbtn");
    std::ofstream(dir.path / "0.txt")
        << "*define\ngame\n*start\n"
           "selectcolor #FF0000,#0000FF\n"
           "csel \"First\",*a,\"Second\",*b\n"
           "*customsel\n"
           "btndef \"\"\n"
           "cselbtn 0,1,20,20\n"
           "cselbtn 1,2,20,80\n"
           "btnwait %0\n"
           "cselgoto %0-1\n"
           "*a\nend\n*b\nend\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    engine.mouseMove(25, 25);
    assert(engine.step(16));
    assert(engine.wait_ == vnns::WaitKind::Button);
    const vnns::Image &f = engine.frame();
    assert(hasColor(f, 20, 20, 120, 60, vnns::rgba(0xFF, 0x00, 0x00)));
    assert(!hasColor(f, 20, 20, 120, 60, vnns::rgba(0x00, 0x00, 0xFF)));
    assert(hasColor(f, 20, 80, 120, 120, vnns::rgba(0x00, 0x00, 0xFF)));
    assert(!hasColor(f, 20, 80, 120, 120, vnns::rgba(0xFF, 0x00, 0x00)));
    vnns_set_glyph_function(nullptr, nullptr);
}

int main() {
    testCselBtnColors();
    return 0;
}
