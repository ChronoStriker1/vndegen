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

void testGlobalSaveDelegatesAndRefs(const std::string &dir) {
    auto makeAin = [] {
        Ain ain;
        ain.version = 5;
        ain.globals.push_back({"n", {T_INT, -1, 0}});
        ain.globals.push_back({"s", {T_STRING, -1, 0}});
        ain.globals.push_back({"dg", {63, -1, 0}});
        ain.globals.push_back({"dgs", {67, -1, 1}});
        ain.globals.push_back({"rb", {T_REF_BOOL, -1, 0}});
        ain.globals.push_back({"<void>", {T_VOID, -1, 0}});
        ain.globals.push_back({"rab", {T_REF_ARRAY_BOOL, -1, 0}});
        ain.globals.push_back({"rf", {T_REF_FUNCTYPE, -1, 0}});
        ain.globals.push_back({"raf", {T_REF_ARRAY_FUNCTYPE, -1, 0}});
        ain.globals.push_back({"rl", {59, -1, 0}});
        ain.globals.push_back({"<void>", {T_VOID, -1, 0}});
        return ain;
    };

    for (uint32_t layout : {5u, 7u}) {
        std::string sub = dir + "/gsave_" + std::to_string(layout);
        fs::create_directories(sub);

        VM vm1(makeAin());
        vm1.saveDir = vm1.rootDir = sub;
        vm1.saveFormat.globalLayout = layout;
        vm1.start();
        int32_t dummy = vm1.newString("dummy");
        Page *g1 = vm1.page(vm1.globalPage);
        g1->v[0] = 42;
        vm1.str(g1->v[1]) = "hello";
        vm1.delegate(g1->v[2])->push_back({-1, 1});
        int32_t dim = 2;
        int32_t arr = vm1.newArray(63, -1, 1, &dim, 1);
        vm1.decref(g1->v[3]);
        g1->v[3] = arr;
        g1->v[4] = dummy;
        g1->v[6] = dummy;
        g1->v[7] = dummy;
        g1->v[8] = dummy;
        g1->v[9] = dummy;
        check(save::globalSave(vm1, "k", "slot1.asd", "") == 1, "globalSave succeeds for layout " + std::to_string(layout));

        VM vm2(makeAin());
        vm2.saveDir = vm2.rootDir = sub;
        vm2.saveFormat.globalLayout = layout;
        vm2.start();
        int32_t extra = vm2.newString("unrelated");
        int32_t extraRefs = vm2.heap[size_t(extra)].refs;
        int32_t origDg = vm2.page(vm2.globalPage)->v[2];
        check(save::globalLoad(vm2, "k", "slot1.asd", "") == 1, "globalLoad succeeds for layout " + std::to_string(layout));
        Page *g2 = vm2.page(vm2.globalPage);
        check(g2->v[0] == 42 && vm2.str(g2->v[1]) == "hello", "plain and string globals roundtrip");
        check(g2->v[2] == origDg && vm2.delegate(g2->v[2]) != nullptr, "delegate global keeps a valid delegate slot");
        Page *a2 = vm2.page(g2->v[3]);
        check(a2 && a2->v.size() == 2 && vm2.delegate(a2->v[0]) != nullptr && vm2.delegate(a2->v[1]) != nullptr &&
                  a2->v[0] != a2->v[1],
              "delegate array elements load as distinct valid delegates");
        check(g2->v[4] == -1 && g2->v[6] == -1 && g2->v[7] == 0 && g2->v[8] == -1 && g2->v[9] == -1,
              "ref bool/functype/lint globals are not overwritten with saved slots");
        check(vm2.heap[size_t(extra)].refs == extraRefs, "unrelated heap slot refcount is untouched");

        check(save::globalSave(vm2, "k", "slot2.asd", "") == 1, "roundtrip globalSave succeeds");
        VM vm3(makeAin());
        vm3.saveDir = vm3.rootDir = sub;
        vm3.saveFormat.globalLayout = layout;
        vm3.start();
        check(save::globalLoad(vm3, "k", "slot2.asd", "") == 1, "roundtrip globalLoad succeeds");
        Page *g3 = vm3.page(vm3.globalPage);
        Page *a3 = vm3.page(g3->v[3]);
        check(g3->v[0] == 42 && vm3.str(g3->v[1]) == "hello" && vm3.delegate(g3->v[2]) != nullptr &&
                  a3 && a3->v.size() == 2 && vm3.delegate(a3->v[0]) != nullptr && vm3.delegate(a3->v[1]) != nullptr &&
                  g3->v[4] == -1 && g3->v[6] == -1 && g3->v[7] == 0 && g3->v[8] == -1 && g3->v[9] == -1,
              "second roundtrip matches every field");
        vm3.decref(g3->v[3]);
        g3->v[3] = -1;
        check(vm3.valid(vm3.globalPage) && vm3.page(vm3.globalPage)->v[0] == 42, "freeing loaded delegate array keeps globals page alive");
    }
}

