#include "sgtest.h"

static bool on_map(SG *g, const char *name) { return g->field.loaded && g->field.map.name && !strcmp(g->field.map.name, name); }

static void test_escape_gate_keeps_lap(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    g->vars[10] = 2;
    warp(g, "幽玄の塔01Ｆ", 26, 2, 0);
    for (int i = 0; i < 10 && strcmp(vnsmilegame_scene((VNSmileGame *)g), "field"); i++) press_slow(g, VK_OK, 48);
    CHECK(on_map(g, "幽玄の塔01Ｆ") && cell_x(g) == 26 && cell_z(g) == 2);
    press_slow(g, VK_UP, 300);
    for (int i = 0; i < 20 && !(g->interp.active && g->interp.state == 4); i++) run(g, 100);
    CHECK(g->interp.active && g->interp.state == 4 && g->interp.a.choiceCount == 2 && !strcmp(g->interp.a.choices[0], "脱出する"));
    press_slow(g, VK_OK, 48);
    run(g, 3000);
    CHECK(on_map(g, "ワールド"));
    CHECK(cell_x(g) == 40 && cell_z(g) == 11);
    CHECK(g->vars[10] == 2);
    vnsmilegame_close((VNSmileGame *)g);
}

static const char *page_text(SG *g) {
    Interp *ip = &g->interp;
    return ip->active && ip->state == 1 && ip->page < ip->pageCount ? ip->pages[ip->page] : NULL;
}

