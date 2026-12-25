#include "ikura.h"
#include "vnfont.h"

#undef NDEBUG
#include <assert.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

static void rm_tree(const char *path) {
    DIR *d = opendir(path);
    if (!d) {
        unlink(path);
        return;
    }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        char sub[512];
        snprintf(sub, sizeof sub, "%s/%s", path, de->d_name);
        rm_tree(sub);
    }
    closedir(d);
    rmdir(path);
}

static void make_dir(char *out, size_t cap) {
    snprintf(out, cap, "/tmp/ikura-test-XXXXXX");
    assert(mkdtemp(out) != NULL);
}

static void write_bytes(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(data, 1, n, f) == n);
    assert(fclose(f) == 0);
}

static void copy_file(const char *src, const char *dst) {
    size_t n = 0;
    u8 *d = ik_read_file(src, &n);
    assert(d != NULL && n > 0);
    write_bytes(dst, d, n);
    free(d);
}

typedef struct MpxFile {
    const char *name;
    const u8 *data;
    size_t size;
} MpxFile;

static void write_archive(const char *path, const char *tag, const MpxFile *files, int count) {
    u32 start = (u32)(0x20 + count * 0x14);
    size_t bodySize = 0;
    for (int i = 0; i < count; i++) bodySize += files[i].size;
    u8 *out = ik_alloc(start + bodySize);
    memcpy(out, "SM2MPX10", 8);
    wr32(out + 8, (u32)count);
    wr32(out + 12, start);
    memcpy(out + 16, tag, strnlen(tag, 12));
    wr32(out + 28, 0x20);
    u32 off = start;
    for (int i = 0; i < count; i++) {
        u8 *ent = out + 0x20 + i * 0x14;
        memcpy(ent, files[i].name, strnlen(files[i].name, 12));
        wr32(ent + 12, off);
        wr32(ent + 16, (u32)files[i].size);
        memcpy(out + off, files[i].data, files[i].size);
        off += (u32)files[i].size;
    }
    write_bytes(path, out, start + bodySize);
    free(out);
}

typedef struct ScrBuf {
    u8 *code;
    size_t len, cap;
} ScrBuf;

static void scr_op(ScrBuf *b, u16 op, const void *args, size_t argLen) {
    size_t need = b->len + 4 + argLen;
    if (need > b->cap) {
        b->cap = need * 2 + 128;
        b->code = ik_realloc(b->code, b->cap);
    }
    wr16(b->code + b->len, op);
    wr16(b->code + b->len + 2, (u16)(4 + argLen));
    if (argLen) memcpy(b->code + b->len + 4, args, argLen);
    b->len += 4 + argLen;
}

static u8 *scr_finish(ScrBuf *b, const u32 *labels, int labelCount, size_t *outSize) {
    size_t tabSize = (size_t)labelCount * 4;
    size_t total = 16 + tabSize + b->len;
    u8 *out = ik_alloc(total);
    wr32(out, (u32)tabSize);
    wr32(out + 4, (u32)b->len);
    for (int i = 0; i < labelCount; i++) wr32(out + 16 + i * 4, labels[i]);
    if (b->len) memcpy(out + 16 + tabSize, b->code, b->len);
    free(b->code);
    b->code = NULL;
    b->len = b->cap = 0;
    *outSize = total;
    return out;
}

static void scr_u16(ScrBuf *b, u16 op, u16 v) {
    u8 a[2];
    wr16(a, v);
    scr_op(b, op, a, 2);
}

static void scr_u32(ScrBuf *b, u16 op, u32 v) {
    u8 a[4];
    wr32(a, v);
    scr_op(b, op, a, 4);
}

static void make_minimal_game(const char *dir, const u8 *startSnr, size_t startLen) {
    char p[512];
    MpxFile snr[] = {{"START.SNR", startSnr, startLen}};
    u8 blank = 0;
    MpxFile grp[] = {{"BLANK.GGP", &blank, 1}};
    snprintf(p, sizeof p, "%s/SNR", dir);
    write_archive(p, "SNR", snr, 1);
    snprintf(p, sizeof p, "%s/GRP", dir);
    write_archive(p, "GRP", grp, 1);
}