void writeSolidQnt(const std::string &path, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> rgba(4 * 4 * 4);
    for (size_t i = 0; i < rgba.size(); i += 4) { rgba[i] = r; rgba[i + 1] = g; rgba[i + 2] = b; rgba[i + 3] = 255; }
    std::vector<uint8_t> qnt = encodeQNT(rgba.data(), 4, 4);
    save::writeFile(path, qnt.data(), qnt.size());
}

void testPartsLoopCancelledBySetPartsCG(const std::string &dir) {
    std::string sub = dir + "/parts_loop";
    fs::create_directories(sub);
    writeSolidQnt(sub + "/loop00", 20, 20, 200);
    writeSolidQnt(sub + "/loop01", 20, 200, 20);
    writeSolidQnt(sub + "/still", 200, 20, 20);

    Game g(GameConfig{sub, sub});
    g.noThread = true;
    g.screenW = 16;
    g.screenH = 16;
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});
    g.vm->rootDir = g.vm->saveDir = sub;

    callHll("PartsEngine.Parts_SetLoopCG",
            {{HllArg::Int, 1}, {HllArg::Str, 0, 0, 0, "loop"}, {HllArg::Int, 0}, {HllArg::Int, 2}, {HllArg::Int, 100}, {HllArg::Int, 1}});
    callHll("ChipmunkSpriteEngine.Update", {});
    std::vector<uint8_t> f;
    int w, h;
    g.takeFrame(f, w, h);
    check(f[2] > 180 && f[0] < 40, "loop starts on loop00 (blue)");

    callHll("PartsEngine.Parts_SetPartsCG", {{HllArg::Int, 1}, {HllArg::Str, 0, 0, 0, "still"}, {HllArg::Int, 0}, {HllArg::Int, 1}});
    callHll("ChipmunkSpriteEngine.Update", {});
    g.takeFrame(f, w, h);
    check(f[0] > 180 && f[1] < 40, "SetPartsCG shows still picture (red)");

    g.step(100);
    callHll("ChipmunkSpriteEngine.Update", {});
    g.takeFrame(f, w, h);
    check(f[0] > 180 && f[1] < 40, "still picture stays red after loop interval, got R=" + std::to_string(f[0]) + " G=" + std::to_string(f[1]));
}

void testPartsGettersDoNotCreate(const std::string &dir) {
    Game g(GameConfig{dir, dir});
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});
    int32_t s = g.vm->newString("keep");
    check(callHll("PartsEngine.Parts_GetPartsWidth", {{HllArg::Int, 500}, {HllArg::Int, 1}}) == 0, "missing part width is 0");
    check(callHll("PartsEngine.IsExist", {{HllArg::Int, 500}}) == 0, "GetPartsWidth does not create part 500");
    check(callHll("PartsEngine.Parts_GetPartsHeight", {{HllArg::Int, 501}, {HllArg::Int, 1}}) == 0, "missing part height is 0");
    check(callHll("PartsEngine.IsExist", {{HllArg::Int, 501}}) == 0, "GetPartsHeight does not create part 501");
    callHll("PartsEngine.Parts_GetPartsCGName", {{HllArg::Int, 502}, {HllArg::RefStr, s}, {HllArg::Int, 1}});
    check(g.vm->str(s).empty(), "missing part CG name is empty");
    check(callHll("PartsEngine.IsExist", {{HllArg::Int, 502}}) == 0, "GetPartsCGName does not create part 502");
}

