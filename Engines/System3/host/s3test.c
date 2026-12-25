#include "s3.h"
#include "vm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int checks, failed;

static void check(bool ok, const char *what) {
    checks++;
    if (ok) return;
    failed++;
    printf("FAIL %s\n", what);
}

static void put16(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }

static void emit_expr(u8 *code, size_t *n, u16 v) {
    if (v < 0x34) code[(*n)++] = (u8)(0x40 + v);
    else { code[(*n)++] = (u8)(v >> 8); code[(*n)++] = (u8)(v & 0xff); }
    code[(*n)++] = 0x7f;
}

static void write_adisk(const char *dir, const u8 *page0, size_t len) {
    u8 buf[256 * 4];
    memset(buf, 0, sizeof buf);
    put16(buf + 0, 2);
    put16(buf + 2, 3);
    put16(buf + 4, 4);
    buf[256 + 0] = 1;
    buf[256 + 1] = 1;
    buf[512 + 0] = 0;
    buf[512 + 1] = 0;
    memcpy(buf + 512 + 2, page0, len);
    char *path = s3_path(dir, "ADISK.DAT");
    s3_write_file(path, buf, sizeof buf);
    free(path);
}

static void test_v_keeps_b3_save_flag(const char *root) {
    char dir[512];
    snprintf(dir, sizeof dir, "%s/b3_v", root);
    mkdir(dir, 0755);
    u8 code[256];
    size_t n = 0;
    code[n++] = 'B'; code[n++] = 3;
    emit_expr(code, &n, 2);
    emit_expr(code, &n, 1);
    emit_expr(code, &n, 10);
    emit_expr(code, &n, 10);
    emit_expr(code, &n, 50);
    emit_expr(code, &n, 1);
    code[n++] = 'V';
    emit_expr(code, &n, 1);
    emit_expr(code, &n, 1);
    code[n++] = 'Y';
    emit_expr(code, &n, 255);
    emit_expr(code, &n, 0);
    write_adisk(dir, code, n);

    VNS3Config cfg = { .gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1767225600 };
    char err[256] = "";
    VNS3 *g = vns3_open(&cfg, err, sizeof err);
    check(g != NULL, "b3_v opens");
    if (!g) return;
    S3 *s = (S3 *)g;
    vns3_frame(g, 16);
    check(s->msgWin[2].save == 1, "B3 keep-background flag survives V command");
    s3_fill(s, 8, 10, 16, 16, 7);
    s3_msg_select_window(s, 2, 0, 0, 0);
    check(s->dib.p8[10 * s->dib.w + 8] == 0, "B4 clears window area");
    s3_msg_select_window(s, 2, 0, 0, 1);
    check(s->dib.p8[10 * s->dib.w + 8] == 7, "B4 restore puts back covered pixels after V command");
    vns3_close(g);
}

static void emit_var(u8 *code, size_t *n, u8 varIdx) {
    code[(*n)++] = (u8)(0x80 + varIdx);
    code[(*n)++] = 0x7f;
}

