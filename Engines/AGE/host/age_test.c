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

int main(void) {
    const char *dirs[] = {AG_FONTS_DIR};
    vnfont_init(AG_FONTS_DIR "/fonts.tsv", dirs, 1);
    test_entry2();
    test_entry3();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all age tests passed\n");
    return 0;
}
