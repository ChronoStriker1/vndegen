#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "game.h"
#include "audio.h"
#include "canvas.h"
#include "files.h"

#include <unistd.h>

namespace wolf {
struct TestAccess {
    static std::string readStr(const Game &g, int32_t id, const Thread &t) { return g.readStr(id, t); }
    static void writeStr(Game &g, int32_t id, const std::string &s, const Thread &t) { g.writeStr(id, s, t); }
    static auto &cself(Game &g) { return g.cself_; }
    static auto &cselfStr(Game &g) { return g.cselfStr_; }
};
}  // namespace wolf

using namespace wolf;

namespace {

uint64_t hashOf(const Bitmap &b) {
    uint64_t h = 1469598103934665603ull;
    for (uint8_t v : b.px) h = (h ^ v) * 1099511628211ull;
    return h;
}

enum Alpha { Opaque, Mixed, Soft };

Bitmap pattern(int w, int h, uint32_t seed, Alpha alpha) {
    Bitmap b(w, h);
    uint32_t state = seed;
    auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return uint8_t(state >> 24);
    };
    for (int i = 0; i < w * h; i++) {
        uint8_t *p = b.px.data() + size_t(i) * 4;
        p[0] = next();
        p[1] = next();
        p[2] = next();
        uint8_t a = next();
        p[3] = alpha == Opaque ? 255 : alpha == Soft ? a : a < 96 ? 0 : a < 192 ? 255 : a;
    }
    return b;
}

Bitmap screen(Alpha alpha = Opaque) { return pattern(64, 48, 99, alpha); }

std::array<int, 4> pixel(const Bitmap &b, int x, int y) {
    const uint8_t *p = b.row(y) + x * 4;
    return {p[0], p[1], p[2], p[3]};
}

void workedBlends() {
    Bitmap src(1, 1);
    src.px = {200, 100, 50, 128};
    auto over = [&](Blend blend) {
        Bitmap frame(1, 1);
        frame.px = {10, 20, 30, 255};
        DrawOptions o;
        o.blend = blend;
        Canvas(frame).draw(src, 0, 0, o);
        return pixel(frame, 0, 0);
    };
    assert((over(Blend::Normal) == std::array{105, 60, 40, 255}));
    assert((over(Blend::Add) == std::array{110, 70, 55, 255}));
    assert((over(Blend::Subtract) == std::array{0, 0, 5, 255}));
    assert((over(Blend::Multiply) == std::array{8, 13, 17, 255}));

    Bitmap frame(1, 1);
    frame.px = {10, 20, 30, 255};
    DrawOptions half;
    half.opacity = 0.5f;
    half.r = 2;
    Canvas(frame).draw(src, 0, 0, half);
    assert((pixel(frame, 0, 0) == std::array{107, 40, 35, 255}));

    Bitmap solid(1, 1);
    solid.px = {1, 2, 3, 255};
    Canvas(frame).draw(solid, 0, 0);
    assert((pixel(frame, 0, 0) == std::array{1, 2, 3, 255}));
}

