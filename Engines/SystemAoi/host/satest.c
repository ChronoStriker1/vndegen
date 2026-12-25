#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#undef SA_STACK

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
    sa_image_free(s->bg.img);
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

static void build_pc_save_image(u8 *img, int totalMembers) {
    memset(img, 0, 1128076);
    for (int cell = 0; cell < 33; cell++) wr32(img + 998000 + (size_t)cell * 4, (u32)-1);
    for (int i = 0; i < 30; i++) wr32(img + 1008208 + (size_t)i * 4, (u32)-1);
    wr32(img + 1119076 + 60 * 4, 42);
    wr32(img + 1119076 + 200 * 4, 500);
    wr32(img + 1119076 + 201 * 4, 1200);
    wr32(img + 1119076 + 202 * 4, 3400);
    wr32(img + 1119076 + 203 * 4, 890);
    img[1119076 + 1000 * 4 + 41] = 1;
    wr32(img + 1010852 + 0 * 20 + 0, 100);
    wr32(img + 1010852 + 0 * 20 + 4, 1);
    wr32(img + 1010852 + 0 * 20 + 8, 3);
    wr32(img + 1010852 + 0 * 20 + 12, 17);
    wr32(img + 1004728 + 0, 100);
    wr32(img + 1004728 + 4, 2);
    wr32(img + 1004728 + 8, 3);
    wr32(img + 1008328 + 0, 1);
    wr32(img + 1008328 + 4, 2);
    wr32(img + 1008328 + 8, 3);
    wr32(img + 44 + 0, 1 << 16 | 1 << 8);
    wr32(img + 44 + 4, 5);
    wr32(img + 44 + 8, 6);
    wr32(img + 44 + 12, 20);
    wr32(img + 44 + 16, 100);
    wr32(img + 44 + 20, 0);
    wr32(img + 6172 + 16, 1 << 16 | 2 << 8);
    wr32(img + 6172 + 20 + 3 * 4, 1u << 4);
    wr32(img + 6172 + 20 + 128 + 3 * 4, 1u << 4);
    wr32(img + 6172 + 532 + 0, 5);
    wr32(img + 6172 + 532 + 4, 0x81);
    for (int k = 0; k < totalMembers; k++) {
        size_t m = 86008 + (size_t)k * 1296;
        wr32(img + m + 0, (u32)(k + 1));
        wr32(img + m + 12, (u32)(2 + k));
        wr32(img + m + 16, (u32)(100 + k * 7));
        wr32(img + m + 28, (u32)(90 + k));
        wr32(img + m + 32, (u32)(30 + k));
        wr32(img + m + 80, (u32)(5 + (k % 11)));
        for (int t = 0; t < 10; t++) wr32(img + m + 84 + (size_t)t * 4, (u32)(k + t));
        wr32(img + m + 1212, k < 3 ? 100u : 0u);
    }
    static const int fieldCells[6] = {9, 10, 11, 14, 15, 16};
    for (int i = 0; i < 6 && i < totalMembers; i++) wr32(img + 998000 + (size_t)fieldCells[i] * 4, (u32)i);
    for (int i = 0; i < 5 && 6 + i < totalMembers; i++) wr32(img + 998000 + (size_t)(23 + i) * 4, (u32)(6 + i));
    if (totalMembers > 25) {
        wr32(img + 1008208 + 1 * 4, 20);
        wr32(img + 1008208 + 11 * 4, 25);
    }
}

static void init_many_units(SA *s, int totalMembers) {
    table_init(&s->party.units, totalMembers, 64);
    for (int k = 0; k < totalMembers; k++) {
        char key[16], name[16];
        snprintf(key, sizeof key, "u%d", k + 1);
        snprintf(name, sizeof name, "Unit%d", k + 1);
        add_unit_row(&s->party.units, k, k + 1, key, name, 150, 40, 10, 1);
    }
}

static void assert_parties_equal(const Party *a, const Party *b) {
    assert(a->rosterCount == b->rosterCount);
    for (int i = 0; i < a->rosterCount; i++) assert(a->roster[i] == b->roster[i]);
    for (int sl = 0; sl < PARTY_SLOTS; sl++) {
        assert(a->unit[sl] == b->unit[sl]);
        assert(a->hp[sl] == b->hp[sl]);
        assert(a->mp[sl] == b->mp[sl]);
        assert(a->level[sl] == b->level[sl]);
        assert(a->exp[sl] == b->exp[sl]);
        assert(a->equip[sl] == b->equip[sl]);
        assert(a->sp[sl] == b->sp[sl]);
        assert(!memcmp(a->trained[sl], b->trained[sl], sizeof a->trained[sl]));
    }
    assert(a->benchCount == b->benchCount);
    for (int i = 0; i < a->benchCount; i++) {
        assert(a->bench[i].unit == b->bench[i].unit);
        assert(a->bench[i].hp == b->bench[i].hp);
        assert(a->bench[i].mp == b->bench[i].mp);
        assert(a->bench[i].level == b->bench[i].level);
        assert(a->bench[i].exp == b->bench[i].exp);
        assert(a->bench[i].equip == b->bench[i].equip);
        assert(a->bench[i].sp == b->bench[i].sp);
        assert(a->bench[i].tile == b->bench[i].tile);
        assert(!memcmp(a->bench[i].trained, b->bench[i].trained, sizeof a->bench[i].trained));
    }
    assert(!memcmp(a->post, b->post, sizeof a->post));
    assert(a->items == b->items);
    for (int i = 0; i < a->items; i++) {
        assert(a->itemId[i] == b->itemId[i]);
        assert(a->itemCount[i] == b->itemCount[i]);
    }
}

