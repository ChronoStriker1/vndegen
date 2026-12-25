#include "age.h"
#include "vnfont.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;

static void check(bool ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        failures++;
    }
}

typedef struct Buf {
    u8 *d;
    size_t n, cap;
} Buf;

static void bput(Buf *b, const void *p, size_t n) {
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2 + 256;
        b->d = ag_realloc(b->d, b->cap);
    }
    memcpy(b->d + b->n, p, n);
    b->n += n;
}

static void b32(Buf *b, u32 v) {
    u8 t[4];
    wr32(t, v);
    bput(b, t, 4);
}

static void bzero_(Buf *b, size_t n) {
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2 + 256;
        b->d = ag_realloc(b->d, b->cap);
    }
    memset(b->d + b->n, 0, n);
    b->n += n;
}

static u8 *lzss_literals(const u8 *src, size_t n, size_t *outLen) {
    Buf o = {0};
    for (size_t i = 0; i < n;) {
        size_t chunk = n - i < 8 ? n - i : 8;
        u8 fl = 0xff;
        bput(&o, &fl, 1);
        bput(&o, src + i, chunk);
        i += chunk;
    }
    *outLen = o.n;
    return o.d;
}

static u8 *make_script(const u32 *code, size_t ncode, size_t *outLen) {
    Buf b = {0};
    bput(&b, "SYS4433 ", 8);
    u32 end = (u32)ncode;
    u32 hdr[13] = {4, 1, 4, 1, 1, 1, 0x1c, 0, end, 0, end, 0, end};
    for (int i = 0; i < 13; i++) b32(&b, hdr[i]);
    for (size_t i = 0; i < ncode; i++) b32(&b, code[i]);
    *outLen = b.n;
    return b.d;
}

static u8 *make_bmp_2x2(u32 bgr, size_t *outLen) {
    int w = 2, h = 2, stride = 8;
    size_t n = 54 + (size_t)stride * (size_t)h;
    u8 *d = ag_alloc(n);
    d[0] = 'B';
    d[1] = 'M';
    wr32(d + 2, (u32)n);
    wr32(d + 10, 54);
    wr32(d + 14, 40);
    wr32(d + 18, (u32)w);
    wr32(d + 22, (u32)h);
    wr16(d + 26, 1);
    wr16(d + 28, 24);
    wr32(d + 34, (u32)(stride * h));
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            u8 *p = d + 54 + y * stride + x * 3;
            p[0] = (u8)(bgr >> 16);
            p[1] = (u8)(bgr >> 8);
            p[2] = (u8)bgr;
        }
    *outLen = n;
    return d;
}

typedef struct ResItem {
    const char *name;
    const u8 *data;
    size_t size;
} ResItem;

static void make_temp_dir(char *buf, size_t n) {
    snprintf(buf, n, "/tmp/age-test-XXXXXX");
    if (!mkdtemp(buf)) abort();
}

static void rm_rf(const char *dir) {
    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd) != 0) abort();
}

static void write_game(const char *dir, const char *gameId, const ResItem *items, int count, const char *const *kv, int nkv) {
    Buf alf = {0};
    Buf idx = {0};
    b32(&idx, 1);
    u8 arc[0x100] = {0};
    memcpy(arc, "DATA1.ALF", 9);
    bput(&idx, arc, sizeof arc);
    b32(&idx, (u32)count);
    for (int i = 0; i < count; i++) {
        u32 off = (u32)alf.n;
        bput(&alf, items[i].data, items[i].size);
        u8 name[0x40] = {0};
        snprintf((char *)name, sizeof name, "%s", items[i].name);
        bput(&idx, name, sizeof name);
        b32(&idx, 0);
        b32(&idx, 0);
        b32(&idx, off);
        b32(&idx, (u32)items[i].size);
    }
    if (nkv > 0) {
        b32(&idx, 0);
        b32(&idx, 0);
        b32(&idx, (u32)nkv);
        for (int i = 0; i < nkv; i++) {
            bput(&idx, kv[i * 2], strlen(kv[i * 2]) + 1);
            bput(&idx, kv[i * 2 + 1], strlen(kv[i * 2 + 1]) + 1);
        }
    }
    char p[300];
    snprintf(p, sizeof p, "%s/DATA1.ALF", dir);
    ag_write_file(p, alf.d, alf.n);
    free(alf.d);

    size_t packedN = 0;
    u8 *packed = lzss_literals(idx.d, idx.n, &packedN);
    Buf ini = {0};
    bzero_(&ini, 0x138);
    memcpy(ini.d, "S4IC433 ", 8);
    snprintf((char *)ini.d + 8, 0xe8, "%s", gameId);
    for (int i = 0; i < 6; i++) {
        wr32(ini.d + 0xf0 + i * 4, 32);
        wr32(ini.d + 0x114 + i * 4, 32);
    }
    wr32(ini.d + 0x130, (u32)idx.n);
    wr32(ini.d + 0x134, (u32)packedN);
    bput(&ini, packed, packedN);
    snprintf(p, sizeof p, "%s/SYS4INI.BIN", dir);
    ag_write_file(p, ini.d, ini.n);
    free(packed);
    free(idx.d);
    free(ini.d);
}