static void test_save30_palbank_roundtrip(const char *root) {
    char dir[512];
    snprintf(dir, sizeof dir, "%s/save30_pal", root);
    mkdir(dir, 0755);
    u8 code[256];
    size_t n = 0;
    code[n++] = '{';
    emit_var(code, &n, 1);
    size_t jSave = n;
    n += 2;
    code[n++] = 'L';
    emit_var(code, &n, 2);
    code[n++] = 'Y'; emit_expr(code, &n, 255); emit_expr(code, &n, 0);

    put16(code + jSave, (u16)(n + 2));
    code[n++] = 'Z'; emit_expr(code, &n, 0); emit_expr(code, &n, 2);
    code[n++] = 'Z'; emit_expr(code, &n, 1); emit_expr(code, &n, 14);
    code[n++] = 'Z'; emit_expr(code, &n, 2); emit_expr(code, &n, 13);
    code[n++] = 'Z'; emit_expr(code, &n, 3); emit_expr(code, &n, 12);
    code[n++] = 'Z'; emit_expr(code, &n, 4); emit_expr(code, &n, 1);
    code[n++] = 'Z'; emit_expr(code, &n, 5); emit_expr(code, &n, 11);
    code[n++] = 'Z'; emit_expr(code, &n, 6); emit_expr(code, &n, 3);
    code[n++] = 'Y'; emit_expr(code, &n, 25); emit_expr(code, &n, 2);
    code[n++] = 'Y'; emit_expr(code, &n, 26); emit_expr(code, &n, 3);
    code[n++] = '!'; code[n++] = 0x85; emit_expr(code, &n, 123);
    code[n++] = 'B'; code[n++] = 1;
    emit_expr(code, &n, 2); emit_expr(code, &n, 2); emit_expr(code, &n, 20);
    emit_expr(code, &n, 12); emit_expr(code, &n, 60); emit_expr(code, &n, 1);
    code[n++] = 'B'; code[n++] = 3;
    emit_expr(code, &n, 2); emit_expr(code, &n, 3); emit_expr(code, &n, 30);
    emit_expr(code, &n, 15); emit_expr(code, &n, 90); emit_expr(code, &n, 0);
    code[n++] = 'Q'; emit_expr(code, &n, 1);
    code[n++] = 'A';
    code[n++] = '{';
    emit_var(code, &n, 3);
    size_t jEnd = n;
    n += 2;
    code[n++] = 'Q'; emit_expr(code, &n, 2);
    put16(code + jEnd, (u16)(n + 2));
    code[n++] = 'Y'; emit_expr(code, &n, 255); emit_expr(code, &n, 0);
    write_adisk(dir, code, n);

    VNS3Config cfg = { .gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1767225600 };
    char err[256] = "";
    VNS3 *g = vns3_open(&cfg, err, sizeof err);
    check(g != NULL, "save30_pal opens for save");
    if (!g) return;
    vns3_frame(g, 16);
    check(((S3 *)g)->palBank == 2, "Z 0 sets palBank before save");
    vns3_close(g);

    g = vns3_open(&cfg, err, sizeof err);
    check(g != NULL, "save30_pal opens for load 1");
    if (!g) return;
    S3 *s = (S3 *)g;
    vns3_set_variable(g, 1, 1);
    vns3_set_variable(g, 2, 1);
    vns3_frame(g, 16);
    check(s->palBank == 2, "load30 restores palBank");
    check(s->msgColor == 14 && s->menuColor == 13 && s->menuFrame == 12 && s->menuBg == 1 && s->msgFrame == 11 && s->msgBg == 3, "load30 restores Z 1-6 colours");
    check(s->menuFontSize == 24 && s->fontSize == 32, "load30 restores font sizes");
    check(s3_var_get(s, 5) == 123, "load30 restores variables");
    check(s->selWin[2].x == 16 && s->selWin[2].y == 20 && s->selWin[2].save == 1, "load30 restores B1 menu window");
    check(s->msgWin[2].x == 24 && s->msgWin[2].y == 30, "load30 restores B3 msg window");
    vns3_set_variable(g, 3, 1);
    vns3_key(g, 0x0d, true);
    vns3_frame(g, 16);
    vns3_close(g);

    g = vns3_open(&cfg, err, sizeof err);
    check(g != NULL, "save30_pal opens for load 2");
    if (!g) return;
    s = (S3 *)g;
    vns3_set_variable(g, 1, 1);
    vns3_set_variable(g, 2, 2);
    vns3_frame(g, 16);
    check(s->palBank == 2, "roundtrip load restores palBank");
    check(s->msgColor == 14 && s->menuColor == 13 && s->menuFrame == 12 && s->menuBg == 1 && s->msgFrame == 11 && s->msgBg == 3, "roundtrip load restores Z 1-6");
    check(s->menuFontSize == 24 && s->fontSize == 32 && s3_var_get(s, 5) == 123, "roundtrip load restores fonts and vars");
    check(s->selWin[2].x == 16 && s->selWin[2].y == 20 && s->selWin[2].save == 1, "roundtrip load restores B1 menu window");
    check(s->msgWin[2].x == 24 && s->msgWin[2].y == 30, "roundtrip load restores B3 msg window");
    vns3_close(g);

    char *badPath = s3_path(dir, "ASLEEP_C.DAT");
    const char badData[] = "corrupt save";
    s3_write_file(badPath, badData, sizeof badData - 1);
    g = vns3_open(&cfg, err, sizeof err);
    check(g != NULL, "save30_pal opens for corrupt load");
    if (g) {
        vns3_set_variable(g, 1, 1);
        vns3_set_variable(g, 2, 3);
        vns3_frame(g, 16);
        check(s3_var_get((S3 *)g, 0) == 255, "corrupt save fails load cleanly");
        vns3_close(g);
    }
    size_t badLen = 0;
    u8 *afterBad = s3_read_file(badPath, &badLen);
    check(afterBad && badLen == sizeof badData - 1 && memcmp(afterBad, badData, badLen) == 0, "corrupt save is not overwritten");
    free(afterBad);
    free(badPath);
}

