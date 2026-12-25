#include "sgtest.h"

static void step(SG *g, int vk) {
    vnsmilegame_key((VNSmileGame *)g, vk, true);
    run(g, 160);
    vnsmilegame_key((VNSmileGame *)g, vk, false);
    run(g, 400);
}

static void finish_events(SG *g) {
    for (int i = 0; i < 600 && g->interp.active; i++) {
        press48(g, VK_OK);
        run(g, 100);
    }
}

static void test_keys_follow_camera(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    CHECK(sg_debug_warp((VNSmileGame *)g, "CG・回想ルーム", 11, 14, 0));
    run(g, 1500);
    step(g, VK_UP);
    CHECK(cell_x(g) == 11 && cell_z(g) == 14);
    step(g, VK_DOWN);
    CHECK(cell_x(g) == 12 && cell_z(g) == 14);
    step(g, VK_LEFT);
    CHECK(cell_x(g) == 12 && cell_z(g) == 15);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_cg_viewer(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    CHECK(sg_debug_warp((VNSmileGame *)g, "CG・回想ルーム", 18, 9, 0));
    run(g, 1500);
    step(g, VK_RIGHT);
    CHECK(g->interp.active);
    finish_events(g);
    CHECK(cell_x(g) == 18 && cell_z(g) == 7);
    CHECK(g->vars[10] == 1);
    step(g, VK_LEFT);
    finish_events(g);
    CHECK(g->vars[10] == 30);
    CHECK(cell_x(g) == 18 && cell_z(g) == 7);
    press48(g, VK_ESC);
    run(g, 400);
    CHECK(menu_page(g) == NULL);
    step(g, VK_RIGHT);
    finish_events(g);
    CHECK(g->vars[10] == 1);
    CHECK(cell_x(g) == 18 && cell_z(g) == 7);
    step(g, VK_DOWN);
    finish_events(g);
    run(g, 600);
    CHECK(cell_x(g) == 18 && cell_z(g) == 9);
    press48(g, VK_ESC);
    run(g, 400);
    CHECK(menu_page(g) != NULL);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_walk_stops_at_dragon(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    static const int after[] = {10, 20, 21, 22, 23, 24, 25, 26, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 51, 52, 62};
    for (size_t i = 0; i < sizeof after / sizeof after[0]; i++) g->switches[after[i]] = true;
    CHECK(sg_debug_warp((VNSmileGame *)g, "城下町ルディアノ", 19, 11, 2));
    for (int i = 0; i < 100 && !g->interp.active; i++) run(g, 50);
    CHECK(g->interp.active);
    for (int i = 0; i < 100 && g->interp.state != 1; i++) run(g, 50);
    CHECK(cell_x(g) == 19 && cell_z(g) == 15);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_no_border_under_noon_sky(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    CHECK(sg_debug_warp((VNSmileGame *)g, "パワースポット", 11, 21, 0));
    run(g, 600);
    CHECK(sg_view(g)->look.sky == 0 && sg_view(g)->look.sun && sg_view(g)->border == 0);
    CHECK(sg_debug_warp((VNSmileGame *)g, "王家の洞窟", 15, 21, 0));
    run(g, 600);
    CHECK(!sg_view(g)->look.sun && sg_view(g)->border > 0);
    vnsmilegame_close((VNSmileGame *)g);
}

int main(void) {
    const char *sacred = getenv("SG_SACRED");
    if (sacred) {
        test_keys_follow_camera(sacred);
        test_cg_viewer(sacred);
        test_walk_stops_at_dragon(sacred);
        test_no_border_under_noon_sky(sacred);
    } else
        printf("SG_SACRED not set: Sacred checks skipped\n");
    return sgtest_done();
}