static void test_entry2(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    u32 code[] = {
        0x1f9, 0, 1, 0, 1100, 0, (u32)-1,
        0x1f9, 0, 1, 0, (u32)-1, 0, (u32)-1,
        0x249, 0, 1, 0, 1100, 0, (u32)-1,
        0x249, 0, 1, 0, (u32)-1, 0, (u32)-1,
        0x2,
    };
    size_t sn = 0, bn = 0;
    u8 *sc = make_script(code, sizeof code / sizeof code[0], &sn);
    u8 *bmp = make_bmp_2x2(0x00ff00, &bn);
    ResItem items[] = {
        {"SYSTEM4.BIN", sc, sn},
        {"PIC.AGF", bmp, bn},
    };
    write_game(dir, "Test AGE", items, 2, NULL, 0);
    free(sc);
    free(bmp);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry2 open");
    if (n) {
        AG *g = (AG *)n;
        g->gfx.target = 1000;
        g->gfx.rangeFirst = 11;
        g->gfx.rangeCount = 22;
        g->gfx.range.handle = 33;
        vnage_frame(n, 16);
        check(g->gfx.target == 1000 && g->gfx.rangeFirst == 11 && g->gfx.rangeCount == 22 && g->gfx.range.handle == 33, "entry2 gfx fields intact after out-of-range surface loads");
        vnage_close(n);
    }
    rm_rf(dir);
}

static float age_mix_peak(VNAge *n, int frames) {
    float *buf = ag_alloc(sizeof(float) * (size_t)frames * 2);
    vnage_audio(n, buf, frames);
    float peak = 0;
    for (int i = 0; i < frames * 2; i++) {
        float a = fabsf(buf[i]);
        if (a > peak) peak = a;
    }
    free(buf);
    return peak;
}

static void test_entry3(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    size_t mn = 0;
    u8 *mpg = ag_read_file(AG_TEST_MPG, &mn);
    check(mpg && mn > 0, "entry3 read test mpg");

    u32 codeDelay[] = {
        0x236, 0, 1, 0, 5, 0, 0, 0, 400,
        0x82, 0, 10000, 0, 0, 0, 0, 0, 0, 0, 0,
        0x2,
    };
    size_t sn = 0;
    u8 *sc = make_script(codeDelay, sizeof codeDelay / sizeof codeDelay[0], &sn);
    ResItem items[] = {
        {"SYSTEM4.BIN", sc, sn},
        {"CLIP.MPG", mpg, mn},
    };
    write_game(dir, "Test AGE", items, 2, NULL, 0);
    free(sc);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry3 delay open");
    if (n) {
        vnage_frame(n, 16);
        usleep(80000);
        float duringDelay = 0;
        for (int i = 0; i < 15; i++) {
            vnage_frame(n, 20);
            float p = age_mix_peak(n, 882);
            if (p > duringDelay) duringDelay = p;
        }
        check(duringDelay == 0.0f, "entry3 movie audio silent during start delay");
        float afterDelay = 0;
        for (int i = 0; i < 20; i++) {
            vnage_frame(n, 20);
            usleep(5000);
            float p = age_mix_peak(n, 882);
            if (p > afterDelay) afterDelay = p;
        }
        check(afterDelay > 0.05f, "entry3 movie audio audible after start delay");
        vnage_close(n);
    }

    int audible0 = 0, audible300 = 0;
    for (int pass = 0; pass < 2; pass++) {
        u32 posMs = pass == 0 ? 0 : 300;
        u32 codePos[] = {
            0x241, 0, 1, 0, 5, 0, 0, 0, 0, 0, posMs,
            0x82, 0, 10000, 0, 0, 0, 0, 0, 0, 0,
            0x2,
        };
        sc = make_script(codePos, sizeof codePos / sizeof codePos[0], &sn);
        ResItem it2[] = {{"SYSTEM4.BIN", sc, sn}, {"CLIP.MPG", mpg, mn}};
        write_game(dir, "Test AGE", it2, 2, NULL, 0);
        free(sc);
        n = vnage_open(&cfg, err, sizeof err);
        check(n != NULL, "entry3 pos open");
        if (n) {
            int blocks = 0;
            vnage_frame(n, 16);
            usleep(80000);
            for (int i = 0; i < 120; i++) {
                vnage_frame(n, 20);
                usleep(3000);
                float p = age_mix_peak(n, 882);
                if (p > 0.01f) blocks++;
            }
            if (pass == 0) audible0 = blocks;
            else audible300 = blocks;
            vnage_close(n);
        }
    }
    check(audible0 >= 20 && audible300 > 0 && audible0 - audible300 >= 10, "entry3 posMs skips initial audio");
    free(mpg);
    rm_rf(dir);
}

