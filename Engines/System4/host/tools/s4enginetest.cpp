#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "audio.h"
#include "game.h"
#include "save.h"

using namespace s4;
namespace fs = std::filesystem;

namespace {

int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string &what) {
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAIL %s\n", what.c_str());
}

struct HllArg {
    enum Kind { Int, Float, Str, Ref, RefStr } kind;
    int32_t a = 0, b = 0;
    float f = 0;
    std::string s;
};

int32_t callHll(const std::string &name, const std::vector<HllArg> &args) {
    auto it = HllRegistry::table().find(name);
    if (it == HllRegistry::table().end()) {
        check(false, name + " isn't registered");
        return 0;
    }
    VM &vm = *game().vm;
    HllFunction decl;
    decl.name = name;
    HllCall c{vm, decl};
    for (const HllArg &x : args) {
        c.argWord.push_back(int(c.words.size()));
        if (x.kind == HllArg::Int) c.words.push_back(x.a);
        else if (x.kind == HllArg::Float) { int32_t v; std::memcpy(&v, &x.f, 4); c.words.push_back(v); }
        else if (x.kind == HllArg::Str) c.words.push_back(vm.newString(x.s));
        else if (x.kind == HllArg::Ref) { c.words.push_back(x.a); c.words.push_back(x.b); }
        else if (x.kind == HllArg::RefStr) c.words.push_back(x.a);
    }
    it->second(c);
    return c.ret;
}

std::shared_ptr<std::vector<uint8_t>> makeConstantWav(int samples, int16_t value) {
    uint32_t dataBytes = uint32_t(samples) * 2;
    uint32_t riffSize = 36 + dataBytes;
    auto d = std::make_shared<std::vector<uint8_t>>(44 + dataBytes, 0);
    std::memcpy(d->data() + 0, "RIFF", 4);
    std::memcpy(d->data() + 4, &riffSize, 4);
    std::memcpy(d->data() + 8, "WAVEfmt ", 8);
    uint32_t fmtLen = 16, rate = 44100, byteRate = 44100 * 2;
    uint16_t pcm = 1, ch = 1, align = 2, bits = 16;
    std::memcpy(d->data() + 16, &fmtLen, 4);
    std::memcpy(d->data() + 20, &pcm, 2);
    std::memcpy(d->data() + 22, &ch, 2);
    std::memcpy(d->data() + 24, &rate, 4);
    std::memcpy(d->data() + 28, &byteRate, 4);
    std::memcpy(d->data() + 32, &align, 2);
    std::memcpy(d->data() + 34, &bits, 2);
    std::memcpy(d->data() + 36, "data", 4);
    std::memcpy(d->data() + 40, &dataBytes, 4);
    for (int i = 0; i < samples; i++) std::memcpy(d->data() + 44 + i * 2, &value, 2);
    return d;
}

void testMixerDefault(const std::string &dir) {
    Game g(GameConfig{dir, dir});
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});
    int32_t pg = g.vm->newPage(PageKind::Array, -1, 4);
    callHll("SystemService.GetMixerVolume", {{HllArg::Int, 0}, {HllArg::Ref, pg, 0}});
    callHll("SystemService.GetMixerVolume", {{HllArg::Int, 1}, {HllArg::Ref, pg, 1}});
    check(g.vm->page(pg)->v[0] == 100, "default master mixer volume reads 100, got " + std::to_string(g.vm->page(pg)->v[0]));
    check(g.vm->page(pg)->v[1] == 100, "default music mixer volume reads 100, got " + std::to_string(g.vm->page(pg)->v[1]));

    int h = g.audio.open(makeConstantWav(1024, 16384));
    g.audio.setGroup(h, 1);
    g.audio.play(h);
    std::vector<float> out1(128 * 2, 0.0f);
    g.audio.render(out1.data(), 128);
    callHll("SystemService.SetMixerMute", {{HllArg::Int, 1}, {HllArg::Int, 0}});
    std::vector<float> out2(128 * 2, 0.0f);
    g.audio.render(out2.data(), 128);
    check(std::fabs(out1[10] - 0.5f) < 0.01f && std::fabs(out2[10] - out1[10]) < 0.01f,
          "unmuting an untouched group keeps playback at 100%");
}

void testMasterVolume(const std::string &dir) {
    Game g(GameConfig{dir, dir});
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});
    int h = g.audio.open(makeConstantWav(4096, 16384));
    g.audio.setGroup(h, 1);
    g.audio.play(h);
    std::vector<float> out(64 * 2, 0.0f);
    g.audio.render(out.data(), 64);
    check(std::fabs(out[10] - 0.5f) < 0.01f, "unset master keeps group 1 playback at full loudness");

    callHll("SystemService.SetMixerVolume", {{HllArg::Int, 0}, {HllArg::Int, 50}});
    g.audio.render(out.data(), 64);
    check(std::fabs(out[10] - 0.25f) < 0.01f, "master 50% halves group 1 playback, got " + std::to_string(out[10]));

    g.audio.stop(h);
    g.audio.setStream([](float *dst, int frames) {
        for (int i = 0; i < frames * 2; i++) dst[i] = 0.4f;
        return frames;
    }, 1, 100);
    g.audio.render(out.data(), 64);
    check(std::fabs(out[10] - 0.2f) < 0.01f, "master 50% halves group 1 stream, got " + std::to_string(out[10]));

    callHll("SystemService.SetMixerMute", {{HllArg::Int, 0}, {HllArg::Int, 1}});
    g.audio.render(out.data(), 64);
    check(std::fabs(out[10]) < 0.001f, "master mute silences stream, got " + std::to_string(out[10]));
    g.audio.clearStream();
}

void testDamagedWavChunkOverflow() {
    auto bad = std::make_shared<std::vector<uint8_t>>(20, 0);
    std::memcpy(bad->data() + 0, "RIFF", 4);
    std::memcpy(bad->data() + 8, "WAVE", 4);
    std::memcpy(bad->data() + 12, "JUNK", 4);
    uint32_t sz = 0xFFFFFFF8u;
    std::memcpy(bad->data() + 16, &sz, 4);
    Audio audio;
    check(audio.open(bad) == 0, "damaged WAV with 0xFFFFFFF8 chunk size fails cleanly without hanging");
}

void testFadeResetOnStopAndEnd() {
    Audio audio;
    int h = audio.open(makeConstantWav(22050, 16384));
    audio.play(h);
    audio.fade(h, 2000, 0, true);
    std::vector<float> buf(26460 * 2, 0.0f);
    audio.render(buf.data(), 11025);
    audio.stop(h);
    audio.play(h);
    std::vector<float> out(64 * 2, 0.0f);
    audio.render(out.data(), 64);
    check(!audio.fading(h), "play after stop does not resume old fade");
    check(std::fabs(out[10] - 0.5f) < 0.01f, "play after stop starts at full volume, got " + std::to_string(out[10]));

    audio.fade(h, 2000, 0, true);
    audio.render(buf.data(), 26460);
    check(!audio.playing(h), "short sound ends naturally");
    audio.play(h);
    audio.render(out.data(), 64);
    check(!audio.fading(h), "play after natural end does not resume old fade");
    check(std::fabs(out[10] - 0.5f) < 0.01f, "play after natural end starts at full volume, got " + std::to_string(out[10]));
}

}  // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: s4enginetest <scratch folder>\n");
        return 2;
    }
    fs::create_directories(argv[1]);
    testMixerDefault(argv[1]);
    testMasterVolume(argv[1]);
    testDamagedWavChunkOverflow();
    testFadeResetOnStopAndEnd();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
