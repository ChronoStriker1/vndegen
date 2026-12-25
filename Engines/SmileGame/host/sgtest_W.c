#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sg.h"

static int failures, checks;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(cond)) {                                                                                                 \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond);                                                 \
        }                                                                                                              \
    } while (0)

enum { VK_UP = 0x26, VK_OK = 0x0d };

static void run(SG *g, int ms) {
    for (int t = 0; t < ms; t += 16) vnsmilegame_frame((VNSmileGame *)g, 16);
}

static void press(SG *g, int vk) {
    vnsmilegame_key((VNSmileGame *)g, vk, true);
    run(g, 48);
    vnsmilegame_key((VNSmileGame *)g, vk, false);
    run(g, 32);
}

static SG *new_game(const char *dir) {
    VNSmileGameConfig cfg = {.gameDir = dir, .saveDir = "/nonexistent-sgtest-w", .audioRate = 44100};
    char err[512];
    SG *g = (SG *)vnsmilegame_open(&cfg, err, sizeof err);
    CHECK(g != NULL);
    if (!g) {
        fprintf(stderr, "open %s: %s\n", dir, err);
        return NULL;
    }
    run(g, 16);
    if (g->titleCursor == 1) press(g, VK_UP);
    press(g, VK_OK);
    run(g, 200);
    interp_free(&g->interp);
    return g;
}

static void box_mean(SG *g, int x0, int y0, int w, int h, float out[3]) {
    double s[3] = {0};
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) {
            u32 p = g->fb[(size_t)y * (size_t)g->w + (size_t)x];
            s[0] += p & 255;
            s[1] += (p >> 8) & 255;
            s[2] += (p >> 16) & 255;
        }
    for (int i = 0; i < 3; i++) out[i] = (float)(s[i] / (w * h));
}

static bool near(const float c[3], int r, int g, int b, int tol) {
    return fabsf(c[0] - (float)r) <= (float)tol && fabsf(c[1] - (float)g) <= (float)tol && fabsf(c[2] - (float)b) <= (float)tol;
}

static void look(const char *dir, const char *map, int x, int z, int d, int bx, int by, int r, int gr, int b) {
    SG *g = new_game(dir);
    if (!g) return;
    CHECK(sg_debug_warp((VNSmileGame *)g, map, x, z, d));
    run(g, 16);
    float c[3];
    box_mean(g, bx, by, 12, 12, c);
    printf("%s %.0f %.0f %.0f\n", map, c[0], c[1], c[2]);
    CHECK(near(c, r, gr, b, 6));
    vnsmilegame_close((VNSmileGame *)g);
}

int main(void) {
    const char *sacred = getenv("SG_SACRED");
    if (sacred) {
        look(sacred, "雪山", 30, 12, 1, 380, 100, 107, 123, 181);
        look(sacred, "呪われた地", 26, 46, 0, 200, 300, 58, 40, 37);
        look(sacred, "魔王城入り口", 15, 17, 1, 420, 200, 47, 49, 115);
    } else
        printf("SG_SACRED not set: Sacred checks skipped\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