static void test_entry4(void) {
    char dir[128], saveDir[256], logPath[300], saveSub[300], sdPath[320], sdBak[340], rtPath[320], rtBak[340];
    make_temp_dir(dir, sizeof dir);
    snprintf(saveDir, sizeof saveDir, "%s/saves", dir);
    snprintf(saveSub, sizeof saveSub, "%s/SAVE", saveDir);
    snprintf(logPath, sizeof logPath, "%s/age.log", dir);
    snprintf(sdPath, sizeof sdPath, "%s/SAVE.DAT", saveSub);
    snprintf(sdBak, sizeof sdBak, "%s/SAVE.DAT.unreadable", saveSub);
    snprintf(rtPath, sizeof rtPath, "%s/RT.DAT", saveSub);
    snprintf(rtBak, sizeof rtBak, "%s/RT.DAT.unreadable", saveSub);

    u32 code[] = {0x2};
    size_t sn = 0, bn = 0;
    u8 *sc = make_script(code, 1, &sn);
    u8 *bmp = make_bmp_2x2(0x112233, &bn);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}, {"PIC.AGF", bmp, bn}};
    write_game(dir, "Test AGE", items, 2, NULL, 0);
    free(sc);
    free(bmp);

    ag_mkdirs(saveSub);
    const char *badSave = "NOT-A-SAVE-FILE-12345";
    const char *badRt = "CORRUPT-RT";
    ag_write_file(sdPath, badSave, strlen(badSave));
    ag_write_file(rtPath, badRt, strlen(badRt));

    VNAgeConfig cfg = {.gameDir = dir, .saveDir = saveDir, .logPath = logPath, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry4 open with unreadable SAVE.DAT");
    if (n) {
        vnage_set_paused(n, true);
        vnage_close(n);
    }

    size_t bsz = 0;
    u8 *bak = ag_read_file(sdBak, &bsz);
    check(bak && bsz == strlen(badSave) && !memcmp(bak, badSave, bsz), "entry4 unreadable SAVE.DAT kept verbatim beside new one");
    free(bak);
    bak = ag_read_file(rtBak, &bsz);
    check(bak && bsz == strlen(badRt) && !memcmp(bak, badRt, bsz), "entry4 unreadable RT.DAT kept verbatim beside new one");
    free(bak);
    u8 *logData = ag_read_file(logPath, &bsz);
    check(logData && strstr((const char *)logData, "SAVE.DAT") && strstr((const char *)logData, "unreadable"), "entry4 logged unreadable backup");
    free(logData);

    char rtDir[128], rtSave[256];
    make_temp_dir(rtDir, sizeof rtDir);
    snprintf(rtSave, sizeof rtSave, "%s/saves", rtDir);
    sc = make_script(code, 1, &sn);
    bmp = make_bmp_2x2(0x445566, &bn);
    ResItem items2[] = {{"SYSTEM4.BIN", sc, sn}, {"PIC.AGF", bmp, bn}};
    write_game(rtDir, "RoundTrip AGE", items2, 2, NULL, 0);
    free(sc);
    free(bmp);

    VNAgeConfig rtCfg = {.gameDir = rtDir, .saveDir = rtSave, .audioRate = 44100};
    VNAge *g1 = vnage_open(&rtCfg, err, sizeof err);
    check(g1 != NULL, "entry4 round-trip open 1");
    if (g1) {
        AG *a = (AG *)g1;
        a->st.seen[0][0] = 1;
        a->st.seen[0][1] = 1;
        a->pint = ag_alloc(sizeof(ProfInt) * 2);
        a->npint = a->cpint = 2;
        a->pint[0] = (ProfInt){3, 42};
        a->pint[1] = (ProfInt){9, -7};
        a->pstr = ag_alloc(sizeof(ProfStr) * 2);
        a->npstr = a->cpstr = 2;
        a->pstr[0] = (ProfStr){2, ag_strdup("Hero")};
        a->pstr[1] = (ProfStr){5, ag_strdup("Workshop")};
        readtext_mark(a, 0, 0, 4);
        readtext_mark(a, 0, 2, 4);
        save_profile_write(a);
        vnage_close(g1);
    }
    VNAge *g2 = vnage_open(&rtCfg, err, sizeof err);
    check(g2 != NULL, "entry4 round-trip load 1");
    if (g2) {
        AG *a = (AG *)g2;
        check(a->st.seen[0][0] == 1 && a->st.seen[0][1] == 1, "entry4 load 1 seen");
        check(a->npint == 2 && a->pint[0].cell == 3 && a->pint[0].v == 42 && a->pint[1].cell == 9 && a->pint[1].v == -7, "entry4 load 1 pint");
        check(a->npstr == 2 && a->pstr[0].cell == 2 && !strcmp(a->pstr[0].v, "Hero") && a->pstr[1].cell == 5 && !strcmp(a->pstr[1].v, "Workshop"), "entry4 load 1 pstr");
        check(a->nrt == 1 && a->rt[0].id == 0 && a->rt[0].count == 4 && a->rt[0].flags[0] == 1 && a->rt[0].flags[1] == 0 && a->rt[0].flags[2] == 1 && a->rt[0].flags[3] == 0, "entry4 load 1 rt");
        save_profile_write(a);
        vnage_close(g2);
    }
    VNAge *g3 = vnage_open(&rtCfg, err, sizeof err);
    check(g3 != NULL, "entry4 round-trip load 2");
    if (g3) {
        AG *a = (AG *)g3;
        check(a->st.seen[0][0] == 1 && a->st.seen[0][1] == 1, "entry4 load 2 seen");
        check(a->npint == 2 && a->pint[0].cell == 3 && a->pint[0].v == 42 && a->pint[1].cell == 9 && a->pint[1].v == -7, "entry4 load 2 pint");
        check(a->npstr == 2 && a->pstr[0].cell == 2 && !strcmp(a->pstr[0].v, "Hero") && a->pstr[1].cell == 5 && !strcmp(a->pstr[1].v, "Workshop"), "entry4 load 2 pstr");
        check(a->nrt == 1 && a->rt[0].id == 0 && a->rt[0].count == 4 && a->rt[0].flags[0] == 1 && a->rt[0].flags[1] == 0 && a->rt[0].flags[2] == 1 && a->rt[0].flags[3] == 0, "entry4 load 2 rt");
        vnage_close(g3);
    }

    rm_rf(dir);
    rm_rf(rtDir);
}