void testPartsSaveLoadExtremeSteps(const std::string &dir) {
    Game g(GameConfig{dir, dir});
    g.screenW = 16;
    g.screenH = 16;
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});

    callHll("PartsEngine.Parts_AddCreateToPartsConstructionProcess", {{HllArg::Int, 10}, {HllArg::Int, 8}, {HllArg::Int, 8}, {HllArg::Int, 1}});
    callHll("PartsEngine.Parts_AddFillToPartsConstructionProcess",
            {{HllArg::Int, 10}, {HllArg::Int, 0}, {HllArg::Int, 0}, {HllArg::Int, 8}, {HllArg::Int, 8},
             {HllArg::Int, 100}, {HllArg::Int, 150}, {HllArg::Int, 200}, {HllArg::Int, 1}});
    callHll("PartsEngine.Parts_AddFillToPartsConstructionProcess",
            {{HllArg::Int, 10}, {HllArg::Int, 0}, {HllArg::Int, 0}, {HllArg::Int, -1}, {HllArg::Int, 4},
             {HllArg::Int, 10}, {HllArg::Int, 20}, {HllArg::Int, 30}, {HllArg::Int, 1}});
    callHll("PartsEngine.Parts_AddFillToPartsConstructionProcess",
            {{HllArg::Int, 10}, {HllArg::Int, 0}, {HllArg::Int, 0}, {HllArg::Int, 9000}, {HllArg::Int, 4},
             {HllArg::Int, 10}, {HllArg::Int, 20}, {HllArg::Int, 30}, {HllArg::Int, 1}});
    callHll("PartsEngine.Parts_BuildPartsConstructionProcess", {{HllArg::Int, 10}, {HllArg::Int, 1}});

    int32_t arr1 = g.vm->newPage(PageKind::Array, -1, 0);
    check(callHll("PartsEngine.Save", {{HllArg::Int, arr1}}) == 1, "PartsEngine.Save succeeds with negative/oversize steps");
    std::vector<int32_t> saved1 = g.vm->page(arr1)->v;

    callHll("PartsEngine.ReleaseAll", {});
    check(callHll("PartsEngine.Load", {{HllArg::Int, arr1}}) == 1, "PartsEngine.Load accepts saved negative/oversize steps");
    check(callHll("PartsEngine.Parts_GetPartsWidth", {{HllArg::Int, 10}, {HllArg::Int, 1}}) == 8 &&
              callHll("PartsEngine.Parts_GetPartsHeight", {{HllArg::Int, 10}, {HllArg::Int, 1}}) == 8,
          "loaded part keeps 8x8 built surface");

    int32_t arr2 = g.vm->newPage(PageKind::Array, -1, 0);
    check(callHll("PartsEngine.Save", {{HllArg::Int, arr2}}) == 1, "roundtrip PartsEngine.Save succeeds");
    check(g.vm->page(arr2)->v == saved1, "roundtrip PartsEngine save matches every field");
    callHll("PartsEngine.ReleaseAll", {});
    check(callHll("PartsEngine.Load", {{HllArg::Int, arr2}}) == 1, "second PartsEngine.Load succeeds");

    int32_t bad = g.vm->newPage(PageKind::Array, -1, 2);
    check(callHll("PartsEngine.Load", {{HllArg::Int, bad}}) == 0, "corrupt PartsEngine array fails Load");
    check(callHll("PartsEngine.IsExist", {{HllArg::Int, 10}}) == 1, "failed Load preserves existing parts");
}