static void test_pcsave_many_members_roundtrip(void) {
    char dir[] = "/tmp/satest-pcsave-XXXXXX";
    assert(mkdtemp(dir));
    const int counts[2] = {30, 64};
    for (int ci = 0; ci < 2; ci++) {
        int total = counts[ci];
        u8 *img = sa_alloc(1128076);
        build_pc_save_image(img, total);
        size_t packedSize = 0;
        u8 *packed = vnsystemaoi_pack(img, 1128076, &packedSize);
        assert(packed != NULL);
        char *origPath = sa_fmt("%s/orig_%d.dat", dir, total);
        char *savedPath = sa_fmt("%s/saved_%d.dat", dir, total);
        assert(sa_write_file(origPath, packed, packedSize));
        free(packed);
        free(img);

        SA *s1 = sa_test_new();
        SA *s2 = sa_test_new();
        init_many_units(s1, total);
        init_many_units(s2, total);

        assert(sa_pcsave_read(s1, origPath));
        assert(s1->party.rosterCount == total);
        assert(sa_party_members(&s1->party) == 6);
        assert(s1->party.benchCount == total - 6);
        assert(s1->party.post[1] == 21);
        assert(s1->party.post[10] == 26);

        assert(sa_pcsave_write(s1, savedPath));
        assert(sa_pcsave_read(s2, savedPath));
        assert_parties_equal(&s1->party, &s2->party);
        assert(s2->vm.c[C_TURN] == 42);
        assert(s2->vm.c[C_RESIDENTS] == 500);
        assert(s2->vm.c[C_FOOD] == 1200);
        assert(s2->vm.c[C_MONEY] == 3400);
        assert(s2->vm.c[C_RESOURCES] == 890);
        assert(s2->vm.f[41] == 1);
        assert(s2->town.cell[0].type == 100 && s2->town.cell[0].level == 3 && s2->town.cell[0].exp == 17 && s2->town.cell[0].built == 1);
        assert(s2->exp.explored[1][2][3 * DUN_SIDE + 4]);
        assert(s2->exp.passages[1][2][3 * DUN_SIDE + 4] == PASS_EAST);
        assert(s2->exp.floorInfo[1][2][0] == 5 && s2->exp.floorInfo[1][2][1] == 0x81);
        assert(s2->dungeon.editCount == 1 && s2->dungeon.edit[0].x == 5 && s2->dungeon.edit[0].y == 6 && s2->dungeon.edit[0].value == 100);
        assert(s2->missions.logCount == 1 && s2->missions.log[0][0] == 1 && s2->missions.log[0][2] == 3);

        sa_test_free(s1);
        sa_test_free(s2);
        free(origPath);
        free(savedPath);
    }
    rm_tree(dir);
}

static u8 *make_map_bytes(int w, int h, size_t *outSize) {
    size_t n = 48 + (size_t)(w * h) * 104;
    u8 *buf = sa_alloc(n);
    wr32(buf + 4, (u32)w);
    wr32(buf + 8, (u32)h);
    *outSize = n;
    return buf;
}

static void test_resume_preserves_counters(void) {
    char dir[] = "/tmp/satest-resume-XXXXXX";
    assert(mkdtemp(dir));
    const char *pvm = "Layer(root) { }";
    size_t mapSize = 0;
    u8 *map = make_map_bytes(4, 4, &mapSize);
    TestFile files[2] = {
        {"m000set.pvm", (const u8 *)pvm, strlen(pvm)},
        {"mp0101.amd", map, mapSize},
    };
    char *vfsPath = sa_fmt("%s/map.vfs", dir);
    write_vfs(vfsPath, files, 2);
    free(vfsPath);
    free(map);

    VNSystemAoiConfig cfg = {.gameDir = dir, .saveDir = dir, .audioRate = 44100, .seed = 12345};
    VNSystemAoi *eng = vnsystemaoi_open(&cfg, NULL, 0);
    assert(eng != NULL);
    SA *s = (SA *)eng;
    s->opt.value[OPT_AUTOSAVE] = 0;

    sa_table_free(&s->exp.dungeons);
    table_init(&s->exp.dungeons, 1, 4);
    table_set_text(&s->exp.dungeons, 0, 1, "TestDungeon");
    sa_table_free(&s->exp.floors);
    table_init(&s->exp.floors, 1, 40);
    table_set_int(&s->exp.floors, 0, 0, 1);
    table_set_int(&s->exp.floors, 0, 1, 1);
    table_set_text(&s->exp.floors, 0, 4, "Floor1");
    table_set_text(&s->exp.floors, 0, 5, "mp0101.amd");
    table_set_int(&s->exp.floors, 0, 6, 0);

    s->vm.c[C_SINCE_BATTLE] = 40;
    s->vm.c[0x3e] = 55;
    s->vm.c[0x3f] = 22;
    sa_exp_resume(s, 1, 1, 1, 1, DIR_N, true);
    assert(s->vm.c[C_SINCE_BATTLE] == 40);
    assert(s->vm.c[0x3e] == 55);
    assert(s->vm.c[0x3f] == 22);

    sa_exp_enter(s, 1, 1);
    assert(s->vm.c[C_SINCE_BATTLE] == 1);
    assert(s->vm.c[0x3e] == 1);
    assert(s->vm.c[0x3f] == 1);

    vnsystemaoi_close(eng);
    rm_tree(dir);
}