static void test_entry5(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    u32 code[] = {
        0xb4, 0, 1, 0, 0,
        0xb4, 0, 2, 0, 1,
        0xbf, 0, 1,
        0x2,
    };
    const u8 badWav[] = "NOT-WAV-OR-OGG";
    const u8 badOgg[] = "OggS-truncated";
    size_t sn = 0;
    u8 *sc = make_script(code, sizeof code / sizeof code[0], &sn);
    ResItem items[] = {
        {"SYSTEM4.BIN", sc, sn},
        {"BADWAV.WAV", badWav, sizeof badWav},
        {"BADOGG.OGG", badOgg, sizeof badOgg},
        {"BGM001.OGG", badWav, sizeof badWav},
    };
    write_game(dir, "Test AGE", items, 4, NULL, 0);
    free(sc);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry5 open");
    if (n) {
        vnage_frame(n, 16);
        vnage_close(n);
    }
    rm_rf(dir);
}

static void test_entry6(void) {
    char dir[128], p[300];
    make_temp_dir(dir, sizeof dir);
    Buf ini = {0};
    bzero_(&ini, 0x138);
    memcpy(ini.d, "S4IC433 ", 8);
    wr32(ini.d + 0x130, 0xffffffffu);
    wr32(ini.d + 0x134, 9);
    u8 payload[9] = {0xff, 1, 2, 3, 4, 5, 6, 7, 8};
    bput(&ini, payload, sizeof payload);
    snprintf(p, sizeof p, "%s/SYS4INI.BIN", dir);
    ag_write_file(p, ini.d, ini.n);
    free(ini.d);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n == NULL, "entry6 rejects 0xffffffff unpacked catalog size");
    if (n) vnage_close(n);
    rm_rf(dir);
}

