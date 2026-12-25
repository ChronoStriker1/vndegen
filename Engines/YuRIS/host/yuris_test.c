#include "yr.h"
#include "vm.h"
#include "gfx.h"
#include "text.h"
#include "vnfont.h"
#include "vnvideo.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct ArgSpec {
    const char *key;
    u8 data[128];
    u32 size;
} ArgSpec;

static ArgSpec arg_int(const char *key, int32_t v) {
    ArgSpec a = { 0 };
    a.key = key;
    a.data[0] = 'I';
    a.data[1] = 4;
    a.data[2] = 0;
    memcpy(a.data + 3, &v, 4);
    a.size = 7;
    return a;
}

static ArgSpec arg_str(const char *key, const char *s) {
    ArgSpec a = { 0 };
    a.key = key;
    size_t n = strlen(s);
    u16 len = (u16)(n + 2);
    a.data[0] = 'M';
    a.data[1] = (u8)len;
    a.data[2] = (u8)(len >> 8);
    a.data[3] = '"';
    memcpy(a.data + 4, s, n);
    a.data[4 + n] = '"';
    a.size = 3 + len;
    return a;
}

static ArgSpec arg_var(const char *key, u16 vid) {
    ArgSpec a = { 0 };
    a.key = key;
    a.data[0] = 'H';
    a.data[1] = 3;
    a.data[2] = 0;
    a.data[3] = '@';
    a.data[4] = (u8)vid;
    a.data[5] = (u8)(vid >> 8);
    a.size = 6;
    return a;
}

static ArgSpec arg_whole(const char *key, u16 vid) {
    ArgSpec a = { 0 };
    a.key = key;
    a.data[0] = 'v';
    a.data[1] = 3;
    a.data[2] = 0;
    a.data[3] = '@';
    a.data[4] = (u8)vid;
    a.data[5] = (u8)(vid >> 8);
    a.size = 6;
    return a;
}

static ArgSpec arg_elem(const char *key, u16 vid, int32_t idx) {
    ArgSpec a = { 0 };
    a.key = key;
    a.data[0] = 'V';
    a.data[1] = 3;
    a.data[2] = 0;
    a.data[3] = '@';
    a.data[4] = (u8)vid;
    a.data[5] = (u8)(vid >> 8);
    a.data[6] = 'I';
    a.data[7] = 4;
    a.data[8] = 0;
    memcpy(a.data + 9, &idx, 4);
    a.data[13] = ')';
    a.data[14] = 1;
    a.data[15] = 0;
    a.data[16] = 0;
    a.size = 17;
    return a;
}

static int run_cmd(YR *y, YTask *t, int (*fn)(YCall *, int), int cmdId, const ArgSpec *specs, int nspecs) {
    char *keys[16];
    YArg args[16];
    memset(keys, 0, sizeof keys);
    memset(args, 0, sizeof args);
    for (int i = 0; i < nspecs; i++) {
        keys[i] = (char *)specs[i].key;
        args[i].key = (u16)i;
        args[i].data = specs[i].data;
        args[i].size = specs[i].size;
    }
    YCmdInfo cmd = { .name = "CMD", .id = cmdId, .keyCount = nspecs, .keys = keys };
    YCmdInfo *oldCmds = y->cmds;
    u32 oldCmdCount = y->cmdCount;
    y->cmds = &cmd;
    y->cmdCount = 1;
    YIns ins = { .cmd = 0, .argc = (u8)nspecs, .arg = 0 };
    YScript sc = { .args = args, .argCount = (u32)nspecs };
    YCall c = { .y = y, .t = t, .s = &sc, .in = &ins };
    int rc = fn(&c, cmdId);
    y->cmds = oldCmds;
    y->cmdCount = oldCmdCount;
    return rc;
}

static YR *make_save_yr(u32 version, const char *saveDir) {
    YR *y = yr_alloc(sizeof(YR));
    y->scriptVersion = version;
    y->saveDir = yr_strdup(saveDir);
    y->gameDir = yr_strdup(saveDir);
    y->audioRate = 44100;
    y->varCount = 1006;
    y->vars = yr_alloc(sizeof(YVar) * y->varCount);
    yr_sysvars_init(y, version);
    yr_var_declare(y, &y->vars[0], YT_INT, 0, NULL, NULL);
    YVal sentinel = yv_int(999999);
    yr_var_set(&y->vars[0], 0, &sentinel);

    y->vars[1000].scope = 1;
    y->vars[1000].cls = 1;
    y->vars[1000].init.t = YT_INT;
    yr_var_declare(y, &y->vars[1000], YT_INT, 0, NULL, NULL);

    u32 dims2[1] = { 3 };
    y->vars[1001].scope = 1;
    y->vars[1001].cls = 1;
    y->vars[1001].init.t = YT_INT;
    yr_var_declare(y, &y->vars[1001], YT_INT, 1, dims2, NULL);

    y->vars[1002].scope = 1;
    y->vars[1002].cls = 2;
    y->vars[1002].init.t = YT_INT;
    yr_var_declare(y, &y->vars[1002], YT_INT, 0, NULL, NULL);

    y->vars[1003].scope = 1;
    y->vars[1003].cls = 1;
    y->vars[1003].init.t = YT_STR;
    yr_var_declare(y, &y->vars[1003], YT_STR, 0, NULL, NULL);

    u32 dimsStr[1] = { 2 };
    y->vars[1004].scope = 1;
    y->vars[1004].cls = 1;
    y->vars[1004].init.t = YT_STR;
    yr_var_declare(y, &y->vars[1004], YT_STR, 1, dimsStr, NULL);

    y->vars[1005].scope = 0;
    y->vars[1005].cls = 1;
    y->vars[1005].init.t = YT_INT;
    yr_var_declare(y, &y->vars[1005], YT_INT, 0, NULL, NULL);
    return y;
}