void testMultiSpriteSwitchCgAndText(const std::string &dir) {
    Game g(GameConfig{dir, dir});
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});

    callHll("StoatSpriteEngine.MultiSprite_SetText", {{HllArg::Int, 5}, {HllArg::Int, 1}, {HllArg::Str, 0, 0, 0, "A"}});
    callHll("StoatSpriteEngine.MultiSprite_UpdateView", {});
    check(g.sprites.get(1000000).hasOwn, "MultiSprite initially draws text");

    callHll("StoatSpriteEngine.MultiSprite_SetCG", {{HllArg::Int, 5}, {HllArg::Int, 1}, {HllArg::Int, 5}});
    callHll("StoatSpriteEngine.MultiSprite_UpdateView", {});
    check(!g.sprites.get(1000000).hasOwn, "MultiSprite switches to CG");

    callHll("StoatSpriteEngine.MultiSprite_SetCG", {{HllArg::Int, 5}, {HllArg::Int, 1}, {HllArg::Int, 0}});
    callHll("StoatSpriteEngine.MultiSprite_UpdateView", {});
    check(g.sprites.get(1000000).hasOwn, "MultiSprite switches back to text after clearing CG");

    callHll("StoatSpriteEngine.MultiSprite_SetCG", {{HllArg::Int, 5}, {HllArg::Int, 1}, {HllArg::Int, 5}});
    callHll("StoatSpriteEngine.MultiSprite_UpdateView", {});
    check(!g.sprites.get(1000000).hasOwn, "MultiSprite switches back to same CG after text");
}

void testMultiSpriteTextStyleRedraw(const std::string &dir) {
    Game g(GameConfig{dir, dir});
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});

    callHll("StoatSpriteEngine.MultiSprite_SetText", {{HllArg::Int, 5}, {HllArg::Int, 1}, {HllArg::Str, 0, 0, 0, "AB"}});
    callHll("StoatSpriteEngine.MultiSprite_UpdateView", {});
    int h0 = g.sprites.get(1000000).height();
    check(h0 == 16, "initial MultiSprite text height is 16, got " + std::to_string(h0));

    callHll("StoatSpriteEngine.MultiSprite_CharSpriteProperty_SetSize", {{HllArg::Int, 5}, {HllArg::Int, 1}, {HllArg::Int, 32}});
    callHll("StoatSpriteEngine.MultiSprite_UpdateView", {});
    int h1 = g.sprites.get(1000000).height();
    int w1 = g.sprites.get(1000000).width();
    check(h1 == 32, "SetSize redraws MultiSprite text on UpdateView, got " + std::to_string(h1));

    callHll("StoatSpriteEngine.MultiSprite_SetCharSpace", {{HllArg::Int, 5}, {HllArg::Int, 1}, {HllArg::Int, 10}});
    callHll("StoatSpriteEngine.MultiSprite_UpdateView", {});
    int w2 = g.sprites.get(1000000).width();
    check(w2 > w1, "SetCharSpace redraws MultiSprite text on UpdateView");

    callHll("StoatSpriteEngine.MultiSprite_CharSpriteProperty_SetEdgeWeight", {{HllArg::Int, 5}, {HllArg::Int, 1}, {HllArg::Float, 0, 0, 4.0f}});
    callHll("StoatSpriteEngine.MultiSprite_UpdateView", {});
    int h3 = g.sprites.get(1000000).height();
    check(h3 == 40, "SetEdgeWeight redraws MultiSprite text on UpdateView, got " + std::to_string(h3));
}

void testAfaFactoryLoadArchiveBadFile(const std::string &dir) {
    std::string sub = dir + "/afa_bad";
    fs::create_directories(sub);
    save::writeFile(sub + "/bad.afa", "not an archive", 14);
    Game g(GameConfig{sub, sub});
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});
    int32_t ok = callHll("AFAFactory.LoadArchive", {{HllArg::Int, 2}, {HllArg::Str, 0, 0, 0, "bad"}});
    check(ok == 0, "AFAFactory.LoadArchive returns false for an unreadable archive, got " + std::to_string(ok));
    check(g.extraAfa.empty(), "unreadable archive is not added to extraAfa");
}

