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

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: s3test <scratch dir>\n"); return 2; }
    mkdir(argv[1], 0755);
    test_v_keeps_b3_save_flag(argv[1]);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
