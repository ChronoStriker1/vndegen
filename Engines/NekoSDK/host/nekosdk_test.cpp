#include <cassert>
#include <cstdio>
#include <cstdlib>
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

void clickAt(VNNekoEngine *e, float x, float y) {
    vnneko_mouse_move(e, x, y);
    vnneko_mouse_button(e, 0, true);
    vnneko_mouse_button(e, 0, false);
}

void testReplayDuringGoodTimingDoesNotPlayExtensionScripts() {
    std::string init = "UserDataDirectory\twaffle\\mother3\n"
                       "FirstFlow\tflow\\t.txt\n";
    auto btn = [](const char *name, int x) {
        return std::string("#inner ") + name + "\nobj\\b.bmp\n2\n" + std::to_string(x) + ",600\n1,5\n0,0\n0,1\n0,2\n0,3\n0,4\nnone\n0,0\n1,1\n##\n";
    };
    std::string gtCfg = "#Extension\ngt\\scr\\onex.txt\n##\n"
                        "#GroupA\ngt\\scr\\oneA1.txt\n##\n"
                        "#GroupB\ngt\\scr\\oneB1.txt\n##\n"
                        "#GroupC\ngt\\scr\\oneC1.txt\n##\n"
                        "#Ejaculate\ngt\\scr\\onee.txt\n##\n";
    auto oneLine = makeScript({{0, 2, 0, {}, {}}, {5, 0, 0, {}, {{2, "x"}}}});
    auto mainScene = makeScript({
        {0, 2, 0, {}, {}},
        {153, 3, 0, {}, {{1, "gt\\cfg\\one.txt"}}},
        {5, 4, 0, {}, {{2, "before"}}},
        {154, 5, 0, {}, {}},
        {5, 0, 0, {}, {{2, "after"}}},
    });
    TempGame game("gtreplay", {
        {"cfg/init.ini", bytesOf(init)},
        {"cfg/msg_button.ini", bytesOf(btn("Extension", 1000) + btn("Config", 900))},
        {"cfg/play_view.ini", bytesOf("0\tobj\\b.bmp\t-1\t0\tflow\\replay.txt\tscr\\unlocked.txt\n")},
        {"obj.pak", makePak({{"b.bmp", makeBmp(40, 100, 255, 0, 255)}})},
        {"flow/t.txt", makeScript({
            {0, 2, 0, {}, {}},
            {1, 3, 0, {}, {{1, "scr\\s1.txt"}}},
            {2, 0, 0, {}, {}},
        })},
        {"flow/replay.txt", makeScript({
            {0, 2, 0, {}, {}},
            {1, 3, 0, {}, {{1, "scr\\r1.txt"}}},
            {2, 0, 0, {}, {}},
        })},
        {"scr/s1.txt", mainScene},
        {"scr/r1.txt", oneLine},
        {"gt/cfg/one.txt", bytesOf(gtCfg)},
        {"gt/scr/onex.txt", oneLine},
        {"gt/scr/oneA1.txt", oneLine},
        {"gt/scr/oneB1.txt", oneLine},
        {"gt/scr/oneC1.txt", oneLine},
        {"gt/scr/onee.txt", oneLine},
    });
    {
        fs::path seenPath = game.data / "AppData" / "Roaming" / "waffle" / "mother3" / "save" / "vndegen_seen.txt";
        fs::create_directories(seenPath.parent_path());
        std::ofstream f(seenPath);
        f << "scr\\unlocked.txt\n";
    }
    VNNekoLaunch launch{game.root.c_str(), game.data.c_str(), nullptr, NEKO_FONTS_DIR, nullptr};
    VNNekoEngine *e = vnneko_start(&launch);
    assert(e != nullptr);
    assert(vnneko_debug_press(e, "start"));
    for (int i = 0; i < 40; i++) vnneko_step(e, 16);
    assert(std::string(vnneko_debug_status(e)).find("scr\\s1.txt") != std::string::npos);
    assert(vnneko_debug_press(e, "Extension"));
    clickAt(e, 0.5f, 0.3f);
    for (int i = 0; i < 40; i++) vnneko_step(e, 16);
    assert(std::string(vnneko_debug_status(e)).find("gt\\scr\\onex.txt") != std::string::npos);

    assert(vnneko_debug_press(e, "Config"));
    vnneko_step(e, 16);
    assert(vnneko_debug_press(e, "nav_scene"));
    vnneko_step(e, 16);
    clickAt(e, 340.0f / 1280.0f, 120.0f / 720.0f);
    for (int i = 0; i < 40; i++) vnneko_step(e, 16);
    assert(std::string(vnneko_debug_status(e)).find("scr\\r1.txt") != std::string::npos);

    clickAt(e, 0.5f, 0.3f);
    for (int i = 0; i < 40; i++) vnneko_step(e, 16);
    std::string after = vnneko_debug_status(e);
    assert(after.find("gt\\scr\\") == std::string::npos);
    assert(after.find("scene") != std::string::npos);

    assert(vnneko_debug_press(e, "back"));
    for (int i = 0; i < 40; i++) vnneko_step(e, 16);
    assert(std::string(vnneko_debug_status(e)).find("gt\\scr\\onex.txt") != std::string::npos);
    vnneko_stop(e);
}

