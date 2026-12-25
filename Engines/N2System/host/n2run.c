// Runs an N2System game headless with scripted input and writes frames as PNG files.
//
//   n2run <game dir> <save dir> <out dir> [commands...]
//
// Commands run in order: "wait:MS" runs the game for MS milliseconds, "click:X,Y" clicks the left button there,
// "rclick:X,Y" the right one, "key:VK" presses a Windows virtual key (hex with 0x), "shot:NAME" writes NAME.png,
// "move:X,Y" moves the pointer, "wheel:N" turns the wheel, "clicks:N,MS" clicks at the pointer N times MS apart.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "n2.h"
#include "vnfont.h"
#include "vnn2.h"

#include "hostpng.h"
#include "hostwav.h"

static HostWav wav;
static float audio[2048];

static int step(VNN2 *n) {
    if (n->movie) usleep(16000);
    int alive = vnn2_frame(n, 16);
    vnn2_audio(n, audio, 705);
    hostwav_write(&wav, audio, 705);
    return alive;
}

static int run(VNN2 *n, int ms) {
    for (int t = 0; t < ms; t += 16)
        if (!step(n)) return 0;
    return 1;
}

static void dump(FILE *f, Obj *o, int depth) {
    for (int i = 0; i < o->childCount; i++) {
        Obj *c = o->children[i];
        fprintf(f, "%*s%s kind=%d prio=%d xy=%.0f,%.0f wh=%d,%d op=%.0f img=%s ms=%d%s\n", depth * 2, "", c->name, c->kind,
                c->prio, c->x, c->y, c->w, c->h, c->opacity, c->image ? "y" : "n", c->mouseState,
                c->disused ? " disused" : "");
        dump(f, c, depth + 1);
    }
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: n2run <game> <saves> <out> [commands]\n");
        return 2;
    }
    const char *dirs[] = {N2_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", N2_FONTS_DIR);
    vnfont_init(table, dirs, 1);
    char log[1024];
    snprintf(log, sizeof log, "%s/n2run.log", argv[3]);
    VNN2Config cfg = {.gameDir = argv[1], .saveDir = argv[2], .logPath = log, .audioRate = 44100,
                      .startTime = 1700000000};
    char err[512];
    VNN2 *n = vnn2_open(&cfg, err, sizeof err);
    if (!n) {
        fprintf(stderr, "open failed: %s\n", err);
        return 1;
    }
    char wavPath[1024];
    snprintf(wavPath, sizeof wavPath, "%s/audio.wav", argv[3]);
    hostwav_open(&wav, wavPath);
    int alive = 1;
    for (int i = 4; i < argc && alive; i++) {
        const char *c = argv[i];
        int x, y, k;
        if (sscanf(c, "wait:%d", &k) == 1) {
            for (int t = 0; t < k && alive; t += 16) alive = step(n);
        } else if (sscanf(c, "click:%d,%d", &x, &y) == 2) {
            vnn2_mouse_move(n, x, y);
            alive = run(n, 32);
            vnn2_mouse_button(n, VNN2_MOUSE_LEFT, 1);
            alive = alive && run(n, 48);
            vnn2_mouse_button(n, VNN2_MOUSE_LEFT, 0);
            alive = alive && run(n, 32);
        } else if (sscanf(c, "tap:%d,%d", &x, &y) == 2) {
            vnn2_mouse_move(n, x, y);
            vnn2_mouse_button(n, VNN2_MOUSE_LEFT, 1);
            vnn2_mouse_button(n, VNN2_MOUSE_LEFT, 0);
            alive = run(n, 64);
        } else if (sscanf(c, "rclick:%d,%d", &x, &y) == 2) {
            vnn2_mouse_move(n, x, y);
            vnn2_mouse_button(n, VNN2_MOUSE_RIGHT, 1);
            alive = run(n, 48);
            vnn2_mouse_button(n, VNN2_MOUSE_RIGHT, 0);
            alive = alive && run(n, 32);
        } else if (sscanf(c, "move:%d,%d", &x, &y) == 2) {
            vnn2_mouse_move(n, x, y);
            alive = run(n, 32);
        } else if (sscanf(c, "clicks:%d,%d", &k, &x) == 2) {
            for (int j = 0; j < k && alive; j++) {
                vnn2_mouse_button(n, VNN2_MOUSE_LEFT, 1);
                alive = run(n, 32);
                vnn2_mouse_button(n, VNN2_MOUSE_LEFT, 0);
                alive = alive && run(n, x);
            }
        } else if (sscanf(c, "key:%i", &k) == 1) {
            vnn2_key(n, k, 1);
            alive = run(n, 48);
            vnn2_key(n, k, 0);
            alive = alive && run(n, 32);
        } else if (sscanf(c, "wheel:%d", &k) == 1) {
            vnn2_wheel(n, k);
            alive = run(n, 32);
        } else if (strncmp(c, "set:", 4) == 0 && strchr(c, '=')) {
            const char *eq = strchr(c, '=');
            char name[256];
            snprintf(name, sizeof name, "%.*s", (int)(eq - c - 4), c + 4);
            Value v = v_num(atof(eq + 1));
            var_set(n, name, &v);
        } else if (strncmp(c, "print:", 6) == 0) {
            Value *v = var_get(n, c + 6);
            char tmp[256];
            printf("%s = %s\n", c + 6, v ? v_tostr(v, tmp, sizeof tmp) : "(unset)");
        } else if (strncmp(c, "tree:", 5) == 0) {
            char path[1024];
            snprintf(path, sizeof path, "%s/%s.txt", argv[3], c + 5);
            FILE *f = fopen(path, "w");
            if (f) {
                dump(f, &n->root, 0);
                fprintf(f, "-- system\n");
                dump(f, &n->sysRoot, 0);
                fclose(f);
            }
        } else if (strncmp(c, "shot:", 5) == 0) {
            int w, h;
            const uint32_t *px = vnn2_pixels(n, &w, &h);
            char path[1024];
            snprintf(path, sizeof path, "%s/%s.png", argv[3], c + 5);
            write_png(path, px, w, h, 1, 0);
            printf("wrote %s\n", path);
        }
    }
    if (!alive) printf("game ended: %s\n", vnn2_problem(n) ? vnn2_problem(n) : "normally");
    vnn2_close(n);
    hostwav_close(&wav);
    return 0;
}
