#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <thread>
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

static void writeWav(const fs::path &path, int frames, int rate = 44100, int16_t sample = 1000) {
    uint32_t dataSize = uint32_t(frames) * 4;
    uint32_t riffSize = 36 + dataSize;
    std::vector<uint8_t> b(44 + dataSize, 0);
    auto u16 = [&](size_t at, uint16_t v) {
        b[at] = uint8_t(v);
        b[at + 1] = uint8_t(v >> 8);
    };
    auto u32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; i++) b[at + size_t(i)] = uint8_t(v >> (8 * i));
    };
    std::memcpy(&b[0], "RIFF", 4);
    u32(4, riffSize);
    std::memcpy(&b[8], "WAVEfmt ", 8);
    u32(16, 16);
    u16(20, 1);
    u16(22, 2);
    u32(24, uint32_t(rate));
    u32(28, uint32_t(rate) * 4);
    u16(32, 4);
    u16(34, 16);
    std::memcpy(&b[36], "data", 4);
    u32(40, dataSize);
    for (int i = 0; i < frames * 2; i++) u16(44 + size_t(i) * 2, uint16_t(sample));
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(b.data()), std::streamsize(b.size()));
}

static void testLoopBgmPendingCleared() {
    {
        TempDir dir("vnns-loopbgm-stop");
        writeWav(dir.path / "head.wav", 44100);
        writeWav(dir.path / "tail.wav", 44100);
        writeWav(dir.path / "other.wav", 44100);
        std::ofstream(dir.path / "0.txt")
            << "*define\ngame\n*start\n"
               "loopbgm \"head.wav\",\"tail.wav\"\n"
               "bgmstop\n"
               "click\n"
               "loopbgm \"head.wav\",\"tail.wav\"\n"
               "stop\n"
               "click\n"
               "loopbgm \"head.wav\",\"tail.wav\"\n"
               "bgmonce \"other.wav\"\n"
               "click\nend\n";
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        assert(engine.step(16));
        assert(!engine.loopBgmPending_);
        assert(engine.loopBgmTail_.empty());
        assert(engine.step(16));
        assert(!engine.audio_.playing(vnns::AudioMixer::kBgm));
        engine.mouseButton(1, true);
        engine.mouseButton(1, false);
        assert(engine.step(16));
        assert(!engine.loopBgmPending_);
        assert(engine.step(16));
        assert(!engine.audio_.playing(vnns::AudioMixer::kBgm));
        engine.mouseButton(1, true);
        engine.mouseButton(1, false);
        assert(engine.step(16));
        assert(!engine.loopBgmPending_);
        assert(engine.loopBgmHead_.empty());
        assert(engine.loopBgmTail_.empty());
        engine.audio_.stop(vnns::AudioMixer::kBgm);
        assert(engine.step(16));
        assert(!engine.audio_.playing(vnns::AudioMixer::kBgm));
    }
    {
        TempDir dir("vnns-loopbgm-reset");
        writeWav(dir.path / "head.wav", 44100);
        writeWav(dir.path / "tail.wav", 44100);
        std::ofstream(dir.path / "0.txt")
            << "*define\nglobalon\ngame\n*start\n"
               "if %200 == 1 goto *after\n"
               "mov %200,1\n"
               "loopbgm \"head.wav\",\"tail.wav\"\n"
               "reset\n"
               "*after\nclick\nend\n";
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        assert(engine.step(16));
        assert(!engine.loopBgmPending_);
        assert(engine.step(16));
        assert(!engine.audio_.playing(vnns::AudioMixer::kBgm));
    }
}