static void free_save_yr(YR *y) {
    yr_save_close(y);
    for (u32 i = 0; i < y->varCount; i++) {
        if (y->vars[i].strs) {
            for (u32 k = 0; k < y->vars[i].count; k++) free(y->vars[i].strs[k]);
        }
        free(y->vars[i].ints);
        free(y->vars[i].flts);
        free(y->vars[i].strs);
    }
    free(y->vars);
    free(y->saveDir);
    free(y->gameDir);
    free(y);
}

static void set_i(YR *y, u32 id, long idx, i64 val) {
    YVal v = yv_int(val);
    yr_var_set(&y->vars[id], idx, &v);
}

static void set_s(YR *y, u32 id, long idx, const char *val) {
    YVal v = yv_str(val);
    yr_var_set(&y->vars[id], idx, &v);
    yv_free(&v);
}

static void test_save_group_version(u32 version) {
    char dir[] = "/tmp/yuris-save-XXXXXX";
    assert(mkdtemp(dir) != NULL);
    YR *y = make_save_yr(version, dir);

    set_i(y, 1000, 0, 123);
    set_i(y, 1001, 0, 11);
    set_i(y, 1001, 1, 22);
    set_i(y, 1001, 2, 33);
    set_i(y, 1002, 0, 777);
    set_s(y, 1003, 0, "alpha");
    set_s(y, 1004, 0, "beta");
    set_s(y, 1004, 1, "gamma");
    set_i(y, 1005, 0, 555);

    ArgSpec s1[] = { arg_int("DNO", 1), arg_int("G_INT", 1) };
    ArgSpec s2[] = { arg_int("DNO", 2), arg_int("G_STR", 1), arg_str("FILE", "grp1") };
    run_cmd(y, NULL, yr_cmd_save, C_SAVE, s1, 2);
    run_cmd(y, NULL, yr_cmd_save, C_SAVE, s2, 3);

    set_i(y, 1000, 0, -1);
    set_i(y, 1001, 0, -2);
    set_i(y, 1001, 1, -3);
    set_i(y, 1001, 2, -4);
    set_i(y, 1002, 0, 888);
    set_s(y, 1003, 0, "mut1");
    set_s(y, 1004, 0, "mut2");
    set_s(y, 1004, 1, "mut3");

    ArgSpec lOne[] = { arg_int("DNO", 1), arg_whole("LET", 1001), arg_str("FILE", "grp1") };
    run_cmd(y, NULL, yr_cmd_save, C_LOAD, lOne, 3);
    assert(y->vars[0].ints[0] == 999999);
    assert(y->vars[1000].ints[0] == -1);
    assert(y->vars[1001].ints[0] == 11);
    assert(y->vars[1001].ints[1] == 22);
    assert(y->vars[1001].ints[2] == 33);

    ArgSpec lInt[] = { arg_int("DNO", 1), arg_int("G_INT", 1), arg_str("FILE", "grp1") };
    ArgSpec lStr[] = { arg_int("DNO", 2), arg_int("G_STR", 1), arg_str("FILE", "grp1") };
    run_cmd(y, NULL, yr_cmd_save, C_LOAD, lInt, 3);
    run_cmd(y, NULL, yr_cmd_save, C_LOAD, lStr, 3);

    assert(y->vars[0].ints[0] == 999999);
    assert(y->vars[1000].ints[0] == 123);
    assert(y->vars[1001].ints[0] == 11);
    assert(y->vars[1001].ints[1] == 22);
    assert(y->vars[1001].ints[2] == 33);
    assert(y->vars[1002].ints[0] == 888);
    assert(strcmp(y->vars[1003].strs[0], "alpha") == 0);
    assert(strcmp(y->vars[1004].strs[0], "beta") == 0);
    assert(strcmp(y->vars[1004].strs[1], "gamma") == 0);
    assert(y->vars[1005].ints[0] == 555);

    ArgSpec rt1[] = { arg_int("DNO", 1), arg_int("G_INT", 1) };
    ArgSpec rt2[] = { arg_int("DNO", 2), arg_int("G_STR", 1), arg_str("FILE", "grp2") };
    run_cmd(y, NULL, yr_cmd_save, C_SAVE, rt1, 2);
    run_cmd(y, NULL, yr_cmd_save, C_SAVE, rt2, 3);

    size_t sz1 = 0, sz2 = 0;
    char *p1 = yr_save_path(y, "grp1.sd"), *p2 = yr_save_path(y, "grp2.sd");
    u8 *b1 = yr_read_file(p1, &sz1), *b2 = yr_read_file(p2, &sz2);
    assert(b1 && b2 && sz1 == sz2 && memcmp(b1, b2, sz1) == 0);
    free(b1);
    free(b2);

    set_i(y, 1000, 0, 0);
    set_i(y, 1001, 0, 0);
    set_i(y, 1001, 1, 0);
    set_i(y, 1001, 2, 0);
    set_s(y, 1003, 0, "");
    set_s(y, 1004, 0, "");
    set_s(y, 1004, 1, "");

    ArgSpec lInt2[] = { arg_int("DNO", 1), arg_int("G_INT", 1), arg_str("FILE", "grp2") };
    ArgSpec lStr2[] = { arg_int("DNO", 2), arg_int("G_STR", 1), arg_str("FILE", "grp2") };
    run_cmd(y, NULL, yr_cmd_save, C_LOAD, lInt2, 3);
    run_cmd(y, NULL, yr_cmd_save, C_LOAD, lStr2, 3);
    assert(y->vars[0].ints[0] == 999999);
    assert(y->vars[1000].ints[0] == 123);
    assert(y->vars[1001].ints[0] == 11);
    assert(y->vars[1001].ints[1] == 22);
    assert(y->vars[1001].ints[2] == 33);
    assert(strcmp(y->vars[1003].strs[0], "alpha") == 0);
    assert(strcmp(y->vars[1004].strs[0], "beta") == 0);
    assert(strcmp(y->vars[1004].strs[1], "gamma") == 0);

    unlink(p1);
    unlink(p2);
    free(p1);
    free(p2);
    free_save_yr(y);
    rmdir(dir);
}