void put16(std::vector<uint8_t> &out, uint16_t v) {
    out.push_back(uint8_t(v));
    out.push_back(uint8_t(v >> 8));
}

std::vector<uint8_t> makeWav(int seconds) {
    uint32_t frames = uint32_t(44100 * seconds);
    std::vector<uint8_t> d;
    const char riff[] = "RIFF";
    d.insert(d.end(), riff, riff + 4);
    put32(d, 36 + frames * 4);
    const char wave[] = "WAVEfmt ";
    d.insert(d.end(), wave, wave + 8);
    put32(d, 16);
    put16(d, 1);
    put16(d, 2);
    put32(d, 44100);
    put32(d, 44100 * 4);
    put16(d, 4);
    put16(d, 16);
    const char dataTag[] = "data";
    d.insert(d.end(), dataTag, dataTag + 4);
    put32(d, frames * 4);
    for (uint32_t i = 0; i < frames * 2; i++) put16(d, 16384);
    return d;
}

neko::SaveData readSaveSlot(const fs::path &saveDir, int slot, const neko::SaveLayout &layout) {
    char name[32];
    std::snprintf(name, sizeof(name), "save%03d.sav", slot);
    std::ifstream f(saveDir / name, std::ios::binary);
    assert(f.good());
    std::vector<uint8_t> packed((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto plain = neko::unpackEntry(packed.data(), packed.size());
    assert(!plain.empty());
    neko::SaveData out;
    assert(neko::parseSave(plain, layout, out));
    return out;
}

void assertSavesMatch(const neko::SaveData &a, const neko::SaveData &b) {
    assert(a.flow == b.flow);
    assert(a.flowNode == b.flowNode);
    assert(a.scene == b.scene);
    assert(a.node == b.node);
    assert(a.windowShown == b.windowShown);
    assert(a.current.name == b.current.name);
    assert(a.current.text == b.current.text);
    assert(a.current.voice == b.current.voice);
    assert(a.variables == b.variables);
    assert(a.choiceImage == b.choiceImage);
    assert(a.backlog.size() == b.backlog.size());
    for (size_t i = 0; i < a.backlog.size(); i++) {
        assert(a.backlog[i].name == b.backlog[i].name);
        assert(a.backlog[i].text == b.backlog[i].text);
    }
    assert(a.sounds.size() == b.sounds.size());
    for (size_t i = 0; i < a.sounds.size(); i++) {
        assert(a.sounds[i].index == b.sounds[i].index);
        assert(a.sounds[i].path == b.sounds[i].path);
        assert(a.sounds[i].volume == b.sounds[i].volume);
        assert(a.sounds[i].pan == b.sounds[i].pan);
        assert(a.sounds[i].playing == b.sounds[i].playing);
    }
}

void testSoundVolumeAndPanSavedAndRoundTripped() {
    std::string init = "UserDataDirectory\twaffle\\x2019_retry\n"
                       "FirstFlow\tflow\\t.txt\n";
    auto wav = makeWav(2);
    TempGame game("soundsave", {
        {"cfg/init.ini", bytesOf(init)},
        {"bgm.pak", makePak({{"b.wav", wav}})},
        {"se.pak", makePak({{"e.wav", wav}})},
        {"flow/t.txt", makeScript({
            {0, 2, 0, {}, {}},
            {1, 3, 0, {}, {{1, "scr\\s.txt"}}},
            {2, 0, 0, {}, {}},
        })},
        {"scr/s.txt", makeScript({
            {0, 2, 0, {}, {}},
            {30, 3, 0, {{0, 0}, {1, 100}, {2, 0}, {3, 0}, {4, 0}}, {{1, "bgm\\b.wav"}}},
            {35, 4, 0, {{0, 2}, {1, 90}, {2, 0}, {3, 0}, {4, 0}}, {{1, "se\\e.wav"}}},
            {33, 5, 0, {{0, 0}, {1, 40}, {2, 0}}, {}},
            {34, 6, 0, {{0, 0}, {1, -50}, {2, 0}}, {}},
            {38, 7, 0, {{0, 2}, {1, 35}, {2, 0}}, {}},
            {39, 8, 0, {{0, 2}, {1, 60}, {2, 0}}, {}},
            {5, 0, 0, {}, {{2, "saved line"}}},
        })},
    });
    VNNekoLaunch launch{game.root.c_str(), game.data.c_str(), nullptr, NEKO_FONTS_DIR, nullptr};
    VNNekoEngine *e = vnneko_start(&launch);
    assert(e != nullptr);
    assert(vnneko_debug_jump(e, "flow\\t.txt", 0));
    for (int i = 0; i < 40; i++) vnneko_step(e, 16);
    assert(vnneko_debug_save(e, 1));

    const neko::SaveLayout *layout = neko::saveLayout("waffle\\x2019_retry");
    assert(layout != nullptr);
    fs::path saveDir = game.data / "AppData" / "Roaming" / "waffle" / "x2019_retry" / "save";
    neko::SaveData d1 = readSaveSlot(saveDir, 1, *layout);
    bool sawBgm = false, sawSe = false;
    for (const auto &s : d1.sounds) {
        if (s.index == 0) {
            assert(s.playing);
            assert(s.volume == 40);
            assert(s.pan == -50);
            sawBgm = true;
        } else if (s.index == 62) {
            assert(s.playing);
            assert(s.volume == 35);
            assert(s.pan == 60);
            sawSe = true;
        }
    }
    assert(sawBgm && sawSe);

    assert(vnneko_debug_load(e, 1));
    vnneko_step(e, 16);
    assert(vnneko_debug_save(e, 2));
    neko::SaveData d2 = readSaveSlot(saveDir, 2, *layout);
    assertSavesMatch(d1, d2);

    assert(vnneko_debug_load(e, 2));
    vnneko_step(e, 16);
    assert(vnneko_debug_save(e, 3));
    neko::SaveData d3 = readSaveSlot(saveDir, 3, *layout);
    assertSavesMatch(d1, d3);
    vnneko_stop(e);
}

void testFunbagFantasy1BackVoiceSwitchMutesBackVoice() {
    std::string init = "UserDataDirectory\twaffle\\funbagfantasy\n"
                       "FirstFlow\tflow\\t.txt\n";
    std::string msgBtn = "#inner Config\nobj\\h001_002.bmp\n0\n10,10\n1,5\n0,0\n0,1\n0,2\n0,3\n0,4\nnone\n0,0\n1,1\n##\n";
    TempGame game("fbf1bv", {
        {"cfg/init.ini", bytesOf(init)},
        {"cfg/msg_button.ini", bytesOf(msgBtn)},
        {"cfg/voice_type.ini", bytesOf("#type 50\nbgv\n##\n")},
        {"obj.pak", makePak({{"h001_002.bmp", makeBmp(80, 100, 255, 255, 255)}})},
        {"voice.pak", makePak({{"bgv_01.wav", makeWav(2)}})},
        {"flow/t.txt", makeScript({
            {0, 2, 0, {}, {}},
            {1, 3, 0, {}, {{1, "scr\\s.txt"}}},
            {2, 0, 0, {}, {}},
        })},
        {"scr/s.txt", makeScript({
            {0, 2, 0, {}, {}},
            {41, 3, 0, {{0, 0}, {1, 100}, {2, 0}, {3, 0}, {4, 0}}, {{1, "voice\\bgv_01.wav"}}},
            {2, 0, 0, {{0, 100000}}, {}},
        })},
    });
    VNNekoLaunch launch{game.root.c_str(), game.data.c_str(), nullptr, NEKO_FONTS_DIR, nullptr};
    VNNekoEngine *e = vnneko_start(&launch);
    assert(e != nullptr);
    assert(vnneko_debug_jump(e, "flow\\t.txt", 0));
    for (int i = 0; i < 5; i++) vnneko_step(e, 16);
    float buf[512] = {};
    vnneko_audio_render(e, buf, 256);
    assert(buf[200] > 0.1f);

    assert(vnneko_debug_press(e, "Config"));
    vnneko_step(e, 16);
    clickAt(e, 925.0f / 1280.0f, 525.0f / 720.0f);
    std::memset(buf, 0, sizeof(buf));
    vnneko_audio_render(e, buf, 256);
    assert(buf[200] == 0.0f);

    clickAt(e, 810.0f / 1280.0f, 525.0f / 720.0f);
    std::memset(buf, 0, sizeof(buf));
    vnneko_audio_render(e, buf, 256);
    assert(buf[200] > 0.1f);
    vnneko_stop(e);
}

void testCorruptWavChunkSizeDoesNotHang() {
    neko::Audio audio;
    for (uint32_t badSize : {0xFFFFFFF8u, 0xFFFFFFF7u}) {
        auto wav = std::make_shared<std::vector<uint8_t>>();
        const char hdr[] = "RIFF\x24\x00\x00\x00WAVELIST";
        wav->insert(wav->end(), hdr, hdr + 16);
        put32(*wav, badSize);
        wav->resize(32, 0);
        assert(audio.open(wav) == 0);
    }
}

void testRandSeededOnEngineStart() {
    std::srand(1);
    int a = std::rand(), b = std::rand(), c = std::rand();
    std::srand(1);
    TempGame game("seed", {
        {"cfg/init.ini", bytesOf("FirstFlow\tflow\\t.txt\n")},
        {"flow/t.txt", makeScript({{0, 2, 0, {}, {}}, {2, 0, 0, {}, {}}})},
    });
    VNNekoLaunch launch{game.root.c_str(), game.data.c_str(), nullptr, NEKO_FONTS_DIR, nullptr};
    VNNekoEngine *e = vnneko_start(&launch);
    assert(e != nullptr);
    int x = std::rand(), y = std::rand(), z = std::rand();
    vnneko_stop(e);
    assert(!(x == a && y == b && z == c));
}

void testFailedSeenAndReadWritesRetryOnExit() {
    std::string init = "UserDataDirectory\twaffle\\x2019_retry\n"
                       "FirstFlow\tflow\\t.txt\n";
    std::string msgBtn = "#inner Title\nobj\\b.bmp\n0\n10,10\n1,5\n0,0\n0,1\n0,2\n0,3\n0,4\nnone\n0,0\n1,1\n##\n";
    TempGame game("retrywrite", {
        {"cfg/init.ini", bytesOf(init)},
        {"cfg/msg_button.ini", bytesOf(msgBtn)},
        {"obj.pak", makePak({{"b.bmp", makeBmp(40, 100, 255, 255, 255)}})},
        {"flow/t.txt", makeScript({
            {0, 2, 0, {}, {}},
            {1, 3, 0, {}, {{1, "scr\\s1.txt"}}},
            {1, 4, 0, {}, {{1, "scr\\s2.txt"}}},
            {2, 0, 0, {}, {}},
        })},
        {"scr/s1.txt", makeScript({{0, 2, 0, {}, {}}, {5, 0, 0, {}, {{2, "one"}}}})},
        {"scr/s2.txt", makeScript({{0, 2, 0, {}, {}}, {5, 0, 0, {}, {{2, "two"}}}})},
    });
    fs::path saveDir = game.data / "AppData" / "Roaming" / "waffle" / "x2019_retry" / "save";
    fs::create_directories(saveDir / "vndegen_seen.txt");
    fs::create_directories(saveDir / "vndegen_read.txt");

    vnneko_debug_table_prefix("screen defaults\ndefault confirm_title 0\n\n");
    VNNekoLaunch launch{game.root.c_str(), game.data.c_str(), nullptr, NEKO_FONTS_DIR, nullptr};
    VNNekoEngine *e = vnneko_start(&launch);
    vnneko_debug_table_prefix("");
    assert(e != nullptr);
    assert(vnneko_debug_jump(e, "flow\\t.txt", 0));
    for (int i = 0; i < 40; i++) vnneko_step(e, 16);
    clickAt(e, 0.5f, 0.3f);
    for (int i = 0; i < 40; i++) vnneko_step(e, 16);
    assert(vnneko_debug_press(e, "Title"));

    fs::remove(saveDir / "vndegen_seen.txt");
    fs::remove(saveDir / "vndegen_read.txt");
    vnneko_stop(e);

    assert(fs::is_regular_file(saveDir / "vndegen_seen.txt"));
    assert(fs::is_regular_file(saveDir / "vndegen_read.txt"));
}

void testAnimotherConfigButtonsAlignedAcrossTabs() {
    neko::Files files;
    neko::Images images(files);
    auto screens = neko::parseScreens(neko::menuTable("waffle\\animother"), images, [](const std::string &) {});
    auto posOf = [&](const char *screen, const char *action) -> std::pair<int, int> {
        const auto &btns = screens.at(screen).buttons;
        for (const auto &b : btns)
            if (b.action == action) return {b.x, b.y};
        assert(false);
        return {-1, -1};
    };
    for (const char *tab : {"config", "config2", "config3"}) {
        assert((posOf(tab, "cfg_defaults") == std::pair<int, int>{816, 33}));
        assert((posOf(tab, "cfg_undo") == std::pair<int, int>{910, 33}));
        assert((posOf(tab, "cfg_apply") == std::pair<int, int>{1004, 33}));
    }
}

void testFunbagFantasy1QuickSlotsPast100() {
    neko::Files files;
    neko::Images images(files);
    auto screens = neko::parseScreens(neko::menuTable("waffle\\funbagfantasy"), images, [](const std::string &) {});
    const auto *quick = screens.at("defaults").setting("quickslots");
    assert(quick != nullptr && quick->size() >= 2);
    assert(std::atoi((*quick)[0].c_str()) > 100);
}

void testMankitsuQuickSlotsPast90() {
    neko::Files files;
    neko::Images images(files);
    for (const char *game : {"waffle\\漫喫ハプニング", "waffle\\漫喫ハプニング特典ストーリー"}) {
        auto screens = neko::parseScreens(neko::menuTable(game), images, [](const std::string &) {});
        const auto *quick = screens.at("defaults").setting("quickslots");
        assert(quick != nullptr && quick->size() >= 2);
        assert(std::atoi((*quick)[0].c_str()) > 90);
    }
}

void testYabaiTreeShortLevelTokenDoesNotThrow() {
    std::string tree = "//Level1 notes\nLevel01Rank01Num\t3\nLevel01Rank01Ans\t0\n";
    TempGame game("yabaitree", {
        {"cfg/init.ini", bytesOf("UserDataDirectory\tvndegen\\treetest\n")},
        {"cfg/ayano_tree.ini", bytesOf(tree)},
        {"cfg/misuzu_tree.ini", bytesOf(tree)},
        {"cfg/rina_tree.ini", bytesOf(tree)},
    });
    VNNekoLaunch launch{game.root.c_str(), game.data.c_str(), nullptr, NEKO_FONTS_DIR, nullptr};
    VNNekoEngine *e = vnneko_start(&launch);
    assert(e != nullptr);
    for (int i = 0; i < 5; i++) vnneko_step(e, 16);
    assert(std::string(vnneko_debug_status(e)).find("part screen") != std::string::npos);
    vnneko_stop(e);
}

}  // namespace

int main() {
    testRandSeededOnEngineStart();
    testRinjinMainStoryUsesMainFlow1();
    testSustainedShakeBlurAndLockResetOnStoryChange();
    testReplayDuringGoodTimingDoesNotPlayExtensionScripts();
    testSoundVolumeAndPanSavedAndRoundTripped();
    testFunbagFantasy1BackVoiceSwitchMutesBackVoice();
    testCorruptWavChunkSizeDoesNotHang();
    testFailedSeenAndReadWritesRetryOnExit();
    testAnimotherConfigButtonsAlignedAcrossTabs();
    testFunbagFantasy1QuickSlotsPast100();
    testMankitsuQuickSlotsPast90();
    testYabaiTreeShortLevelTokenDoesNotThrow();
    std::printf("nekosdk_test passed\n");
    return 0;
}
