#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "th.h"
#include "vnfont.h"
#include "vntmrhiro.h"

static int checks, failures;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(cond)) {                                                                                                 \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond);                                                 \
        }                                                                                                              \
    } while (0)

typedef struct PacItem {
    const char *name;
    const u8 *data;
    size_t size;
} PacItem;

static bool write_pac(const char *path, const PacItem *items, int count) {
    int nameLen = 16;
    u32 dataStart = (u32)(7 + (nameLen + 12) * count);
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    u8 hdr[7];
    wr16(hdr, (u16)count);
    hdr[2] = (u8)nameLen;
    wr32(hdr + 3, dataStart);
    fwrite(hdr, 1, 7, f);
    u64 off = 0;
    for (int i = 0; i < count; i++) {
        u8 ent[28] = {0};
        size_t n = strlen(items[i].name);
        if (n > (size_t)nameLen) n = (size_t)nameLen;
        memcpy(ent, items[i].name, n);
        for (int k = 0; k < 8; k++) ent[nameLen + k] = (u8)(off >> (k * 8));
        wr32(ent + nameLen + 8, (u32)items[i].size);
        fwrite(ent, 1, (size_t)(nameLen + 12), f);
        off += items[i].size;
    }
    for (int i = 0; i < count; i++) fwrite(items[i].data, 1, items[i].size, f);
    return fclose(f) == 0;
}

static u8 *make_ini(const char *const *lines, int count, size_t *outSize) {
    size_t total = 0;
    for (int i = 0; i < count; i++) total += 2 + strlen(lines[i]);
    u8 *buf = th_alloc(total ? total : 1);
    size_t pos = 0;
    for (int i = 0; i < count; i++) {
        size_t n = strlen(lines[i]);
        wr16(buf + pos, (u16)n);
        memcpy(buf + pos + 2, lines[i], n);
        pos += 2 + n;
    }
    *outSize = total;
    return buf;
}

typedef struct RecBuf {
    u8 *p;
    size_t n, cap;
    u32 count;
} RecBuf;

static void rb_add_ex(RecBuf *b, u16 cls, u16 op, const void *body, size_t len, bool swap) {
    size_t recSize = 4 + len;
    if (b->n + 2 + recSize > b->cap) {
        b->cap = (b->n + 2 + recSize) * 2 + 256;
        b->p = th_realloc(b->p, b->cap);
    }
    wr16(b->p + b->n, (u16)recSize);
    b->n += 2;
    wr16(b->p + b->n, cls);
    wr16(b->p + b->n + 2, op);
    const u8 *src = (const u8 *)body;
    for (size_t i = 0; i < len; i++) b->p[b->n + 4 + i] = swap ? (u8)(src[i] >> 4 | src[i] << 4) : src[i];
    b->n += recSize;
    b->count++;
}

static void rb_add(RecBuf *b, u16 cls, u16 op, const void *body, size_t len) {
    rb_add_ex(b, cls, op, body, len, false);
}

static u8 *finish_script(RecBuf *b, size_t *outSize) {
    u8 *out = th_alloc(b->n + 4);
    wr32(out, b->count);
    if (b->n) memcpy(out + 4, b->p, b->n);
    *outSize = b->n + 4;
    free(b->p);
    *b = (RecBuf){0};
    return out;
}

static void rm_tree(const char *dir) {
    char cmd[512];
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
    if (system(cmd) != 0) fprintf(stderr, "cleanup failed for %s\n", dir);
}