static void test_short_sound_movie_ends(void) {
    char game[256], save[256], mov[320];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);

    ScrBuf sb = {0};
    scr_u16(&sb, 0x0100, 14);
    scr_u16(&sb, 0x0200, 29);
    scr_u16(&sb, 0x0300, 640);
    scr_u16(&sb, 0x0400, 512);
    scr_u32(&sb, 0x0700, 80);
    scr_op(&sb, 0x0706, NULL, 0);
    size_t startLen = 0;
    u8 *start = scr_finish(&sb, NULL, 0, &startLen);
    make_minimal_game(game, start, startLen);
    free(start);

    snprintf(mov, sizeof mov, "%s/RED.MPG", game);
    copy_file(IK_TEST_DATA "/red-tone-mp3-mono.mpg", mov);

    VNIkuraConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100};
    char err[256] = "";
    VNIkura *v = vnikura_open(&cfg, err, sizeof err);
    if (!v) fprintf(stderr, "vnikura_open failed: %s\n", err);
    assert(v != NULL);
    IK *t = (IK *)v;
    assert(movie_play(t, "RED.MPG", 0, 0, 800, 600, false));
    t->wait = W_MOVIE;

    float pcm[1024 * 2];
    bool ended = false;
    for (int i = 0; i < 300; i++) {
        vnikura_audio(v, pcm, 1024);
        assert(vnikura_frame(v, 20));
        if (!t->movie) {
            ended = true;
            break;
        }
        usleep(2000);
    }
    assert(ended);
    assert(t->wait != W_MOVIE);

    vnikura_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void scr_add_raidy2_sizes(ScrBuf *sb) {
    scr_u16(sb, 0x0300, 900);
    scr_u16(sb, 0x0400, 512);
    u8 am[12];
    wr32(am, 40);
    wr32(am + 4, 40);
    wr32(am + 8, 14);
    scr_op(sb, 0x0c00, am, sizeof am);
    scr_u16(sb, 0x0100, 27);
    scr_u16(sb, 0x0200, 45);
    scr_u32(sb, 0x0700, 80);
}

static void scr_open_save(ScrBuf *sb, const char *name, u32 slots) {
    u8 a[16] = {0};
    memcpy(a, name, strnlen(name, 12));
    wr32(a + 12, slots);
    scr_op(sb, 0x0a00, a, sizeof a);
}

static void test_raidy2_fresh_save_and_damaged_backup(void) {
    char game[256], save[256], log[300], sav[300], bak[320];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);

    ScrBuf sb = {0};
    scr_add_raidy2_sizes(&sb);
    scr_open_save(&sb, "RAIDY2R.SAV", 50);
    scr_op(&sb, 0x0a02, NULL, 0);
    scr_op(&sb, 0x0a04, NULL, 0);
    scr_op(&sb, 0x0a0b, NULL, 0);
    scr_op(&sb, 0x0706, NULL, 0);
    size_t startLen = 0;
    u8 *start = scr_finish(&sb, NULL, 0, &startLen);
    make_minimal_game(game, start, startLen);
    free(start);

    snprintf(log, sizeof log, "%s/log.txt", save);
    snprintf(sav, sizeof sav, "%s/RAIDY2R.SAV", save);
    write_bytes(sav, "short-bad", 9);

    VNIkuraConfig cfg = {.gameDir = game, .saveDir = save, .logPath = log, .audioRate = 44100};
    char err[256] = "";
    VNIkura *v = vnikura_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IK *t = (IK *)v;
    assert(vnikura_frame(v, 20));

    snprintf(bak, sizeof bak, "%s/RAIDY2R.SAV.damaged", save);
    size_t bn = 0;
    u8 *b = ik_read_file(bak, &bn);
    assert(b != NULL && bn == 9 && memcmp(b, "short-bad", 9) == 0);
    free(b);

    size_t ln = 0;
    u8 *lg = ik_read_file(log, &ln);
    assert(lg != NULL && strstr((const char *)lg, "damaged") != NULL);
    free(lg);

    assert(t->save.read != NULL && t->save.readUnits == 200);
    t->settings[6] = 91;
    t->flags[64] = 0x5a;
    t->flags[88] = 0xa5;
    t->vars[400] = 12345;
    t->vars[421] = -77;
    assert(save_read_mark(t, 5, 42));
    assert(save_exec(t, 0x0a01, NULL, 0));
    u8 gargs[16];
    wr32(gargs, 512);
    wr32(gargs + 4, 200);
    wr32(gargs + 8, 400);
    wr32(gargs + 12, 22);
    assert(save_exec(t, 0x0a03, gargs, sizeof gargs));
    assert(save_exec(t, 0x0a0a, NULL, 0));
    vnikura_close(v);

    for (int pass = 0; pass < 2; pass++) {
        VNIkura *v2 = vnikura_open(&cfg, err, sizeof err);
        assert(v2 != NULL);
        IK *t2 = (IK *)v2;
        assert(vnikura_frame(v2, 20));
        assert(t2->settings[6] == 91);
        assert(t2->flags[64] == 0x5a && t2->flags[88] == 0xa5);
        assert(t2->vars[400] == 12345 && t2->vars[421] == -77);
        assert(t2->save.read != NULL && t2->save.readUnits == 200);
        assert((t2->save.read[5 * 128 + (42 >> 3)] & (0x80 >> (42 & 7))) != 0);
        if (pass == 0) {
            assert(save_exec(t2, 0x0a01, NULL, 0));
            assert(save_exec(t2, 0x0a03, gargs, sizeof gargs));
            t2->save.readDirty = true;
            assert(save_exec(t2, 0x0a0a, NULL, 0));
        }
        vnikura_close(v2);
    }

    rm_tree(game);
    rm_tree(save);
}