void referenceFrames() {
    const Bitmap opaque = pattern(40, 30, 1, Opaque), mixed = pattern(40, 30, 2, Mixed), soft = pattern(23, 17, 3, Soft);
    std::map<std::string, uint64_t> got;
    auto frame = [&](const char *name, Alpha alpha, auto draw) {
        Bitmap f = screen(alpha);
        Canvas c(f);
        draw(c);
        got[name] = hashOf(f);
    };
    auto options = [](Blend blend, float opacity = 1, float r = 1, float g = 1, float b = 1) {
        DrawOptions o;
        o.blend = blend;
        o.opacity = opacity;
        o.r = r;
        o.g = g;
        o.b = b;
        return o;
    };
    frame("direct opaque", Opaque, [&](Canvas &c) { c.draw(opaque, 5, 7); });
    frame("direct clipped", Opaque, [&](Canvas &c) {
        c.draw(mixed, -10, -5);
        c.draw(mixed, 50, 40);
        c.draw(soft, {3, 4, 15, 9}, {10.3f, 8.7f, 15, 9});
    });
    frame("direct faded tint", Opaque, [&](Canvas &c) { c.draw(mixed, 9, 3, options(Blend::Normal, 0.6f, 1.5f, 0.5f, 1)); });
    frame("direct add", Opaque, [&](Canvas &c) {
        c.draw(mixed, 4, 4, options(Blend::Add));
        c.draw(soft, 30, 20, options(Blend::Add, 0.5f, 2, 1, 0.25f));
    });
    frame("direct subtract", Opaque, [&](Canvas &c) {
        c.draw(mixed, 4, 4, options(Blend::Subtract));
        c.draw(soft, 30, 20, options(Blend::Subtract, 0.5f, 2, 1, 0.25f));
    });
    frame("direct multiply", Opaque, [&](Canvas &c) {
        c.draw(mixed, 4, 4, options(Blend::Multiply));
        c.draw(soft, 30, 20, options(Blend::Multiply, 0.5f, 2, 1, 0.25f));
    });
    frame("direct onto alpha", Soft, [&](Canvas &c) {
        c.draw(mixed, 2, 2);
        c.draw(soft, 20, 25, options(Blend::Normal, 0.7f, 1.2f, 1, 1));
    });
    frame("scaled", Opaque, [&](Canvas &c) {
        c.draw(mixed, {0, 0, 40, 30}, {0, 0, 64, 48});
        c.draw(opaque, {0, 0, 40, 30}, {40.5f, 2.25f, 17, 11});
        DrawOptions flipped = options(Blend::Add, 0.8f);
        flipped.flipX = flipped.flipY = true;
        c.draw(soft, {0, 0, 23, 17}, {3, 20, 41, 26}, flipped);
        c.draw(soft, {0, 0, 23, 17}, {10, 5, 50, 40}, options(Blend::Multiply, 0.9f, 0.5f, 1.5f, 1));
    });
    frame("rotated", Opaque, [&](Canvas &c) {
        DrawOptions turned = options(Blend::Normal, 0.9f, 1.3f, 1, 0.7f);
        turned.angle = 30;
        c.draw(mixed, {0, 0, 40, 30}, {12, 9, 40, 30}, turned);
        DrawOptions quarter = options(Blend::Add);
        quarter.angle = 90;
        quarter.flipX = true;
        c.draw(soft, {0, 0, 23, 17}, {20, 10, 30, 20}, quarter);
        DrawOptions smooth = options(Blend::Normal, 0.75f);
        smooth.smooth = true;
        smooth.angle = -200;
        c.draw(soft, {0, 0, 23, 17}, {5, 5, 50, 36}, smooth);
    });
    frame("quad", Opaque, [&](Canvas &c) {
        c.drawQuad(mixed, {0, 0, 40, 30}, {4.5f, 3, 58, 9.25f, 9, 44, 61.75f, 39});
        c.drawQuad(soft, {2, 2, 20, 14}, {30, 2, 60, 20, 2, 30, 40, 46}, options(Blend::Subtract, 0.6f, 1.5f, 1, 0.5f));
    });
    frame("fill", Soft, [&](Canvas &c) {
        c.fill({2.5f, 3, 30, 20}, 200, 90, 30, 140);
    });
    {
        Bitmap ramp(256, 256);
        for (int y = 0; y < 256; y++)
            for (int x = 0; x < 256; x++) {
                uint8_t *p = ramp.row(y) + x * 4;
                p[0] = uint8_t(x);
                p[1] = uint8_t(255 - x);
                p[2] = uint8_t(x * 7);
                p[3] = uint8_t(y);
            }
        uint64_t all = 0;
        for (int shade : {0, 1, 77, 128, 254, 255})
            for (Blend blend : {Blend::Normal, Blend::Add, Blend::Subtract, Blend::Multiply})
                for (float opacity : {1.0f, 0.37f}) {
                    Bitmap wide(256, 256);
                    std::fill(wide.px.begin(), wide.px.end(), uint8_t(shade));
                    for (int i = 3; i < int(wide.px.size()); i += 4) wide.px[i] = 255;
                    Canvas(wide).draw(ramp, 0, 0, options(blend, opacity));
                    all = all * 1000003 + hashOf(wide);
                }
        got["every alpha"] = all;
    }

    const std::map<std::string, uint64_t> expected = {
        {"direct add", 0x0776e2d33e3ab316ull},
        {"direct clipped", 0x4380157d82b7cb01ull},
        {"direct faded tint", 0xabd9d38bba8bfc65ull},
        {"direct multiply", 0xad00273e5ac9a025ull},
        {"direct onto alpha", 0xf84aa2673b1b8f6eull},
        {"direct opaque", 0x815ac1a4a863ac01ull},
        {"direct subtract", 0x758058d9d99862e4ull},
        {"every alpha", 0x4d95274a3999911dull},
        {"fill", 0x068358570c013df2ull},
        {"quad", 0x334d01aa5d1f03abull},
        {"rotated", 0xdd7b6c24453a2b03ull},
        {"scaled", 0x883fd446313388c9ull},
    };
    bool same = got.size() == expected.size();
    for (auto &[name, hash] : got) {
        auto it = expected.find(name);
        if (it != expected.end() && it->second == hash) continue;
        std::printf("%s: got 0x%016llxull\n", name.c_str(), static_cast<unsigned long long>(hash));
        same = false;
    }
    assert(same);
}