static void test_speed_special_round_one_order(void) {
    SA *s = sa_test_new();
    table_init(&s->party.units, 2, 64);
    add_unit_row(&s->party.units, 0, 1, "darkus", "Darkus", 170, 50, 10, 1);
    add_unit_row(&s->party.units, 1, 200, "foe", "Foe", 80, 20, 0, 1);
    table_set_int(&s->party.units, 0, 25 + STAT_SPEED, 5);
    table_set_int(&s->party.units, 1, 25 + STAT_SPEED, 20);
    sa_party_new_game(&s->party, &s->vfs);

    table_init(&s->battle.groups, 1, 76);
    add_group_row(&s->battle.groups, 0, 1, "FastFoe", "foe", "*", 0);

    table_init(&s->exp.dungeons, 1, 4);
    table_set_text(&s->exp.dungeons, 0, 1, "TestDungeon");
    table_init(&s->exp.floors, 1, 40);
    table_set_int(&s->exp.floors, 0, 0, 1);
    table_set_int(&s->exp.floors, 0, 1, 1);
    table_set_text(&s->exp.floors, 0, 4, "Floor1");
    table_set_text(&s->exp.floors, 0, 30, "FastFoe");
    table_set_int(&s->exp.floors, 0, 32, 100);

    s->mode = MODE_DUNGEON;
    s->exp.active = true;
    s->exp.dungeon = 1;
    s->exp.floor = 1;
    s->exp.row = 0;
    s->vm.rng = 12345;
    sa_exp_add_group_at(s, "FastFoe", 0, 0);
    assert(sa_exp_special(s, 10, 50, 0));
    sa_exp_force_battle(s);
    assert(s->battle.open);
    assert(s->battle.orderCount == 2);
    assert(!s->battle.f[s->battle.order[0]].enemy);
    assert(s->battle.f[s->battle.order[0]].stat[STAT_SPEED] == 55);

    sa_test_free(s);
}

static void test_missing_battle_group_frees_backdrop(void) {
    SA *s = sa_test_new();
    Image *backdrop = sa_image_new(8, 8);
    assert(!sa_battle_begin(&s->battle, &s->vfs, "NoSuchGroup", NULL, backdrop, 0, 1));
    sa_test_free(s);
}

static void test_equip_scroll(void) {
    SA *s = sa_test_new();
    table_init(&s->party.units, 1, 64);
    add_unit_row(&s->party.units, 0, 1, "darkus", "Darkus", 170, 50, 10, 1);
    sa_party_new_game(&s->party, &s->vfs);

    table_init(&s->equip.items, 30, 10);
    for (int i = 0; i < 30; i++) {
        char name[24];
        snprintf(name, sizeof name, "Sword%02d", i);
        table_set_int(&s->equip.items, i, 0, 100 + i);
        table_set_text(&s->equip.items, i, 1, name);
        table_set_int(&s->equip.items, i, 3, -1);
        table_set_text(&s->equip.items, i, 5, "剣");
        sa_party_add_item(&s->party, 100 + i, 1);
    }

    sa_equip_open(s);
    vnsystemaoi_wheel((VNSystemAoi *)s, -5);
    s->mouseX = 625 + 10;
    s->mouseY = 76 + 22 * 26 + 5;
    s->clicked = true;
    sa_equip_frame(s);
    s->mouseX = 2 + 10;
    s->mouseY = 76 + 5;
    s->clicked = true;
    sa_equip_frame(s);
    assert(s->party.equip[PARTY_FRONT + 1] == 127);

    s->mouseX = 900 + 5;
    s->mouseY = 686 + 5;
    s->clicked = true;
    sa_equip_frame(s);
    s->mouseX = 625 + 10;
    s->mouseY = 76 + 22 * 26 + 5;
    s->clicked = true;
    sa_equip_frame(s);
    s->mouseX = 2 + 10;
    s->mouseY = 76 + 5;
    s->clicked = true;
    sa_equip_frame(s);
    assert(s->party.equip[PARTY_FRONT + 1] == 128);

    sa_test_free(s);
}

