#include "anim.h"

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void write_gax(const char *path, const u8 *plain, size_t size, const u8 key[16]) {
    u8 *out = an_alloc(size + 20);
    wr32(out, 0x01000000u);
    memcpy(out + 4, key, 16);
    memcpy(out + 20, plain, size);
    u8 k[16];
    memcpy(k, key, 16);
    an_gax_crypt(k, out + 20, size, true);
    assert(an_write_file(path, out, size + 20));
    free(out);
}

static void make_minimal_game(const char *dir, const u8 *code, size_t codeLen, const char *const *strs, int strCount) {
    char *cgDir = an_fmt("%s/cg", dir);
    assert(an_mkdirs(cgDir));
    free(cgDir);

    u8 key[16];
    for (int i = 0; i < 16; i++) key[i] = (u8)(0x11 + i * 7);

    size_t strBytes = 0;
    for (int i = 0; i < strCount; i++) strBytes += strlen(strs[i]) + 1;
    u32 codeEnd = (u32)(8 + codeLen);
    u32 tableEnd = codeEnd;
    size_t sceSize = tableEnd + strBytes;
    u8 *sce = an_alloc(sceSize);
    wr32(sce, codeEnd);
    wr32(sce + 4, tableEnd);
    memcpy(sce + 8, code, codeLen);
    size_t p = tableEnd;
    for (int i = 0; i < strCount; i++) {
        size_t len = strlen(strs[i]) + 1;
        memcpy(sce + p, strs[i], len);
        p += len;
    }
    char *scePath = an_fmt("%s/test_sce.dat", dir);
    write_gax(scePath, sce, sceSize, key);
    free(scePath);
    free(sce);

    u8 def[4096];
    memset(def, 0, sizeof def);
    size_t dp = 0;
    for (int i = 0; i < 8; i++) {
        wr32(def + dp, 2);
        wr32(def + dp + 4, (u32)i);
        int n = snprintf((char *)def + dp + 8, 16, "CG00%da", i);
        dp += 8 + (size_t)n + 1;
    }
    wr32(def + dp, 3);
    wr32(def + dp + 4, 0);
    memcpy(def + dp + 8, "MV001.mpg", 10);
    dp += 18;
    wr32(def + dp, 8);
    wr32(def + dp + 4, 1);
    wr32(def + dp + 8, 0);
    memcpy(def + dp + 12, "MemOne", 7);
    dp += 19;
    wr32(def + dp, 0x11);
    wr32(def + dp + 4, 0);
    wr32(def + dp + 8, 101);
    wr32(def + dp + 12, 100);
    wr32(def + dp + 16, 100);
    dp += 20;
    wr32(def + dp, 0x11);
    wr32(def + dp + 4, 0);
    wr32(def + dp + 8, 102);
    wr32(def + dp + 12, 1400);
    wr32(def + dp + 16, 100);
    dp += 20;
    wr32(def + dp, 0x22);
    wr32(def + dp + 4, 0);
    wr32(def + dp + 8, 101);
    wr32(def + dp + 12, 102);
    wr32(def + dp + 16, 0x80a);
    dp += 20;
    char *defPath = an_fmt("%s/test_define.dat", dir);
    write_gax(defPath, def, dp, key);
    free(defPath);

    size_t sysSize = 0x80000;
    u8 *sys = an_alloc(sysSize);
    wr32(sys + 0x08, (u32)-1);
    wr32(sys + 0x0c, (u32)-1);
    char *sysPath = an_fmt("%s/test_system.dat", dir);
    write_gax(sysPath, sys, sysSize, key);
    free(sysPath);
    free(sys);
}

static void rm_tree(const char *dir) {
    char *cmd = an_fmt("rm -rf '%s'", dir);
    int rc = system(cmd);
    (void)rc;
    free(cmd);
}

