#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "sa_private.h"

static void wr16(u8 *p, u16 v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static void wr32be(u8 *p, u32 v) {
    p[0] = (u8)(v >> 24);
    p[1] = (u8)(v >> 16);
    p[2] = (u8)(v >> 8);
    p[3] = (u8)v;
}

typedef struct TestFile {
    const char *name;
    const u8 *data;
    size_t size;
} TestFile;

static void write_vfs(const char *path, const TestFile *files, int count) {
    size_t nameChars = 1;
    for (int i = 0; i < count; i++) nameChars += strlen(files[i].name) + 1;
    size_t idxSize = (size_t)count * 23;
    size_t dataOff = 16 + idxSize + 8 + nameChars * 2;
    size_t total = dataOff;
    for (int i = 0; i < count; i++) total += files[i].size;
    u8 *buf = sa_alloc(total);
    buf[0] = 'V';
    buf[1] = 'F';
    wr16(buf + 2, 0x200);
    wr16(buf + 4, (u16)count);
    wr16(buf + 6, 23);
    wr32(buf + 12, (u32)total);
    u8 *names = buf + 16 + idxSize + 8;
    wr32(buf + 16 + idxSize, (u32)nameChars);
    size_t nc = 1, off = dataOff;
    for (int i = 0; i < count; i++) {
        u8 *e = buf + 16 + (size_t)i * 23;
        wr32(e, (u32)nc);
        wr32(e + 0xa, (u32)off);
        wr32(e + 0xe, (u32)files[i].size);
        wr32(e + 0x12, (u32)files[i].size);
        for (size_t k = 0; files[i].name[k]; k++) wr16(names + (nc + k) * 2, (u8)files[i].name[k]);
        nc += strlen(files[i].name) + 1;
        if (files[i].size) memcpy(buf + off, files[i].data, files[i].size);
        off += files[i].size;
    }
    assert(sa_write_file(path, buf, total));
    free(buf);
}

static u8 *make_box(const TestFile *entries, int count, size_t *outSize) {
    static const u8 magic[16] = {'A', 0, 'O', 0, 'I', 0, 'M', 0, 'Y', 0, '0', 0, '1', 0, 0, 0};
    size_t off = 0x18 + (size_t)count * 0x28;
    size_t total = off;
    for (int i = 0; i < count; i++) total += entries[i].size;
    u8 *buf = sa_alloc(total);
    memcpy(buf, magic, 16);
    wr32be(buf + 0x10, (u32)count);
    for (int i = 0; i < count; i++) {
        u8 *r = buf + 0x18 + (size_t)i * 0x28;
        for (size_t k = 0; entries[i].name[k] && k < 15; k++) wr16(r + k * 2, (u8)entries[i].name[k]);
        wr32be(r + 0x20, (u32)off);
        wr32be(r + 0x24, (u32)entries[i].size);
        for (size_t k = 0; k < entries[i].size; k++) buf[off + k] = entries[i].data[k] ^ sa_box_key((u32)(off + k));
        off += entries[i].size;
    }
    *outSize = total;
    return buf;
}

static void rm_tree(const char *path) {
    DIR *d = opendir(path);
    if (!d) {
        unlink(path);
        return;
    }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        char *sub = sa_fmt("%s/%s", path, de->d_name);
        struct stat st;
        if (!lstat(sub, &st) && S_ISDIR(st.st_mode)) rm_tree(sub);
        else unlink(sub);
        free(sub);
    }
    closedir(d);
    rmdir(path);
}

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

static void add_group_row(Table *g, int r, int id, const char *name, const char *enemyKey, const char *afterBox, int afterEntry) {
    table_set_int(g, r, 0, id);
    table_set_text(g, r, 2, name);
    table_set_text(g, r, 7, "停止");
    table_set_int(g, r, 17, 1);
    for (int row = 0; row < 3; row++) {
        int base = 18 + row * 8;
        for (int c = 0; c < 6; c++) table_set_text(g, r, base + c, "*");
    }
    table_set_text(g, r, 19, enemyKey);
    table_set_text(g, r, 74, afterBox);
    table_set_int(g, r, 75, afterEntry);
}