static float renderPeak(vnns::AudioMixer &audio) {
    float buf[1024 * 2] = {};
    float peak = 0;
    for (int i = 0; i < 40; i++) {
        audio.render(buf, 1024);
        for (float v : buf) peak = std::max(peak, std::fabs(v));
        if (peak > 0.01f) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return peak;
}

static void testLoopBgmSaveRoundTrip() {
    TempDir dir("vnns-loopbgm-save");
    writeWav(dir.path / "a.wav", 44100, 44100, 4000);
    writeWav(dir.path / "h.wav", 44100, 44100, 8000);
    writeWav(dir.path / "t.wav", 44100, 44100, 20000);
    std::ofstream(dir.path / "0.txt")
        << "*define\ngame\n*start\n"
           "bgm \"a.wav\"\n"
           "loopbgm \"h.wav\",\"t.wav\"\n"
           "saveoff\n"
           "savegame 1\n"
           "bgm \"(0.1)a.wav\"\n"
           "saveon\n"
           "saveoff\n"
           "savegame 2\n"
           "bgmonce \"(0.1)a.wav\"\n"
           "saveon\n"
           "saveoff\n"
           "savegame 3\n"
           "click\nend\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    assert(engine.step(16));
    assert(engine.loadSlot(1));
    assert(engine.bgmName_.empty());
    assert(!engine.bgmLoop_);
    assert(engine.loopBgmHead_ == "h.wav");
    assert(engine.loopBgmTail_ == "t.wav");
    assert(engine.audio_.playing(vnns::AudioMixer::kBgm));
    float peakT = renderPeak(engine.audio_);
    assert(peakT > 0.5f && peakT < 0.7f);

    engine.playBgm("(0.1)a.wav", false);
    assert(!engine.bgmLoop_);
    assert(engine.loadSlot(2));
    assert(engine.bgmName_ == "(0.1)a.wav");
    assert(engine.bgmLoop_);
    assert(engine.loopBgmHead_.empty() && engine.loopBgmTail_.empty());
    assert(engine.audio_.playing(vnns::AudioMixer::kBgm));
    float peakA = renderPeak(engine.audio_);
    assert(peakA > 0.08f && peakA < 0.2f);

    assert(engine.loadSlot(3));
    assert(engine.bgmName_.empty());
    assert(!engine.bgmLoop_);
    assert(!engine.audio_.playing(vnns::AudioMixer::kBgm));
}

static void testResetClearsWaveAndLogTags() {
    TempDir dir("vnns-reset-wave");
    writeWav(dir.path / "rain.wav", 44100, 44100, 12000);
    std::ofstream(dir.path / "0.txt")
        << "*define\nglobalon\ngame\n*start\n"
           "if %200 == 1 goto *after\n"
           "mov %200,1\n"
           "waveloop \"rain.wav\"\n"
           "[Alice]Hello\\\n"
           "reset\n"
           "*after\n"
           "saveoff\n"
           "savegame 1\n"
           "click\nend\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    for (int i = 0; i < 20 && !fs::exists(dir.path / "save1.dat"); i++) {
        assert(engine.step(200));
        if (engine.wait_ == vnns::WaitKind::Click) {
            engine.mouseButton(1, true);
            engine.mouseButton(1, false);
        }
    }
    assert(fs::exists(dir.path / "save1.dat"));
    assert(engine.waveName_.empty());
    assert(!engine.waveLoop_);
    assert(engine.logTags_.empty());
    assert(engine.loadSlot(1));
    assert(engine.waveName_.empty());
    assert(!engine.waveLoop_);
    assert(!engine.audio_.playing(vnns::AudioMixer::kWave));
    assert(engine.logTags_.empty());
}

static void testRngSeeding() {
    TempDir dir("vnns-rng");
    std::ofstream(dir.path / "0.txt")
        << "*define\ngame\n*start\n"
           "rnd %0,100\n"
           "rnd %1,1000000\n"
           "click\nend\n";
    std::set<int> firsts;
    for (int i = 0; i < 8; i++) {
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        assert(engine.step(16));
        firsts.insert(engine.num_[1]);
    }
    assert(firsts.size() > 1);
    vnns::Engine::Config fixed{dir.path.string(), dir.path.string(), false, 12345};
    vnns::Engine a(fixed), b(fixed);
    std::string err;
    assert(a.start(&err) && b.start(&err));
    assert(a.step(16) && b.step(16));
    assert(a.num_[0] == 30 && b.num_[0] == 30);
    assert(a.num_[1] == b.num_[1]);
    a.resetGame(false);
    assert(a.step(16));
    assert(a.num_[1] != b.num_[1]);
}

