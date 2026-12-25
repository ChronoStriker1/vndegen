#include "sgtest.h"

static unsigned damage_set(int attack, int defense) {
    unsigned set = 0;
    u32 rng = 7;
    for (int i = 0; i < 5000; i++) {
        int d = battle_attack_damage(attack, defense, battle_spread(&rng));
        if (d >= 0 && d < 32) set |= 1u << d;
    }
    return set;
}

static unsigned bits(const int *v, int n) {
    unsigned s = 0;
    for (int i = 0; i < n; i++) s |= 1u << v[i];
    return s;
}

static void test_formulas(void) {
    CHECK(damage_set(42, 5) == bits((int[]){14, 15}, 2));
    CHECK(damage_set(54, 5) == bits((int[]){18, 19, 20}, 3));
    CHECK(damage_set(66, 5) == bits((int[]){22, 23, 24}, 3));
    CHECK(damage_set(25, 25) == bits((int[]){3}, 1));
    CHECK(damage_set(30, 35) == bits((int[]){2, 3}, 2));
    CHECK(damage_set(30, 45) == bits((int[]){0}, 1));
    CHECK(damage_set(30, 55) == bits((int[]){0}, 1));
    u32 rng = 1;
    int fails = 0;
    for (int i = 0; i < 300; i++) fails += !battle_escape_roll(&rng, 15, 40);
    CHECK(fails > 150);
}

static void start_party(SG *g, const char *const *names, int n, int level) {
    press(g, 0x0d);
    interp_free(&g->interp);
    Party *p = &sgb(g)->party;
    p->count = 0;
    for (int i = 0; i < n; i++) {
        const HeroDef *h = hero_named(&sgb(g)->tables, names[i]);
        CHECK(h != NULL);
        if (!h) continue;
        party_add_hero(g, h->id);
        Member *m = &p->members[p->count - 1];
        if (level) {
            m->level = level;
            m->exp = battle_exp_for_level(level);
        }
        m->hp = member_max_hp(&sgb(g)->tables, m);
        m->mp = member_max_mp(&sgb(g)->tables, m);
    }
}

static void wait_phase(SG *g, const char *phase) {
    for (int t = 0; t < 2000 && sg_battle_active(g) && strcmp(battle_phase(g), phase) != 0; t++) run(g, 16);
}

static void test_sacred(const char *dir) {
    SG *g = open_game(dir, "/nonexistent-sgtest-c");
    CHECK(g != NULL);
    if (!g) return;
    BattleSetup s;
    CHECK(find_battle_script(g, "c426b710", &s));
    CHECK(s.count == 1);
    CHECK(guid_eq(s.monsters[0], monster_named(&sgb(g)->tables, "スライミー")->id));
    CHECK(s.continueOnLose);
    CHECK(s.noEscape);
    CHECK(guid_zero(s.background));
    CHECK(s.hasLayout && s.layout[0][0] == 0 && s.layout[0][1] == -3);

    start_party(g, (const char *const[]){"アリア"}, 1, 2);
    Member *aria = &sgb(g)->party.members[0];
    CHECK(aria->exp == 26);
    CHECK(member_attack(&sgb(g)->tables, aria) == 42);
    i32 money = sgb(g)->party.money;
    battle_seed(g, 12345);
    sg_battle_start(g, &s);
    CHECK(sg_battle_active(g));
    CHECK(strcmp(battle_bar(g), "モンスターが現れた！") == 0);
    wait_phase(g, "command");
    CHECK(strcmp(battle_phase(g), "command") == 0);
    press(g, 0x28);
    press(g, 0x28);
    press(g, 0x28);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "command") == 0);
    press(g, 0x28);
    int hp = battle_monster_hp(g, 0);
    CHECK(hp == 30);
    int hits = 0;
    while (sg_battle_active(g) && hits < 6) {
        wait_phase(g, "command");
        if (strcmp(battle_phase(g), "command") != 0) break;
        press(g, 0x0d);
        CHECK(strcmp(battle_phase(g), "target") == 0);
        CHECK(strcmp(battle_bar(g), "スライミー") == 0);
        press(g, 0x0d);
        CHECK(strcmp(battle_bar(g), "アリアの攻撃！") == 0);
        run(g, 700);
        int now = battle_monster_hp(g, 0);
        int dealt = hp - now;
        CHECK(now == 0 || dealt == 14 || dealt == 15 || dealt == 0);
        hp = now;
        hits++;
    }
    wait_phase(g, "result");
    CHECK(strcmp(battle_phase(g), "result") == 0);
    press(g, 0x0d);
    CHECK(!sg_battle_active(g));
    CHECK(sg_battle_result(g) == BATTLE_WON);
    CHECK(aria->exp == 31);
    CHECK(aria->level == 2);
    CHECK(sgb(g)->party.money == money + 5);

    member_set_level(&sgb(g)->tables, aria, 4);
    aria->exp = 346;
    aria->hp = member_max_hp(&sgb(g)->tables, aria);
    CHECK(aria->hp == 85);
    sg_battle_start(g, &s);
    for (int n = 0; n < 6 && sg_battle_active(g); n++) {
        wait_phase(g, "command");
        if (strcmp(battle_phase(g), "command") != 0) break;
        press(g, 0x0d);
        press(g, 0x0d);
    }
    wait_phase(g, "result");
    press(g, 0x0d);
    CHECK(sg_battle_result(g) == BATTLE_WON);
    CHECK(aria->exp == 351);
    CHECK(aria->level == 5);
    CHECK(member_max_hp(&sgb(g)->tables, aria) == 100);
    CHECK(aria->hp == 85);
    vnsmilegame_close((VNSmileGame *)g);
}

