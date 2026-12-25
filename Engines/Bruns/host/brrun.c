#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "br.h"
#include "vnbruns.h"

#include "hostpng.h"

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
                    if (!write_png(path, px, w, h, 1, 0)) { fprintf(stderr, "can't write %s\n", path); status = 1; }
                    print_state((BR *)n);
                }
            }
        } else if (sscanf(c, "jump:%d", &k) == 1) {
            BR *e = (BR *)n;
            e->wait = W_NONE;
            vm_start(e, k);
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
            if (write_png(path, px, w, h, 1, 0)) printf("wrote %s\n", path);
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
                    if (!write_png(path, px, w, h, 1, 0)) { fprintf(stderr, "can't write %s\n", path); status = 1; }
                }
        } else fprintf(stderr, "unknown command %s\n", c);
    }
    if (!alive) printf("game ended: %s\n", vnbruns_problem(n) ? vnbruns_problem(n) : "normally");
    vnbruns_close(n);
    return status;
}