void equalPaths() {
    const Bitmap mixed = pattern(40, 30, 2, Mixed);
    Bitmap mirrored(40, 30);
    for (int y = 0; y < 30; y++)
        for (int x = 0; x < 40; x++) std::memcpy(mirrored.row(y) + x * 4, mixed.row(y) + (39 - x) * 4, 4);
    for (Blend blend : {Blend::Normal, Blend::Add, Blend::Subtract, Blend::Multiply})
        for (float opacity : {1.0f, 0.45f}) {
            DrawOptions o;
            o.blend = blend;
            o.opacity = opacity;
            Bitmap direct = screen(), flipped = screen(), quad = screen();
            Canvas(direct).draw(mixed, {4, 3, 30, 20}, {11, 6, 30, 20}, o);
            DrawOptions back = o;
            back.flipX = true;
            Canvas(flipped).draw(mirrored, {6, 3, 30, 20}, {11, 6, 30, 20}, back);
            Canvas(quad).drawQuad(mixed, {4, 3, 30, 20}, {11, 6, 41, 6, 11, 26, 41, 26}, o);
            assert(direct.px == flipped.px);
            assert(direct.px == quad.px);
        }
}

void stringGuards(const std::filesystem::path &root) {
    Game game(root);
    Thread none;
    assert(TestAccess::readStr(game, 1600005, none).empty());
    TestAccess::writeStr(game, 1600005, "lost", none);
    assert(game.debugVariable(1600005) == 0);
    game.debugVariable(1600000);
    assert(game.expandText("[\\cself[5]]", &none) == "[]");

    Thread outside;
    outside.stack.push_back({nullptr, 0, 3, -1});
    assert(TestAccess::readStr(game, 1600006, outside).empty());
    TestAccess::writeStr(game, 1600006, "lost", outside);
    assert(game.expandText("[\\cself[6]][\\cself[0]]", &outside) == "[][]");

    TestAccess::cself(game).assign(2, {});
    TestAccess::cselfStr(game).assign(2, {});
    Thread inside;
    inside.stack.push_back({nullptr, 0, 1, -1});
    TestAccess::writeStr(game, 1600006, "kept", inside);
    TestAccess::cself(game)[1][0] = 42;
    assert(TestAccess::readStr(game, 1600006, inside) == "kept");
    assert(game.expandText("[\\cself[6]][\\cself[0]]", &inside) == "[kept][42]");
    Thread edge;
    edge.stack.push_back({nullptr, 0, 2, -1});
    assert(TestAccess::readStr(game, 1600006, edge).empty());
    TestAccess::writeStr(game, 1600006, "lost", edge);
    assert(game.expandText("[\\cself[6]]", &edge) == "[]");
    assert(TestAccess::readStr(game, 1600006, inside) == "kept");
}