static void test_save_groups_all_versions(void) {
    test_save_group_version(466);
    test_save_group_version(479);
    test_save_group_version(480);
    test_save_group_version(481);
}

static void write_wav(const char *path, int rate, int frames) {
    u32 dataBytes = (u32)(frames * 4);
    u32 riffSize = dataBytes + 36;
    u32 byteRate = (u32)(rate * 4);
    u8 hdr[44] = {
        'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
        16, 0, 0, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 16, 0,
        'd', 'a', 't', 'a', 0, 0, 0, 0,
    };
    memcpy(hdr + 4, &riffSize, 4);
    memcpy(hdr + 24, &rate, 4);
    memcpy(hdr + 28, &byteRate, 4);
    memcpy(hdr + 40, &dataBytes, 4);
    u8 *buf = yr_alloc(44 + dataBytes);
    memcpy(buf, hdr, 44);
    for (int i = 0; i < frames * 2; i++) {
        int16_t s = 16384;
        memcpy(buf + 44 + (size_t)i * 2, &s, 2);
    }
    assert(yr_write_file(path, buf, 44 + dataBytes));
    free(buf);
}

static void test_sound_fadeout_silent_stops(void) {
    char dir[] = "/tmp/yuris-snd-XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char *wavPath = yr_path(dir, "bgm.wav");
    write_wav(wavPath, 44100, 44100);

    YR *y = make_save_yr(480, dir);
    assert(yr_fs_open(y));
    yr_snd_open(y);

    ArgSpec startSilent[] = {
        arg_str("ID", "bgm"), arg_str("FILE", "bgm.wav"), arg_int("VOLUME", 0), arg_int("LOOP", 0), arg_int("PLAY", 1),
    };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUND, startSilent, 5);
    ArgSpec info[] = { arg_str("ID", "bgm"), arg_int("PLAY", 1), arg_var("LET", 1000) };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUNDINFO, info, 3);
    assert(y->vars[1000].ints[0] == 1);

    ArgSpec fadeOut[] = { arg_str("ID", "bgm"), arg_int("PLAY", 0), arg_int("FADE", 1000) };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUND, fadeOut, 3);
    float abuf[1024];
    for (int i = 0; i < 120; i++) yr_snd_mix(y, abuf, 512);
    run_cmd(y, NULL, yr_cmd_sound, C_SOUNDINFO, info, 3);
    assert(y->vars[1000].ints[0] == 0);

    ArgSpec startLoud[] = {
        arg_str("ID", "bgm"), arg_int("VOLUME", 256), arg_int("LOOP", 0), arg_int("PLAY", 1),
    };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUND, startLoud, 4);
    ArgSpec fadeLoud[] = { arg_str("ID", "bgm"), arg_int("PLAY", 0), arg_int("FADE", 100) };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUND, fadeLoud, 3);
    for (int i = 0; i < 4; i++) yr_snd_mix(y, abuf, 512);
    run_cmd(y, NULL, yr_cmd_sound, C_SOUNDINFO, info, 3);
    assert(y->vars[1000].ints[0] == 1);
    for (int i = 0; i < 10; i++) yr_snd_mix(y, abuf, 512);
    run_cmd(y, NULL, yr_cmd_sound, C_SOUNDINFO, info, 3);
    assert(y->vars[1000].ints[0] == 0);

    yr_snd_close(y);
    yr_fs_close(y);
    free_save_yr(y);
    unlink(wavPath);
    free(wavPath);
    rmdir(dir);
}

static void write_ypf(const char *path, const char *entryName, const void *body, size_t bodyLen) {
    u8 key = 0x55;
    size_t n = strlen(entryName);
    u32 hash = yr_murmur2((const u8 *)entryName, n);
    size_t entrySize = 5 + n + 10 + 8;
    u32 dirSize = (u32)(32 + entrySize);
    u32 dataOff = dirSize;
    u8 *buf = yr_alloc(dirSize + bodyLen);
    memcpy(buf, "YPF\0", 4);
    u32 ver = 480, count = 1;
    memcpy(buf + 4, &ver, 4);
    memcpy(buf + 8, &count, 4);
    memcpy(buf + 12, &dirSize, 4);
    u8 *p = buf + 32;
    memcpy(p, &hash, 4);
    p[4] = (u8)(n ^ 0xff);
    for (size_t i = 0; i < n; i++) p[5 + i] = (u8)entryName[i] ^ key;
    u8 *q = p + 5 + n;
    q[0] = 0;
    q[1] = 0;
    u32 sz = (u32)bodyLen;
    memcpy(q + 2, &sz, 4);
    memcpy(q + 6, &sz, 4);
    memcpy(q + 10, &dataOff, 4);
    memcpy(buf + dataOff, body, bodyLen);
    assert(yr_write_file(path, buf, dirSize + bodyLen));
    free(buf);
}

