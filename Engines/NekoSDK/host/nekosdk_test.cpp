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

}  // namespace

int main() {
    testRinjinMainStoryUsesMainFlow1();
    std::printf("nekosdk_test passed\n");
    return 0;
}