static void test_entry12_16(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    u32 code[] = {
        0x1f9, 0, 1, 0, 0, 0, (u32)-1,
        0x25, 0, 0, 0, 0, 0, 50,
        0x2,
    };
    size_t sn = 0, bn = 0;
    u8 *sc = make_script(code, sizeof code / sizeof code[0], &sn);
    u8 *bmp = make_bmp_2x2(0xff0000, &bn);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}, {"PIC.AGF", bmp, bn}};
    write_game(dir, "Test AGE", items, 2, NULL, 0);
    free(sc);
    free(bmp);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry12_16 open");
    if (n) {
        AG *g = (AG *)n;
        g->pint = ag_alloc(sizeof(ProfInt));
        g->npint = g->cpint = 1;
        g->pint[0] = (ProfInt){1, 7};
        g->pstr = ag_alloc(sizeof(ProfStr));
        g->npstr = g->cpstr = 1;
        g->pstr[0] = (ProfStr){2, ag_strdup("val")};
        g->sw.keys = ag_alloc(sizeof(char *));
        g->sw.pcs = ag_alloc(sizeof(u32));
        g->sw.keys[0] = ag_strdup("k");
        g->sw.count = 1;
        g->q[0].v = ag_alloc(sizeof(i32) * 4);
        g->q[0].cap = 4;
        g->stk[0].v = ag_alloc(sizeof(i32) * 4);
        g->stk[0].cap = 4;
        vnage_frame(n, 16);
        check(g->gfx.trA != NULL && g->gfx.trB != NULL, "entry12_16 mid-transition");
        vnage_close(n);
    }
    rm_rf(dir);
}

static void test_entry13(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    u32 code[] = {
        0x1f9, 0, 1, 0, 0, 0, (u32)-1,
        0x1f9, 0, 1, 0, 1, 0, (u32)-1,
        0x32, 0, 0, 0, 1, 0, (u32)-4, 0, 0, 0, 4, 0, 2, 0, 0, 0, 0, 0, 2, 0, 2,
        0x32, 0, 0, 0, 1, 0, 0, 0, (u32)-4, 0, 2, 0, 4, 0, 0, 0, 0, 0, 2, 0, 2,
        0x2,
    };
    size_t sn = 0, bn = 0;
    u8 *sc = make_script(code, sizeof code / sizeof code[0], &sn);
    u8 *bmp = make_bmp_2x2(0x224466, &bn);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}, {"PIC.AGF", bmp, bn}};
    write_game(dir, "Test AGE", items, 2, NULL, 0);
    free(sc);
    free(bmp);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry13 open");
    if (n) {
        vnage_frame(n, 16);
        vnage_close(n);
    }
    rm_rf(dir);
}

static void test_entry14(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    u32 code[] = {
        0x1f9, 0, 1, 0, 0, 0, (u32)-1,
        0x27, 0, 0, 0, 1, 0, 8, 0, 2,
        0x27, 0, 0, 0, 1, 0, 8, 0, 0,
        0x2,
    };
    size_t sn = 0, bn = 0;
    u8 *sc = make_script(code, sizeof code / sizeof code[0], &sn);
    u8 *bmp = make_bmp_2x2(0x112233, &bn);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}, {"PIC.AGF", bmp, bn}};
    const char *kv[] = {"SCREENX", "1280", "SCREENY", "720"};
    write_game(dir, "Test AGE", items, 2, kv, 2);
    free(sc);
    free(bmp);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry14 open");
    if (n) {
        AG *g = (AG *)n;
        check(g->width == 1280 && g->height == 720, "entry14 1280x720 resolution");
        vnage_frame(n, 0);
        check(g->wait == W_TRANS, "entry14 horizontal strips started");
        g->now += 75;
        check(!gfx_transition_done(g), "entry14 horizontal strips not done at 75ms (needs 90ms)");
        g->now += 20;
        check(gfx_transition_done(g), "entry14 horizontal strips done at 95ms");
        vnage_frame(n, 1);
        check(g->wait == W_TRANS, "entry14 vertical strips started");
        g->now += 135;
        check(!gfx_transition_done(g), "entry14 vertical strips not done at 135ms (needs 160ms)");
        g->now += 30;
        check(gfx_transition_done(g), "entry14 vertical strips done at 165ms");
        vnage_close(n);
    }
    rm_rf(dir);
}