static void test_key_ignored_when_backlog_open(void) {
    SA *s = sa_test_new();
    s->mode = MODE_STORY;
    s->hover = -1;
    s->vm.depth = 1;
    s->vm.state = VM_WAIT_CHOICE;
    s->vm.choiceCount = 2;
    s->vm.choice[0].label = sa_strdup("First");
    s->vm.choice[0].target = 10;
    s->vm.choice[1].label = sa_strdup("Second");
    s->vm.choice[1].target = 20;
    char *line = "Hello";
    sa_log_add(&s->log, "Speaker", "", &line, 1);

    vnsystemaoi_wheel((VNSystemAoi *)s, 1);
    assert(s->log.open);
    vnsystemaoi_key((VNSystemAoi *)s, 0x0d, true);
    vnsystemaoi_key((VNSystemAoi *)s, 0x20, true);
    vnsystemaoi_key((VNSystemAoi *)s, 0x28, true);
    assert(s->vm.state == VM_WAIT_CHOICE);
    assert(s->vm.choiceCount == 2);
    assert(s->hover == -1);
    assert(!s->clicked);

    s->log.open = false;
    s->mode = MODE_OPTION;
    vnsystemaoi_key((VNSystemAoi *)s, 0x0d, true);
    assert(s->vm.state == VM_WAIT_CHOICE);
    assert(s->vm.choiceCount == 2);

    s->mode = MODE_STORY;
    s->clicked = false;
    vnsystemaoi_key((VNSystemAoi *)s, 0x0d, true);
    assert(s->vm.state == VM_RUN);
    assert(s->vm.choiceCount == 0);

    sa_log_free(&s->log);
    sa_test_free(s);
}

static void test_shop_blocks_selling_bench_equipped(void) {
    SA *s = sa_test_new();
    table_init(&s->party.units, 2, 64);
    add_unit_row(&s->party.units, 0, 1, "darkus", "Darkus", 170, 50, 10, 1);
    add_unit_row(&s->party.units, 1, 2, "ally", "Ally", 120, 40, 5, 1);
    sa_party_new_game(&s->party, &s->vfs);
    assert(sa_party_join(&s->party, &s->vfs, "ally"));

    table_init(&s->equip.items, 1, 35);
    table_set_int(&s->equip.items, 0, 0, 100);
    table_set_text(&s->equip.items, 0, 1, "BenchSword");
    table_set_int(&s->equip.items, 0, 3, -1);
    table_set_int(&s->equip.items, 0, 7, 0);
    table_set_int(&s->equip.items, 0, 9, 400);
    table_set_text(&s->equip.items, 0, 32, "");
    table_set_text(&s->equip.items, 0, 33, "");
    sa_party_add_item(&s->party, 100, 1);
    s->party.bench[0].equip = 100;

    sa_shop_open(s);
    s->mouseX = 765 + 10;
    s->mouseY = 74 + 10;
    s->clicked = true;
    sa_shop_frame(s);
    assert(s->shop.trade[0] == 0);
    s->mouseX = 1048 + 10;
    s->mouseY = 620 + 10;
    s->clicked = true;
    sa_shop_frame(s);
    assert(sa_party_item_count(&s->party, 100) == 1);
    assert(s->vm.c[C_MONEY] == 0);

    sa_party_add_item(&s->party, 100, 1);
    s->mouseX = 765 + 10;
    s->mouseY = 74 + 10;
    s->clicked = true;
    sa_shop_frame(s);
    s->clicked = true;
    sa_shop_frame(s);
    assert(s->shop.trade[0] == -1);
    s->mouseX = 1048 + 10;
    s->mouseY = 620 + 10;
    s->clicked = true;
    sa_shop_frame(s);
    assert(sa_party_item_count(&s->party, 100) == 1);
    assert(s->vm.c[C_MONEY] == 100);

    sa_test_free(s);
}

static void test_shop_hover_over_100_items(void) {
    SA *s = sa_test_new();
    table_init(&s->equip.items, 120, 35);
    for (int i = 0; i < 120; i++) {
        char name[24];
        snprintf(name, sizeof name, "Item%03d", i);
        table_set_int(&s->equip.items, i, 0, i + 1);
        table_set_text(&s->equip.items, i, 1, name);
        table_set_int(&s->equip.items, i, 3, -1);
        table_set_int(&s->equip.items, i, 7, 0);
        table_set_int(&s->equip.items, i, 9, 100);
        table_set_text(&s->equip.items, i, 32, "");
        table_set_text(&s->equip.items, i, 33, "");
    }
    s->vm.c[C_MONEY] = 10000;
    sa_party_add_item(&s->party, 1, 5);

    sa_shop_open(s);
    sa_shop_wheel(s, -100);

    s->mouseX = 241 + 10;
    s->mouseY = 74 + 10;
    s->clicked = true;
    sa_shop_frame(s);
    assert(s->shop.focus == 100);
    assert(s->shop.trade[0] == 0);

    s->mouseX = 693 + 10;
    s->mouseY = 74 + 10;
    s->clicked = true;
    sa_shop_frame(s);
    assert(s->shop.trade[100] == 1);
    assert(s->shop.trade[0] == 0);

    s->mouseX = 837 + 10;
    s->mouseY = 74 + 10;
    s->clicked = true;
    sa_shop_frame(s);
    assert(s->shop.trade[100] == 0);

    sa_test_free(s);
}

