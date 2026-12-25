#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ex.h"
#include "vnexhibit.h"

#include "hostpng.h"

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
            if (write_png(path, px, w, h, 1, 0)) printf("wrote %s\n", path);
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
                    if (!write_png(path, px, w, h, 1, 0)) { fprintf(stderr, "can't write %s\n", path); status = 1; }
                }
        } else fprintf(stderr, "unknown command %s\n", c);
    }
    if (!alive) printf("game ended: %s\n", vnexhibit_problem(n) ? vnexhibit_problem(n) : "normally");
    vnexhibit_close(n);
    return status;
}
