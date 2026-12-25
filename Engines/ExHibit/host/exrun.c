#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ex.h"
#include "vnexhibit.h"

static int write_png(const char *path, const uint32_t *px, int w, int h);

static float audio[2048];

static int step(VNExHibit *n) {
    int alive = vnexhibit_frame(n, 16);
    vnexhibit_audio(n, audio, 705);
    return alive;
}

static int run(VNExHibit *n, int ms) {
    for (int t = 0; t < ms; t += 16)
        if (!step(n)) return 0;
    return 1;
}

static int press(VNExHibit *n, int x, int y, int button) {
    vnexhibit_mouse_move(n, x, y);
    int alive = run(n, 32);
    vnexhibit_mouse_button(n, button, 1);
    alive = alive && run(n, 48);
    vnexhibit_mouse_button(n, button, 0);
    return alive && run(n, 32);
}

static void print_state(EX *e) {
    printf("script=%s pc=%d wait=%d sp=%d view=%d result=%d text=%d cg=%d focus=%d bubbles=%d bubbleMode=%d\n", e->sc ? e->sc->name : "-", e->pc, e->wait, e->sp, e->view.shown, e->view.result, e->msg.textId, e->cgId, e->focus, e->msg.bubbleCount, e->msg.bubbleMode);
    for (int i = 0; i < EX_BILLBOARDS; i++)
        if (e->bb[i].used) printf("  bb %d kind %d a %.0f y %d\n", e->bb[i].id, e->bb[i].kind, e->bb[i].a, e->bb[i].y);
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: exrun <game> <saves> <out> [commands]\n");
        return 2;
    }
    char log[1024];
    snprintf(log, sizeof log, "%s/exrun.log", argv[3]);
    VNExHibitConfig cfg = {.gameDir = argv[1], .saveDir = argv[2], .cacheDir = argv[2], .logPath = log, .audioRate = 44100, .startTime = 1700000000};
    char err[512];
    VNExHibit *n = vnexhibit_open(&cfg, err, sizeof err);
    if (!n) {
        fprintf(stderr, "open failed: %s\n", err);
        return 1;
    }
    int alive = 1, status = 0;
    for (int i = 4; i < argc && alive; i++) {
        const char *c = argv[i];
        int x, y, k;
        if (sscanf(c, "wait:%d", &k) == 1) alive = run(n, k);
        else if (sscanf(c, "skipto:%d", &k) == 1) {
            EX *e = (EX *)n;
            e->skipping = true;
            for (int guard = 0; guard < 200000 && alive && e->msg.textId != k && !e->view.active && !e->extra; guard++) alive = run(n, 16);
            e->skipping = false;
            alive = alive && run(n, 1000);
        } else if (sscanf(c, "upto:%d", &k) == 1) {
            EX *e = (EX *)n;
            for (int guard = 0; guard < 4000 && alive && e->msg.textId != k; guard++) {
                alive = press(n, 900, 500, VNEXHIBIT_MOUSE_LEFT);
                for (int t = 0; t < 60 && alive && e->wait != W_TEXT; t++) alive = run(n, 16);
            }
            alive = alive && run(n, 2000);
        } else if (sscanf(c, "click:%d,%d", &x, &y) == 2) alive = press(n, x, y, VNEXHIBIT_MOUSE_LEFT);
        else if (sscanf(c, "rclick:%d,%d", &x, &y) == 2) alive = press(n, x, y, VNEXHIBIT_MOUSE_RIGHT);
        else if (sscanf(c, "move:%d,%d", &x, &y) == 2) {
            vnexhibit_mouse_move(n, x, y);
            alive = run(n, 32);
        } else if (sscanf(c, "key:%i", &k) == 1) {
            vnexhibit_key(n, k, 1);
            alive = run(n, 48);
            vnexhibit_key(n, k, 0);
            alive = alive && run(n, 32);
        } else if (!strcmp(c, "state")) print_state((EX *)n);
        else if (!strncmp(c, "shot:", 5)) {
            int w, h;
            const uint32_t *px = vnexhibit_pixels(n, &w, &h);
            char path[1024];
            snprintf(path, sizeof path, "%s/%s.png", argv[3], c + 5);
            if (write_png(path, px, w, h)) printf("wrote %s\n", path);
            else { fprintf(stderr, "can't write %s\n", path); status = 1; }
        } else if (!strncmp(c, "shots:", 6)) {
            int every, count;
            if (sscanf(c + 6, "%d,%d", &every, &count) == 2)
                for (int s = 0; s < count && alive; s++) {
                    alive = run(n, every);
                    int w, h;
                    const uint32_t *px = vnexhibit_pixels(n, &w, &h);
                    char path[1024];
                    snprintf(path, sizeof path, "%s/s%03d.png", argv[3], s);
                    if (!write_png(path, px, w, h)) { fprintf(stderr, "can't write %s\n", path); status = 1; }
                }
        } else fprintf(stderr, "unknown command %s\n", c);
    }
    if (!alive) printf("game ended: %s\n", vnexhibit_problem(n) ? vnexhibit_problem(n) : "normally");
    vnexhibit_close(n);
    return status;
}