static void test_colette(const char *dir) {
    SG *g = open_game(dir, "/nonexistent-sgtest-c");
    CHECK(g != NULL);
    if (!g) return;
    BattleSetup s;
    CHECK(find_battle_script(g, "4ff8bc66", &s));
    CHECK(s.count == 1);
    CHECK(guid_eq(s.monsters[0], monster_named(&sgb(g)->tables, "スライムＬＶ01")->id));
    CHECK(!s.continueOnLose && !s.noEscape && !s.hasLayout && !s.hasCenter);
    CHECK(!guid_zero(s.background));
    CHECK(find_battle_script(g, "5afb7767", &s));
    CHECK(s.count == 2 && s.noEscape && !s.continueOnLose);
    CHECK(s.hasLayout && s.layout[0][0] == -2 && s.layout[0][1] == -3 && s.layout[1][0] == 2 && s.layout[1][1] == -3);

    start_party(g, (const char *const[]){"ダーク", "コレット"}, 2, 0);
    Tables *t = &sgb(g)->tables;
    Member *dark = &sgb(g)->party.members[0], *colette = &sgb(g)->party.members[1];
    CHECK(member_max_hp(t, dark) == 32 && member_max_mp(t, dark) == 10);
    CHECK(member_max_hp(t, colette) == 29 && member_max_mp(t, colette) == 8);
    const MonsterDef *golem = monster_named(&sgb(g)->tables, "ゴーレムＬＶ01");
    CHECK(damage_set(member_attack(t, dark), golem->stats[3]) == bits((int[]){3}, 1));
    CHECK(damage_set(member_attack(t, colette), golem->stats[3]) == bits((int[]){3}, 1));
    CHECK(damage_set(golem->stats[2], member_defense(t, dark)) & bits((int[]){26}, 1));
    CHECK(damage_set(golem->stats[2], member_defense(t, colette)) & bits((int[]){27}, 1));
    CHECK(battle_skill_damage(20, 6, member_max_hp(t, colette)) == 21);

    BattleSetup gs = {0};
    gs.monsters[0] = golem->id;
    gs.count = 1;
    battle_seed(g, 99);
    sg_battle_start(g, &gs);
    wait_phase(g, "command");
    press(g, 0x0d);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "command") == 0);
    press(g, 0x0d);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "act") == 0);
    run(g, 32);
    const char *bar = battle_bar(g);
    CHECK(strstr(bar, "ゴーレム") != NULL || strcmp(bar, "落石ＬＶ01") == 0);
    vnsmilegame_close((VNSmileGame *)g);
}