void pictureSteps() {
    PictureMap pictures;
    Picture &moved = pictures[4];
    moved.x.set(100, 4);
    Picture &shot = pictures[9];
    shot.kind = PictureKind::File;
    shot.source = std::string(kScreenshotPicture);
    uint64_t members = pictures.membership();
    pictures.step(1);
    assert(pictures.all().at(4).x.value() == 25);
    assert(pictures.screenshots() == std::vector<int>{9});
    pictures.step(2);
    assert(pictures.all().at(4).x.value() == 50);
    for (int frame = 3; frame < 10; frame++) pictures.step(frame);
    assert(pictures.all().at(4).x.value() == 100);
    assert(pictures.membership() == members);

    auto fading = pictures.find(9);
    fading->second.opacity.set(255, 0);
    pictures.step(10);
    fading = pictures.find(9);
    fading->second.opacity.set(0, 2);
    fading->second.erasing = true;
    pictures.step(11);
    assert(pictures.all().count(9) == 1);
    pictures.step(12);
    assert(pictures.all().count(9) == 0);
    assert(pictures.screenshots().empty());
    assert(pictures.membership() != members);

    pictures.find(4)->second.shakeFrames = 2;
    pictures.find(4)->second.flashLeft = 3;
    for (int frame = 13; frame < 20; frame++) pictures.step(frame);
    assert(pictures.all().at(4).shakeFrames == 0 && pictures.all().at(4).flashLeft == 0);

    pictures.erase(pictures.find(4));
    pictures.step(20);
    assert(pictures.all().empty());
}

std::vector<uint8_t> oggHeader(uint8_t channels, uint32_t rate) {
    std::vector<uint8_t> b = {'O', 'g', 'g', 'S', 0, 2};
    b.resize(26, 0);
    b.push_back(1);
    b.push_back(30);
    b.insert(b.end(), {1, 'v', 'o', 'r', 'b', 'i', 's', 0, 0, 0, 0, channels});
    for (int i = 0; i < 4; i++) b.push_back(uint8_t(rate >> (8 * i)));
    b.resize(b.size() + 12, 0);
    b.push_back(0xB8);
    b.push_back(1);
    return b;
}

std::vector<uint8_t> wavFile(uint16_t channels, uint32_t rate, int frames, int16_t sample) {
    std::vector<uint8_t> b;
    auto text = [&](const char *s) { b.insert(b.end(), s, s + 4); };
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; i++) b.push_back(uint8_t(v >> (8 * i))); };
    auto u16 = [&](uint16_t v) { for (int i = 0; i < 2; i++) b.push_back(uint8_t(v >> (8 * i))); };
    uint32_t data = uint32_t(frames) * std::max<uint16_t>(channels, 1) * 2;
    text("RIFF");
    u32(36 + data);
    text("WAVE");
    text("fmt ");
    u32(16);
    u16(1);
    u16(channels);
    u32(rate);
    u32(rate * channels * 2);
    u16(uint16_t(channels * 2));
    u16(16);
    text("data");
    u32(data);
    for (uint32_t i = 0; i < data / 2; i++) u16(uint16_t(sample));
    return b;
}

