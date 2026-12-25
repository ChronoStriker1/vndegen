#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "archive.h"
#include "audio.h"
#include "engine.h"
#include "save.h"
#include "sjis.h"
#include "tables.h"
#include "ui.h"
#include "vnneko.h"

namespace fs = std::filesystem;

namespace {

struct FlowNode {
    uint32_t op = 0;
    uint32_t next = 0;
    uint32_t otherwise = 0;
    std::map<int, int32_t> p;
    std::map<int, std::string> s;
};

void put32(std::vector<uint8_t> &out, uint32_t v) {
    uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
    out.insert(out.end(), b, b + 4);
}

std::vector<uint8_t> makeScript(const std::vector<FlowNode> &nodes) {
    std::vector<uint8_t> out;
    const char magic[] = "NEKOSDK_ADVSCRIPT2";
    out.insert(out.end(), magic, magic + sizeof(magic));
    put32(out, uint32_t(nodes.size()));
    for (size_t i = 0; i < nodes.size(); i++) {
        const auto &n = nodes[i];
        put32(out, uint32_t(i + 1));
        put32(out, 1);
        put32(out, 0);
        put32(out, n.op);
        for (int k = 0; k < 32; k++) {
            auto it = n.p.find(k);
            put32(out, it == n.p.end() ? 0u : uint32_t(it->second));
        }
        put32(out, n.next);
        put32(out, n.otherwise);
        for (int k = 1; k < 16; k++) put32(out, 0);
        for (int k = 0; k < 33; k++) {
            auto it = n.s.find(k);
            if (it == n.s.end() || it->second.empty()) {
                put32(out, 0);
            } else {
                std::string sj = neko::sjis::fromUtf8(it->second);
                put32(out, uint32_t(sj.size() + 1));
                out.insert(out.end(), sj.begin(), sj.end());
                out.push_back(0);
            }
        }
    }
    return out;
}

std::vector<uint8_t> makeEmptyPak() {
    std::vector<uint8_t> out;
    const char hdr[] = "NEKOPACK4A";
    out.insert(out.end(), hdr, hdr + 10);
    const uint8_t tail[] = {4, 0, 0, 0, 0, 0, 0, 0};
    out.insert(out.end(), tail, tail + sizeof(tail));
    return out;
}

struct TempGame {
    fs::path root;
    fs::path data;
    explicit TempGame(const char *tag, const std::map<std::string, std::vector<uint8_t>> &files) {
        static int seq = 0;
        root = fs::temp_directory_path() / ("nekosdk-test-" + std::string(tag) + "-" + std::to_string(++seq));
        data = root / "data";
        fs::remove_all(root);
        fs::create_directories(data);
        auto all = files;
        if (!all.count("obj.pak")) all["obj.pak"] = makeEmptyPak();
        for (const auto &[rel, bytes] : all) {
            bool isPak = rel.size() >= 4 && rel.compare(rel.size() - 4, 4, ".pak") == 0;
            fs::path p = isPak ? (root / rel) : (root / "sys_1" / rel);
            fs::create_directories(p.parent_path());
            std::ofstream f(p, std::ios::binary);
            f.write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
        }
    }
    ~TempGame() { fs::remove_all(root); }
};

std::vector<uint8_t> bytesOf(const std::string &s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

void testRinjinMainStoryUsesMainFlow1() {
    std::string init = "UserDataDirectory\t" + neko::sjis::fromUtf8("waffle\\隣人に壊されていく俺の妻") + "\n"
                       "FirstFlow\tflow\\first.txt\n"
                       "MainFlow1\tflow\\main1.txt\n";
    TempGame game("rinjin", {
        {"cfg/init.ini", bytesOf(init)},
        {"flow/first.txt", makeScript({
            {0, 2, 0, {}, {}},
            {1, 3, 0, {}, {{1, "scr\\p.txt"}}},
            {2, 0, 0, {}, {}},
        })},
        {"flow/main1.txt", makeScript({
            {0, 2, 0, {}, {}},
            {1, 3, 0, {}, {{1, "scr\\m.txt"}}},
            {2, 0, 0, {}, {}},
        })},
        {"scr/p.txt", makeScript({{0, 2, 0, {}, {}}, {5, 0, 0, {}, {{2, "prologue"}}}})},
        {"scr/m.txt", makeScript({{0, 2, 0, {}, {}}, {5, 0, 0, {}, {{2, "main"}}}})},
    });
    VNNekoLaunch launch{game.root.c_str(), game.data.c_str(), nullptr, NEKO_FONTS_DIR, nullptr};
    VNNekoEngine *e = vnneko_start(&launch);
    assert(e != nullptr);
    assert(vnneko_debug_press(e, "start_main"));
    for (int i = 0; i < 20; i++) vnneko_step(e, 16);
    const char *status = vnneko_debug_status(e);
    assert(vnneko_problem(e) == nullptr);
    assert(std::string(status).find("scr\\m.txt") != std::string::npos);
    vnneko_stop(e);
}

std::vector<uint8_t> makeBmp(int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    int row = (w * 3 + 3) & ~3;
    std::vector<uint8_t> d;
    d.push_back('B');
    d.push_back('M');
    put32(d, uint32_t(54 + row * h));
    put32(d, 0);
    put32(d, 54);
    put32(d, 40);
    put32(d, uint32_t(w));
    put32(d, uint32_t(h));
    uint8_t planesBpp[] = {1, 0, 24, 0};
    d.insert(d.end(), planesBpp, planesBpp + 4);
    put32(d, 0);
    put32(d, uint32_t(row * h));
    put32(d, 0);
    put32(d, 0);
    put32(d, 0);
    put32(d, 0);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            d.push_back(b);
            d.push_back(g);
            d.push_back(r);
        }
        while (int(d.size() - 54) % row != 0) d.push_back(0);
    }
    return d;
}