static void test_system_save_on_close_pause_and_qsave(void) {
    char tmpl[] = "/tmp/anim_test_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[64];
    size_t cp = 0;
    code[cp++] = 0x1f;
    wr32(code + cp, 0);
    cp += 4;
    code[cp++] = 0x02;
    code[cp++] = 1;
    code[cp++] = 0x48;
    code[cp++] = 0x43;
    wr32(code + cp, 1);
    cp += 4;
    code[cp++] = 0xe1;
    wr32(code + cp, 1);
    cp += 4;
    wr32(code + cp, 42);
    cp += 4;
    const char *strs[] = {"CG000a", "Hello line"};
    make_minimal_game(dir, code, cp, strs, 2);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    assert(vnanim_frame(v, 16));
    assert(an_is_read(a, 42));
    assert(an_cg_unlocked(a, 0));
    assert(an_memory_unlocked(a, 1));
    assert(rd32(a->sys + 0x17bc) == 2);
    assert(rd32(a->sys + 0x17bc + 4) == 1);

    vnanim_set_paused(v, true);
    VNANIM *vCheck = vnanim_open(&cfg, err, sizeof err);
    assert(vCheck != NULL);
    AN *aCheck = (AN *)vCheck;
    assert(an_is_read(aCheck, 42));
    assert(an_cg_unlocked(aCheck, 0));
    assert(an_memory_unlocked(aCheck, 1));
    assert(rd32(aCheck->sys + 0x17bc) == 2);
    assert(rd32(aCheck->sys + 0x17bc + 4) == 1);
    vnanim_close(vCheck);

    vnanim_set_paused(v, false);
    an_mark_read(a, 99);
    an_cg_unlock(a, "CG003a");
    an_movie_unlock(a, "MV001.mpg");
    an_memory_unlock(a, 2);
    a->lastSlot = 5;
    a->volume[0] = 65;
    a->mute[1] = true;
    a->voiceVolume[0] = 55;
    a->bgvVolume[0] = 45;
    a->talkVolume[0] = 35;
    a->option[OPT_SKIP_UNREAD] = 0;
    a->windowOpacity = 100;
    a->textSpeed = 50;
    a->autoSpeed = 100;
    snprintf(a->fontName, sizeof a->fontName, "Arial");
    vnanim_close(v);

    VNANIM *v2 = vnanim_open(&cfg, err, sizeof err);
    assert(v2 != NULL);
    AN *a2 = (AN *)v2;
    assert(an_is_read(a2, 42));
    assert(an_is_read(a2, 99));
    assert(an_cg_unlocked(a2, 0));
    assert(an_cg_unlocked(a2, 3));
    assert(an_movie_unlocked(a2, 0));
    assert(an_memory_unlocked(a2, 1));
    assert(an_memory_unlocked(a2, 2));
    assert(rd32(a2->sys + 0x17bc) == 2);
    assert(rd32(a2->sys + 0x17bc + 4) == 1);
    assert(a2->lastSlot == 5);
    assert(a2->volume[0] == 65);
    assert(a2->mute[1] == true);
    assert(a2->voiceVolume[0] == 55);
    assert(a2->bgvVolume[0] == 45);
    assert(a2->talkVolume[0] == 35);
    assert(a2->option[OPT_SKIP_UNREAD] == 0);
    assert(a2->windowOpacity == 100 && rd32(a2->sys + 0x298) == 217);
    assert(a2->textSpeed == 50 && rd32(a2->sys + 0x27c) == 114);
    assert(a2->autoSpeed == 100 && rd32(a2->sys + 0x280) == 7);
    assert(strcmp(a2->fontName, "Arial") == 0);

    an_mark_read(a2, 123);
    a2->textPc = 8;
    assert(an_quick_save(a2));
    VNANIM *v3 = vnanim_open(&cfg, err, sizeof err);
    assert(v3 != NULL);
    assert(an_is_read((AN *)v3, 123));
    vnanim_close(v3);
    vnanim_close(v2);

    char *sysPath = an_fmt("%s/test_system.dat", dir);
    const u8 broken[] = {0xde, 0xad, 0xbe, 0xef, 1, 2, 3, 4};
    assert(an_write_file(sysPath, broken, sizeof broken));
    VNANIM *vBad = vnanim_open(&cfg, err, sizeof err);
    assert(vBad != NULL);
    assert(((AN *)vBad)->sys == NULL);
    vnanim_set_paused(vBad, true);
    vnanim_close(vBad);
    size_t got = 0;
    u8 *after = an_read_file(sysPath, &got);
    assert(after != NULL && got == sizeof broken && memcmp(after, broken, sizeof broken) == 0);
    free(after);
    free(sysPath);

    rm_tree(dir);
}