static void test_loose_japanese_files_override_and_read(void) {
    char dir[] = "/tmp/yuris-jpfs-XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char *cgDir = yr_path(dir, "cg");
    char *mvDir = yr_path(dir, "movie");
    assert(mkdir(cgDir, 0755) == 0);
    assert(mkdir(mvDir, 0755) == 0);

    const char *bgSjis = "cg/\x94\x77\x8c\x69.png";
    const char *fgSjis = "cg/\x91\x4f\x8c\x69.png";
    const char *mvSjis = "movie/\x89\x66\x91\x9c.mpg";

    char *arcPath = yr_path(dir, "cg.ypf");
    write_ypf(arcPath, bgSjis, "archived", 8);

    char *bgLoose = yr_path(cgDir, "\xe8\x83\x8c\xe6\x99\xaf.png");
    char *fgLoose = yr_path(cgDir, "\xe5\x89\x8d\xe6\x99\xaf.png");
    char *mvLoose = yr_path(mvDir, "\xe6\x98\xa0\xe5\x83\x8f.mpg");
    assert(yr_write_file(bgLoose, "loose-override", 14));
    assert(yr_write_file(fgLoose, "loose-only", 10));
    const u8 mpeg[4] = { 0x00, 0x00, 0x01, 0xba };
    assert(yr_write_file(mvLoose, mpeg, 4));

    YR *y = make_save_yr(480, dir);
    y->enc = YR_SJIS;
    assert(yr_fs_open(y));

    YFile f = { 0 };
    assert(yr_fs_read(y, "CG\\\x94\x77\x8c\x69.PNG", NULL, &f));
    assert(f.size == 14 && memcmp(f.data, "loose-override", 14) == 0);
    yr_file_free(&f);

    assert(yr_fs_read(y, fgSjis, NULL, &f));
    assert(f.size == 10 && memcmp(f.data, "loose-only", 10) == 0);
    yr_file_free(&f);

    ArgSpec mvInfo[] = { arg_str("CODEC", mvSjis), arg_var("LET", 1000) };
    run_cmd(y, NULL, yr_cmd_movie, C_MOVIEINFO, mvInfo, 2);
    assert(y->vars[1000].ints[0] == 1);

    yr_fs_close(y);
    free_save_yr(y);
    unlink(bgLoose);
    unlink(fgLoose);
    unlink(mvLoose);
    unlink(arcPath);
    rmdir(cgDir);
    rmdir(mvDir);
    rmdir(dir);
    free(bgLoose);
    free(fgLoose);
    free(mvLoose);
    free(arcPath);
    free(cgDir);
    free(mvDir);
}

typedef struct MemSrc {
    u8 *data;
    size_t size;
} MemSrc;

static int64_t mem_read(void *user, uint64_t offset, void *buf, size_t len) {
    MemSrc *s = user;
    if (offset >= s->size) return 0;
    if (len > s->size - offset) len = s->size - offset;
    memcpy(buf, s->data + offset, len);
    return (int64_t)len;
}

static void test_movie_audio_does_not_skip_samples(void) {
    char *path = yr_path(YR_TESTDATA_DIR, "red-tone.ogv");
    size_t size = 0;
    u8 *raw = yr_read_file(path, &size);
    assert(raw != NULL);
    free(path);

    MemSrc src = { raw, size };
    char err[256] = "";
    vnvideo *refv = vnvideo_open(mem_read, &src, size, 0, err, sizeof err);
    assert(refv != NULL);
    vnvideo_info info = { 0 };
    vnvideo_get_info(refv, &info);
    assert(info.audio_rate > 0 && info.audio_channels > 0);
    int ch = info.audio_channels;
    for (int w = 0; w < 200; w++) {
        int chg = 0;
        if (vnvideo_frame(refv, 0.0, &chg)) break;
        usleep(5000);
    }
    size_t wantTotal = 2048;
    float *ref = yr_alloc(sizeof(float) * wantTotal * (size_t)ch);
    size_t refGot = 0;
    for (int tries = 0; tries < 200 && refGot < wantTotal; tries++) {
        size_t g = vnvideo_read_audio(refv, ref + refGot * (size_t)ch, wantTotal - refGot);
        refGot += g;
        if (refGot < wantTotal) usleep(5000);
    }
    assert(refGot == wantTotal);
    vnvideo_close(refv);
    free(raw);

    YR *y = make_save_yr(480, YR_TESTDATA_DIR);
    y->width = 64;
    y->height = 64;
    y->screen = yr_alloc(sizeof(uint32_t) * 64 * 64);
    y->audioRate = info.audio_rate;
    yr_fs_open(y);
    yr_gfx_open(y);
    yr_snd_open(y);

    ArgSpec mvPlay[] = { arg_str("FILE", "red-tone.ogv"), arg_int("PLAY", 1) };
    run_cmd(y, NULL, yr_cmd_movie, C_MOVIE, mvPlay, 2);
    for (int w = 0; w < 200; w++) {
        bool chg = false;
        yr_movie_draw(y, &chg);
        usleep(5000);
        if (w >= 20) break;
    }

    float *mixed = yr_alloc(sizeof(float) * wantTotal * 2);
    size_t outPos = 0;
    while (outPos < wantTotal) {
        float chunk[64 * 2];
        memset(chunk, 0, sizeof chunk);
        yr_movie_mix(y, chunk, 64);
        memcpy(mixed + outPos * 2, chunk, sizeof chunk);
        outPos += 64;
    }

    for (size_t i = 0; i < 512; i++) {
        float rl = ref[i * (size_t)ch];
        float rr = ch > 1 ? ref[i * (size_t)ch + 1] : rl;
        assert(fabsf(mixed[i * 2] - rl) < 1e-4f);
        assert(fabsf(mixed[i * 2 + 1] - rr) < 1e-4f);
    }

    free(mixed);
    free(ref);
    yr_movie_close(y);
    yr_snd_close(y);
    yr_gfx_close(y);
    yr_fs_close(y);
    free(y->screen);
    free_save_yr(y);
}

static void w16(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void w32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

static void write_file_bytes(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(data, 1, n, f) == n);
    fclose(f);
}