static void test_entry15(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    u32 code[] = {
        0x1f9, 0, 1, 0, 0, 0, (u32)-1,
        0x1f9, 0, 2, 0, 1, 0, (u32)-1,
        0x25, 0, 0, 0, 1, 0, 4,
        0xc8, 0, 1000,
        0x2,
    };
    size_t sn = 0, b1n = 0, b2n = 0;
    u8 *sc = make_script(code, sizeof code / sizeof code[0], &sn);
    u8 *bmp1 = make_bmp_2x2(0x0000ff, &b1n);
    u8 *bmp2 = make_bmp_2x2(0x00ff00, &b2n);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}, {"A.AGF", bmp1, b1n}, {"B.AGF", bmp2, b2n}};
    write_game(dir, "Test AGE", items, 3, NULL, 0);
    free(sc);
    free(bmp1);
    free(bmp2);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry15 open");
    if (n) {
        vnage_frame(n, 0);
        vnage_frame(n, 200);
        int w = 0, h = 0;
        const u32 *px = vnage_pixels(n, &w, &h);
        check(px[0] == 0xff00ff00u, "entry15 short crossfade finishes on destination picture");
        vnage_close(n);
    }
    rm_rf(dir);
}

static void test_entry17(void) {
    char dir[128], saveDir[256];
    make_temp_dir(dir, sizeof dir);
    snprintf(saveDir, sizeof saveDir, "%s/saves", dir);
    u32 saveCode[] = {
        0x19e, 3, 1, 0, 1,
        0x2,
    };
    size_t sn = 0;
    u8 *sc = make_script(saveCode, sizeof saveCode / sizeof saveCode[0], &sn);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}};
    write_game(dir, "Test AGE", items, 1, NULL, 0);
    free(sc);

    VNAgeConfig cfg = {.gameDir = dir, .saveDir = saveDir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry17 open save");
    if (n) {
        AG *g = (AG *)n;
        g->gi[0] = 1234;
        g->gi[5] = -55;
        str_set(&g->gs[0], "Kamidori");
        g->playBase = 777;
        vnage_frame(n, 16);
        check(g->gi[1] == 0, "entry17 initial save succeeded");
        vnage_close(n);
    }

    char upperDir[300], mixedDir[300], upperDat[340], mixedDat[340], mixedSth[340];
    snprintf(upperDir, sizeof upperDir, "%s/SAVE", saveDir);
    snprintf(mixedDir, sizeof mixedDir, "%s/Save", saveDir);
    snprintf(upperDat, sizeof upperDat, "%s/SAVE01.DAT", mixedDir);
    snprintf(mixedDat, sizeof mixedDat, "%s/save01.dat", mixedDir);
    snprintf(mixedSth, sizeof mixedSth, "%s/save01.sth", mixedDir);
    check(rename(upperDir, mixedDir) == 0, "entry17 rename SAVE to Save");
    check(rename(upperDat, mixedDat) == 0, "entry17 rename SAVE01.DAT to save01.dat");
    ag_write_file(mixedSth, "BM", 2);

    u32 exitCode[] = {0x2};
    u32 metaCode[] = {0x1a0, 3, 1, 0, 1, 3, 2, 3, 3, 3, 4, 3, 5, 3, 6, 3, 7, 3, 8, 0x2};
    u32 load1Code[] = {0x1a1, 3, 1, 0, 1, 0x2};
    u32 save2Code[] = {0x19e, 3, 1, 0, 2, 0x2};
    u32 load2Code[] = {0x1a1, 3, 1, 0, 2, 0x2};
    u32 delCode[] = {0x1ab, 3, 1, 0, 1, 0x2};
    size_t s0n = 0, s1n = 0, s2n = 0, s3n = 0, s4n = 0, s5n = 0;
    u8 *s0 = make_script(exitCode, 1, &s0n);
    u8 *s1 = make_script(metaCode, sizeof metaCode / sizeof metaCode[0], &s1n);
    u8 *s2 = make_script(load1Code, sizeof load1Code / sizeof load1Code[0], &s2n);
    u8 *s3 = make_script(save2Code, sizeof save2Code / sizeof save2Code[0], &s3n);
    u8 *s4 = make_script(load2Code, sizeof load2Code / sizeof load2Code[0], &s4n);
    u8 *s5 = make_script(delCode, sizeof delCode / sizeof delCode[0], &s5n);
    ResItem items2[] = {
        {"SYSTEM4.BIN", s0, s0n},
        {"META.BIN", s1, s1n},
        {"LOAD1.BIN", s2, s2n},
        {"SAVE2.BIN", s3, s3n},
        {"LOAD2.BIN", s4, s4n},
        {"DEL1.BIN", s5, s5n},
    };
    write_game(dir, "Test AGE", items2, 6, NULL, 0);
    free(s0); free(s1); free(s2); free(s3); free(s4); free(s5);

    n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry17 open meta");
    if (n) {
        AG *g = (AG *)n;
        vm_call_script(g, 1);
        vnage_frame(n, 16);
        check(g->gi[1] == 0 && g->gi[2] >= 2020 && g->gi[8] == 777, "entry17 op_meta finds mixed-case Save/save01.dat");
        vnage_close(n);
    }

    n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry17 open round-trip load 1");
    if (n) {
        AG *g = (AG *)n;
        vm_call_script(g, 2);
        vnage_frame(n, 16);
        check(g->gi[0] == 1234 && g->gi[5] == -55 && g->gs[0].s && !strcmp(g->gs[0].s, "Kamidori") && g->playBase == 777, "entry17 load 1 matches saved fields");
        g->halted = false;
        vm_load_root(g, 0);
        vm_call_script(g, 3);
        vnage_frame(n, 16);
        check(g->gi[1] == 0, "entry17 round-trip re-save slot 2");
        vnage_close(n);
    }

    n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry17 open round-trip load 2");
    if (n) {
        AG *g = (AG *)n;
        vm_call_script(g, 4);
        vnage_frame(n, 16);
        check(g->gi[0] == 1234 && g->gi[5] == -55 && g->gs[0].s && !strcmp(g->gs[0].s, "Kamidori") && g->playBase == 777, "entry17 load 2 matches every field after round-trip");
        vnage_close(n);
    }

    n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry17 open delete");
    if (n) {
        AG *g = (AG *)n;
        vm_call_script(g, 5);
        vnage_frame(n, 16);
        check(g->gi[1] == 0, "entry17 op_delete returns 0 on mixed-case files");
        check(access(mixedDat, F_OK) != 0 && access(mixedSth, F_OK) != 0, "entry17 op_delete removed mixed-case files");
        vnage_close(n);
    }
    rm_rf(dir);
}