static void test_pcsave_clears_previous_maps(void) {
    char dir[] = "/tmp/satest-maps-XXXXXX";
    assert(mkdtemp(dir));
    u8 *img = sa_alloc(1128076);
    build_pc_save_image(img, 2);
    size_t packedSize = 0;
    u8 *packed = vnsystemaoi_pack(img, 1128076, &packedSize);
    assert(packed != NULL);
    char *origPath = sa_fmt("%s/orig.dat", dir);
    char *savedPath = sa_fmt("%s/saved.dat", dir);
    assert(sa_write_file(origPath, packed, packedSize));
    free(packed);
    free(img);

    SA *s1 = sa_test_new();
    SA *s2 = sa_test_new();
    init_many_units(s1, 2);
    init_many_units(s2, 2);
    s1->exp.explored[3][2][1 * DUN_SIDE + 1] = true;
    s1->exp.passages[3][2][1 * DUN_SIDE + 1] = PASS_SOUTH;
    s1->exp.floorInfo[3][2][0] = 7;

    assert(sa_pcsave_read(s1, origPath));
    assert(s1->exp.explored[1][2][3 * DUN_SIDE + 4]);
    assert(!s1->exp.explored[3][2][1 * DUN_SIDE + 1]);
    assert(s1->exp.passages[3][2][1 * DUN_SIDE + 1] == 0);
    assert(s1->exp.floorInfo[3][2][0] == 0);

    assert(sa_pcsave_write(s1, savedPath));
    assert(sa_pcsave_read(s2, savedPath));
    assert(s2->exp.explored[1][2][3 * DUN_SIDE + 4]);
    assert(!s2->exp.explored[3][2][1 * DUN_SIDE + 1]);
    assert(s2->exp.passages[3][2][1 * DUN_SIDE + 1] == 0);
    assert(s2->exp.floorInfo[3][2][0] == 0);

    sa_test_free(s1);
    sa_test_free(s2);
    free(origPath);
    free(savedPath);
    rm_tree(dir);
}

static void test_sidecar_roundtrip_and_truncation(void) {
    char dir[] = "/tmp/satest-sidecar-XXXXXX";
    assert(mkdtemp(dir));

    SA *s1 = sa_test_new();
    s1->saveDir = sa_strdup(dir);
    init_many_units(s1, 5);
    sa_party_new_game(&s1->party, &s1->vfs);
    for (int i = 2; i <= 5; i++) {
        char key[16];
        snprintf(key, sizeof key, "u%d", i);
        assert(sa_party_join(&s1->party, &s1->vfs, key));
    }
    sa_party_set_reserve(&s1->party, 0, 0);
    s1->party.post[1] = 4;
    sa_party_add_item(&s1->party, 100, 3);
    s1->party.equip[PARTY_FRONT + 1] = 100;
    s1->vm.c[C_TURN] = 12;
    s1->vm.c[C_MONEY] = 777;
    s1->vm.f[50] = 1;
    s1->vm.g[5] = 9;
    s1->town.cell[0] = (Facility){100, 2, 11, 1};
    s1->exp.explored[1][1][2 * DUN_SIDE + 3] = true;
    s1->exp.passages[1][1][2 * DUN_SIDE + 3] = PASS_EAST;
    s1->exp.floorInfo[1][1][0] = 3;
    s1->dungeon.editCount = 1;
    s1->dungeon.edit[0] = (DunEdit){1 << 16 | 1 << 8, 2, 3, 20, 100, 0};

    assert(sa_save_write(s1, 0, 7));

    SA *s2 = sa_test_new();
    s2->saveDir = sa_strdup(dir);
    init_many_units(s2, 5);
    assert(sa_save_read(s2, 0));
    assert_parties_equal(&s1->party, &s2->party);
    assert(s2->vm.c[C_TURN] == 12);
    assert(s2->vm.c[C_MONEY] == 777);
    assert(s2->vm.f[50] == 1);
    assert(s2->vm.g[5] == 9);
    assert(s2->exp.explored[1][1][2 * DUN_SIDE + 3]);

    assert(sa_save_write(s2, 1, 8));
    SA *s3 = sa_test_new();
    s3->saveDir = sa_strdup(dir);
    init_many_units(s3, 5);
    assert(sa_save_read(s3, 1));
    assert_parties_equal(&s2->party, &s3->party);
    assert(s3->vm.c[C_TURN] == 12 && s3->vm.c[C_MONEY] == 777 && s3->vm.g[5] == 9);

    char *sidePath = sa_fmt("%s/vndegen/slot00.sav", dir);
    size_t sideSize = 0;
    u8 *sideData = sa_read_file(sidePath, &sideSize);
    assert(sideData != NULL && sideSize > 200);
    assert(sa_write_file(sidePath, sideData, sideSize - 1));
    free(sideData);

    SA *s4 = sa_test_new();
    s4->saveDir = sa_strdup(dir);
    init_many_units(s4, 5);
    s4->vm.c[C_TURN] = 999;
    s4->vm.g[5] = 77;
    assert(sa_save_read(s4, 0));
    assert(s4->vm.c[C_TURN] == 12);
    assert(s4->vm.c[C_MONEY] == 777);
    assert(s4->vm.g[5] == 77);
    assert_parties_equal(&s1->party, &s4->party);

    free(sidePath);
    sa_test_free(s1);
    sa_test_free(s2);
    sa_test_free(s3);
    sa_test_free(s4);
    rm_tree(dir);
}