static void test_chain_battle(void) {
    char dir[] = "/tmp/satest-chain-XXXXXX";
    assert(mkdtemp(dir));
    u8 scriptChain[15] = {0xb1, 0x88, 6, 'G', 0, 'r', 0, 'o', 0, 'u', 0, 'p', 0, 'B', 0};
    u8 scriptEmpty[1] = {0};
    TestFile boxEntries[2] = {
        {"e0", scriptChain, sizeof scriptChain},
        {"e1", scriptEmpty, 0},
    };
    size_t boxSize = 0;
    u8 *boxData = make_box(boxEntries, 2, &boxSize);
    TestFile vfsFiles[1] = {{"ga0000.box", boxData, boxSize}};
    char *vfsPath = sa_fmt("%s/box.vfs", dir);
    write_vfs(vfsPath, vfsFiles, 1);
    free(vfsPath);
    free(boxData);

    VNSystemAoiConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .seed = 12345};
    char err[256] = "";
    VNSystemAoi *eng = vnsystemaoi_open(&cfg, err, sizeof err);
    assert(eng != NULL);
    SA *s = (SA *)eng;

    sa_table_free(&s->party.units);
    table_init(&s->party.units, 2, 64);
    add_unit_row(&s->party.units, 0, 1, "darkus", "Darkus", 170, 50, 10, 1);
    add_unit_row(&s->party.units, 1, 200, "foe", "Foe", 80, 20, 0, 1);
    sa_party_new_game(&s->party, &s->vfs);

    sa_table_free(&s->battle.groups);
    table_init(&s->battle.groups, 3, 76);
    add_group_row(&s->battle.groups, 0, 9851, "GroupA", "foe", "ga0000.box", 0);
    add_group_row(&s->battle.groups, 1, 9852, "GroupB", "foe", "*", 0);
    add_group_row(&s->battle.groups, 2, 9853, "GroupC", "foe", "ga0000.box", 1);

    sa_table_free(&s->exp.dungeons);
    table_init(&s->exp.dungeons, 1, 4);
    table_set_text(&s->exp.dungeons, 0, 1, "TestDungeon");
    sa_table_free(&s->exp.floors);
    table_init(&s->exp.floors, 1, 8);
    table_set_int(&s->exp.floors, 0, 0, 1);
    table_set_int(&s->exp.floors, 0, 1, 1);
    table_set_text(&s->exp.floors, 0, 2, "Floor1");

    s->inGame = true;
    s->exp.active = true;
    s->exp.dungeon = 1;
    s->exp.floor = 1;
    s->exp.row = 0;
    s->exp.fighting = -1;
    s->opt.value[OPT_AUTOSAVE] = 0;

    s->battle.group = 0;
    s->battle.open = false;
    sa_exp_battle_over(s, BATTLE_WON);
    for (int i = 0; i < 10 && s->mode == MODE_STORY; i++) vnsystemaoi_frame(eng, 16);
    assert(s->mode == MODE_BATTLE);
    assert(s->battle.open);
    assert(s->battle.group == 1);

    s->battle.open = false;
    sa_exp_battle_over(s, BATTLE_WON);
    for (int i = 0; i < 10 && s->mode == MODE_STORY; i++) vnsystemaoi_frame(eng, 16);
    assert(s->mode == MODE_DUNGEON);
    assert(!s->battle.open);

    s->battle.group = 2;
    s->battle.open = false;
    sa_exp_battle_over(s, BATTLE_WON);
    for (int i = 0; i < 10 && s->mode == MODE_STORY; i++) vnsystemaoi_frame(eng, 16);
    assert(s->mode == MODE_DUNGEON);
    assert(!s->battle.open);

    vnsystemaoi_close(eng);
    rm_tree(dir);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    test_unbench_sole_fielded_unit();
    test_chain_battle();
    printf("satest: all passed\n");
    return 0;
}