void soundGuards(const std::filesystem::path &root) {
    namespace fs = std::filesystem;
    fs::create_directories(root / "Data" / "SE");
    auto put = [&](const char *name, const std::vector<uint8_t> &bytes) {
        std::ofstream(root / "Data" / "SE" / name, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
    };
    put("silent-channels.ogg", oggHeader(0, 44100));
    put("silent-rate.ogg", oggHeader(2, 0));
    put("cut.ogg", oggHeader(2, 44100));
    put("silent-channels.wav", wavFile(0, 44100, 16, 0));
    put("silent-rate.wav", wavFile(1, 0, 16, 0));
    std::vector<uint8_t> reserved(4096, 0);
    reserved[0] = 0xFF;
    reserved[1] = 0xFB;
    reserved[2] = 0x9C;
    put("reserved-rate.mp3", reserved);
    put("empty.mp3", {});
    put("half.wav", wavFile(1, 44100, 4096, 16384));

    {
        GameFiles files(root);
        Audio audio(files, 44100, false);
        for (const char *bad : {"SE/silent-channels.ogg", "SE/silent-rate.ogg", "SE/cut.ogg", "SE/silent-channels.wav",
                                "SE/silent-rate.wav", "SE/reserved-rate.mp3", "SE/empty.mp3", "SE/missing.ogg"})
            assert(!audio.playSE(bad));

        std::vector<float> out(2048);
        assert(audio.playSE("SE/half.wav"));
        audio.render(out.data(), 1024);
        for (int i = 0; i < 2048; i++) assert(out[i] == 0.5f);

        fs::remove(root / "Data" / "SE" / "half.wav");
        assert(audio.playSE("se\\HALF.WAV", 50));
        audio.stopAllSE();
        assert(audio.playSE("SE/half.wav", 50));
        audio.render(out.data(), 1024);
        audio.render(out.data(), 1024);
        for (int i = 0; i < 2048; i++) assert(out[i] == 0.25f);

        for (int i = 0; i < 300; i++) assert(audio.playSE("SE/half.wav", 1));
        audio.pause();
        audio.render(out.data(), 1024);
        for (int i = 0; i < 2048; i++) assert(out[i] == 0);
        audio.resume();
        audio.stopAllSE();
        for (int block = 0; block < 8; block++) audio.render(out.data(), 1024);
        for (int i = 0; i < 2048; i++) assert(out[i] == 0);

        put("half.wav", wavFile(1, 44100, 4096, 16384));
        assert(audio.playMusic(SoundKind::BGM, "SE/half.wav", {}));
        assert(audio.musicPath(SoundKind::BGM) == "SE/half.wav");
        assert(audio.playMusic(SoundKind::BGM, "se/HALF.wav", {.volume = 50}));
        assert(audio.musicPath(SoundKind::BGM) == "SE/half.wav");
        audio.render(out.data(), 1024);
        assert(out[2046] == 0.25f && out[2047] == 0.25f);
        audio.stopMusic(SoundKind::BGM);
        assert(audio.musicPath(SoundKind::BGM).empty());
        for (int block = 0; block < 4; block++) audio.render(out.data(), 1024);
        assert(out[2046] == 0 && out[2047] == 0);
    }
    {
        GameFiles files(root);
        Audio threaded(files, 44100, true);
        for (int i = 0; i < 300; i++) assert(threaded.playSE("SE/half.wav", 1));
        threaded.stopAllSE();
        assert(threaded.playMusic(SoundKind::BGS, "SE/half.wav", {}));
        std::vector<float> out(2048);
        for (int block = 0; block < 16; block++) threaded.render(out.data(), 1024);
    }
}

}  // namespace

int main() {
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("wolf-blit-guard-" + std::to_string(getpid()));
    std::filesystem::create_directories(root);
    workedBlends();
    referenceFrames();
    equalPaths();
    stringGuards(root);
    pictureSteps();
    soundGuards(root);
    std::filesystem::remove_all(root);
    std::puts("blit guard: ok");
}