static unsigned crc_table[256];
static unsigned crc(const unsigned char *b, size_t n, unsigned c) {
    if (!crc_table[1])
        for (unsigned i = 0; i < 256; i++) {
            unsigned v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xedb88320u ^ (v >> 1) : v >> 1;
            crc_table[i] = v;
        }
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ b[i]) & 0xff] ^ (c >> 8);
    return c;
}
static void be32(unsigned char *p, unsigned v) {
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}
static void chunk(FILE *f, const char *type, const unsigned char *data, size_t n) {
    unsigned char h[8];
    be32(h, (unsigned)n);
    memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    unsigned c = crc((const unsigned char *)type, 4, 0xffffffffu);
    c = crc(data, n, c) ^ 0xffffffffu;
    be32(h, c);
    fwrite(h, 1, 4, f);
}
static int write_png(const char *path, const uint32_t *px, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    unsigned char ihdr[13];
    be32(ihdr, w);
    be32(ihdr + 4, h);
    ihdr[8] = 8;
    ihdr[9] = 2;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    size_t row = (size_t)w * 3 + 1, raw = row * h;
    unsigned char *r = malloc(raw);
    for (int y = 0; y < h; y++) {
        r[y * row] = 0;
        for (int x = 0; x < w; x++) {
            uint32_t p = px[y * w + x];
            r[y * row + 1 + x * 3] = p & 0xff;
            r[y * row + 2 + x * 3] = p >> 8 & 0xff;
            r[y * row + 3 + x * 3] = p >> 16 & 0xff;
        }
    }
    size_t blocks = (raw + 65534) / 65535;
    unsigned char *z = malloc(raw + blocks * 5 + 6);
    size_t zn = 0;
    z[zn++] = 0x78;
    z[zn++] = 0x01;
    unsigned a = 1, b = 0;
    for (size_t i = 0; i < raw; i++) {
        a = (a + r[i]) % 65521;
        b = (b + a) % 65521;
    }
    for (size_t off = 0; off < raw; off += 65535) {
        size_t len = raw - off < 65535 ? raw - off : 65535;
        z[zn++] = off + len >= raw;
        z[zn++] = len & 0xff;
        z[zn++] = len >> 8;
        z[zn++] = ~len & 0xff;
        z[zn++] = (~len >> 8) & 0xff;
        memcpy(z + zn, r + off, len);
        zn += len;
    }
    be32(z + zn, b << 16 | a);
    zn += 4;
    chunk(f, "IDAT", z, zn);
    chunk(f, "IEND", NULL, 0);
    free(z);
    free(r);
    int ok = !ferror(f);
    return fclose(f) == 0 && ok;
}