static void test_replay_cleared_on_title_load_and_flow_jump(void) {
    char tmpl[] = "/tmp/anim_replay_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[64];
    size_t cp = 0;
    code[cp++] = 0xe1;
    wr32(code + cp, 0);
    cp += 4;
    wr32(code + cp, 1);
    cp += 4;
    code[cp++] = 0x02;
    code[cp++] = 2;
    code[cp++] = 0xe1;
    wr32(code + cp, 0);
    cp += 4;
    wr32(code + cp, 2);
    cp += 4;
    const char *strs[] = {"Line"};
    make_minimal_game(dir, code, cp, strs, 1);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    assert(vnanim_frame(v, 16));
    assert(an_save_slot(a, 0));
    assert(an_quick_save(a));

    a->replay = 1;
    an_go_title(a);
    assert(a->replay == 0);

    a->replay = 1;
    assert(an_load_slot(a, 0));
    assert(a->replay == 0);

    a->replay = 1;
    assert(an_quick_load(a));
    assert(a->replay == 0);

    a->replay = 1;
    an_flow_jump(a, 101);
    assert(a->replay == 0);

    assert(an_load_slot(a, 0));
    assert(vnanim_frame(v, 16));
    a->textComplete = true;
    a->clicked = true;
    assert(vnanim_frame(v, 16));
    assert(a->phase == PH_GAME && a->screen == SCR_NONE);
    assert(an_memory_unlocked(a, 2));

    vnanim_close(v);
    rm_tree(dir);
}

static float peak_audio(VNANIM *v, int frames) {
    float *buf = an_alloc(sizeof(float) * (size_t)frames * 2);
    vnanim_audio(v, buf, frames);
    float peak = 0;
    for (int i = 0; i < frames * 2; i++) {
        float a = fabsf(buf[i]);
        if (a > peak) peak = a;
    }
    free(buf);
    return peak;
}

static void test_movie_sound_respects_master_volume_and_mute(void) {
    char tmpl[] = "/tmp/anim_movie_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[1] = {0x01};
    make_minimal_game(dir, code, sizeof code, NULL, 0);
    char *movieDir = an_fmt("%s/movie", dir);
    assert(an_mkdirs(movieDir));
    free(movieDir);
    size_t mpgSize = 0;
    u8 *mpg = an_read_file(AN_SHARED_TESTDATA "/red-tone.mpg", &mpgSize);
    assert(mpg != NULL && mpgSize > 0);
    char *dstMpg = an_fmt("%s/movie/tone.mpg", dir);
    assert(an_write_file(dstMpg, mpg, mpgSize));
    free(dstMpg);
    free(mpg);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;

    a->volume[0] = 100;
    a->mute[0] = false;
    assert(an_movie_play(a, "tone.mpg", true, 0));
    float fullPeak = 0;
    for (int tries = 0; tries < 50 && fullPeak < 0.05f; tries++) {
        usleep(5000);
        fullPeak = peak_audio(v, 1024);
    }
    assert(fullPeak > 0.05f);

    an_volume_open(a);
    a->mx = 480;
    a->my = 140;
    a->clicked = true;
    assert(an_screens_input(a));
    assert(a->mute[0] == true);
    float mutedPeak = peak_audio(v, 1024);
    assert(mutedPeak == 0.0f);

    a->mx = 480;
    a->my = 140;
    a->clicked = true;
    assert(an_screens_input(a));
    assert(a->mute[0] == false);
    a->dragSlider = 0;
    a->mx = 51 + 9 + 125;
    a->my = 173;
    a->down = false;
    assert(an_screens_input(a));
    assert(a->volume[0] == 25);
    float quarterPeak = peak_audio(v, 1024);
    assert(quarterPeak > 0.02f && fabsf(quarterPeak - fullPeak * 0.25f) < 0.03f);

    vnanim_close(v);
    rm_tree(dir);
}

