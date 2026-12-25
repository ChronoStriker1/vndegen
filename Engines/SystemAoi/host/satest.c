#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sa_private.h"

static void table_init(Table *t, int rows, int cols) {
    memset(t, 0, sizeof *t);
    t->rows = rows;
    t->cols = cols;
    t->cell = sa_alloc(sizeof(i32) * (size_t)(rows * cols ? rows * cols : 1));
    t->isText = sa_alloc((size_t)(cols ? cols : 1));
    t->text = sa_alloc(sizeof(char *) * (size_t)(rows * cols ? rows * cols : 1));
}

static void table_set_int(Table *t, int r, int c, i32 v) { t->cell[r * t->cols + c] = v; }

static void table_set_text(Table *t, int r, int c, const char *s) {
    t->isText[c] = 1;
    free(t->text[r * t->cols + c]);
    t->text[r * t->cols + c] = sa_strdup(s);
}

static void add_unit_row(Table *u, int r, int id, const char *key, const char *name, int hp, int mp, int sp, int rank) {
    table_set_int(u, r, 0, id);
    table_set_text(u, r, 1, key);
    table_set_text(u, r, 2, name);
    table_set_int(u, r, 11, id);
    table_set_text(u, r, 14, "");
    table_set_int(u, r, 15, rank);
    table_set_int(u, r, 17, 1);
    table_set_text(u, r, 19, "");
    table_set_int(u, r, 23, hp);
    table_set_int(u, r, 24, mp);
    for (int i = 0; i < 8; i++) table_set_int(u, r, 25 + i, 10);
    table_set_text(u, r, 33, "");
    table_set_text(u, r, 34, "");
    table_set_text(u, r, 35, "");
    table_set_text(u, r, 36, "");
    table_set_int(u, r, 37, sp);
    table_set_int(u, r, 38, 1);
    for (int k = 0; k < 8; k++) {
        table_set_int(u, r, 40 + k * 3, 99);
        table_set_text(u, r, 41 + k * 3, "*");
    }
}

static SA *sa_test_new(void) {
    SA *s = sa_alloc(sizeof *s);
    s->fb = sa_alloc(sizeof(u32) * SA_W * SA_H);
    s->from = sa_alloc(sizeof(u32) * SA_W * SA_H);
    s->party.vfs = &s->vfs;
    s->party.sgp = -1;
    s->battle.party = &s->party;
    s->town.party = &s->party;
    s->town.vfs = &s->vfs;
    s->exp.explored = sa_alloc(sizeof(*s->exp.explored) * EXP_DUNGEONS);
    s->exp.passages = sa_alloc(sizeof(*s->exp.passages) * EXP_DUNGEONS);
    s->exp.floorInfo = sa_alloc(sizeof(*s->exp.floorInfo) * EXP_DUNGEONS);
    return s;
}

static void sa_test_free(SA *s) {
    sa_party_free(&s->party);
    sa_battle_free(&s->battle);
    sa_town_free(&s->town);
    sa_equip_free(&s->equip);
    sa_shop_free(&s->shop);
    sa_deploy_free(&s->deploy);
    sa_extra_free(s);
    sa_dungeon_free(&s->dungeon);
    sa_vm_free(&s->vm);
    sa_vfs_close(&s->vfs);
    free(s->exp.explored);
    free(s->exp.passages);
    free(s->exp.floorInfo);
    sa_table_free(&s->exp.floors);
    sa_table_free(&s->exp.dungeons);
    free(s->gameDir);
    free(s->saveDir);
    free(s->fb);
    free(s->from);
    free(s);
}

static void test_unbench_sole_fielded_unit(void) {
    SA *s = sa_test_new();
    table_init(&s->party.units, 2, 64);
    add_unit_row(&s->party.units, 0, 1, "darkus", "Darkus", 170, 50, 10, 1);
    add_unit_row(&s->party.units, 1, 2, "ally", "Ally", 120, 40, 5, 1);

    Party *p = &s->party;
    sa_party_new_game(p, &s->vfs);
    p->level[PARTY_FRONT + 1] = 7;
    p->exp[PARTY_FRONT + 1] = 123;
    p->hp[PARTY_FRONT + 1] = 90;
    p->mp[PARTY_FRONT + 1] = 35;
    p->equip[PARTY_FRONT + 1] = 100;
    p->sp[PARTY_FRONT + 1] = 15;
    p->trained[PARTY_FRONT + 1][0] = 30;

    assert(sa_party_join(p, &s->vfs, "ally"));
    assert(p->benchCount == 1);
    p->bench[0].level = 3;
    p->bench[0].exp = 45;
    p->bench[0].hp = 60;
    p->bench[0].mp = 20;
    p->bench[0].equip = 104;
    p->bench[0].sp = 8;
    p->bench[0].trained[1] = 10;
    p->post[3] = 2;

    assert(!sa_party_bench(p, PARTY_FRONT + 1));
    assert(p->unit[PARTY_FRONT + 1] == 1);

    sa_party_unbench(p, &s->vfs, 0, PARTY_FRONT + 1);
    assert(p->unit[PARTY_FRONT + 1] == 2);
    assert(p->level[PARTY_FRONT + 1] == 3);
    assert(p->exp[PARTY_FRONT + 1] == 45);
    assert(p->hp[PARTY_FRONT + 1] == 60);
    assert(p->mp[PARTY_FRONT + 1] == 20);
    assert(p->equip[PARTY_FRONT + 1] == 104);
    assert(p->sp[PARTY_FRONT + 1] == 8);
    assert(p->trained[PARTY_FRONT + 1][1] == 10);

    assert(p->benchCount == 1);
    assert(p->bench[0].unit == 1);
    assert(p->bench[0].level == 7);
    assert(p->bench[0].exp == 123);
    assert(p->bench[0].hp == 90);
    assert(p->bench[0].mp == 35);
    assert(p->bench[0].equip == 100);
    assert(p->bench[0].sp == 15);
    assert(p->bench[0].trained[0] == 30);
    assert(p->bench[0].tile == -1);

    s->vm.c[C_RANK_MAX] = 10;
    sa_deploy_open(s);
    s->mouseX = 600;
    s->mouseY = 77 + 5;
    s->clicked = true;
    sa_deploy_frame(s, 0);
    s->mouseX = 112 + 117 + 10;
    s->mouseY = 86 + 10;
    s->clicked = true;
    sa_deploy_frame(s, 0);
    assert(p->unit[PARTY_FRONT + 1] == 1);
    assert(p->level[PARTY_FRONT + 1] == 7);
    assert(p->benchCount == 1);
    assert(p->bench[0].unit == 2);
    assert(p->bench[0].level == 3);

    p->bench[0].unit = 999;
    p->post[4] = 999;
    s->mouseX = 600;
    s->mouseY = 77 + 26 + 5;
    s->clicked = true;
    sa_deploy_frame(s, 0);
    s->mouseX = 112 + 117 + 10;
    s->mouseY = 86 + 10;
    s->clicked = true;
    sa_deploy_frame(s, 0);
    assert(p->unit[PARTY_FRONT + 1] == 1);
    assert(p->level[PARTY_FRONT + 1] == 7);
    assert(p->benchCount == 1);
    assert(p->bench[0].unit == 999);
    assert(p->post[4] == 999);

    sa_test_free(s);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    test_unbench_sole_fielded_unit();
    printf("satest: all passed\n");
    return 0;
}