static void test_yrrun_releases_click_at_1016ms(void) {
    char dir[] = "/tmp/yuris_yrrun_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char ysbin[512];
    snprintf(ysbin, sizeof ysbin, "%s/ysbin", dir);
    assert(mkdir(ysbin, 0700) == 0);

    u8 ysc[256];
    size_t o = 0;
    memcpy(ysc + o, "YSCM", 4); o += 4;
    w32(ysc + o, 480); o += 4;
    w32(ysc + o, 8); o += 4;
    w32(ysc + o, 0); o += 4;
    const char *cmds[] = { "LOOP", "IF", "ELSE", "IFEND", "LOOPBREAK", "LOOPEND", "WAIT", "END" };
    for (int i = 0; i < 8; i++) {
        size_t l = strlen(cmds[i]) + 1;
        memcpy(ysc + o, cmds[i], l); o += l;
        if (i == 1) {
            ysc[o++] = 1;
            memcpy(ysc + o, "SET", 4); o += 4;
            ysc[o++] = 0; ysc[o++] = 0;
        } else {
            ysc[o++] = 0;
        }
    }
    char path[600];
    snprintf(path, sizeof path, "%s/ysc.ybn", ysbin);
    write_file_bytes(path, ysc, o);

    u8 ystl[64];
    memset(ystl, 0, sizeof ystl);
    memcpy(ystl, "YSTL", 4);
    w32(ystl + 4, 480);
    w32(ystl + 8, 1);
    const char *sname = "system_start.yst";
    u32 slen = (u32)strlen(sname);
    w32(ystl + 12, 0);
    w32(ystl + 16, slen);
    memcpy(ystl + 20, sname, slen);
    snprintf(path, sizeof path, "%s/yst_list.ybn", ysbin);
    write_file_bytes(path, ystl, 20 + slen + 20);

    u8 ysl[12 + 1024];
    memset(ysl, 0, sizeof ysl);
    memcpy(ysl, "YSLB", 4);
    w32(ysl + 4, 480);
    w32(ysl + 8, 0);
    snprintf(path, sizeof path, "%s/ysl.ybn", ysbin);
    write_file_bytes(path, ysl, sizeof ysl);

    u8 ysv[10];
    memset(ysv, 0, sizeof ysv);
    memcpy(ysv, "YSVR", 4);
    w32(ysv + 4, 480);
    w16(ysv + 8, 0);
    snprintf(path, sizeof path, "%s/ysv.ybn", ysbin);
    write_file_bytes(path, ysv, sizeof ysv);

    u8 ins[][4] = {
        { 0, 0, 0, 0 },
        { 1, 1, 0, 0 },
        { 4, 0, 0, 0 },
        { 3, 0, 0, 0 },
        { 6, 0, 0, 0 },
        { 5, 0, 0, 0 },
        { 0, 0, 0, 0 },
        { 1, 1, 0, 0 },
        { 6, 0, 0, 0 },
        { 2, 0, 0, 0 },
        { 4, 0, 0, 0 },
        { 3, 0, 0, 0 },
        { 5, 0, 0, 0 },
        { 7, 0, 0, 0 },
    };
    u8 tok[13] = { 'H', 3, 0, '@', 125, 0, 'B', 1, 0, 0, '>', 0, 0 };
    u32 nins = (u32)(sizeof ins / sizeof ins[0]);
    u32 codeSz = nins * 4;
    u32 argsSz = 2 * 12;
    u32 dataSz = 13;
    u32 lineSz = nins * 4;
    u8 yst[512];
    memset(yst, 0, sizeof yst);
    memcpy(yst, "YSTB", 4);
    w32(yst + 4, 480);
    w32(yst + 8, nins);
    w32(yst + 12, codeSz);
    w32(yst + 16, argsSz);
    w32(yst + 20, dataSz);
    w32(yst + 24, lineSz);
    memcpy(yst + 32, ins, codeSz);
    u8 *ap = yst + 32 + codeSz;
    for (int i = 0; i < 2; i++) {
        w16(ap + i * 12 + 0, 0);
        w16(ap + i * 12 + 2, 1);
        w32(ap + i * 12 + 4, 13);
        w32(ap + i * 12 + 8, 0);
    }
    memcpy(ap + argsSz, tok, 13);
    snprintf(path, sizeof path, "%s/yst00000.ybn", ysbin);
    write_file_bytes(path, yst, 32 + codeSz + argsSz + dataSz + lineSz);

    char cmd[1024];
    snprintf(cmd, sizeof cmd, "\"%s\" \"%s\" --ms 1200 --hz 60 1016:click:100,100", YRRUN_PATH, dir);
    FILE *p = popen(cmd, "r");
    assert(p != NULL);
    char out[256] = "";
    size_t got = fread(out, 1, sizeof out - 1, p);
    out[got] = 0;
    int st = pclose(p);
    assert(st == 0);
    assert(strstr(out, "ended") != NULL);

    snprintf(cmd, sizeof cmd, "\"%s\" \"%s\" --ms 1200 --hz 120 1016:click:100,100", YRRUN_PATH, dir);
    p = popen(cmd, "r");
    assert(p != NULL);
    got = fread(out, 1, sizeof out - 1, p);
    out[got] = 0;
    st = pclose(p);
    assert(st == 0);
    assert(strstr(out, "ended") != NULL);

    snprintf(path, sizeof path, "%s/ysc.ybn", ysbin); unlink(path);
    snprintf(path, sizeof path, "%s/yst_list.ybn", ysbin); unlink(path);
    snprintf(path, sizeof path, "%s/ysl.ybn", ysbin); unlink(path);
    snprintf(path, sizeof path, "%s/ysv.ybn", ysbin); unlink(path);
    snprintf(path, sizeof path, "%s/yst00000.ybn", ysbin); unlink(path);
    rmdir(ysbin);
    rmdir(dir);
}