static void test_truncated_or_unreadable_save_not_overwritten_and_roundtrip(void) {
    char tmpl[] = "/tmp/anim_save_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[32];
    size_t cp = 0;
    code[cp++] = 0xe1;
    wr32(code + cp, 0);
    cp += 4;
    wr32(code + cp, 7);
    cp += 4;
    const char *strs[] = {"Save test line"};
    make_minimal_game(dir, code, cp, strs, 1);

    char *savePath = an_fmt("%s/test_save.dat", dir);
    u8 key[16];
    for (int i = 0; i < 16; i++) key[i] = (u8)(0x55 + i);
    u8 shortPlain[1024];
    for (size_t i = 0; i < sizeof shortPlain; i++) shortPlain[i] = (u8)(i & 0xff);
    write_gax(savePath, shortPlain, sizeof shortPlain, key);
    size_t origSize = 0;
    u8 *origBytes = an_read_file(savePath, &origSize);
    assert(origBytes != NULL);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    assert(vnanim_frame(v, 16));
    assert(an_save_slot(a, 0));
    vnanim_close(v);

    char *asidePath = an_fmt("%s.unreadable", savePath);
    size_t asideSize = 0;
    u8 *asideBytes = an_read_file(asidePath, &asideSize);
    assert(asideBytes != NULL && asideSize == origSize && memcmp(asideBytes, origBytes, origSize) == 0);
    free(asideBytes);

    assert(an_write_file(savePath, origBytes, origSize));
    v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    a = (AN *)v;
    assert(vnanim_frame(v, 16));
    assert(!an_save_slot(a, 0));
    an_auto_save(a, 8);
    assert(!an_delete_slot(a, 0));
    assert(!an_reset_saves(a));
    vnanim_close(v);
    assert(remove(asidePath) == 0);
    free(asidePath);

    size_t afterSize = 0;
    u8 *afterBytes = an_read_file(savePath, &afterSize);
    assert(afterBytes != NULL && afterSize == origSize && memcmp(afterBytes, origBytes, origSize) == 0);
    free(afterBytes);

    if (geteuid() != 0) {
        assert(chmod(savePath, 0) == 0);
        VNANIM *vUn = vnanim_open(&cfg, err, sizeof err);
        assert(vUn != NULL);
        AN *aUn = (AN *)vUn;
        assert(vnanim_frame(vUn, 16));
        assert(!an_save_slot(aUn, 0));
        vnanim_close(vUn);
        assert(chmod(savePath, 0644) == 0);
        size_t unSize = 0;
        u8 *unBytes = an_read_file(savePath, &unSize);
        assert(unBytes != NULL && unSize == origSize && memcmp(unBytes, origBytes, origSize) == 0);
        free(unBytes);
    }
    free(origBytes);
    assert(remove(savePath) == 0);
    free(savePath);

    VNANIM *v1 = vnanim_open(&cfg, err, sizeof err);
    assert(v1 != NULL);
    AN *a1 = (AN *)v1;
    assert(vnanim_frame(v1, 16));
    snprintf(a1->scene.bg, sizeof a1->scene.bg, "BG010");
    a1->scene.camera = true;
    a1->scene.bgX = 320;
    a1->scene.bgY = 180;
    a1->scene.bgScale = 1500;
    a1->scene.bgMoveTime = 400;
    a1->slotX[0] = 430;
    a1->scene.layer[0].kind = LK_EMOTE;
    snprintf(a1->scene.layer[0].name, sizeof a1->scene.layer[0].name, "Risa.psb");
    snprintf(a1->scene.layer[0].idle, sizeof a1->scene.layer[0].idle, "sPauseWait01");
    a1->scene.layer[0].toX = 25;
    a1->scene.layer[0].toY = -40;
    a1->scene.layer[0].scale = 1200;
    an_layer_set_var(&a1->scene.layer[0], "face_mouth", 20.0f);
    a1->scene.layer[1].kind = LK_IMAGE;
    snprintf(a1->scene.layer[1].name, sizeof a1->scene.layer[1].name, "pCutIn");
    a1->scene.layer[1].toX = 400;
    a1->scene.layer[1].scale = 900;
    a1->L[0] = 12345;
    a1->L[90] = 101;
    a1->sceneKind = 3;
    a1->emoteScale = 0.75f;
    a1->name = "Risa";
    assert(an_save_slot(a1, 3));
    vnanim_close(v1);

    VNANIM *v2 = vnanim_open(&cfg, err, sizeof err);
    assert(v2 != NULL);
    AN *a2 = (AN *)v2;
    SlotInfo info;
    assert(an_slot_info(a2, 3, &info));
    assert(strstr(info.comment, "Risa@nSave test line") != NULL);
    assert(an_load_slot(a2, 3));
    assert(strcmp(a2->scene.bg, "BG010") == 0);
    assert(a2->scene.camera == true && a2->scene.bgX == 320 && a2->scene.bgY == 180 && a2->scene.bgScale == 1500);
    assert(a2->slotX[0] == 430);
    assert(a2->scene.layer[0].kind == LK_EMOTE && strcmp(a2->scene.layer[0].name, "Risa.psb") == 0);
    assert(strcmp(a2->scene.layer[0].idle, "sPauseWait01") == 0);
    assert(a2->scene.layer[0].toX == 25 && a2->scene.layer[0].toY == -40 && a2->scene.layer[0].scale == 1200);
    assert(a2->scene.layer[0].varCount == 1 && strcmp(a2->scene.layer[0].vars[0].name, "face_mouth") == 0);
    assert(fabsf(a2->scene.layer[0].vars[0].value - 20.0f) < 0.001f);
    assert(a2->scene.layer[1].kind == LK_IMAGE && strcmp(a2->scene.layer[1].name, "pCutIn") == 0);
    assert(a2->scene.layer[1].toX == 400 && a2->scene.layer[1].scale == 900);
    assert(a2->L[0] == 12345 && a2->L[90] == 101 && a2->sceneKind == 3);
    assert(fabsf(a2->emoteScale - 0.75f) < 0.001f);
    assert(a2->th.pc == 8);
    a2->textPc = 8;
    a2->name = "Risa";
    a2->text = "Save test line";
    assert(an_save_slot(a2, 4));
    vnanim_close(v2);

    VNANIM *v3 = vnanim_open(&cfg, err, sizeof err);
    assert(v3 != NULL);
    AN *a3 = (AN *)v3;
    assert(an_load_slot(a3, 4));
    assert(strcmp(a3->scene.bg, "BG010") == 0);
    assert(a3->scene.camera == true && a3->scene.bgX == 320 && a3->scene.bgY == 180 && a3->scene.bgScale == 1500);
    assert(a3->scene.layer[0].toX == 25 && a3->scene.layer[0].toY == -40 && a3->scene.layer[0].scale == 1200);
    assert(a3->scene.layer[1].toX == 400 && a3->scene.layer[1].scale == 900);
    assert(a3->L[0] == 12345 && a3->L[90] == 101 && a3->sceneKind == 3);
    assert(fabsf(a3->emoteScale - 0.75f) < 0.001f);
    vnanim_close(v3);

    rm_tree(dir);
}