void testCommonSystemDataSkipUnchangedAndRoundtrip(const std::string &dir) {
    std::string sub = dir + "/csd";
    fs::create_directories(sub);
    fs::path file = fs::path(sub) / "common.asd";
    fs::remove(file);

    Game g(GameConfig{sub, sub});
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});
    g.vm->rootDir = g.vm->saveDir = sub;

    callHll("CommonSystemData.SetFullPathSaveFileName", {{HllArg::Str, 0, 0, 0, "common.asd"}});
    callHll("CommonSystemData.SetDataInt", {{HllArg::Str, 0, 0, 0, "i"}, {HllArg::Int, 7}});
    callHll("CommonSystemData.SetDataFloat", {{HllArg::Str, 0, 0, 0, "f"}, {HllArg::Float, 0, 0, 1.5f}});
    callHll("CommonSystemData.SetDataString", {{HllArg::Str, 0, 0, 0, "s"}, {HllArg::Str, 0, 0, 0, "abc"}});
    callHll("CommonSystemData.SetDataBool", {{HllArg::Str, 0, 0, 0, "b"}, {HllArg::Int, 1}});
    check(fs::exists(file), "CommonSystemData writes save file");

    HllState::resetAll();
    callHll("CommonSystemData.SetFullPathSaveFileName", {{HllArg::Str, 0, 0, 0, "common.asd"}});
    check(callHll("CommonSystemData.LoadAtStartup", {}) == 1, "CommonSystemData.LoadAtStartup loads saved file");

    int32_t pg = g.vm->newPage(PageKind::Array, -1, 4);
    int32_t strSlot = g.vm->newString("");
    callHll("CommonSystemData.GetDataInt", {{HllArg::Str, 0, 0, 0, "i"}, {HllArg::Ref, pg, 0}});
    callHll("CommonSystemData.GetDataFloat", {{HllArg::Str, 0, 0, 0, "f"}, {HllArg::Ref, pg, 1}});
    callHll("CommonSystemData.GetDataString", {{HllArg::Str, 0, 0, 0, "s"}, {HllArg::RefStr, strSlot}});
    callHll("CommonSystemData.GetDataBool", {{HllArg::Str, 0, 0, 0, "b"}, {HllArg::Ref, pg, 2}});
    float loadedF = 0;
    std::memcpy(&loadedF, &g.vm->page(pg)->v[1], 4);
    check(g.vm->page(pg)->v[0] == 7 && loadedF == 1.5f && g.vm->str(strSlot) == "abc" && g.vm->page(pg)->v[2] == 1,
          "CommonSystemData loads every field");

    fs::remove(file);
    callHll("CommonSystemData.SetDataInt", {{HllArg::Str, 0, 0, 0, "i"}, {HllArg::Int, 7}});
    callHll("CommonSystemData.SetDataFloat", {{HllArg::Str, 0, 0, 0, "f"}, {HllArg::Float, 0, 0, 1.5f}});
    callHll("CommonSystemData.SetDataString", {{HllArg::Str, 0, 0, 0, "s"}, {HllArg::Str, 0, 0, 0, "abc"}});
    callHll("CommonSystemData.SetDataBool", {{HllArg::Str, 0, 0, 0, "b"}, {HllArg::Int, 1}});
    check(!fs::exists(file), "CommonSystemData skips writing when values are unchanged");

    callHll("CommonSystemData.SetDataInt", {{HllArg::Str, 0, 0, 0, "i"}, {HllArg::Int, 8}});
    check(fs::exists(file), "CommonSystemData writes when a value changes");

    HllState::resetAll();
    callHll("CommonSystemData.SetFullPathSaveFileName", {{HllArg::Str, 0, 0, 0, "common.asd"}});
    check(callHll("CommonSystemData.LoadAtStartup", {}) == 1, "roundtrip CommonSystemData.LoadAtStartup succeeds");
    callHll("CommonSystemData.GetDataInt", {{HllArg::Str, 0, 0, 0, "i"}, {HllArg::Ref, pg, 0}});
    callHll("CommonSystemData.GetDataFloat", {{HllArg::Str, 0, 0, 0, "f"}, {HllArg::Ref, pg, 1}});
    callHll("CommonSystemData.GetDataString", {{HllArg::Str, 0, 0, 0, "s"}, {HllArg::RefStr, strSlot}});
    callHll("CommonSystemData.GetDataBool", {{HllArg::Str, 0, 0, 0, "b"}, {HllArg::Ref, pg, 2}});
    std::memcpy(&loadedF, &g.vm->page(pg)->v[1], 4);
    check(g.vm->page(pg)->v[0] == 8 && loadedF == 1.5f && g.vm->str(strSlot) == "abc" && g.vm->page(pg)->v[2] == 1,
          "roundtrip CommonSystemData matches every field");
}