static void test_corrupt_wav_chunk_does_not_hang(void) {
    char dir[] = "/tmp/yuris_wav_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    u8 wav1[20] = { 'R', 'I', 'F', 'F', 12, 0, 0, 0, 'W', 'A', 'V', 'E', 'L', 'I', 'S', 'T', 0xf7, 0xff, 0xff, 0xff };
    u8 wav2[20] = { 'R', 'I', 'F', 'F', 12, 0, 0, 0, 'W', 'A', 'V', 'E', 'L', 'I', 'S', 'T', 0xf8, 0xff, 0xff, 0xff };
    char p1[512], p2[512];
    snprintf(p1, sizeof p1, "%s/bad1.wav", dir);
    snprintf(p2, sizeof p2, "%s/bad2.wav", dir);
    write_file_bytes(p1, wav1, sizeof wav1);
    write_file_bytes(p2, wav2, sizeof wav2);

    YR *y = make_save_yr(480, dir);
    yr_fs_open(y);
    yr_snd_open(y);
    ArgSpec a1[] = { arg_str("ID", "b1"), arg_str("FILE", "bad1.wav"), arg_int("PLAY", 1) };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUND, a1, 3);
    ArgSpec a2[] = { arg_str("ID", "b2"), arg_str("FILE", "bad2.wav"), arg_int("PLAY", 1) };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUND, a2, 3);
    ArgSpec q[] = { arg_str("ID", "b1"), arg_int("PLAY", 1), arg_var("LET", 1000) };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUNDINFO, q, 3);
    assert(y->vars[1000].ints[0] == 0);

    yr_snd_close(y);
    yr_fs_close(y);
    free_save_yr(y);
    unlink(p1);
    unlink(p2);
    rmdir(dir);
}

static void test_sound_negative_start_delay_uses_output_rate(void) {
    char dir[] = "/tmp/yuris_delay_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    u32 rate = 22050;
    u32 nframes = 2205;
    u32 dataSz = nframes * 2;
    u8 *wav = yr_alloc(44 + dataSz);
    memcpy(wav, "RIFF", 4); w32(wav + 4, 36 + dataSz);
    memcpy(wav + 8, "WAVE", 4);
    memcpy(wav + 12, "fmt ", 4); w32(wav + 16, 16);
    w16(wav + 20, 1); w16(wav + 22, 1);
    w32(wav + 24, rate); w32(wav + 28, rate * 2);
    w16(wav + 32, 2); w16(wav + 34, 16);
    memcpy(wav + 36, "data", 4); w32(wav + 40, dataSz);
    for (u32 i = 0; i < nframes; i++) w16(wav + 44 + i * 2, 16384);
    char path[512];
    snprintf(path, sizeof path, "%s/tone22k.wav", dir);
    write_file_bytes(path, wav, 44 + dataSz);
    free(wav);

    YR *y = make_save_yr(480, dir);
    y->audioRate = 44100;
    yr_fs_open(y);
    yr_snd_open(y);

    ArgSpec play[] = {
        arg_str("ID", "d1"), arg_str("FILE", "tone22k.wav"),
        arg_int("START", -1000), arg_int("VOLUME", 256), arg_int("PLAY", 1),
    };
    run_cmd(y, NULL, yr_cmd_sound, C_SOUND, play, 5);

    float buf[1024 * 2];
    int total = 0;
    while (total < 44100) {
        int n = 44100 - total > 1024 ? 1024 : 44100 - total;
        yr_snd_mix(y, buf, n);
        for (int i = 0; i < n * 2; i++) assert(buf[i] == 0.0f);
        total += n;
    }
    yr_snd_mix(y, buf, 64);
    assert(buf[0] > 0.4f && buf[1] > 0.4f);

    yr_snd_close(y);
    yr_fs_close(y);
    free_save_yr(y);
    unlink(path);
    rmdir(dir);
}

static void test_windowinfo_caption_returns_game_encoding(void) {
    const char *sjis = "\x83\x51\x81\x5b\x83\x80";
    const char *utf8 = "\xe3\x82\xb2\xe3\x83\xbc\xe3\x83\xa0";
    YR *y = make_save_yr(480, "/tmp");
    y->enc = YR_SJIS;

    ArgSpec setCap[] = { arg_str("CAPTION", sjis) };
    run_cmd(y, NULL, yr_cmd_system, C_WINDOW, setCap, 1);
    assert(strcmp(y->title, utf8) == 0);

    ArgSpec getCap[] = { arg_int("CAPTION", 1), arg_var("LET", 1003) };
    run_cmd(y, NULL, yr_cmd_system, C_WINDOWINFO, getCap, 2);
    assert(y->vars[1003].strs[0] != NULL);
    assert(strcmp(y->vars[1003].strs[0], sjis) == 0);

    free_save_yr(y);
}

static void test_math_rnd_seeded_per_instance_from_start_time(void) {
    YR *a = make_save_yr(480, "/tmp");
    YR *b = make_save_yr(480, "/tmp");
    YR *c = make_save_yr(480, "/tmp");
    a->startUnix = 1767225600;
    b->startUnix = 1767225600;
    c->startUnix = 1767225601;

    i64 sa[8], sb[8], sc[8];
    ArgSpec rnd[] = { arg_int("RND", 1), arg_int("SET", 1), arg_int("SET2", 1000000), arg_var("LET", 1000) };
    for (int i = 0; i < 8; i++) {
        run_cmd(a, NULL, yr_cmd_vars, C_MATH, rnd, 4);
        sa[i] = a->vars[1000].ints[0];
    }
    for (int i = 0; i < 8; i++) {
        run_cmd(b, NULL, yr_cmd_vars, C_MATH, rnd, 4);
        sb[i] = b->vars[1000].ints[0];
        run_cmd(c, NULL, yr_cmd_vars, C_MATH, rnd, 4);
        sc[i] = c->vars[1000].ints[0];
    }
    assert(memcmp(sa, sb, sizeof sa) == 0);
    assert(memcmp(sa, sc, sizeof sa) != 0);

    free_save_yr(a);
    free_save_yr(b);
    free_save_yr(c);
}

