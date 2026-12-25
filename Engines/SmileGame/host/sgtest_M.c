#include "sgtest.h"

static void add_hero(SG *g, const char *name) {
    const HeroDef *h = hero_named(&sgb(g)->tables, name);
    if (!h) return;
    party_add_hero(g, h->id);
    Member *m = &sgb(g)->party.members[sgb(g)->party.count - 1];
    m->hp = member_max_hp(&sgb(g)->tables, m);
    m->mp = member_max_mp(&sgb(g)->tables, m);
}

static Guid item_id(SG *g, const char *name) {
    const ItemDef *it = item_named(&sgb(g)->tables, name);
    return it ? it->id : (Guid){{0}};
}

static int item_count(SG *g, const char *name) {
    Party *p = &sgb(g)->party;
    Guid id = item_id(g, name);
    for (int i = 0; i < p->itemCount; i++)
        if (guid_eq(p->items[i].item, id)) return p->items[i].count;
    return 0;
}

static void finish_event(SG *g) {
    for (int i = 0; i < 60 && g->interp.active; i++) {
        if (g->interp.state == 1) press48(g, VK_OK);
        run(g, 150);
    }
}

static void test_talk_while_stepping(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    add_hero(g, "メイリ");
    warp(g, "ワールド", 6, 16, 0);
    int wall = event_named(g, "イベント4_2");
    CHECK(wall >= 0 && g->field.npcs[wall].visible);
    vnsmilegame_key((VNSmileGame *)g, VK_UP, true);
    bool started = false;
    for (int t = 0; t < 1500 && !started; t += 16) {
        bool moving = g->field.player.moving;
        if (moving) vnsmilegame_key((VNSmileGame *)g, VK_OK, true);
        vnsmilegame_frame((VNSmileGame *)g, 16);
        vnsmilegame_key((VNSmileGame *)g, VK_OK, false);
        started = g->interp.active;
        if (started) CHECK(moving);
    }
    vnsmilegame_key((VNSmileGame *)g, VK_UP, false);
    CHECK(started && g->interp.a.eventIndex == wall);
    finish_event(g);
    run(g, 1000);
    CHECK(wall >= 0 && !g->field.npcs[wall].visible);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_fishing(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    warp(g, "ワールド", 1, 10, 3);
    party_give_item(&sgb(g)->party, item_id(g, "針と糸"), 1);
    party_give_item(&sgb(g)->party, item_id(g, "エサ"), 1);
    vnsmilegame_key((VNSmileGame *)g, VK_LEFT, true);
    run(g, 200);
    vnsmilegame_key((VNSmileGame *)g, VK_LEFT, false);
    for (int i = 0; i < 20 && g->interp.active && g->interp.state != 4; i++) press48(g, VK_OK), run(g, 100);
    CHECK(g->interp.active && g->interp.state == 4 && g->interp.a.choiceCount == 2);
    CHECK(g->interp.a.choiceCount > 0 && strstr(g->interp.a.choices[0], "釣りをする"));
    press48(g, VK_OK);
    bool vibrator = false;
    for (int i = 0; i < 60 && g->interp.active; i++) {
        Interp *ip = &g->interp;
        if (ip->state == 1 && ip->page < ip->pageCount && strstr(ip->pages[ip->page], "調教バイブを手に入れた")) vibrator = true;
        if (ip->state == 1) press48(g, VK_OK);
        run(g, 150);
    }
    CHECK(vibrator);
    CHECK(item_count(g, "調教バイブ") == 1);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_chest_stays_open(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    warp(g, "ネコ屋敷", 4, 2, 0);
    press48(g, VK_OK);
    finish_event(g);
    CHECK(item_count(g, "針と糸") == 1);
    run(g, 2000);
    double r = 0, gr = 0;
    for (int y = 240; y < 260; y++)
        for (int x = 462; x < 500; x++) {
            u32 c = g->fb[y * g->w + x];
            r += c & 255, gr += c >> 8 & 255;
        }
    r /= 20.0 * 38.0, gr /= 20.0 * 38.0;
    CHECK(gr < 90 && r > gr * 1.6);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_hall_battle_backdrop(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    warp(g, "幽玄の塔集会場", 16, 7, 0);
    CHECK(start_event_battle(g, "静止-話す_3"));
    CHECK(strcmp(battle_phase(g), "command") == 0);
    CHECK((g->fb[20 * g->w + 900] & 0xffffff) == 0);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_four_heroes(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    add_hero(g, "コレット");
    add_hero(g, "メイリ");
    add_hero(g, "サキュバス");
    CHECK(sgb(g)->party.count == 4);
    warp(g, "ワールド", 6, 14, 0);
    bool ok = start_event_battle(g, "歩行-話すとバトル（逃げられる）_2_2_3_4_2_2");
    CHECK(ok);
    if (ok) {
        CHECK(strcmp(battle_phase(g), "command") == 0);
        double sum = 0;
        int n = 0;
        for (int y = 60; y < 420; y++)
            for (int x = 640; x < g->w; x++) {
                u32 c = g->fb[y * g->w + x];
                int r = c & 255, gg = c >> 8 & 255, b = c >> 16 & 255;
                if (b > r + 25 && r > gg + 10 && b > 120 && gg < 140) sum += x, n++;
            }
        CHECK(n > 500);
        CHECK(n > 0 && fabs(sum / n - 773.0) < 20.0);
    }
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_noon_sky_edge(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    warp(g, "ネコ屋敷", 4, 2, 0);
    run(g, 500);
    u32 c = g->fb[20 * g->w + 20], d = g->fb[300 * g->w + 60];
    CHECK((c & 0xffffff) == 0xffffff && (d & 0xffffff) == 0xffffff);
    warp(g, "幽玄の塔01Ｆ", 27, 3, 0);
    run(g, 500);
    u32 e = g->fb[300 * g->w + 800];
    CHECK((e & 0xffffff) == 0);
    vnsmilegame_close((VNSmileGame *)g);
}

static const Res *res_named(SG *g, const char *name) {
    for (int i = 0; i < g->res.count; i++)
        if (strcmp(g->res.items[i].name, name) == 0) return &g->res.items[i];
    return NULL;
}

static void test_ending_sprites(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    g->vars[17] = 1;
    warp(g, "エンドロール", 9, 17, 0);
    int epilogue = event_named(g, "イベント2");
    CHECK(epilogue >= 0 && g->field.npcs[epilogue].waitSheet != NULL);
    g->vars[17] = 0;
    const Res *hime = res_named(g, "w_hime001");
    CHECK(hime != NULL);
    if (hime) {
        Image *im = sg_image(g, hime->id);
        CHECK(im && sg_sprite_rows(hime, im) == 4);
        Actor a = {0};
        a.graphic = hime;
        a.sheet = im;
        sg_actor_wait_sheet(g, &a);
        CHECK(a.waitSheet && a.waitFrames == 8 && a.waitSheet->w == 1088 && a.waitSheet->h == 136);
    }
    Tables *t = &sgb(g)->tables;
    Guid dark = sgb(g)->party.members[0].hero;
    CHECK(t->heroCount > 0 && sgb(g)->party.count > 0);
    g->interp.active = true;
    Cmd c = {69, 0, NULL, 0};
    CmdArg args[4] = {{.kind = ARG_GUID, .g = dark}, {.kind = ARG_GUID}, {.kind = ARG_GUID}, {.kind = ARG_STR, .s = ""}};
    c.args = args;
    c.argCount = 4;
    sga_exec(g, &c);
    g->interp.active = false;
    CHECK(g->field.player.graphic == NULL);
    vnsmilegame_close((VNSmileGame *)g);
}

int main(void) {
    const char *colette = getenv("SG_COLETTE");
    if (colette) {
        test_talk_while_stepping(colette);
        test_fishing(colette);
        test_chest_stays_open(colette);
        test_four_heroes(colette);
        test_noon_sky_edge(colette);
        test_hall_battle_backdrop(colette);
        test_ending_sprites(colette);
    } else
        printf("SG_COLETTE not set: Colette checks skipped\n");
    return sgtest_done();
}