static void test_entry18(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    Buf sc = {0};
    bput(&sc, "SYS4433 ", 8);
    u32 hdr[13] = {1, 1, 1, 1, 1, 1, 0x1c, 0x10u, 0xfffffff0u, 0x10u, 0xfffffff0u, 0x10u, 0xfffffff0u};
    for (int i = 0; i < 13; i++) b32(&sc, hdr[i]);
    b32(&sc, 0x2);
    ResItem items[] = {{"SYSTEM4.BIN", sc.d, sc.n}};
    write_game(dir, "Test AGE", items, 1, NULL, 0);
    free(sc.d);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry18 open");
    if (n) {
        AG *g = (AG *)n;
        Script *s = g->fr[0].sc;
        check(s && s->t1 == NULL && s->t1Count == 0 && s->t2 == NULL && s->t3 == NULL, "entry18 wrapped table bounds rejected");
        if (s && s->t1) (void)script_table_index(s->t1, s->t1Count, 0);
        vnage_close(n);
    }
    rm_rf(dir);
}

static void test_entry19(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    size_t on = 0;
    u8 *ogg = ag_read_file(AG_TEST_OGG, &on);
    check(ogg && on > 0, "entry19 read test ogg");

    u32 codeFade[] = {
        0x1d5,
        0xc4, 0, 1,
        0xc2, 0, 5000, 0, 100,
        0xc8, 0, 500,
        0x2,
    };
    u32 codeHist[] = {
        0x1d5,
        0xc4, 0, 1,
        0x1bd, 0, 1,
        0xc8, 0, 500,
        0x2,
    };
    u32 codeSched[] = {
        0x1d5,
        0xc4, 0, 1,
        0x2c0, 0, 1, 0, 0, 0, 20,
        0xc8, 0, 500,
        0x2,
    };

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    size_t sn = 0;

    u8 *sc = make_script(codeFade, sizeof codeFade / sizeof codeFade[0], &sn);
    ResItem it1[] = {{"SYSTEM4.BIN", sc, sn}, {"V1.OGG", ogg, on}};
    write_game(dir, "Test AGE", it1, 2, NULL, 0);
    free(sc);
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry19 fade open");
    if (n) {
        vnage_frame(n, 16);
        check(age_mix_peak(n, 1024) == 0.0f, "entry19 muted voice stays silent after bgm fade");
        vnage_close(n);
    }

    sc = make_script(codeHist, sizeof codeHist / sizeof codeHist[0], &sn);
    ResItem it2[] = {{"SYSTEM4.BIN", sc, sn}, {"V1.OGG", ogg, on}};
    write_game(dir, "Test AGE", it2, 2, NULL, 0);
    free(sc);
    n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry19 hist open");
    if (n) {
        vnage_frame(n, 16);
        check(age_mix_peak(n, 1024) > 0.05f, "entry19 history voice replay is audible after mute-next");
        vnage_close(n);
    }

    sc = make_script(codeSched, sizeof codeSched / sizeof codeSched[0], &sn);
    ResItem it3[] = {{"SYSTEM4.BIN", sc, sn}, {"V1.OGG", ogg, on}};
    write_game(dir, "Test AGE", it3, 2, NULL, 0);
    free(sc);
    n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry19 sched open");
    if (n) {
        vnage_frame(n, 16);
        vnage_frame(n, 32);
        check(age_mix_peak(n, 1024) > 0.05f, "entry19 scheduled voice is audible after mute-next");
        vnage_close(n);
    }

    free(ogg);
    rm_rf(dir);
}

