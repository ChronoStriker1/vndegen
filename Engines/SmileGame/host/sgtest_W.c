#include "sgtest.h"

static bool near(const float c[3], int r, int g, int b, int tol) {
    return fabsf(c[0] - (float)r) <= (float)tol && fabsf(c[1] - (float)g) <= (float)tol && fabsf(c[2] - (float)b) <= (float)tol;
}

static void look(const char *dir, const char *map, int x, int z, int d, int bx, int by, int r, int gr, int b) {
    SG *g = new_game(dir, NULL);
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
    return sgtest_done();
}