static void test_oob_array_ref_does_not_overwrite_whole_array(void) {
    YR *y = make_save_yr(480, "/tmp");
    y->vars[1001].ints[0] = 11;
    y->vars[1001].ints[1] = 22;
    y->vars[1001].ints[2] = 33;

    u8 oobTok[] = {
        'V', 3, 0, '@', (u8)(1001 & 0xff), (u8)(1001 >> 8),
        'B', 1, 0, 3,
        ')', 1, 0, 0,
    };
    YRef ref;
    assert(yr_lvalue(y, NULL, oobTok, (u32)sizeof oobTok, &ref));
    YVal got = yr_ref_get(y, NULL, &ref);
    assert(got.t == YT_INT && got.i == 0);
    yv_free(&got);

    YVal seven = yv_int(7);
    yr_ref_set(y, NULL, &ref, &seven);
    assert(y->vars[1001].ints[0] == 11);
    assert(y->vars[1001].ints[1] == 22);
    assert(y->vars[1001].ints[2] == 33);

    u8 wholeTok[] = {
        'v', 3, 0, '@', (u8)(1001 & 0xff), (u8)(1001 >> 8),
        ')', 1, 0, 0,
    };
    assert(yr_lvalue(y, NULL, wholeTok, (u32)sizeof wholeTok, &ref));
    YVal nine = yv_int(9);
    yr_ref_set(y, NULL, &ref, &nine);
    assert(y->vars[1001].ints[0] == 9);
    assert(y->vars[1001].ints[1] == 9);
    assert(y->vars[1001].ints[2] == 9);

    free_save_yr(y);
}

static void test_real_bold_font_is_not_synthetically_emboldened(void) {
    const char *fontDirs[] = { YR_FONTS_DIR };
    vnfont_init(YR_FONTS_DIR "/fonts.tsv", fontDirs, 1);
    vnfont_match m;
    assert(vnfont_resolve("Arial", 1, 0, &m));
    assert(m.embolden == 0);

    YR *y = make_save_yr(480, "/tmp");
    y->width = 256;
    y->height = 64;
    yr_text_open(y);
    YFontSlot *slot = yr_font_slot(y, 0);
    slot->name = yr_strdup("Arial");
    slot->sx = 24;
    slot->sy = 24;
    slot->bold = true;
    slot->aa = false;

    const char *sample = "IIIIIIIIII";
    int w = yr_text_width(y, 0, sample);
    YLayer l = { 0 };
    yr_layer_pixels(&l, 256, 64);
    yr_text_draw(y, &l, 0, sample, 0, 8);
    int maxX = -1;
    for (int py = 0; py < l.h; py++)
        for (int px = 0; px < l.w; px++)
            if ((l.px[(size_t)py * l.w + px] >> 24) && px > maxX) maxX = px;
    assert(maxX > 0);
    assert(maxX <= w + 1);

    free(l.px);
    yr_text_close(y);
    free_save_yr(y);
}

static void test_text_width_includes_synthetic_bold_advance(void) {
    const char *fontDirs[] = { YR_FONTS_DIR };
    vnfont_init(YR_FONTS_DIR "/fonts.tsv", fontDirs, 1);
    vnfont_match m;
    assert(vnfont_resolve("MS Gothic", 1, 0, &m));
    assert(m.embolden == 1);

    YR *y = make_save_yr(480, "/tmp");
    yr_text_open(y);
    YFontSlot *slot = yr_font_slot(y, 0);
    slot->name = yr_strdup("MS Gothic");
    slot->sx = 24;
    slot->sy = 24;
    slot->bold = false;
    int wPlain = yr_text_width(y, 0, "ABCDEFGHIJ");
    slot->bold = true;
    int wBold = yr_text_width(y, 0, "ABCDEFGHIJ");
    assert(wBold == wPlain + 10);

    yr_text_close(y);
    free_save_yr(y);
}

static void test_utf8_key_folds_slash_and_case_after_multibyte(void) {
    char dir[] = "/tmp/yuris_utf8key_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    const char *arcEntry = "\xe3\x81\x82\\A.png";
    const char *payload = "utf8-archive";
    char ypfPath[512];
    snprintf(ypfPath, sizeof ypfPath, "%s/data.ypf", dir);
    write_ypf(ypfPath, arcEntry, payload, strlen(payload));

    YR *y = make_save_yr(481, dir);
    y->enc = YR_SJIS;
    yr_fs_open(y);
    y->enc = YR_UTF8;
    yr_fs_rekey(y);
    YFile f;
    assert(yr_fs_read(y, "\xe3\x81\x82/a.png", NULL, &f));
    assert(f.size == strlen(payload) && memcmp(f.data, payload, f.size) == 0);
    yr_file_free(&f);

    char k[64];
    yr_key(YR_UTF8, k, sizeof k, "\xe3\x81\x82" "A.png");
    assert(strcmp(k, "\xe3\x81\x82" "a.png") == 0);
    yr_key(YR_SJIS, k, sizeof k, "\x83\x5c\\A.png");
    assert(strcmp(k, "\x83\x5c/a.png") == 0);

    yr_fs_close(y);
    free_save_yr(y);
    unlink(ypfPath);
    rmdir(dir);
}