static void testSaveMenuScrolling() {
    TempDir dir("vnns-savemenu-scroll");
    std::ofstream(dir.path / "0.txt")
        << "*define\nsavenumber 20\ngame\n*start\nclick\nend\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    assert(engine.step(16));
    engine.openSaveLoad(true);
    assert(engine.step(16));
    assert(engine.ui_);
    assert(engine.ui_->rowTop >= 0);
    assert(engine.ui_->rowTop + engine.ui_->rowH <= engine.height());
    int visible = (engine.height() - engine.ui_->rowTop) / engine.ui_->rowH;
    assert(visible >= 1);
    assert(engine.ui_->rowTop >= 32);
    engine.key(VNNS_KEY_UP, true);
    engine.key(VNNS_KEY_UP, false);
    assert(engine.step(16));
    assert(engine.ui_->hover == 19);
    engine.key(VNNS_KEY_RETURN, true);
    engine.key(VNNS_KEY_RETURN, false);
    assert(engine.step(16));
    assert(fs::exists(dir.path / "save20.dat"));

    engine.openSaveLoad(true);
    assert(engine.step(16));
    assert(engine.ui_->rowTop >= 0);
    engine.wheel(-20);
    assert(engine.step(16));
    int lastRowY = engine.ui_->rowTop + (engine.ui_->visibleRows - 1) * engine.ui_->rowH + 4;
    assert(lastRowY >= 0 && lastRowY < engine.height());
    engine.mouseMove(engine.ui_->boxX + 40, lastRowY);
    engine.mouseButton(1, true);
    engine.mouseButton(1, false);
    assert(engine.step(16));
    assert(!engine.ui_);

    engine.openSaveLoad(true);
    assert(engine.step(16));
    assert(engine.ui_->nextRect[2] > 0);
    engine.mouseMove(engine.ui_->nextRect[0] + 4, engine.ui_->nextRect[1] + 4);
    engine.mouseButton(1, true);
    engine.mouseButton(1, false);
    assert(engine.step(16));
    assert(engine.ui_ && engine.ui_->scroll > 0);
    int slot19Row = 18 - engine.ui_->scroll;
    assert(slot19Row >= 0 && slot19Row < engine.ui_->visibleRows);
    int slot19Y = engine.ui_->rowTop + slot19Row * engine.ui_->rowH + 4;
    engine.mouseMove(engine.ui_->boxX + 40, slot19Y);
    engine.mouseButton(1, true);
    engine.mouseButton(1, false);
    assert(engine.step(16));
    assert(fs::exists(dir.path / "save19.dat"));

    engine.openSaveLoad(true);
    assert(engine.step(16));
    int slot1Y = engine.ui_->rowTop + 4;
    assert(slot1Y >= 0 && slot1Y < engine.height());
    engine.mouseMove(engine.ui_->boxX + 40, slot1Y);
    engine.mouseButton(1, true);
    engine.mouseButton(1, false);
    assert(engine.step(16));
    assert(fs::exists(dir.path / "save1.dat"));
}

static void testRestingPointerDoesNotOverrideKeys() {
    {
        TempDir dir("vnns-menu-pointer");
        std::ofstream(dir.path / "0.txt")
            << "*define\nsavenumber 20\ngame\n*start\nclick\nend\n";
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        assert(engine.step(16));
        engine.openSaveLoad(true);
        assert(engine.step(16));
        int row2X = engine.ui_->boxX + 40;
        int row2Y = engine.ui_->rowTop + 2 * engine.ui_->rowH + 4;
        engine.closeUi(-1);
        assert(engine.step(16));
        engine.mouseMove(row2X, row2Y);
        assert(engine.step(16));
        engine.openSaveLoad(true);
        assert(engine.step(16));
        assert(engine.step(16));
        assert(engine.ui_->hover == 2);
        engine.wheel(-1);
        assert(engine.step(16));
        assert(engine.ui_->scroll == 1);
        assert(engine.ui_->hover == 3);
        engine.key(VNNS_KEY_DOWN, true);
        engine.key(VNNS_KEY_DOWN, false);
        assert(engine.step(16));
        assert(engine.ui_->hover == 4);
        assert(engine.step(16));
        assert(engine.ui_->hover == 4);
        engine.key(VNNS_KEY_RETURN, true);
        engine.key(VNNS_KEY_RETURN, false);
        assert(engine.step(16));
        assert(fs::exists(dir.path / "save5.dat"));
        assert(!fs::exists(dir.path / "save4.dat"));
    }
    {
        TempDir dir("vnns-select-pointer");
        std::ofstream(dir.path / "0.txt")
            << "*define\ngame\n*start\n"
               "selnum %0,\"One\",\"Two\",\"Three\"\n"
               "click\nend\n";
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        engine.mouseMove(engine.win_.tx + 10, engine.win_.ty + 4);
        assert(engine.step(16));
        assert(engine.wait_ == vnns::WaitKind::Select);
        assert(engine.step(16));
        assert(engine.selectHover_ == 0);
        engine.key(VNNS_KEY_DOWN, true);
        engine.key(VNNS_KEY_DOWN, false);
        assert(engine.step(16));
        assert(engine.selectHover_ == 1);
        assert(engine.step(16));
        assert(engine.selectHover_ == 1);
        engine.key(VNNS_KEY_RETURN, true);
        engine.key(VNNS_KEY_RETURN, false);
        assert(engine.step(16));
        assert(engine.num_[0] == 1);
    }
}