static void test_bgv_volume_and_mute_updates_playing_loop(void) {
    char tmpl[] = "/tmp/anim_bgv_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[1] = {0x01};
    make_minimal_game(dir, code, sizeof code, NULL, 0);
    char *bgmDir = an_fmt("%s/bgm", dir);
    assert(an_mkdirs(bgmDir));
    free(bgmDir);
    size_t oggSize = 0;
    u8 *ogg = an_read_file(AN_TEST_OGG, &oggSize);
    assert(ogg != NULL && oggSize > 0);
    char *dstOgg = an_fmt("%s/bgm/loop_a.eog", dir);
    assert(an_write_file(dstOgg, ogg, oggSize));
    free(dstOgg);
    free(ogg);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    a->volume[0] = 100;
    a->bgvVolume[0] = 100;
    a->talkVolume[0] = 20;
    a->soundTag = 'a';
    an_snd_play(a, CH_BGV0, "loop_a", true, true);
    a->soundTag = 0;

    float fullPeak = peak_audio(v, 1024);
    assert(fullPeak > 0.05f);

    an_volume_open(a);
    a->volumeChar = 0;
    a->mx = 1110;
    a->my = 440;
    a->clicked = true;
    assert(an_screens_input(a));
    assert(a->bgvMute[0] == true);
    assert(peak_audio(v, 1024) == 0.0f);

    a->mx = 1110;
    a->my = 440;
    a->clicked = true;
    assert(an_screens_input(a));
    assert(a->bgvMute[0] == false);
    a->dragSlider = 6;
    a->mx = 680 + 9 + 125;
    a->my = 473;
    a->down = false;
    assert(an_screens_input(a));
    assert(a->bgvVolume[0] == 25);
    float quarterPeak = peak_audio(v, 1024);
    assert(quarterPeak > 0.01f && fabsf(quarterPeak - fullPeak * 0.25f) < 0.01f);

    a->mx = 480;
    a->my = 140;
    a->clicked = true;
    assert(an_screens_input(a));
    assert(a->mute[0] == true);
    assert(peak_audio(v, 1024) == 0.0f);

    vnanim_close(v);
    rm_tree(dir);
}