static void test_gosub_missing_script_does_not_push_or_loop(void) {
    char dir[] = "/tmp/yuris_gosub_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char ysbin[512];
    snprintf(ysbin, sizeof ysbin, "%s/ysbin", dir);
    assert(mkdir(ysbin, 0700) == 0);
    char path[600];

    u8 ysc[128];
    size_t o = 0;
    memcpy(ysc + o, "YSCM", 4); o += 4;
    w32(ysc + o, 480); o += 4;
    w32(ysc + o, 2); o += 4;
    w32(ysc + o, 0); o += 4;
    memcpy(ysc + o, "GOSUB", 6); o += 6;
    ysc[o++] = 1;
    memcpy(ysc + o, "#", 2); o += 2;
    ysc[o++] = 0; ysc[o++] = 0;
    memcpy(ysc + o, "END", 4); o += 4;
    ysc[o++] = 0;
    snprintf(path, sizeof path, "%s/ysc.ybn", ysbin);
    write_file_bytes(path, ysc, o);

    u8 ystl[128];
    memset(ystl, 0, sizeof ystl);
    memcpy(ystl, "YSTL", 4);
    w32(ystl + 4, 480);
    w32(ystl + 8, 2);
    o = 12;
    const char *s0 = "system_start.yst", *s1 = "missing.yst";
    w32(ystl + o, 0); w32(ystl + o + 4, (u32)strlen(s0));
    memcpy(ystl + o + 8, s0, strlen(s0)); o += 8 + strlen(s0) + 20;
    w32(ystl + o, 1); w32(ystl + o + 4, (u32)strlen(s1));
    memcpy(ystl + o + 8, s1, strlen(s1)); o += 8 + strlen(s1) + 20;
    snprintf(path, sizeof path, "%s/yst_list.ybn", ysbin);
    write_file_bytes(path, ystl, o);

    u8 ysl[12 + 1024 + 32];
    memset(ysl, 0, sizeof ysl);
    memcpy(ysl, "YSLB", 4);
    w32(ysl + 4, 480);
    w32(ysl + 8, 1);
    size_t lo = 12 + 1024;
    const char *lbl = "BROKEN";
    ysl[lo] = (u8)strlen(lbl);
    memcpy(ysl + lo + 1, lbl, strlen(lbl));
    w32(ysl + lo + 1 + strlen(lbl) + 4, 0);
    w16(ysl + lo + 1 + strlen(lbl) + 8, 1);
    snprintf(path, sizeof path, "%s/ysl.ybn", ysbin);
    write_file_bytes(path, ysl, lo + 1 + strlen(lbl) + 12);

    u8 ysv[10];
    memset(ysv, 0, sizeof ysv);
    memcpy(ysv, "YSVR", 4);
    w32(ysv + 4, 480);
    w16(ysv + 8, 0);
    snprintf(path, sizeof path, "%s/ysv.ybn", ysbin);
    write_file_bytes(path, ysv, sizeof ysv);

    u8 ins[2][4] = { { 0, 1, 0, 0 }, { 1, 0, 0, 0 } };
    u8 tok[11] = { 'M', 8, 0, '"', 'B', 'R', 'O', 'K', 'E', 'N', '"' };
    u8 yst[256];
    memset(yst, 0, sizeof yst);
    memcpy(yst, "YSTB", 4);
    w32(yst + 4, 480);
    w32(yst + 8, 2);
    w32(yst + 12, 8);
    w32(yst + 16, 12);
    w32(yst + 20, 11);
    w32(yst + 24, 8);
    memcpy(yst + 32, ins, 8);
    u8 *ap = yst + 32 + 8;
    w16(ap + 0, 0); w16(ap + 2, 1); w32(ap + 4, 11); w32(ap + 8, 0);
    memcpy(ap + 12, tok, 11);
    snprintf(path, sizeof path, "%s/yst00000.ybn", ysbin);
    write_file_bytes(path, yst, 32 + 8 + 12 + 11 + 8);

    VNYConfig cfg = { 0 };
    cfg.gameDir = dir;
    cfg.saveDir = dir;
    cfg.audioRate = 44100;
    cfg.startTime = 1767225600;
    char err[256] = "";
    VNY *g = vny_open(&cfg, err, sizeof err);
    assert(g != NULL);
    YR *y = (YR *)g;
    assert(y->taskCount == 1);
    YTask *t = y->tasks[0];
    assert(!yr_gosub(y, t, "BROKEN", NULL, 1));
    assert(t->depth == 1);
    assert(!vny_frame(g, 16));
    vny_close(g);

    snprintf(path, sizeof path, "%s/ysc.ybn", ysbin); unlink(path);
    snprintf(path, sizeof path, "%s/yst_list.ybn", ysbin); unlink(path);
    snprintf(path, sizeof path, "%s/ysl.ybn", ysbin); unlink(path);
    snprintf(path, sizeof path, "%s/ysv.ybn", ysbin); unlink(path);
    snprintf(path, sizeof path, "%s/yst00000.ybn", ysbin); unlink(path);
    rmdir(ysbin);
    rmdir(dir);
}

int main(void) {
    test_save_groups_all_versions();
    test_sound_fadeout_silent_stops();
    test_loose_japanese_files_override_and_read();
    test_movie_audio_does_not_skip_samples();
    test_yrrun_releases_click_at_1016ms();
    test_corrupt_wav_chunk_does_not_hang();
    test_sound_negative_start_delay_uses_output_rate();
    test_windowinfo_caption_returns_game_encoding();
    test_math_rnd_seeded_per_instance_from_start_time();
    test_oob_array_ref_does_not_overwrite_whole_array();
    test_real_bold_font_is_not_synthetically_emboldened();
    test_text_width_includes_synthetic_bold_advance();
    test_utf8_key_folds_slash_and_case_after_multibyte();
    test_gosub_missing_script_does_not_push_or_loop();
    puts("yuris_test: ok");
    return 0;
}