static const u8 kTinyMpg0[] = {
    0x00,0x00,0x01,0xba,0x21,0x00,0x01,0x00,0x01,0xa1,0x9b,0x1d,0x00,0x00,0x01,0xbb,0x00,0x0c,0xa1,0x9b,0x1d,0x04,0x21,0xff,
    0xe0,0xe0,0xe6,0xc0,0xc0,0x20,0x00,0x00,0x01,0xe0,0x02,0x02,0x31,0x00,0x03,0x77,0x01,0x11,0x00,0x03,0x5f,0x91,0x00,0x00,
    0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,0x00,0x40,0x00,0x00,0x01,0x00,0x00,0x0f,
    0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,
    0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,
    0x00,0xc0,0x00,0x00,0x01,0x00,0x00,0x0f,0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,
    0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,
    0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,0x01,0x40,0x00,0x00,0x01,0x00,0x00,0x0f,0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,
    0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,
    0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,0x01,0xc0,0x00,0x00,0x01,0x00,0x00,0x0f,
    0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,
    0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,
    0x02,0x40,0x00,0x00,0x01,0x00,0x00,0x0f,0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,
    0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,
    0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,0x02,0xc0,0x00,0x00,0x01,0x00,0x00,0x0f,0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,
    0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,
    0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,0x03,0x40,0x00,0x00,0x01,0x00,0x00,0x0f,
    0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,
    0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,
    0x03,0xc0,0x00,0x00,0x01,0x00,0x00,0x0f,0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,
    0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0xb3,0x02,0x00,0x20,0x15,0xff,0xff,
    0xe0,0x18,0x00,0x00,0x01,0xb8,0x00,0x08,0x04,0x40,0x00,0x00,0x01,0x00,0x00,0x0f,0xff,0xf8,0x00,0x00,0x01,0x01,0x13,0xf8,
    0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,0x01,0x02,0x13,0xf8,0x7d,0x29,0x48,0x8b,0x94,0xa5,0x22,0x20,0x00,0x00,
    0x01,0xbe,0x05,0xd4,0x0f,
};

static const u8 kTinyMpg2[] = {
    0x00,0x00,0x01,0xc0,0x01,0xa6,0x21,0x00,0x03,0x6f,0x55,0xff,0xfd,0x40,0x04,0x55,0x33,0x6d,0x22,0x5a,0x24,0x0a,0xaa,0xaa,
    0xaa,0xfb,0xef,0xbe,0xfb,0xef,0xbe,0xfb,0xef,0xbe,0xfb,0xe7,0xbd,0xef,0x7b,0xd6,0xc5,0xb1,0x6c,0x5b,0x1f,0x3e,0x6b,0x56,
    0xc7,0xcd,0x6b,0xde,0xf7,0xbd,0xeb,0x62,0xd8,0xb6,0x2d,0x8f,0x9f,0x35,0xab,0x63,0xe6,0xb5,0xef,0x7b,0xde,0xf5,0xb1,0x6c,
    0x5b,0x16,0xc7,0xcf,0x9a,0xd5,0xb1,0xf3,0x5a,0xf7,0xbd,0xef,0x7a,0xd8,0xb6,0x2d,0x8b,0x63,0xe7,0xcd,0x6a,0xd8,0xf9,0xad,
    0x7b,0xde,0xf7,0xbd,0x6c,0x5b,0x16,0xc5,0xb1,0xf3,0xe6,0xb5,0x6c,0x7c,0xd6,0xbd,0xef,0x7b,0xde,0xb6,0x2d,0x8b,0x62,0xd8,
    0xf9,0xf3,0x5a,0xb6,0x3e,0x6b,0x5e,0xf7,0xbd,0xef,0x5b,0x16,0xc5,0xb1,0x6c,0x7c,0xf9,0xad,0x5b,0x1f,0x35,0xaf,0x7b,0xde,
    0xf7,0xad,0x8b,0x62,0xd8,0xb6,0x3e,0x7c,0xd6,0xad,0x8f,0x9a,0xd7,0xbd,0xef,0x7b,0xd6,0xc5,0xb1,0x6c,0x5b,0x1f,0x3e,0x6b,
    0x56,0xc7,0xcd,0x6b,0xde,0xf7,0xbd,0xeb,0x62,0xd8,0xb6,0x2d,0x8f,0x9f,0x35,0xab,0x63,0xe6,0xb5,0xef,0x7b,0xde,0xf5,0xb1,
    0x6c,0x5b,0x16,0xc7,0xcf,0x9a,0xd5,0xb1,0xf3,0x5a,0xf7,0xbd,0xef,0x7a,0xd8,0xb6,0x2d,0x8b,0x63,0xe7,0xcd,0x6a,0xd8,0xf9,
    0xad,0x00,0x00,0xff,0xfd,0x42,0x04,0x55,0x33,0x6d,0x22,0x5a,0x44,0x0a,0xaa,0xaa,0xaa,0xfb,0xef,0xbe,0xfb,0xef,0xbe,0xfb,
    0xef,0xbe,0xfb,0xe7,0xbd,0xef,0x7b,0xd6,0xc5,0xb1,0x6c,0x5b,0x1f,0x3e,0x6b,0x56,0xc7,0xcf,0x9a,0xf7,0xbd,0xef,0x7a,0xd8,
    0xb6,0x2d,0x8b,0x63,0xe7,0xcd,0x6a,0xd8,0xf9,0xf3,0x5e,0xf7,0xbd,0xef,0x5b,0x16,0xc5,0xb1,0x6c,0x7c,0xf9,0xad,0x5b,0x1f,
    0x3e,0x6b,0xde,0xf7,0xbd,0xeb,0x62,0xd8,0xb6,0x2d,0x8f,0x9f,0x35,0xab,0x63,0xe7,0xcd,0x7b,0xde,0xf7,0xbd,0x6c,0x5b,0x16,
    0xc5,0xb1,0xf3,0xe6,0xb5,0x6c,0x7c,0xf9,0xaf,0x7b,0xde,0xf7,0xad,0x8b,0x62,0xd8,0xb6,0x3e,0x7c,0xd6,0xad,0x8f,0x9f,0x35,
    0xef,0x7b,0xde,0xf5,0xb1,0x6c,0x5b,0x16,0xc7,0xcf,0x9a,0xd5,0xb1,0xf3,0xe6,0xbd,0xef,0x7b,0xde,0xb6,0x2d,0x8b,0x62,0xd8,
    0xf9,0xf3,0x5a,0xb6,0x3e,0x7c,0xd7,0xbd,0xef,0x7b,0xd6,0xc5,0xb1,0x6c,0x5b,0x1f,0x3e,0x6b,0x56,0xc7,0xcf,0x9a,0xf7,0xbd,
    0xef,0x7a,0xd8,0xb6,0x2d,0x8b,0x63,0xe7,0xcd,0x6a,0xd8,0xf9,0xf3,0x5e,0xf7,0xbd,0xef,0x5b,0x16,0xc5,0xb1,0x6c,0x7c,0xf9,
    0xad,0x5b,0x1f,0x3e,0x6b,0xde,0xf7,0xbd,0xeb,0x62,0xd8,0xb6,0x2d,0x8f,0x9f,0x35,0xab,0x63,0xe7,0xcd,0x00,0x00,0x01,0xbe,
    0x06,0x4e,0x0f,
};