static void put32(u8 *p, u32 v) {
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

static void write_sa_ald(const char *dir, const u8 *code, size_t len) {
    u8 buf[256 * 4];
    memset(buf, 0, sizeof buf);
    buf[0] = 1;
    buf[3] = 2;
    buf[256 + 0] = 1;
    buf[256 + 1] = 1;
    buf[256 + 2] = 0;
    u8 *ent = buf + 512;
    put32(ent + 0, 32);
    put32(ent + 4, (u32)(32 + len));
    u8 *pg = ent + 32;
    put32(pg + 4, 32);
    memcpy(pg + 32, code, len);
    char *ain = s3_path(dir, "System39.ain");
    s3_write_file(ain, "", 0);
    free(ain);
    char *ald = s3_path(dir, "TestSA.ALD");
    s3_write_file(ald, buf, sizeof buf);
    free(ald);
}

static void test_num_text_wide_width(const char *root) {
    char dir[512];
    snprintf(dir, sizeof dir, "%s/num_text", root);
    mkdir(dir, 0755);
    u8 code[64];
    size_t n = 0;
    code[n++] = 'M'; code[n++] = 'H';
    emit_expr(code, &n, 1);
    emit_expr(code, &n, 20);
    emit_expr(code, &n, 5);
    code[n++] = 'A';
    write_sa_ald(dir, code, n);

    VNS3Config cfg = { .gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1767225600 };
    char err[256] = "";
    VNS3 *g = vns3_open(&cfg, err, sizeof err);
    check(g != NULL, "num_text game opens");
    if (!g) return;
    vns3_frame(g, 16);
    S3 *s = (S3 *)g;
    u8 expect[41];
    for (int i = 0; i < 19; i++) { expect[i * 2] = 0x81; expect[i * 2 + 1] = 0x40; }
    expect[38] = 0x82; expect[39] = 0x54; expect[40] = 0;
    check(s->str[1] != NULL && strlen(s->str[1]) == 40 && memcmp(s->str[1], expect, 40) == 0,
          "MH with width 20 keeps all 19 spaces and digit 5");
    vns3_close(g);
}

static void test_zoom_effect_key_color(void) {
    S3 s;
    memset(&s, 0, sizeof s);
    s3_gfx_init(&s, 16, 16, 24);
    s.pal[5][0] = 0x11; s.pal[5][1] = 0x22; s.pal[5][2] = 0x33;
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            s.dib.p32[y * 16 + x] = x == 0 ? 0x000000u : x == 1 ? 0x112233u : 0xff0000u;
            s.dib.p32[y * 16 + 8 + x] = 0x00ff00u;
        }
    }
    check(s3_effect_start(&s, 0, 0, 4, 4, 8, 0, 10, 1, 5), "zoom effect starts");
    check(s3_effect_update(&s, true), "zoom effect finishes");
    check(s.dib.p32[8] == 0x000000u, "zoom effect draws black when key is non-black");
    check(s.dib.p32[9] == 0x00ff00u, "zoom effect skips key colour");
    check(s.dib.p32[10] == 0xff0000u, "zoom effect draws non-key colour");
    s3_effect_free(&s);
    free(s.dib.p32);
}

static void test_empty_wav_no_leak(const char *root) {
    static const u8 wav[44] = {
        'R','I','F','F', 36,0,0,0, 'W','A','V','E',
        'f','m','t',' ', 16,0,0,0, 1,0, 1,0, 0x44,0xac,0,0, 0x88,0x58,1,0, 2,0, 16,0,
        'd','a','t','a', 0,0,0,0
    };
    S3 s;
    memset(&s, 0, sizeof s);
    s.gameDir = (char *)root;
    s.cfg.audioRate = 44100;
    s3_audio_init(&s);
    s3_wav_play(&s, 0, wav, sizeof wav, 1);
    check(!s3_wav_playing(&s, 0), "empty WAV does not play");
    s3_audio_free(&s);
}