static void test_truncated_define_room_outfits(void) {
    char tmpl[] = "/tmp/anim_def_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 raw[256];
    memset(raw, 0, sizeof raw);
    size_t p = 4;
    raw[p++] = '}';
    raw[p++] = 0;
    p += 4;
    memcpy(raw + p, "Risa", 5);
    p += 5;
    raw[p++] = '}';
    raw[p++] = 0;
    p += 4;
    memcpy(raw + p, "spRoombg01", 11);
    p += 11;
    raw[p++] = '}';
    raw[p++] = 0;
    p += 4;
    memcpy(raw + p, "Risa", 5);
    p += 5;
    memcpy(raw + p, "Risa01", 7);
    p += 7;
    wr32(raw + p, 1);
    p += 4;
    memcpy(raw + p, "Risa02_cut", 10);
    p += 10;

    u8 key[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    char *defPath = an_fmt("%s/trunc_define.dat", dir);
    write_gax(defPath, raw, p, key);

    Define def;
    assert(an_define_load(&def, defPath));
    assert(def.roomCount == 1);
    assert(def.room[0].outfitCount == 1);
    an_define_free(&def);
    free(defPath);
    rm_tree(dir);
}

static void test_extra_music_restores_title_bgm_after_stop(void) {
    char tmpl[] = "/tmp/anim_exbgm_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[1] = {0x01};
    make_minimal_game(dir, code, sizeof code, NULL, 0);
    char *bgmDir = an_fmt("%s/bgm", dir);
    assert(an_mkdirs(bgmDir));
    free(bgmDir);
    size_t oggSize = 0;
    u8 *ogg = an_read_file(AN_TEST_OGG, &oggSize);
    assert(ogg != NULL && oggSize > 0);
    const char *tracks[] = {"01", "02"};
    for (int i = 0; i < 2; i++) {
        char *dst = an_fmt("%s/bgm/%s.eog", dir, tracks[i]);
        assert(an_write_file(dst, ogg, oggSize));
        free(dst);
    }
    free(ogg);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    an_snd_play(a, CH_BGM, "01", true, false);
    assert(an_snd_playing(a, CH_BGM));

    an_extra_open(a);
    a->extraTab = 4;
    a->mx = 120;
    a->my = 136 + 85 + 10;
    a->clicked = true;
    assert(an_extra_input(a));
    assert(strcmp(a->bgm, "02") == 0);

    a->mx = 760;
    a->my = 75;
    a->clicked = true;
    assert(an_extra_input(a));
    assert(!an_snd_playing(a, CH_BGM));

    a->rclicked = true;
    assert(an_extra_input(a));
    assert(a->screen == SCR_NONE);
    assert(strcmp(a->bgm, "01") == 0);
    assert(an_snd_playing(a, CH_BGM));

    vnanim_close(v);
    rm_tree(dir);
}

static void test_flow_open_clamps_max_scroll_at_small_zoom(void) {
    char tmpl[] = "/tmp/anim_flow_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[1] = {0x01};
    make_minimal_game(dir, code, sizeof code, NULL, 0);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    a->flowZoom = 500;
    a->L[90] = 102;
    an_flow_open(a, false);
    assert(a->flowScroll == 0);

    vnanim_close(v);
    rm_tree(dir);
}

static void test_autosave_bumps_save_serial(void) {
    char tmpl[] = "/tmp/anim_auto_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[32];
    size_t cp = 0;
    code[cp++] = 0xe1;
    wr32(code + cp, 0);
    cp += 4;
    wr32(code + cp, 1);
    cp += 4;
    const char *strs[] = {"Auto"};
    make_minimal_game(dir, code, cp, strs, 1);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    assert(vnanim_frame(v, 16));
    u32 before = a->saveSerial;
    an_auto_save(a, 8);
    assert(a->saveSerial > before);

    vnanim_close(v);
    rm_tree(dir);
}

static void test_card_comment_counts_utf8_chars(void) {
    char out[256];
    an_card_comment("I don\xe2\x80\x99t think that\xe2\x80\x99s right", out, sizeof out);
    assert(strcmp(out, "I don\xe2\x80\x99t think that\xe2\x80\x99s@nright") == 0);

    an_card_comment("\xe4\xb8\x80\xe4\xba\x8c\xe4\xb8\x89\xe5\x9b\x9b\xe4\xba\x94\xe5\x85\xad\xe4\xb8\x83\xe5\x85\xab", out, sizeof out);
    assert(strcmp(out, "\xe4\xb8\x80\xe4\xba\x8c\xe4\xb8\x89\xe5\x9b\x9b\xe4\xba\x94\xe5\x85\xad\xe4\xb8\x83\xe5\x85\xab") == 0);
}

static void test_switch_load_to_save_keeps_scene_thumbnail(void) {
    char tmpl[] = "/tmp/anim_shot_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[1] = {0x01};
    make_minimal_game(dir, code, sizeof code, NULL, 0);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    a->phase = PH_GAME;
    a->screen = SCR_NONE;
    an_gfx_fill(a->fb, a->W, a->H, 0xff0000ffu);
    an_slots_open(a, false);
    an_gfx_fill(a->fb, a->W, a->H, 0xff00ff00u);
    a->mx = 950;
    a->my = 680;
    a->clicked = true;
    assert(an_screens_input(a));
    assert(a->screen == SCR_SAVE);
    assert(a->shot[0] == 0xff0000ffu);

    vnanim_close(v);
    rm_tree(dir);
}

static void test_double_snd_stop_preserves_fade(void) {
    char tmpl[] = "/tmp/anim_fade_XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);

    u8 code[1] = {0x01};
    make_minimal_game(dir, code, sizeof code, NULL, 0);
    char *bgmDir = an_fmt("%s/bgm", dir);
    assert(an_mkdirs(bgmDir));
    free(bgmDir);
    size_t oggSize = 0;
    u8 *ogg = an_read_file(AN_TEST_OGG, &oggSize);
    assert(ogg != NULL && oggSize > 0);
    char *dst = an_fmt("%s/bgm/01.eog", dir);
    assert(an_write_file(dst, ogg, oggSize));
    free(dst);
    free(ogg);

    VNANIMConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1};
    char err[256] = "";
    VNANIM *v = vnanim_open(&cfg, err, sizeof err);
    assert(v != NULL);
    AN *a = (AN *)v;
    a->volume[0] = 100;
    a->volume[1] = 100;
    an_snd_play(a, CH_BGM, "01", true, false);
    an_snd_stop(a, CH_BGM);
    an_snd_stop(a, CH_BGM);
    assert(peak_audio(v, 1024) > 0.01f);

    vnanim_close(v);
    rm_tree(dir);
}

int main(void) {
    test_system_save_on_close_pause_and_qsave();
    test_replay_cleared_on_title_load_and_flow_jump();
    test_movie_sound_respects_master_volume_and_mute();
    test_truncated_or_unreadable_save_not_overwritten_and_roundtrip();
    test_bgv_volume_and_mute_updates_playing_loop();
    test_truncated_define_room_outfits();
    test_extra_music_restores_title_bgm_after_stop();
    test_flow_open_clamps_max_scroll_at_small_zoom();
    test_autosave_bumps_save_serial();
    test_card_comment_counts_utf8_chars();
    test_switch_load_to_save_keeps_scene_thumbnail();
    test_double_snd_stop_preserves_fade();
    printf("all anim tests passed\n");
    return 0;
}