static void test_entry20(void) {
    char dir[128], logPath[300], aaiPath[300];
    make_temp_dir(dir, sizeof dir);
    snprintf(logPath, sizeof logPath, "%s/age.log", dir);
    snprintf(aaiPath, sizeof aaiPath, "%s/APPEND01.AAI", dir);
    u32 code[] = {0x2};
    size_t sn = 0;
    u8 *sc = make_script(code, 1, &sn);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}};
    write_game(dir, "Test AGE", items, 1, NULL, 0);
    free(sc);
    ag_write_file(aaiPath, "S4AC", 4);

    VNAgeConfig cfg = {.gameDir = dir, .logPath = logPath, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry20 open with broken AAI");
    if (n) vnage_close(n);

    size_t ln = 0;
    u8 *log = ag_read_file(logPath, &ln);
    check(log && strstr((const char *)log, "APPEND01.AAI") != NULL, "entry20 broken append catalog is logged");
    free(log);
    rm_rf(dir);
}

static void test_entry21(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    u32 code[] = {
        0x1f9, 0, 1, 0, 0, 0, (u32)-1,
        0x23b, 0, 10, 0, 0, 0, 5, 0, 0, 0, 0, 0, 40, 0, 1,
        0x205, 0, 0, 0, 0, 0, 0, 0, 5, 0, 80, 0, 1,
        0x2,
    };
    size_t sn = 0, bn = 0;
    u8 *sc = make_script(code, sizeof code / sizeof code[0], &sn);
    u8 *bmp = make_bmp_2x2(0x112233, &bn);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}, {"PIC.AGF", bmp, bn}};
    write_game(dir, "Test AGE", items, 2, NULL, 0);
    free(sc);
    free(bmp);

    VNAgeConfig cfg = {.gameDir = dir, .audioRate = 44100};
    char err[256] = "";
    VNAge *n = vnage_open(&cfg, err, sizeof err);
    check(n != NULL, "entry21 open");
    if (n) {
        vnage_frame(n, 16);
        vnage_close(n);
    }
    rm_rf(dir);
}

static void test_entry11(void) {
    char dir[128], saveDir[256], missing[256], outFile[256], cmd[1024];
    make_temp_dir(dir, sizeof dir);
    snprintf(saveDir, sizeof saveDir, "%s/saves", dir);
    snprintf(missing, sizeof missing, "%s/no-such-out-dir", dir);
    snprintf(outFile, sizeof outFile, "%s/stdout.txt", dir);
    ag_mkdirs(saveDir);
    u32 code[] = {0xc8, 0, 1000, 0x2};
    size_t sn = 0;
    u8 *sc = make_script(code, sizeof code / sizeof code[0], &sn);
    ResItem items[] = {{"SYSTEM4.BIN", sc, sn}};
    write_game(dir, "Test AGE", items, 1, NULL, 0);
    free(sc);

    snprintf(cmd, sizeof cmd, "%s %s %s %s shot:title >%s 2>&1", AGRUN_BIN, dir, saveDir, missing, outFile);
    int rc = system(cmd);
    size_t n = 0;
    u8 *out = ag_read_file(outFile, &n);
    check(rc != 0, "entry11 agrun exits non-zero when shot write fails");
    check(out && strstr((const char *)out, "wrote ") == NULL, "entry11 agrun does not print wrote on failure");
    free(out);
    rm_rf(dir);
}

int main(void) {
    const char *dirs[] = {AG_FONTS_DIR};
    vnfont_init(AG_FONTS_DIR "/fonts.tsv", dirs, 1);
    test_entry2();
    test_entry3();
    test_entry4();
    test_entry5();
    test_entry6();
    test_entry12_16();
    test_entry13();
    test_entry14();
    test_entry15();
    test_entry17();
    test_entry18();
    test_entry19();
    test_entry20();
    test_entry21();
    test_entry11();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all age tests passed\n");
    return 0;
}