static void test_short_gaiji_dat(const char *root) {
    char dir[512];
    snprintf(dir, sizeof dir, "%s/short_gaiji", root);
    mkdir(dir, 0755);
    char *path = s3_path(dir, "GAIJI.DAT");
    s3_write_file(path, "short", 5);
    free(path);
    S3 s;
    memset(&s, 0, sizeof s);
    s.gameDir = dir;
    s3_gaiji_load(&s);
    check(s.gaijiCount == 0, "short GAIJI.DAT loads 0 glyphs without aborting");
    free(s.gaiji);
}

static void test_y230_menu_clear(const char *root) {
    char dir[512];
    snprintf(dir, sizeof dir, "%s/y230", root);
    mkdir(dir, 0755);
    u8 code[64];
    size_t n = 0;
    code[n++] = 'Y'; emit_expr(code, &n, 230); emit_expr(code, &n, 0);
    code[n++] = '$';
    size_t targetAt = n;
    n += 2;
    code[n++] = ' ';
    code[n++] = '$';
    code[n++] = ']';
    put16(code + targetAt, (u16)(n + 2));
    code[n++] = 'Y'; emit_expr(code, &n, 255); emit_expr(code, &n, 0);
    write_adisk(dir, code, n);

    VNS3Config cfg = { .gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1767225600 };
    char err[256] = "";
    VNS3 *g = vns3_open(&cfg, err, sizeof err);
    check(g != NULL, "y230 game opens");
    if (!g) return;
    S3 *s = (S3 *)g;
    vns3_frame(g, 16);
    check(!s->msgClearOnSelect, "Y 230,0 disables msgClearOnSelect");
    s3_fill(s, s->msgWin[1].x, s->msgWin[1].y, 16, 16, 9);
    vns3_key(g, 0x0d, true);
    vns3_frame(g, 16);
    check(s->dib.p8[s->msgWin[1].y * s->dib.w + s->msgWin[1].x] == 9, "menu choice keeps message window when Y 230,0");
    vns3_close(g);
}

static void test_k2_held_numpad(const char *root) {
    char dir[512];
    snprintf(dir, sizeof dir, "%s/k2_numpad", root);
    mkdir(dir, 0755);
    u8 code[64];
    size_t n = 0;
    code[n++] = 'K'; code[n++] = 2;
    code[n++] = '!'; code[n++] = 0x81; emit_var(code, &n, 0);
    code[n++] = 'K'; code[n++] = 2;
    code[n++] = '!'; code[n++] = 0x82; emit_var(code, &n, 0);
    code[n++] = 'Y'; emit_expr(code, &n, 255); emit_expr(code, &n, 0);
    write_adisk(dir, code, n);

    static const int vks[4] = { 0x68, 0x62, 0x64, 0x66 };
    static const u16 bits[4] = { 1, 2, 4, 8 };
    for (int i = 0; i < 4; i++) {
        VNS3Config cfg = { .gameDir = dir, .saveDir = dir, .audioRate = 44100, .startTime = 1767225600 };
        char err[256] = "";
        VNS3 *g = vns3_open(&cfg, err, sizeof err);
        check(g != NULL, "k2_numpad opens");
        if (!g) return;
        vns3_key(g, vks[i], true);
        vns3_frame(g, 16);
        check(vns3_variable(g, 1) == bits[i] && vns3_variable(g, 2) == bits[i], "K mode 2 sees held numpad direction on repeated polls");
        vns3_close(g);
    }
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: s3test <scratch dir>\n"); return 2; }
    mkdir(argv[1], 0755);
    test_v_keeps_b3_save_flag(argv[1]);
    test_save30_palbank_roundtrip(argv[1]);
    test_num_text_wide_width(argv[1]);
    test_zoom_effect_key_color();
    test_empty_wav_no_leak(argv[1]);
    test_short_gaiji_dat(argv[1]);
    test_y230_menu_clear(argv[1]);
    test_k2_held_numpad(argv[1]);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
