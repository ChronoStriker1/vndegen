#include "sgtest.h"

static double luma(SG *g) {
    float c[3];
    box_mean(g, 0, 0, g->w, g->h, c);
    return (c[0] + c[1] + c[2]) / 3.0;
}

static void to_innkeeper(SG *g) {
    warp(g, "宿屋", 15, 15, 0);
    press48(g, VK_OK);
    for (int i = 0; i < 20 && !menu_active(g); i++) press48(g, VK_OK), run(g, 200);
    run(g, 300);
}

static void test_inn_stay(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    Party *p = &g->b.party;
    p->money = 77;
    g->vars[8] = 1;
    p->members[0].hp = 1;
    to_innkeeper(g);
    CHECK(menu_page(g) && strcmp(menu_page(g), "inn") == 0);
    double before = luma(g);
    press48(g, VK_OK);
    CHECK(p->money == 27);
    run(g, 3000);
    CHECK(luma(g) < 2.0 && before > 60.0);
    CHECK(menu_active(g));
    run(g, 4500);
    CHECK(luma(g) < 2.0);
    run(g, 3500);
    CHECK(!menu_active(g));
    run(g, 300);
    CHECK(showing(g, "おはようございます"));
    CHECK(p->members[0].hp == member_max_hp(&g->b.tables, &p->members[0]));
    CHECK(g->field.player.dir == 2);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_inn_no_money(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    Party *p = &g->b.party;
    p->money = 27;
    g->vars[8] = 1;
    to_innkeeper(g);
    press48(g, VK_OK);
    run(g, 500);
    CHECK(p->money == 27 && menu_active(g));
    press48(g, VK_OK);
    run(g, 600);
    CHECK(showing(g, "そうですか"));
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_inn_bed(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    warp(g, "宿屋", 15, 15, 2);
    float c[3];
    box_mean(g, 240, 120, 40, 30, c);
    CHECK(c[0] > 0 && c[1] / c[0] > 0.76f);
    box_mean(g, 110, 120, 40, 30, c);
    CHECK(c[0] > 0 && c[1] / c[0] < 0.76f);
    vnsmilegame_close((VNSmileGame *)g);
}

static void warp_clear(SG *g, const char *map, int x, int z, int dir) {
    warp(g, map, x, z, dir);
    for (int i = 0; i < 20 && g->interp.active; i++) press48(g, VK_OK), run(g, 300);
}

static void test_bridges(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    g->switches[69] = 1;
    for (int i = 30; i <= 36; i++) g->switches[i] = 1;
    warp_clear(g, "コムコムの穴Ｂ02Ｆ", 11, 15, 1);
    for (int i = 0; i < 4; i++) walk_step(g, VK_RIGHT);
    CHECK(at(g, 15, 15));
    float c[3];
    warp_clear(g, "コムコムの穴Ｂ02Ｆ", 11, 15, 3);
    box_mean(g, 470, 272, 20, 20, c);
    CHECK((c[0] + c[1] + c[2]) / 3 < 80);
    warp_clear(g, "コムコムの穴Ｂ03Ｆ", 9, 16, 0);
    for (int i = 0; i < 4; i++) walk_step(g, VK_UP);
    CHECK(at(g, 9, 12));
    warp_clear(g, "コムコムの穴Ｂ03Ｆ", 6, 15, 0);
    walk_step(g, VK_UP);
    CHECK(at(g, 6, 15));
    vnsmilegame_close((VNSmileGame *)g);
}

static double loudness(SG *g) {
    static float buf[4096 * 2];
    double e = 0;
    for (int k = 0; k < 4; k++) {
        snd_mix(g, buf, 4096);
        for (int i = 0; i < 4096 * 2; i++) e += (double)buf[i] * buf[i];
    }
    return e;
}

static void test_stop_se(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    snd_bgm_stop(g, 0);
    snd_bgs_stop(g, 0);
    loudness(g);
    Guid se;
    guid_parse("5ab73fad-366b-499c-8688-c3501652dd4e", &se);
    snd_se(g, se, 100, 100);
    CHECK(loudness(g) > 1.0);
    CmdArg arg = {ARG_GUID, 0, se, NULL};
    Cmd stop = {CMD_STOP_SE, 0, &arg, 1};
    sga_exec(g, &stop);
    CHECK(loudness(g) == 0.0);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_event_room(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    warp(g, "ログサキュバスＨ", 7, 12, 0);
    View *v = sg_view(g);
    CHECK(v->eye);
    ViewPose p;
    sg_camera_get(g, &p);
    CHECK(fabsf(p.target.z - 11.5f) < 0.01f && fabsf(p.target.y - (g->field.player.y + 1.7f)) < 0.01f);
    float c[3];
    box_mean(g, 0, 0, g->w, 20, c);
    CHECK(c[0] + c[1] + c[2] < 30);
    vnsmilegame_close((VNSmileGame *)g);
}

static double row_luma(SG *g, int y) {
    float c[3];
    box_mean(g, 600, y, 80, 1, c);
    return c[0] + c[1] + c[2];
}

static void test_map_caption(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    warp(g, "サキュバスタワー06Ｆ", 4, 5, 0);
    CHECK(g->interp.active && g->interp.scrollText && strcmp(g->interp.scrollText, "タワー6Ｆ") == 0);
    double above = row_luma(g, 243), top = row_luma(g, 244), bottom = row_luma(g, 299), below = row_luma(g, 300);
    CHECK(top < above * 0.6 && bottom < below * 0.6 && top > above * 0.4);
    vnsmilegame_close((VNSmileGame *)g);
}

int main(void) {
    const char *colette = getenv("SG_COLETTE");
    if (colette) {
        test_inn_stay(colette);
        test_inn_no_money(colette);
        test_inn_bed(colette);
        test_bridges(colette);
        test_stop_se(colette);
        test_event_room(colette);
        test_map_caption(colette);
    } else
        printf("SG_COLETTE not set: Colette checks skipped\n");
    return sgtest_done();
}