static void test_prison_blank_last_line(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    g->vars[1] = 17;
    warp(g, "地下牢", 7, 9, 0);
    for (int i = 0; i < 20 && !(g->interp.active && g->interp.state == 4); i++) run(g, 100);
    CHECK(g->interp.active && g->interp.state == 4 && g->interp.a.choiceCount == 3 && !strcmp(g->interp.a.choices[1], "陵辱する（騎乗位）"));
    press_slow(g, VK_DOWN, 48);
    press_slow(g, VK_OK, 48);
    const char *t = NULL;
    for (int i = 0; i < 10; i++) {
        t = page_text(g);
        if (t && !strncmp(t, "さっさと脱いで", strlen("さっさと脱いで"))) break;
        run(g, 3000);
        press_slow(g, VK_OK, 48);
    }
    CHECK(t && !strncmp(t, "さっさと脱いで", strlen("さっさと脱いで")));
    run(g, 3000);
    press_slow(g, VK_OK, 48);
    t = page_text(g);
    CHECK(t && !t[0]);
    press_slow(g, VK_OK, 48);
    run(g, 1500);
    t = page_text(g);
    CHECK(t && !strncmp(t, "コレットはまたがったまま", strlen("コレットはまたがったまま")));
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_battle_skills_are_learned_list(const char *dir) {
    SG *g = new_game(dir, NULL);
    if (!g) return;
    const Tables *t = &g->b.tables;
    const HeroDef *meiri = NULL;
    for (int i = 0; i < t->heroCount; i++)
        if (!strcmp(t->heroes[i].name, "メイリ")) meiri = &t->heroes[i];
    CHECK(meiri != NULL);
    if (!meiri) {
        vnsmilegame_close((VNSmileGame *)g);
        return;
    }
    g->b.party.count = 0;
    party_add_hero(g, meiri->id);
    Member *m = &g->b.party.members[0];
    member_set_level(t, m, 20);
    static const char *learned[] = {"キュアラル", "エリアヒール", "ファイアストーム", "レイズ", "ハイエリアヒール", "メテオボム"};
    m->learnedCount = 0;
    for (int i = 0; i < 6; i++) {
        const SkillDef *sk = skill_named(t, learned[i]);
        CHECK(sk != NULL);
        if (sk) m->learned[m->learnedCount++] = sk->id;
    }
    m->mp = member_max_mp(t, m);
    int mp = m->mp;
    BattleSetup s;
    memset(&s, 0, sizeof s);
    for (int i = 0; i < t->monsterCount && !s.count; i++)
        if (!strcmp(t->monsters[i].name, "スライムＬＶ01")) s.monsters[s.count++] = t->monsters[i].id;
    battle_seed(g, 5);
    sg_battle_start(g, &s);
    for (int k = 0; k < 2000 && sg_battle_active(g) && strcmp(battle_phase(g), "command"); k++) run(g, 16);
    press_slow(g, VK_DOWN, 48);
    press_slow(g, VK_DOWN, 48);
    press_slow(g, VK_OK, 48);
    CHECK(!strcmp(battle_phase(g), "list"));
    press_slow(g, VK_RIGHT, 48);
    press_slow(g, VK_OK, 48);
    CHECK(strcmp(battle_phase(g), "target") != 0);
    for (int k = 0; k < 4 && sg_battle_active(g) && strcmp(battle_phase(g), "command") && strcmp(battle_phase(g), "act"); k++)
        if (!strcmp(battle_phase(g), "ally")) press_slow(g, VK_OK, 48);
    for (int k = 0; k < 2000 && sg_battle_active(g) && strcmp(battle_phase(g), "command"); k++) run(g, 16);
    CHECK(mp - g->b.party.members[0].mp == 6);
    vnsmilegame_close((VNSmileGame *)g);
}

static int count_pixels(SG *g, int r0, int r1, int g0, int g1, int b0, int b1) {
    int n = 0;
    for (int i = 0; i < g->w * g->h; i++) {
        u32 c = g->fb[i];
        int r = (int)(c & 0xff), gr = (int)(c >> 8 & 0xff), b = (int)(c >> 16 & 0xff);
        n += r >= r0 && r <= r1 && gr >= g0 && gr <= g1 && b >= b0 && b <= b1;
    }
    return n;
}

static int meiri_skin(const char *dir, bool fallen, int *dim) {
    SG *g = new_game(dir, NULL);
    if (!g) return -1;
    const Tables *t = &g->b.tables;
    for (int i = 0; i < t->heroCount; i++)
        if (!strcmp(t->heroes[i].name, "メイリ")) party_add_hero(g, t->heroes[i].id);
    Member *m = &g->b.party.members[g->b.party.count - 1];
    member_set_level(t, m, 20);
    m->hp = fallen ? 0 : member_max_hp(t, m);
    BattleSetup s;
    memset(&s, 0, sizeof s);
    guid_parse("aa908f92-28de-4d23-a1eb-592da0543644", &s.background);
    for (int i = 0; i < t->monsterCount && !s.count; i++)
        if (!strcmp(t->monsters[i].name, "スライムＬＶ01")) s.monsters[s.count++] = t->monsters[i].id;
    battle_seed(g, 5);
    sg_battle_start(g, &s);
    for (int k = 0; k < 2000 && sg_battle_active(g) && strcmp(battle_phase(g), "command"); k++) run(g, 16);
    run(g, 2000);
    int bright = count_pixels(g, 240, 255, 165, 195, 130, 160);
    *dim = count_pixels(g, 50, 80, 35, 60, 25, 50);
    vnsmilegame_close((VNSmileGame *)g);
    return bright;
}

static void test_fallen_hero_lies_dim(const char *dir) {
    int dimUp = 0, dimDown = 0;
    int up = meiri_skin(dir, false, &dimUp), down = meiri_skin(dir, true, &dimDown);
    CHECK(up > 200);
    CHECK(down >= 0 && down * 10 < up);
    CHECK(dimDown > dimUp + 100);
}

int main(void) {
    const char *colette = getenv("SG_COLETTE");
    if (colette) {
        test_escape_gate_keeps_lap(colette);
        test_prison_blank_last_line(colette);
        test_battle_skills_are_learned_list(colette);
        test_fallen_hero_lies_dim(colette);
    } else
        printf("SG_COLETTE not set: Colette checks skipped\n");
    return sgtest_done();
}