static void test_movie_ends(void) {
    char tmp[] = "/tmp/thtest-mov.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char movieDir[256], moviePath[300], srpPath[256], grdPath[256], saveDir[256];
    snprintf(movieDir, sizeof movieDir, "%s/movie", tmp);
    snprintf(moviePath, sizeof moviePath, "%s/short.mpg", movieDir);
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    mkdir(movieDir, 0755);
    u8 mpg[4096];
    memset(mpg, 0xff, sizeof mpg);
    memcpy(mpg, kTinyMpg0, sizeof kTinyMpg0);
    memcpy(mpg + 2048, kTinyMpg2, sizeof kTinyMpg2);
    CHECK(th_write_file(moviePath, mpg, sizeof mpg));
    static const char *const sysLines[] = {"[GAMESYSTEM]", "GAME_TITLE=Test", "DEF_WINDOW_WIDTH=64", "DEF_WINDOW_HEIGHT=64"};
    size_t sysSz = 0, scSz = 0;
    u8 *sys = make_ini(sysLines, 4, &sysSz);
    RecBuf rb = {0};
    const char *msg = "Hello";
    rb_add(&rb, 0x00, 0x00, msg, strlen(msg) + 1);
    u8 *sc = finish_script(&rb, &scSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", sc, scSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(sc);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        CHECK(movie_play(t, "short.mpg"));
        t->wait = W_MOVIE;
        float audio[1024];
        for (int i = 0; i < 80 && t->movie; i++) {
            usleep(5000);
            vnth_audio(v, audio, 512);
            vnth_frame(v, 16);
        }
        CHECK(t->movie == NULL);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void test_save_roundtrip(void) {
    char tmp[] = "/tmp/thtest-save.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    static const char *const sysLines[] = {"[GAMESYSTEM]", "GAME_TITLE=SaveTest", "DEF_WINDOW_WIDTH=64", "DEF_WINDOW_HEIGHT=64"};
    size_t sysSz = 0, stSz = 0, chSz = 0;
    u8 *sys = make_ini(sysLines, 4, &sysSz);
    RecBuf rb = {0};
    static const u8 callChap[] = {0, 0, 'c', 'h', 'a', 'p', '1', 0};
    rb_add(&rb, 0x10, 0x02, callChap, sizeof callChap);
    rb_add(&rb, 0x00, 0x00, "After", 6);
    u8 *st = finish_script(&rb, &stSz);
    u8 sidBody[2] = {7, 0};
    rb_add_ex(&rb, 0x50, 0x14, sidBody, 2, true);
    rb_add_ex(&rb, 0x00, 0x00, "Line one", 9, true);
    rb_add_ex(&rb, 0x00, 0x00, "Line two", 9, true);
    u8 *ch = finish_script(&rb, &chSz);
    PacItem srpItems[3] = {{"_system", sys, sysSz}, {"start", st, stSz}, {"chap1", ch, chSz}};
    CHECK(write_pac(srpPath, srpItems, 3));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(st);
    free(ch);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        vnth_frame(v, 16);
        CHECK(strcmp(t->scene, "chap1") == 0);
        CHECK(t->sceneId == 7);
        CHECK(t->wait == W_TEXT);
        CHECK(t->sp == 1);
        t->vars[2][5] = 42;
        t->vars[3][10] = 3;
        snprintf(t->sceneTitle, sizeof t->sceneTitle, "Chap1");
        snprintf(t->bgmName, sizeof t->bgmName, "bgm01");
        int savedPc = t->savePc;
        int savedCallerPc = t->stack[0].pc;
        CHECK(save_slot(t, 1));
        char badPath[300];
        snprintf(badPath, sizeof badPath, "%s/savedata.099", saveDir);
        u8 junk[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
        CHECK(th_write_file(badPath, junk, sizeof junk));
        CHECK(!load_slot(t, 99));
        size_t badSz = 0;
        u8 *badAfter = th_read_file(badPath, &badSz);
        CHECK(badAfter && badSz == sizeof junk && memcmp(badAfter, junk, sizeof junk) == 0);
        free(badAfter);
        t->sceneId = 0;
        t->vars[2][5] = 0;
        t->vars[3][10] = 0;
        t->sp = 0;
        t->sceneTitle[0] = 0;
        t->bgmName[0] = 0;
        CHECK(load_slot(t, 1));
        CHECK(strcmp(t->scene, "chap1") == 0);
        CHECK(t->pc == savedPc);
        CHECK(t->sceneId == 7);
        CHECK(t->sp == 1);
        CHECK(strcmp(t->stack[0].scene, "start") == 0);
        CHECK(t->stack[0].pc == savedCallerPc);
        CHECK(t->vars[2][5] == 42);
        CHECK(t->vars[3][10] == 3);
        CHECK(strcmp(t->sceneTitle, "Chap1") == 0);
        CHECK(strcmp(t->bgmName, "bgm01") == 0);
        vnth_frame(v, 16);
        CHECK(t->msgRead == true);
        CHECK(read_flag(t, 0, savedPc, false) == false);
        CHECK(save_slot(t, 2));
        t->sceneId = 0;
        t->vars[2][5] = 0;
        t->vars[3][10] = 0;
        t->sp = 0;
        t->sceneTitle[0] = 0;
        t->bgmName[0] = 0;
        CHECK(load_slot(t, 2));
        CHECK(strcmp(t->scene, "chap1") == 0);
        CHECK(t->pc == savedPc);
        CHECK(t->sceneId == 7);
        CHECK(t->sp == 1);
        CHECK(strcmp(t->stack[0].scene, "start") == 0);
        CHECK(t->stack[0].pc == savedCallerPc);
        CHECK(t->vars[2][5] == 42);
        CHECK(t->vars[3][10] == 3);
        CHECK(strcmp(t->sceneTitle, "Chap1") == 0);
        CHECK(strcmp(t->bgmName, "bgm01") == 0);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void test_replay_depth_cleared(void) {
    char tmp[] = "/tmp/thtest-rep.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    static const char *const sysLines[] = {"[GAMESYSTEM]", "GAME_TITLE=RepTest", "DEF_WINDOW_WIDTH=64", "DEF_WINDOW_HEIGHT=64"};
    size_t sysSz = 0, stSz = 0;
    u8 *sys = make_ini(sysLines, 4, &sysSz);
    RecBuf rb = {0};
    rb_add(&rb, 0x10, 0x00, "TITLE", 6);
    rb_add(&rb, 0x00, 0x00, "Hello", 6);
    u8 *st = finish_script(&rb, &stSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", st, stSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(st);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        vnth_frame(v, 16);
        CHECK(save_slot(t, 1));
        t->replayDepth = 1;
        vm_start(t, "start", "TITLE");
        CHECK(t->replayDepth == 0);
        t->replayDepth = 2;
        CHECK(load_slot(t, 1));
        CHECK(t->replayDepth == 0);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void test_system_skip_and_read_color(void) {
    char tmp[] = "/tmp/thtest-sys.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    static const char *const sysLines[] = {
        "[GAMESYSTEM]", "GAME_TITLE=SysTest", "DEF_WINDOW_WIDTH=128", "DEF_WINDOW_HEIGHT=128",
        "[SYSTEM]", "SYS_DEF_SKIP=0", "SYS_DEF_READ_TEXT_COLOR=1",
        "SYSTEM_PARTS_101=0,S_SKIP,SW_GROUP,10,10,0,0,20,20,2,2,1,20,0,20,0",
        "SYSTEM_PARTS_102=0,S_READ_TEXT_COLOR,SW_GROUP,10,40,0,0,20,20,2,2,1,20,0,20,0",
    };
    size_t sysSz = 0, stSz = 0;
    u8 *sys = make_ini(sysLines, 9, &sysSz);
    RecBuf rb = {0};
    rb_add(&rb, 0x00, 0x00, "First", 6);
    rb_add(&rb, 0x00, 0x00, "Second", 7);
    rb_add(&rb, 0x00, 0x00, "Third", 6);
    u8 *st = finish_script(&rb, &stSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", st, stSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(st);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        vnth_frame(v, 16);
        CHECK(t->wait == W_TEXT && strcmp(t->msgText, "First") == 0);
        CHECK(t->readColor == true);
        t->skipMode = true;
        vnth_frame(v, 16);
        CHECK(t->skipMode == false && strcmp(t->msgText, "First") == 0);
        ui_open(t, UI_SYSTEM);
        vnth_mouse_move(v, 40, 20);
        vnth_mouse_button(v, VNTH_MOUSE_LEFT, true);
        vnth_frame(v, 16);
        vnth_mouse_button(v, VNTH_MOUSE_LEFT, false);
        vnth_frame(v, 16);
        vnth_mouse_move(v, 20, 50);
        vnth_mouse_button(v, VNTH_MOUSE_LEFT, true);
        vnth_frame(v, 16);
        vnth_mouse_button(v, VNTH_MOUSE_LEFT, false);
        vnth_frame(v, 16);
        ui_close(t);
        CHECK(t->readColor == false);
        t->skipMode = true;
        vnth_frame(v, 16);
        CHECK(t->skipMode == true);
        CHECK(strcmp(t->msgText, "Second") == 0);
        vnth_frame(v, 16);
        CHECK(strcmp(t->msgText, "Third") == 0);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void test_grd_huffman_overflow(void) {
    size_t sz = 32 + 1032;
    u8 *buf = th_alloc(sz);
    buf[0] = 1;
    buf[1] = 0xa1;
    wr16(buf + 2, 4);
    wr16(buf + 4, 4);
    wr16(buf + 6, 24);
    wr16(buf + 8, 0);
    wr16(buf + 10, 4);
    wr16(buf + 12, 0);
    wr16(buf + 14, 4);
    wr32(buf + 20, 1032);
    wr32(buf + 32, 0xffffffffu);
    Image *im = grd_decode(buf, sz);
    CHECK(im != NULL);
    image_free(im);
    free(buf);
}

static void test_choice_leak(void) {
    char tmp[] = "/tmp/thtest-ch.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    static const char *const sysLines[] = {"[GAMESYSTEM]", "GAME_TITLE=ChTest", "DEF_WINDOW_WIDTH=64", "DEF_WINDOW_HEIGHT=64"};
    size_t sysSz = 0, stSz = 0;
    u8 *sys = make_ini(sysLines, 4, &sysSz);
    RecBuf rb = {0};
    rb_add(&rb, 0x00, 0x00, "Before", 7);
    static const char chBody[] = "\0\0\x02" "1OptA,LA 2OptB,LB";
    rb_add(&rb, 0x10, 0x14, chBody, sizeof chBody);
    rb_add(&rb, 0x10, 0x00, "LA", 3);
    rb_add(&rb, 0x00, 0x00, "After", 6);
    u8 *st = finish_script(&rb, &stSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", st, stSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(st);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        vnth_frame(v, 16);
        CHECK(t->wait == W_TEXT);
        CHECK(save_slot(t, 1));
        msg_advance(t);
        msg_advance(t);
        vnth_frame(v, 16);
        CHECK(t->wait == W_CHOICE && t->choiceCount == 2);
        CHECK(load_slot(t, 1));
        CHECK(t->choiceCount == 0);
        vnth_frame(v, 16);
        msg_advance(t);
        msg_advance(t);
        vnth_frame(v, 16);
        CHECK(t->wait == W_CHOICE && t->choiceCount == 2);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void render_with_font(const char *fontName, u32 *outBuf, int w, int h) {
    char tmp[] = "/tmp/thtest-fnt.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256], fontLine[128];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    snprintf(fontLine, sizeof fontLine, "TEXT_FONT_NAME=%s", fontName);
    const char *sysLines[] = {"[GAMESYSTEM]", "GAME_TITLE=FontTest", "DEF_WINDOW_WIDTH=64", "DEF_WINDOW_HEIGHT=64", "[MESSAGEWINDOW]", fontLine};
    size_t sysSz = 0, stSz = 0;
    u8 *sys = make_ini(sysLines, 6, &sysSz);
    RecBuf rb = {0};
    rb_add(&rb, 0x00, 0x00, "Hello", 6);
    u8 *st = finish_script(&rb, &stSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", st, stSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(st);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        memset(outBuf, 0, sizeof(u32) * (size_t)w * (size_t)h);
        text_draw((TH *)v, outBuf, w, h, "AgQ", 2, 2, 24, 0xffffffffu, false, -1);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void test_font_reset(void) {
    u32 bufA[64 * 40], bufB[64 * 40];
    render_with_font("Times New Roman", bufA, 64, 40);
    render_with_font("Courier New", bufB, 64, 40);
    bool anyA = false, anyB = false, diff = false;
    for (int i = 0; i < 64 * 40; i++) {
        if (bufA[i]) anyA = true;
        if (bufB[i]) anyB = true;
        if (bufA[i] != bufB[i]) diff = true;
    }
    CHECK(anyA && anyB && diff);
}

static void test_backlog_max(void) {
    char tmp[] = "/tmp/thtest-bl.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    static const char *const sysLines[] = {
        "[GAMESYSTEM]", "GAME_TITLE=BLTest", "DEF_WINDOW_WIDTH=64", "DEF_WINDOW_HEIGHT=64",
        "[BACKLOG]", "BACKLOG_MAX=4",
    };
    size_t sysSz = 0, stSz = 0;
    u8 *sys = make_ini(sysLines, 6, &sysSz);
    RecBuf rb = {0};
    for (int i = 0; i < 10; i++) {
        char line[16];
        snprintf(line, sizeof line, "Line %d", i);
        rb_add(&rb, 0x00, 0x00, line, strlen(line) + 1);
    }
    u8 *st = finish_script(&rb, &stSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", st, stSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(st);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        for (int i = 0; i < 10; i++) {
            vnth_frame(v, 16);
            if (i < 9) {
                msg_advance(t);
                msg_advance(t);
            }
        }
        CHECK(t->backlogCount == 10);
        ui_open(t, UI_BACKLOG);
        CHECK(t->uiMode == UI_BACKLOG);
        vnth_wheel(v, -1);
        vnth_frame(v, 16);
        CHECK(t->uiMode == UI_NONE);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void test_qsave_toast_expires_on_choice(void) {
    char tmp[] = "/tmp/thtest-toast.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    static const char *const sysLines[] = {
        "[GAMESYSTEM]", "GAME_TITLE=ToastTest", "DEF_WINDOW_WIDTH=64", "DEF_WINDOW_HEIGHT=64",
        "[MESSAGEWINDOW]", "MW_DRAW_POS_X=0", "MW_DRAW_POS_Y=0", "TWB_QSAVE=1,0,10,10,0,0,20,20",
    };
    size_t sysSz = 0, stSz = 0;
    u8 *sys = make_ini(sysLines, 8, &sysSz);
    RecBuf rb = {0};
    static const char chBody[] = "\0\0\x02" "1OptA,LA 2OptB,LB";
    rb_add(&rb, 0x10, 0x14, chBody, sizeof chBody);
    rb_add(&rb, 0x10, 0x00, "LA", 3);
    rb_add(&rb, 0x00, 0x00, "After", 6);
    u8 *st = finish_script(&rb, &stSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", st, stSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(st);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        vnth_frame(v, 16);
        CHECK(t->wait == W_CHOICE);
        vnth_mouse_move(v, 20, 20);
        vnth_mouse_button(v, VNTH_MOUSE_LEFT, true);
        vnth_frame(v, 16);
        vnth_mouse_button(v, VNTH_MOUSE_LEFT, false);
        vnth_frame(v, 16);
        CHECK(save_exists(t, 999));
        u32 serialBefore = vnth_frame_serial(v);
        for (int i = 0; i < 15; i++) vnth_frame(v, 100);
        CHECK(vnth_frame_serial(v) > serialBefore);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void make_two_tone_grd(u8 out[80], u8 topR, u8 topG, u8 topB, u8 botR, u8 botG, u8 botB) {
    memset(out, 0, 80);
    out[0] = 1;
    out[1] = 1;
    wr16(out + 2, 20);
    wr16(out + 4, 40);
    wr16(out + 6, 24);
    wr16(out + 8, 0);
    wr16(out + 10, 20);
    wr16(out + 12, 0);
    wr16(out + 14, 40);
    wr32(out + 20, 16);
    wr32(out + 24, 16);
    wr32(out + 28, 16);
    u8 bot[3] = {botR, botG, botB}, top[3] = {topR, topG, topB};
    for (int c = 0; c < 3; c++) {
        u8 *p = out + 32 + c * 16;
        for (int k = 0; k < 4; k++) { p[k * 2] = 0x80 | 100; p[k * 2 + 1] = bot[c]; }
        for (int k = 0; k < 4; k++) { p[8 + k * 2] = 0x80 | 100; p[8 + k * 2 + 1] = top[c]; }
    }
}

static void test_saveload_delete_no_highlight(void) {
    char tmp[] = "/tmp/thtest-del.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    static const char *const sysLines[] = {
        "[GAMESYSTEM]", "GAME_TITLE=DelTest", "DEF_WINDOW_WIDTH=80", "DEF_WINDOW_HEIGHT=64",
        "[SAVE]", "SAVE_DEL_POS=10,10,0,0,20,20", "SAVE_RETURN_POS=40,10,0,0,20,20",
    };
    size_t sysSz = 0, stSz = 0;
    u8 *sys = make_ini(sysLines, 7, &sysSz);
    RecBuf rb = {0};
    rb_add(&rb, 0x00, 0x00, "Hello", 6);
    u8 *st = finish_script(&rb, &stSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", st, stSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    u8 btnGrd[80];
    make_two_tone_grd(btnGrd, 0, 0, 200, 200, 0, 0);
    PacItem grdItems[2] = {{"bl", emptyGrd, sizeof emptyGrd}, {"sys_save_button", btnGrd, sizeof btnGrd}};
    CHECK(write_pac(grdPath, grdItems, 2));
    free(sys);
    free(st);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        ui_open(t, UI_SAVE);
        vnth_mouse_move(v, 0, 0);
        vnth_frame(v, 16);
        int w, h;
        const u32 *px = vnth_pixels(v, &w, &h);
        u32 normalPx = px[15 * w + 15];
        CHECK((normalPx & 0xffffffu) == 0xc80000u);
        vnth_mouse_move(v, 15, 15);
        vnth_frame(v, 16);
        CHECK((px[15 * w + 15] & 0xffffffu) == 0xc80000u);
        vnth_mouse_move(v, 45, 15);
        vnth_frame(v, 16);
        CHECK((px[15 * w + 45] & 0xffffffu) == 0x0000c8u);
        vnth_close(v);
    }
    rm_tree(tmp);
}

static void test_volume_slider_no_drift(void) {
    char tmp[] = "/tmp/thtest-vol.XXXXXX";
    CHECK(mkdtemp(tmp) != NULL);
    char srpPath[256], grdPath[256], saveDir[256];
    snprintf(srpPath, sizeof srpPath, "%s/srp.pac", tmp);
    snprintf(grdPath, sizeof grdPath, "%s/Agrd.pac", tmp);
    snprintf(saveDir, sizeof saveDir, "%s/save", tmp);
    static const char *const sysLines[] = {
        "[GAMESYSTEM]", "GAME_TITLE=VolTest", "DEF_WINDOW_WIDTH=160", "DEF_WINDOW_HEIGHT=120",
        "[SYSTEM]", "SYS_DEF_SOUND_VOLUME=50,50,50,50",
        "SYSTEM_PARTS_101=0,S_SOUND_VOLUME,SW_SLIDE,10,10,0,0,10,16,4,1,4,0,20,0,0,0,0,100,0",
    };
    size_t sysSz = 0, stSz = 0;
    u8 *sys = make_ini(sysLines, 7, &sysSz);
    RecBuf rb = {0};
    rb_add(&rb, 0x00, 0x00, "Hello", 6);
    u8 *st = finish_script(&rb, &stSz);
    PacItem srpItems[2] = {{"_system", sys, sysSz}, {"start", st, stSz}};
    CHECK(write_pac(srpPath, srpItems, 2));
    u8 emptyGrd[32] = {0};
    PacItem grdItems[1] = {{"bl", emptyGrd, sizeof emptyGrd}};
    CHECK(write_pac(grdPath, grdItems, 1));
    free(sys);
    free(st);
    VNTHConfig cfg = {.gameDir = tmp, .saveDir = saveDir, .audioRate = 44100, .startTime = 1700000000};
    char err[256];
    VNTH *v = vnth_open(&cfg, err, sizeof err);
    CHECK(v != NULL);
    if (v) {
        TH *t = (TH *)v;
        ui_open(t, UI_SYSTEM);
        vnth_mouse_move(v, 90, 35);
        vnth_mouse_button(v, VNTH_MOUSE_LEFT, true);
        vnth_frame(v, 16);
        vnth_mouse_button(v, VNTH_MOUSE_LEFT, false);
        vnth_frame(v, 16);
        CHECK(t->sysVol[0] == 50);
        CHECK(t->sysVol[1] == 80);
        CHECK(t->sysVol[2] == 50);
        CHECK(t->sysVol[3] == 50);
        vnth_close(v);
    }
    rm_tree(tmp);
}

int main(void) {
    const char *dirs[] = {TH_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", TH_FONTS_DIR);
    vnfont_init(table, dirs, 1);
    test_movie_ends();
    test_save_roundtrip();
    test_replay_depth_cleared();
    test_system_skip_and_read_color();
    test_grd_huffman_overflow();
    test_choice_leak();
    test_font_reset();
    test_backlog_max();
    test_qsave_toast_expires_on_choice();
    test_saveload_delete_no_highlight();
    test_volume_slider_no_drift();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