std::vector<uint8_t> makePak(const std::vector<std::pair<std::string, std::vector<uint8_t>>> &entries) {
    std::vector<uint8_t> index, body;
    size_t header = 14;
    for (const auto &[name, plain] : entries) header += 4 + name.size() + 1 + 8;
    for (const auto &[name, plain] : entries) {
        auto packed = neko::packEntry(plain);
        uint32_t key = 0;
        for (char ch : name) key += uint32_t(int32_t(int8_t(ch)));
        put32(index, uint32_t(name.size() + 1));
        index.insert(index.end(), name.begin(), name.end());
        index.push_back(0);
        put32(index, uint32_t(header + body.size()) ^ key);
        put32(index, uint32_t(packed.size()) ^ key);
        body.insert(body.end(), packed.begin(), packed.end());
    }
    std::vector<uint8_t> out;
    const char hdr[] = "NEKOPACK4A";
    out.insert(out.end(), hdr, hdr + 10);
    put32(out, uint32_t(index.size()));
    out.insert(out.end(), index.begin(), index.end());
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

void testSustainedShakeBlurAndLockResetOnStoryChange() {
    std::string init = "UserDataDirectory\tvndegen\\widgettest\n"
                       "FirstFlow\tflow\\f1.txt\n"
                       "MainFlow\tflow\\f2.txt\n";
    std::string msgBtn = "#inner Title\nobj\\box.bmp\n0\n10,10\n1,5\n0,0\n0,1\n0,2\n0,3\n0,4\nnone\n0,0\n1,1\n##\n";
    auto f1 = makeScript({
        {0, 2, 0, {}, {}},
        {1, 3, 0, {}, {{1, "scr\\shake.txt"}}},
        {2, 0, 0, {}, {}},
    });
    auto f2 = makeScript({
        {0, 2, 0, {}, {}},
        {1, 3, 0, {}, {{1, "scr\\still.txt"}}},
        {2, 0, 0, {}, {}},
    });
    auto f3 = makeScript({
        {0, 2, 0, {}, {}},
        {1, 3, 0, {}, {{1, "scr\\burst.txt"}}},
        {2, 0, 0, {}, {}},
    });
    auto shakeScene = makeScript({
        {0, 2, 0, {}, {}},
        {55, 3, 0, {{0, 4}, {1, 10}, {2, 30}, {3, 10}, {4, 30}}, {}},
        {74, 4, 0, {{0, 200}}, {}},
        {140, 5, 0, {}, {{1, "0"}}},
        {2, 0, 0, {{0, 100000}}, {}},
    });
    auto stillScene = makeScript({
        {0, 2, 0, {}, {}},
        {2, 0, 0, {{0, 100000}}, {}},
    });
    auto burstScene = makeScript({
        {0, 2, 0, {}, {}},
        {15, 3, 0, {{0, 0}, {1, 200}, {2, 200}, {3, 100}}, {{1, "obj\\box.bmp"}}},
        {9, 4, 0, {{0, 0}, {1, 0}}, {}},
        {53, 5, 0, {{0, 4}}, {}},
        {2, 0, 0, {{0, 100000}}, {}},
    });
    TempGame game("effects", {
        {"cfg/init.ini", bytesOf(init)},
        {"cfg/msg_button.ini", bytesOf(msgBtn)},
        {"obj.pak", makePak({{"box.bmp", makeBmp(40, 40, 255, 255, 255)}})},
        {"flow/f1.txt", f1},
        {"flow/f2.txt", f2},
        {"flow/f3.txt", f3},
        {"scr/shake.txt", shakeScene},
        {"scr/still.txt", stillScene},
        {"scr/burst.txt", burstScene},
    });
    vnneko_debug_table_prefix("screen defaults\ndefault confirm_title 0\n\n");
    VNNekoLaunch launch{game.root.c_str(), game.data.c_str(), nullptr, NEKO_FONTS_DIR, nullptr};
    VNNekoEngine *e = vnneko_start(&launch);
    vnneko_debug_table_prefix("");
    assert(e != nullptr);
    assert(vnneko_debug_jump(e, "flow\\f1.txt", 0));
    vnneko_step(e, 16);
    int w = 0, h = 0;
    bool changed = false;
    vnneko_frame(e, &w, &h, &changed);
    vnneko_step(e, 16);
    vnneko_frame(e, &w, &h, &changed);
    assert(changed);

    assert(vnneko_debug_press(e, "Title"));
    vnneko_step(e, 16);
    assert(vnneko_debug_jump(e, "flow\\f2.txt", 0));
    for (int i = 0; i < 30; i++) {
        vnneko_step(e, 16);
        vnneko_frame(e, &w, &h, &changed);
    }
    vnneko_step(e, 16);
    vnneko_frame(e, &w, &h, &changed);
    assert(!changed);

    assert(vnneko_debug_jump(e, "flow\\f1.txt", 0));
    vnneko_step(e, 16);
    assert(vnneko_debug_press(e, "Title"));
    vnneko_step(e, 16);
    assert(vnneko_debug_jump(e, "flow\\f3.txt", 0));
    vnneko_step(e, 16);
    const uint8_t *fA = vnneko_frame(e, &w, &h, &changed);
    std::vector<uint8_t> snapA(fA, fA + size_t(w) * size_t(h) * 4);
    vnneko_step(e, 50);
    const uint8_t *fB = vnneko_frame(e, &w, &h, &changed);
    bool moved = std::memcmp(snapA.data(), fB, snapA.size()) != 0;
    assert(moved);
    vnneko_stop(e);
}

}  // namespace

int main() {
    testRinjinMainStoryUsesMainFlow1();
    testSustainedShakeBlurAndLockResetOnStoryChange();
    std::printf("nekosdk_test passed\n");
    return 0;
}