static int run_tool(const char *bin, char *const argv[], char *out, size_t outSize) {
    int pfd[2];
    assert(pipe(pfd) == 0);
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);
        execv(bin, argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t got = 0;
    while (got + 1 < outSize) {
        ssize_t r = read(pfd[0], out + got, outSize - 1 - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    out[got] = 0;
    close(pfd[0]);
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void test_satool_codec_missing(const char *satool) {
    char dir[] = "/tmp/satest-codec-XXXXXX";
    assert(mkdtemp(dir));
    char *good = sa_fmt("%s/five.dat", dir);
    assert(sa_write_file(good, "12345", 5));
    char *missing = sa_fmt("%s/missing.dat", dir);
    char *args[] = {(char *)satool, "codec", good, missing, NULL};
    char out[1024];
    int rc = run_tool(satool, args, out, sizeof out);
    assert(rc == 1);
    char *second = strstr(out, missing);
    assert(second != NULL);
    assert(strstr(second, "repacked 0 of 0, different") != NULL);
    free(good);
    free(missing);
    rm_tree(dir);
}

static void test_satool_box_write_failure(const char *satool) {
    char dir[] = "/tmp/satest-box-XXXXXX";
    assert(mkdtemp(dir));
    u8 body[4] = {1, 2, 3, 4};
    TestFile entries[1] = {{"e0", body, sizeof body}};
    size_t boxSize = 0;
    u8 *boxData = make_box(entries, 1, &boxSize);
    TestFile vfsFiles[1] = {{"x.box", boxData, boxSize}};
    char *vfsPath = sa_fmt("%s/box.vfs", dir);
    write_vfs(vfsPath, vfsFiles, 1);
    free(vfsPath);
    free(boxData);

    char *badOut = sa_fmt("%s/missing-folder", dir);
    char *args[] = {(char *)satool, dir, "box", "x.box", badOut, NULL};
    char out[512];
    int rc = run_tool(satool, args, out, sizeof out);
    assert(rc == 1);
    free(badOut);
    rm_tree(dir);
}

static void test_satool_wav_unwritable(const char *satool) {
    char dir[] = "/tmp/satest-wav-XXXXXX";
    assert(mkdtemp(dir));
    u8 dummy[4] = {0};
    TestFile vfsFiles[1] = {{"dummy.bin", dummy, sizeof dummy}};
    char *vfsPath = sa_fmt("%s/box.vfs", dir);
    write_vfs(vfsPath, vfsFiles, 1);
    free(vfsPath);

    char *badWav = sa_fmt("%s/missing-folder/out.wav", dir);
    char *args[] = {(char *)satool, dir, "wav", "voice", badWav, NULL};
    char out[512];
    int rc = run_tool(satool, args, out, sizeof out);
    assert(rc == 1);
    free(badWav);
    rm_tree(dir);
}

static void test_crystal_bounds(void) {
    char dir[] = "/tmp/satest-crystal-XXXXXX";
    assert(mkdtemp(dir));
    size_t base = 48 + (size_t)(4 * 4) * 104;
    size_t total = base + 4 + 12 + 2 * 8;
    u8 *map = sa_alloc(total);
    wr32(map + 4, 4);
    wr32(map + 8, 4);
    wr32(map + 44, 2);
    wr32(map + base + 16, 100000);
    wr32(map + base + 20, 0);
    wr32(map + base + 24, 1);
    wr32(map + base + 28, 2);
    TestFile files[1] = {{"mp0101.amd", map, total}};
    char *vfsPath = sa_fmt("%s/map.vfs", dir);
    write_vfs(vfsPath, files, 1);
    free(vfsPath);
    free(map);

    SA *s = sa_test_new();
    assert(sa_vfs_open(&s->vfs, dir));
    assert(sa_dungeon_read_map(&s->dungeon, &s->vfs, "mp0101.amd"));
    assert(s->dungeon.crystalCount == 1);
    assert(s->dungeon.crystal[0][0] == 1 && s->dungeon.crystal[0][1] == 2);

    s->exp.dungeon = 1;
    s->exp.floor = 1;
    s->exp.floorInfo[1][1][1] = 0x81 | (0x81 << 8);
    s->dungeon.crystal[1][0] = 100000;
    s->dungeon.crystal[1][1] = 0;
    s->dungeon.crystalCount = 2;
    s->dungeon.cell[2 * DUN_SIDE + 1][6] = 60;
    sa_actions_enter(s);
    assert(s->dungeon.cell[2 * DUN_SIDE + 1][6] == 61);

    sa_test_free(s);
    rm_tree(dir);
}

static void test_carry_write_failure_logged(void) {
    char dir[] = "/tmp/satest-carry-XXXXXX";
    assert(mkdtemp(dir));
    char *blocker = sa_fmt("%s/notadir", dir);
    assert(sa_write_file(blocker, "x", 1));
    char *logPath = sa_fmt("%s/log.txt", dir);

    SA *s = sa_test_new();
    s->saveDir = sa_strdup(blocker);
    s->logFile = fopen(logPath, "w");
    assert(s->logFile != NULL);
    sa_carry_register(s);
    fclose(s->logFile);
    s->logFile = NULL;

    size_t n = 0;
    u8 *log = sa_read_file(logPath, &n);
    assert(log != NULL);
    assert(strstr((const char *)log, "carry-over registered") == NULL);
    assert(strstr((const char *)log, "failed") != NULL);
    free(log);
    free(blocker);
    free(logPath);
    sa_test_free(s);
    rm_tree(dir);
}

static void test_failed_resume_clears_flag(void) {
    SA *s = sa_test_new();
    sa_exp_resume(s, 99, 99, 0, 0, DIR_N, false);
    assert(!s->exp.resuming);
    sa_test_free(s);
}

static void test_extra_crafted_sam_vfs(void) {
    char dir[] = "/tmp/satest-sam-XXXXXX";
    assert(mkdtemp(dir));
    u8 sam[16 + 4 + 8 + 4] = {0};
    sam[0] = 'V';
    sam[1] = 'F';
    wr16(sam + 2, 0x200);
    wr16(sam + 4, 1);
    wr16(sam + 6, 4);
    wr32(sam + 16 + 4, 2);
    sam[16 + 4 + 8] = 'a';
    char *samPath = sa_fmt("%s/sam.vfs", dir);
    assert(sa_write_file(samPath, sam, sizeof sam));
    free(samPath);

    SA *s = sa_test_new();
    s->gameDir = sa_strdup(dir);
    s->saveDir = sa_strdup(dir);
    sa_extra_init(s);
    assert(s->extra.sampleCount == 0);
    sa_test_free(s);
    rm_tree(dir);
}

static void test_extra_wheel_ignores_view_page(void) {
    SA *s = sa_test_new();
    table_init(&s->extra.cg, 200, 2);
    s->mode = MODE_EXTRA;
    s->extra.page = 2;
    s->extra.scroll = 20;
    sa_extra_wheel(s, -1);
    sa_extra_wheel(s, 1);
    assert(s->extra.scroll == 20);

    s->extra.page = 1;
    sa_extra_wheel(s, -1);
    assert(s->extra.scroll == 21);

    sa_test_free(s);
}

static void test_pcsave_stock_counts_bench_equipped(void) {
    char dir[] = "/tmp/satest-stock-XXXXXX";
    assert(mkdtemp(dir));
    SA *s1 = sa_test_new();
    SA *s2 = sa_test_new();
    init_many_units(s1, 2);
    init_many_units(s2, 2);
    sa_party_new_game(&s1->party, &s1->vfs);
    assert(sa_party_join(&s1->party, &s1->vfs, "u2"));
    sa_party_add_item(&s1->party, 100, 2);
    s1->party.bench[0].equip = 100;

    char *path = sa_fmt("%s/save.dat", dir);
    assert(sa_pcsave_write(s1, path));
    size_t packedSize = 0, rawSize = 0;
    u8 *packed = sa_read_file(path, &packedSize);
    assert(packed != NULL);
    u8 *img = vnsystemaoi_unpack(packed, packedSize, &rawSize);
    assert(img != NULL && rawSize == 1128076);
    assert(rd32(img + 1004728 + 0) == 100);
    assert(rd32(img + 1004728 + 4) == 1);
    assert(rd32(img + 1004728 + 8) == 1);
    free(img);
    free(packed);

    assert(sa_pcsave_read(s2, path));
    assert_parties_equal(&s1->party, &s2->party);

    free(path);
    sa_test_free(s1);
    sa_test_free(s2);
    rm_tree(dir);
}

static void test_pvm_nested_layer_capacity(void) {
    char *buf = sa_alloc(65536);
    size_t p = (size_t)snprintf(buf, 65536, "Layer(parent) {\n");
    for (int i = 0; i < 64; i++) {
        p += (size_t)snprintf(buf + p, 65536 - p, "  Vertex([%d,0,0],[0,1,0],[0,0])\n", i);
        p += (size_t)snprintf(buf + p, 65536 - p, "  Face(0,0,0)\n");
    }
    p += (size_t)snprintf(buf + p, 65536 - p, "  Layer(child) {\n  }\n");
    p += (size_t)snprintf(buf + p, 65536 - p, "  Vertex([64,0,0],[0,1,0],[0,0])\n  Face(0,0,0)\n}\n");
    Pvm m;
    assert(sa_pvm_parse(&m, (const u8 *)buf, p));
    assert(m.count == 2);
    assert(m.layer[0].vcount == 65);
    assert(m.layer[0].tcount == 65);
    assert(m.layer[0].v[64].pos[0] == 64.0f);
    sa_pvm_free(&m);
    free(buf);

    const char *pvm2 = "Layer(parent) { Layer(child) { Vertex([1,0,0],[0,1,0],[0,0]) } Vertex([2,0,0],[0,1,0],[0,0]) }";
    assert(sa_pvm_parse(&m, (const u8 *)pvm2, strlen(pvm2)));
    assert(m.layer[0].vcount == 1 && m.layer[0].v[0].pos[0] == 2.0f);
    sa_pvm_free(&m);
}

static void test_save_delete_case_insensitive(void) {
    char dir[] = "/tmp/satest-del-XXXXXX";
    assert(mkdtemp(dir));
    char *savDir = sa_fmt("%s/bunny3.sav", dir);
    char *vnDir = sa_fmt("%s/VNDEGEN", dir);
    assert(mkdir(savDir, 0755) == 0);
    assert(mkdir(vnDir, 0755) == 0);

    u8 *img = sa_alloc(1128076);
    build_pc_save_image(img, 1);
    size_t packedSize = 0;
    u8 *packed = vnsystemaoi_pack(img, 1128076, &packedSize);
    assert(packed != NULL);
    char *pcPath = sa_fmt("%s/bunny301.dat", savDir);
    char *sidePath = sa_fmt("%s/SLOT01.SAV", vnDir);
    assert(sa_write_file(pcPath, packed, packedSize));
    assert(sa_write_file(sidePath, "side", 4));
    free(packed);
    free(img);

    SA *s = sa_test_new();
    s->saveDir = sa_strdup(dir);
    SaveSummary sum;
    assert(sa_save_summary(s, 1, &sum));
    sa_save_delete(s, 1);
    assert(!sa_save_summary(s, 1, &sum));
    assert(access(pcPath, F_OK) != 0);
    assert(access(sidePath, F_OK) != 0);

    free(savDir);
    free(vnDir);
    free(pcPath);
    free(sidePath);
    sa_test_free(s);
    rm_tree(dir);
}

static void test_malformed_wav_no_hang(void) {
    char dir[] = "/tmp/satest-badwav-XXXXXX";
    assert(mkdtemp(dir));
    u8 wav[20] = {'R', 'I', 'F', 'F', 12, 0, 0, 0, 'W', 'A', 'V', 'E', 'J', 'U', 'N', 'K', 0xf8, 0xff, 0xff, 0xff};
    TestFile files[1] = {{"bad.wav", wav, sizeof wav}};
    char *vfsPath = sa_fmt("%s/se.vfs", dir);
    write_vfs(vfsPath, files, 1);
    free(vfsPath);

    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        alarm(2);
        Vfs v;
        if (!sa_vfs_open(&v, dir)) _exit(2);
        Mixer *m = sa_mixer_new(44100, &v);
        sa_play(m, CH_SE, 0, "bad.wav", false);
        bool playing = sa_playing(m, CH_SE, 0);
        sa_mixer_free(m);
        sa_vfs_close(&v);
        _exit(playing ? 3 : 0);
    }
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    rm_tree(dir);
}

int main(int argc, char **argv) {
    const char *satool = argc > 1 ? argv[1] : NULL;
    test_unbench_sole_fielded_unit();
    test_chain_battle();
    test_pcsave_many_members_roundtrip();
    test_resume_preserves_counters();
    test_speed_special_round_one_order();
    test_missing_battle_group_frees_backdrop();
    test_equip_scroll();
    test_key_ignored_when_backlog_open();
    test_shop_blocks_selling_bench_equipped();
    test_shop_hover_over_100_items();
    test_pcsave_clears_previous_maps();
    test_sidecar_roundtrip_and_truncation();
    test_crystal_bounds();
    test_carry_write_failure_logged();
    test_failed_resume_clears_flag();
    test_extra_crafted_sam_vfs();
    test_extra_wheel_ignores_view_page();
    test_pcsave_stock_counts_bench_equipped();
    test_pvm_nested_layer_capacity();
    test_save_delete_case_insensitive();
    test_malformed_wav_no_hang();
    if (satool) {
        test_satool_codec_missing(satool);
        test_satool_box_write_failure(satool);
        test_satool_wav_unwritable(satool);
    }
    printf("satest: all passed\n");
    return 0;
}