static void testStopFadeAtZeroGain() {
    TempDir dir("vnns-fade-zero");
    writeWav(dir.path / "loop.wav", 44100, 44100, 10000);
    vnns::Bytes data;
    assert(vnns::readFile((dir.path / "loop.wav").string(), data));
    vnns::AudioMixer mixer;
    assert(mixer.play(vnns::AudioMixer::kBgm, std::move(data), true, 100, 1000));
    mixer.stop(vnns::AudioMixer::kBgm, 1000);
    float buf[1024 * 2];
    for (int i = 0; i < 10; i++) {
        mixer.render(buf, 1024);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    assert(!mixer.playing(vnns::AudioMixer::kBgm));
}

static void testTextExBtnInitialHover() {
    vnns_set_glyph_function(stubGlyph, nullptr);
    TempDir dir("vnns-textexbtn");
    std::ofstream(dir.path / "0.txt")
        << "*define\ngame\n*start\n"
           "lsph 5,\":s/20,20,0;#FFFFFFX\",200,200\n"
           "<1Link>/\n"
           "textexbtn 1,\"P5\"\n"
           "textbtnwait %0\n"
           "end\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    engine.mouseMove(engine.win_.tx + 4, engine.win_.ty + 4);
    for (int i = 0; i < 20 && engine.wait_ != vnns::WaitKind::Button; i++) assert(engine.step(200));
    assert(engine.wait_ == vnns::WaitKind::Button);
    assert(engine.shown_.sp[5].visible);
    vnns_set_glyph_function(nullptr, nullptr);
}

static void testSelectFirstUpSelectsLast() {
    TempDir dir("vnns-select-up");
    std::ofstream(dir.path / "0.txt")
        << "*define\ngame\n*start\n"
           "selnum %0,\"One\",\"Two\",\"Three\"\n"
           "click\nend\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    assert(engine.step(16));
    assert(engine.wait_ == vnns::WaitKind::Select);
    assert(engine.selectHover_ == -1);
    engine.key(VNNS_KEY_UP, true);
    engine.key(VNNS_KEY_UP, false);
    assert(engine.step(16));
    assert(engine.selectHover_ == 2);
}

static void testVolumeRespectsChVol() {
    TempDir dir("vnns-chvol");
    writeWav(dir.path / "tone.wav", 44100, 44100, 16384);
    std::ofstream(dir.path / "0.txt")
        << "*define\ngame\n*start\n"
           "dwaveloop 1,\"tone.wav\"\n"
           "chvol 1,50\n"
           "sevol 80\n"
           "click\n"
           "dwavestop 1\n"
           "dwaveloop 0,\"tone.wav\"\n"
           "chvol 0,50\n"
           "voicevol 80\n"
           "click\nend\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    assert(engine.step(16));
    float sePeak = renderPeak(engine.audio_);
    assert(sePeak > 0.15f && sePeak < 0.25f);
    engine.mouseButton(1, true);
    engine.mouseButton(1, false);
    assert(engine.step(16));
    float voicePeak = renderPeak(engine.audio_);
    assert(voicePeak > 0.15f && voicePeak < 0.25f);
}

static void testLuaQuotedDoubleQuotes() {
    vnns_set_glyph_function(stubGlyph, nullptr);
    TempDir dir("vnns-lua-quoted");
    std::ofstream(dir.path / "system.lua")
        << "function NSCOM_loadq()\n"
           "  NSSpLoad(1, ':s/20,20,0;#FFFFFFSay \"hi\"')\n"
           "end\n";
    std::ofstream(dir.path / "0.txt")
        << "*define\nluasub loadq\ngame\n*start\nloadq\nclick\nend\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    assert(engine.step(16));
    assert(engine.scene_.sp[1].loaded);
    assert(engine.scene_.sp[1].img.tag == ":s/20,20,0;#FFFFFFSay \"hi\"");
    assert(engine.scene_.sp[1].x == engine.width() && engine.scene_.sp[1].y == engine.height());
    vnns_set_glyph_function(nullptr, nullptr);
}

static void testTickLayersOnlyStepsMspDraw() {
    vnns_set_glyph_function(stubGlyph, nullptr);
    TempDir dir("vnns-mspdraw-layer");
    std::ofstream(dir.path / "0.txt")
        << "*define\ngame\n*start\n"
           "setlayer 1,100,\"other.dll\"\n"
           "setlayer 2,100,\"MSpDraw.dll\"\n"
           "lsp 1,\"*2\",0,0\n"
           "print 1\n"
           "layermessage 2,\"draw/1,:s/20,20,0;#FF0000X,100,100,255,0,1,1,0,5,10,0\"\n"
           "click\nend\n";
    vnns::Engine engine({dir.path.string(), dir.path.string()});
    std::string err;
    assert(engine.start(&err));
    assert(engine.step(16));
    assert(engine.step(16));
    const vnns::Image &f = engine.frame();
    assert(hasColor(f, 106, 95, 114, 105, vnns::rgba(0xFF, 0x00, 0x00)));
    assert(!hasColor(f, 118, 95, 125, 105, vnns::rgba(0xFF, 0x00, 0x00)));
    vnns_set_glyph_function(nullptr, nullptr);
}

static void testKidokuOnMenuLoadsKidoku() {
    TempDir dir("vnns-kidoku-menu");
    std::ofstream(dir.path / "0.txt")
        << "*define\ninsertmenu \"ReadOnly\",KIDOKUON\ngame\n*start\n"
           "click\n`Hello`\\\nclick\nend\n";
    size_t textPos = 0;
    {
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        assert(engine.step(16));
        assert(engine.chooseWindowMenuItem(0));
        assert(!engine.kidoku_.empty());
        engine.mouseButton(1, true);
        engine.mouseButton(1, false);
        textPos = engine.script().lineStart(5);
        for (int i = 0; i < 10 && !engine.isRead(textPos); i++) assert(engine.step(200));
        assert(engine.isRead(textPos));
        engine.saveSystemData();
    }
    assert(fs::exists(dir.path / "kidoku.dat"));
    {
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        assert(engine.step(16));
        assert(engine.chooseWindowMenuItem(0));
        assert(engine.isRead(textPos));
    }
}

static int patternGlyph(void *ctx, uint32_t, int w, int h, int, uint8_t *cov) {
    uint8_t v = *static_cast<uint8_t *>(ctx);
    std::memset(cov, v, size_t(w) * size_t(h));
    return 1;
}

static void testGlyphCacheClearedOnFontAndPerEngine() {
    uint8_t fill = 100;
    vnns_set_glyph_function(patternGlyph, &fill);
    TempDir dir("vnns-glyph-cache");
    std::ofstream(dir.path / "0.txt")
        << "*define\ngame\n*start\n"
           "click\n"
           "font \"OtherFont\"\n"
           "click\nend\n";
    {
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        assert(engine.step(16));
        const vnns::Glyph *g1 = nullptr;
        assert(engine.glyphFor('A', 12, 24, false, g1));
        assert(g1 && !g1->coverage.empty() && g1->coverage[0] == 100);
        fill = 200;
        engine.mouseButton(1, true);
        engine.mouseButton(1, false);
        assert(engine.step(16));
        const vnns::Glyph *g2 = nullptr;
        assert(engine.glyphFor('A', 12, 24, false, g2));
        assert(g2 && !g2->coverage.empty() && g2->coverage[0] == 200);
    }
    fill = 250;
    {
        vnns::Engine engine({dir.path.string(), dir.path.string()});
        std::string err;
        assert(engine.start(&err));
        assert(engine.step(16));
        const vnns::Glyph *g3 = nullptr;
        assert(engine.glyphFor('A', 12, 24, false, g3));
        assert(g3 && !g3->coverage.empty() && g3->coverage[0] == 250);
    }
    vnns_set_glyph_function(nullptr, nullptr);
}

int main() {
    testCselBtnColors();
    testLoopBgmPendingCleared();
    testLoopBgmSaveRoundTrip();
    testResetClearsWaveAndLogTags();
    testRngSeeding();
    testSaveMenuScrolling();
    testRestingPointerDoesNotOverrideKeys();
    testStopFadeAtZeroGain();
    testTextExBtnInitialHover();
    testSelectFirstUpSelectsLast();
    testVolumeRespectsChVol();
    testLuaQuotedDoubleQuotes();
    testTickLayersOnlyStepsMspDraw();
    testKidokuOnMenuLoadsKidoku();
    testGlyphCacheClearedOnFontAndPerEngine();
    return 0;
}