static SG *bare_battle_game(void) {
    SG *g = sg_alloc(sizeof *g);
    g->w = 960;
    g->h = 544;
    g->fb = sg_alloc(sizeof(u32) * 960 * 544);
    r3_init(&g->r3, 960, 544);
    g->scene = SCENE_FIELD;
    g->b.loaded = true;
    Tables *t = &g->b.tables;
    t->commandCount = 3;
    t->commands = sg_alloc(sizeof(CommandDef) * 3);
    t->commands[0] = (CommandDef){.id = {{1}}, .name = sg_strdup("Attack"), .kind = 0};
    t->commands[1] = (CommandDef){.id = {{2}}, .name = sg_strdup("Skill"), .kind = 1};
    t->commands[2] = (CommandDef){.id = {{3}}, .name = sg_strdup("Item"), .kind = 5};
    t->skillCount = 2;
    t->skills = sg_alloc(sizeof(SkillDef) * 2);
    t->skills[0] = (SkillDef){.id = {{10}}, .name = sg_strdup("Fire"), .battleUse = 1, .mpCost = 1, .target = TARGET_ENEMY, .power = 10};
    t->skills[1] = (SkillDef){.id = {{11}}, .name = sg_strdup("Ice"), .battleUse = 1, .mpCost = 1, .target = TARGET_ENEMY, .power = 10};
    t->heroCount = 2;
    t->heroes = sg_alloc(sizeof(HeroDef) * 2);
    for (int i = 0; i < 2; i++) {
        HeroDef *h = &t->heroes[i];
        h->id.b[0] = (u8)(20 + i);
        h->name = sg_strdup(i == 0 ? "Hero1" : "Hero2");
        h->level = 1;
        h->hp.base = 50;
        h->mp.base = 20;
        h->stats[STAT_POWER].base = 10;
        h->stats[STAT_VITALITY].base = 10;
        h->stats[STAT_SPEED].base = 20 - i;
        h->commandCount = 3;
        h->commands = sg_alloc(sizeof(Guid) * 3);
        for (int k = 0; k < 3; k++) h->commands[k] = t->commands[k].id;
    }
    t->monsterCount = 1;
    t->monsters = sg_alloc(sizeof(MonsterDef));
    t->monsters[0] = (MonsterDef){.id = {{30}}, .name = sg_strdup("Slime"), .stats = {100, 10, 5, 5, 0, 90, 0, 0, 0, 1}};
    Party *p = &g->b.party;
    for (int i = 0; i < 2; i++) {
        party_add_hero(g, t->heroes[i].id);
        p->members[i].learned[0] = t->skills[i].id;
        p->members[i].learnedCount = 1;
    }
    return g;
}

static void free_bare_battle(SG *g) {
    battle_close(g);
    sgb_close(g);
    r3_free(&g->r3);
    free(g->fb);
    free(g);
}

static void test_stale_skill_cancel(void) {
    SG *g = bare_battle_game();
    BattleSetup s = {0};
    s.monsters[0] = g->b.tables.monsters[0].id;
    s.count = 1;
    battle_seed(g, 1);
    sg_battle_start(g, &s);
    wait_phase(g, "command");
    press(g, 0x28);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "list") == 0);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "target") == 0);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "command") == 0);
    press(g, 0x28);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "list") == 0);
    press(g, 0x1b);
    CHECK(strcmp(battle_phase(g), "command") == 0);
    press(g, 0x1b);
    CHECK(strcmp(battle_phase(g), "command") == 0);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "target") == 0);
    press(g, 0x1b);
    CHECK(strcmp(battle_phase(g), "command") == 0);
    free_bare_battle(g);
}

static void test_battle_item_cure(void) {
    SG *g = bare_battle_game();
    Tables *t = &g->b.tables;
    t->itemCount = 1;
    t->items = sg_alloc(sizeof(ItemDef));
    t->items[0] = (ItemDef){.id = {{40}}, .name = sg_strdup("Antidote"), .kind = ITEM_EXPENDABLE, .cure = {1, 1, 1, 1, 1}, .usable = {1, 1}};
    Party *p = &g->b.party;
    p->count = 1;
    p->members[0].state = 1;
    party_give_item(p, t->items[0].id, 1);
    BattleSetup s = {0};
    s.monsters[0] = t->monsters[0].id;
    s.count = 1;
    battle_seed(g, 1);
    sg_battle_start(g, &s);
    wait_phase(g, "command");
    press(g, 0x28);
    press(g, 0x28);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "list") == 0);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "ally") == 0);
    press(g, 0x0d);
    CHECK(strcmp(battle_phase(g), "act") == 0);
    run(g, 600);
    CHECK(party_item_count(p, t->items[0].id) == 0);
    CHECK(p->members[0].state == 0);
    free_bare_battle(g);
}

static void test_encounter_seed(void) {
    SG *a = bare_battle_game(), *b = bare_battle_game();
    a->field.loaded = b->field.loaded = true;
    a->field.map.id.b[0] = b->field.map.id.b[0] = 1;
    a->clockMs = 100;
    b->clockMs = 50000;
    battle_encounter_tick(a);
    battle_encounter_tick(b);
    CHECK(battle_enc(a)->rng != battle_enc(b)->rng);
    battle_seed(a, 77);
    CHECK(battle_enc(a)->rng == 77);
    free_bare_battle(a);
    free_bare_battle(b);
}

int main(void) {
    test_formulas();
    test_stale_skill_cancel();
    test_battle_item_cure();
    test_encounter_seed();
    const char *sacred = getenv("SG_SACRED"), *colette = getenv("SG_COLETTE");
    if (sacred) test_sacred(sacred);
    else printf("SG_SACRED not set: Sacred checks skipped\n");
    if (colette) test_colette(colette);
    else printf("SG_COLETTE not set: Colette checks skipped\n");
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