static size_t file_size_of(const char *path) {
    struct stat st;
    assert(stat(path, &st) == 0);
    return (size_t)st.st_size;
}

static void test_save_slot_compacts_on_resize(void) {
    char game[256], save[256], sav[300], p[512];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);

    ScrBuf sb = {0};
    scr_u16(&sb, 0x0100, 14);
    scr_u16(&sb, 0x0200, 29);
    scr_u16(&sb, 0x0300, 640);
    scr_u16(&sb, 0x0400, 512);
    scr_u32(&sb, 0x0700, 80);
    scr_open_save(&sb, "TEST.SAV", 50);
    scr_op(&sb, 0x0706, NULL, 0);
    size_t startLen = 0;
    u8 *start = scr_finish(&sb, NULL, 0, &startLen);

    ScrBuf lb = {0};
    scr_op(&lb, 0x0003, NULL, 0);
    size_t loadLen = 0;
    u8 *loadSnr = scr_finish(&lb, NULL, 0, &loadLen);

    MpxFile snr[] = {{"START.SNR", start, startLen}, {"LOAD.SNR", loadSnr, loadLen}};
    u8 blank = 0;
    MpxFile grp[] = {{"BLANK.GGP", &blank, 1}};
    snprintf(p, sizeof p, "%s/SNR", game);
    write_archive(p, "SNR", snr, 2);
    snprintf(p, sizeof p, "%s/GRP", game);
    write_archive(p, "GRP", grp, 1);
    free(start);
    free(loadSnr);

    VNIkuraConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100};
    char err[256] = "";
    VNIkura *v = vnikura_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IK *t = (IK *)v;
    assert(vnikura_frame(v, 20));
    t->resumeSc = t->sc;
    t->resumeLabel = 0;

    u8 slot0[4], slot1[4];
    wr32(slot0, 0);
    wr32(slot1, 1);

    t->vars[10] = 42;
    t->flags[2] = 0x3c;
    t->save.haveSnap = false;
    assert(save_exec(t, 0x0a06, slot1, 4));

    t->vars[10] = 77;
    t->flags[2] = 0x11;
    t->save.haveSnap = false;
    assert(save_exec(t, 0x0a06, slot0, 4));
    snprintf(sav, sizeof sav, "%s/TEST.SAV", save);
    size_t baseSize = file_size_of(sav);

    for (int round = 0; round < 4; round++) {
        for (int b = 0; b < 5; b++) {
            t->buttons[b].made = true;
            t->buttons[b].type = 1;
            t->buttons[b].x = 10 * b;
            t->buttons[b].y = 20;
            t->buttons[b].w = 30;
            t->buttons[b].h = 40;
            t->buttons[b].mode = 1;
        }
        t->vars[10] = 99;
        t->save.haveSnap = false;
        assert(save_exec(t, 0x0a06, slot0, 4));

        for (int b = 0; b < 5; b++) memset(&t->buttons[b], 0, sizeof(Button));
        t->vars[10] = 77;
        t->save.haveSnap = false;
        assert(save_exec(t, 0x0a06, slot0, 4));
    }
    size_t finalSize = file_size_of(sav);
    assert(finalSize == baseSize);

    for (int pass = 0; pass < 2; pass++) {
        t->vars[10] = 0;
        t->flags[2] = 0;
        assert(save_exec(t, 0x0a07, slot1, 4));
        assert(t->vars[10] == 42 && t->flags[2] == 0x3c);
        if (pass == 0) {
            t->save.haveSnap = false;
            assert(save_exec(t, 0x0a06, slot1, 4));
        }
        t->vars[10] = 0;
        t->flags[2] = 0;
        assert(save_exec(t, 0x0a07, slot0, 4));
        assert(t->vars[10] == 77 && t->flags[2] == 0x11);
    }

    vnikura_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_damaged_slot_offset_wrap_rejected(void) {
    char game[256], save[256], sav[300];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);

    ScrBuf sb = {0};
    scr_u16(&sb, 0x0100, 14);
    scr_u16(&sb, 0x0200, 29);
    scr_u16(&sb, 0x0300, 640);
    scr_u16(&sb, 0x0400, 512);
    scr_u32(&sb, 0x0700, 80);
    scr_u16(&sb, 0x0909, 32);
    scr_open_save(&sb, "TEST.SAV", 50);
    scr_op(&sb, 0x0706, NULL, 0);
    size_t startLen = 0;
    u8 *start = scr_finish(&sb, NULL, 0, &startLen);
    make_minimal_game(game, start, startLen);
    free(start);

    u8 bad[0x500] = {0};
    wr32(bad, 50);
    wr32(bad + 4, 0xffffffc0u);
    wr32(bad + 8, 0xdc);
    wr32(bad + 12, 0x114);
    wr32(bad + 0x14, 0xffff9100u);
    wr32(bad + 0x18, 0x400);
    wr32(bad + 0x400, 0xfffffc00u);
    snprintf(sav, sizeof sav, "%s/TEST.SAV", save);
    write_bytes(sav, bad, sizeof bad);

    VNIkuraConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100};
    char err[256] = "";
    VNIkura *v = vnikura_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IK *t = (IK *)v;
    assert(vnikura_frame(v, 20));

    u8 infoArgs[24];
    wr32(infoArgs, 0);
    wr32(infoArgs + 4, 2);
    wr32(infoArgs + 8, (u32)-1);
    wr32(infoArgs + 12, 0);
    wr32(infoArgs + 16, 4);
    wr32(infoArgs + 20, 10);
    assert(save_exec(t, 0x0a08, infoArgs, sizeof infoArgs));
    assert((t->flags[10 >> 3] & (1 << (10 & 7))) == 0);
    assert((t->flags[11 >> 3] & (1 << (11 & 7))) == 0);

    u8 s0[4], s1[4];
    wr32(s0, 0);
    wr32(s1, 1);
    assert(save_exec(t, 0x0a07, s0, 4));
    assert(save_exec(t, 0x0a07, s1, 4));
    assert(save_exec(t, 0x0a02, NULL, 0));

    vnikura_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_save_name_bounded_to_12_bytes(void) {
    char game[256], save[256], expect[300];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);

    ScrBuf sb = {0};
    scr_u16(&sb, 0x0100, 14);
    scr_u16(&sb, 0x0200, 29);
    scr_u16(&sb, 0x0300, 640);
    scr_u16(&sb, 0x0400, 512);
    scr_u32(&sb, 0x0700, 80);
    scr_open_save(&sb, "SAVEGAME.SAV", 50);
    scr_op(&sb, 0x0706, NULL, 0);
    size_t startLen = 0;
    u8 *start = scr_finish(&sb, NULL, 0, &startLen);
    make_minimal_game(game, start, startLen);
    free(start);

    VNIkuraConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100};
    char err[256] = "";
    VNIkura *v = vnikura_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IK *t = (IK *)v;
    assert(vnikura_frame(v, 20));
    snprintf(expect, sizeof expect, "%s/SAVEGAME.SAV", save);
    assert(t->save.path != NULL && strcmp(t->save.path, expect) == 0);
    assert(t->save.slots == 50);

    vnikura_close(v);
    rm_tree(game);
    rm_tree(save);
}

int main(void) {
    const char *dirs[] = {IK_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", IK_FONTS_DIR);
    vnfont_init(table, dirs, 1);
    test_short_sound_movie_ends();
    test_raidy2_fresh_save_and_damaged_backup();
    test_save_slot_compacts_on_resize();
    test_damaged_slot_offset_wrap_rejected();
    test_save_name_bounded_to_12_bytes();
    printf("ikura_test ok\n");
    return 0;
}