void writeTinyMpeg(const std::string &path) {
    std::vector<uint8_t> mpeg = {
        0x00, 0x00, 0x01, 0xBA, 0x21, 0x00, 0x01, 0x00, 0x01, 0x80, 0x00, 0x01,
        0x00, 0x00, 0x01, 0xE0, 0x00, 0x99,
        0x21, 0x00, 0x01, 0x00, 0x01,
        0x00, 0x00, 0x01, 0xB3, 0x01, 0x00, 0x10, 0x15, 0xFF, 0xFF, 0xE0, 0x28,
    };
    mpeg.resize(mpeg.size() + 136, 0);
    mpeg.insert(mpeg.end(), {0x00, 0x00, 0x01, 0xB9});
    save::writeFile(path, mpeg.data(), mpeg.size());
}

std::string readTextFile(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), {});
}

void testMovieClosedOnQuit(const std::string &dir) {
    std::string sub = dir + "/movie_quit";
    fs::create_directories(sub);
    writeTinyMpeg(sub + "/tiny.alm");
    std::string logA = sub + "/logA.txt", logB = sub + "/logB.txt";
    fs::remove(logA);
    fs::remove(logB);

    {
        Game gA(GameConfig{sub, sub, logA});
        gA.noThread = true;
        std::string err;
        gA.start(err);
        gA.vm = std::make_unique<VM>(Ain{});
        gA.vm->rootDir = gA.vm->saveDir = sub;
        check(callHll("DrawMovie2.Load", {{HllArg::Str, 0, 0, 0, "tiny.alm"}}) == 1, "tiny movie loads");
        gA.step(100);
        check(callHll("DrawMovie2.Run", {}) == 1, "tiny movie starts");
        gA.step(100);
        HllState::finishAll();
        check(callHll("DrawMovie2.IsEnd", {}) == 1, "movie is closed on quit (S4_HLL_FINISH)");
    }
    std::string textA = readTextFile(logA);
    check(textA.find("movie: closed after 0 s of game time") != std::string::npos,
          "quitting game logs its own movie close figures");

    {
        Game gB(GameConfig{sub, sub, logB});
        gB.noThread = true;
        std::string err;
        gB.start(err);
        gB.vm = std::make_unique<VM>(Ain{});
        gB.vm->rootDir = gB.vm->saveDir = sub;
    }
    std::string textB = readTextFile(logB);
    check(textB.find("movie: closed") == std::string::npos,
          "next game log contains no stale movie close figures, got: " + textB);
}

void testStoatTransUpdateWithoutBegin(const std::string &dir) {
    Game g(GameConfig{dir, dir});
    g.screenW = 16;
    g.screenH = 16;
    HllState::resetAll();
    g.vm = std::make_unique<VM>(Ain{});
    callHll("StoatSpriteEngine.SP_Create",
            {{HllArg::Int, 1}, {HllArg::Int, 8}, {HllArg::Int, 8},
             {HllArg::Int, 200}, {HllArg::Int, 50}, {HllArg::Int, 10}, {HllArg::Int, 255}});
    check(callHll("StoatSpriteEngine.TRANS_Update", {{HllArg::Float, 0, 0, 0.5f}}) == 1,
          "StoatSpriteEngine.TRANS_Update succeeds without TRANS_Begin");
    std::vector<uint8_t> f;
    int w, h;
    g.takeFrame(f, w, h);
    check(f.size() == 16 * 16 * 4 && f[0] == 200 && f[1] == 50 && f[2] == 10,
          "TRANS_Update without TRANS_Begin shows the current frame");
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
    testGlobalSaveDelegatesAndRefs(argv[1]);
    testPartsLoopCancelledBySetPartsCG(argv[1]);
    testPartsGettersDoNotCreate(argv[1]);
    testPartsSaveLoadExtremeSteps(argv[1]);
    testMultiSpriteSwitchCgAndText(argv[1]);
    testMultiSpriteTextStyleRedraw(argv[1]);
    testAfaFactoryLoadArchiveBadFile(argv[1]);
    testCommonSystemDataSkipUnchangedAndRoundtrip(argv[1]);
    testMovieClosedOnQuit(argv[1]);
    testStoatTransUpdateWithoutBegin(argv[1]);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
