#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "br.h"
#include "vnbruns.h"

static int write_png(const char *path, const uint32_t *px, int w, int h);

static float audio[2048];
static float peak;

static int step(VNBruns *n) {
    int alive = vnbruns_frame(n, 16);
    vnbruns_audio(n, audio, 705);
    for (int i = 0; i < 1410; i++) {
        float a = audio[i] < 0 ? -audio[i] : audio[i];
        if (a > peak) peak = a;
    }
    return alive;
}

static int run(VNBruns *n, int ms) {
    for (int t = 0; t < ms; t += 16)
        if (!step(n)) return 0;
    return 1;
}

static int press(VNBruns *n, int x, int y, int button) {
    vnbruns_mouse_move(n, x, y);
    int alive = run(n, 32);
    vnbruns_mouse_button(n, button, 1);
    alive = alive && run(n, 48);
    vnbruns_mouse_button(n, button, 0);
    return alive && run(n, 32);
}

static void print_state(BR *e) {
    Frame *f = e->sp ? &e->stack[e->sp - 1] : NULL;
    printf("script=%d sub=%d pc=%d sp=%d wait=%d system=%d reflag=%d frozen=%d\n", f ? f->sc->num : -1, f ? f->u->id : -1, f ? f->pc : -1, e->sp, e->wait, e->systemMode, e->reflag, e->frozen);
    for (int i = 0; i < e->layerCount; i++) {
        Layer *l = e->layers[i];
        Pic *p = l->pic >= 0 ? pic_find(e, l->pic) : NULL;
        if (p) printf("  layer %d vis %d pic %d url %d type %d a %d x %d y %d sw %d img %dx%d\n", l->no, l->visible, l->pic, p->url, p->type, l->v[LP_A], l->v[LP_IX], l->v[LP_IY], l->v[LP_SWITCH], p->img ? p->img->w : -1, p->img ? p->img->h : -1);
    }
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: brrun <game> <saves> <out> [commands]\n");
        return 2;
    }
    char log[1024];
    snprintf(log, sizeof log, "%s/brrun.log", argv[3]);
    VNBrunsConfig cfg = {.gameDir = argv[1], .saveDir = argv[2], .logPath = log, .audioRate = 44100, .startTime = 1700000000};
    char err[512];
    VNBruns *n = vnbruns_open(&cfg, err, sizeof err);
    if (!n) {
        fprintf(stderr, "open failed: %s\n", err);
        return 1;
    }
    int alive = 1, status = 0;
    for (int i = 4; i < argc && alive; i++) {
        const char *c = argv[i];
        int x, y, k;
        if (sscanf(c, "wait:%d", &k) == 1) alive = run(n, k);
        else if (sscanf(c, "click:%d,%d", &x, &y) == 2) alive = press(n, x, y, VNBRUNS_MOUSE_LEFT);
        else if (sscanf(c, "rclick:%d,%d", &x, &y) == 2) alive = press(n, x, y, VNBRUNS_MOUSE_RIGHT);
        else if (sscanf(c, "move:%d,%d", &x, &y) == 2) {
            vnbruns_mouse_move(n, x, y);
            alive = run(n, 32);
        } else if (sscanf(c, "key:%i", &k) == 1) {
            vnbruns_key(n, k, 1);
            alive = run(n, 48);
            vnbruns_key(n, k, 0);
            alive = alive && run(n, 32);
        } else if (!strcmp(c, "state")) print_state((BR *)n);
        else if (sscanf(c, "skip:%d", &k) == 1) {
            vnbruns_key(n, 0x11, 1);
            alive = run(n, k);
            vnbruns_key(n, 0x11, 0);
        } else if (sscanf(c, "clicks:%d,%d", &x, &y) == 2) {
            for (int i = 0; i < x && alive; i++) alive = press(n, 640, 360, VNBRUNS_MOUSE_LEFT) && run(n, y);
        } else if (sscanf(c, "monkey:%d,%d", &x, &y) == 2) {
            unsigned r = (unsigned)y;
            for (int i = 0; i < x && alive; i++) {
                r = r * 1103515245u + 12345u;
                int mx = (int)(r >> 8) % 1280;
                r = r * 1103515245u + 12345u;
                int my = (int)(r >> 8) % 720;
                r = r * 1103515245u + 12345u;
                int kind = (int)(r >> 8) % 20;
                if (kind == 0) alive = press(n, mx, my, VNBRUNS_MOUSE_RIGHT);
                else alive = press(n, mx, my, VNBRUNS_MOUSE_LEFT);
                alive = alive && run(n, 250);
                if (i % 200 == 199) {
                    char path[1024];
                    int w, h;
                    const uint32_t *px = vnbruns_pixels(n, &w, &h);
                    snprintf(path, sizeof path, "%s/m%05d.png", argv[3], i);
                    if (!write_png(path, px, w, h)) { fprintf(stderr, "can't write %s\n", path); status = 1; }
                    print_state((BR *)n);
                }
            }
        } else if (sscanf(c, "jump:%d", &k) == 1) {
            BR *e = (BR *)n;
            e->wait = W_NONE;
            vm_jump(e, k);
            alive = run(n, 100);
        } else if (sscanf(c, "wheel:%d", &k) == 1) {
            vnbruns_wheel(n, k);
            alive = run(n, 64);
        } else if (!strcmp(c, "peak")) {
            printf("audio peak %.3f\n", peak);
            peak = 0;
        }
        else if (!strncmp(c, "shot:", 5)) {
            int w, h;
            const uint32_t *px = vnbruns_pixels(n, &w, &h);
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
                    const uint32_t *px = vnbruns_pixels(n, &w, &h);
                    char path[1024];
                    snprintf(path, sizeof path, "%s/s%03d.png", argv[3], s);
                    if (!write_png(path, px, w, h)) { fprintf(stderr, "can't write %s\n", path); status = 1; }
                }
        } else fprintf(stderr, "unknown command %s\n", c);
    }
    if (!alive) printf("game ended: %s\n", vnbruns_problem(n) ? vnbruns_problem(n) : "normally");
    vnbruns_close(n);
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
