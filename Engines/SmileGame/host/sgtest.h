#ifndef SGTEST_H
#define SGTEST_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sg.h"

enum {
    VK_LEFT = 0x25,
    VK_UP = 0x26,
    VK_RIGHT = 0x27,
    VK_DOWN = 0x28,
    VK_OK = 0x0d,
    VK_CANCEL = 0x1b,
    VK_ESC = 0x1b,
};

#ifndef SGTEST_NO_CHECK
static int failures, checks;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(cond)) {                                                                                                 \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond);                                                 \
        }                                                                                                              \
    } while (0)

static inline int sgtest_done(void) {
    printf("%d checks, %d failed\n", checks, failures);
    if (failures) return 1;
    return checks == 0 ? 77 : 0;
}
#endif

static inline Guid guid(const char *s) {
    Guid g = {{0}};
    guid_parse(s, &g);
    return g;
}

static inline void run(SG *g, int ms) {
    for (int t = 0; t < ms; t += 16) vnsmilegame_frame((VNSmileGame *)g, 16);
}

static inline void press_ms(SG *g, int vk, int holdMs, int restMs) {
    vnsmilegame_key((VNSmileGame *)g, vk, true);
    run(g, holdMs);
    vnsmilegame_key((VNSmileGame *)g, vk, false);
    run(g, restMs);
}

static inline void press(SG *g, int vk) { press_ms(g, vk, 48, 32); }

static inline void press48(SG *g, int vk) { press_ms(g, vk, 48, 48); }

static inline void press_hold(SG *g, int vk, int holdMs) { press_ms(g, vk, holdMs, 32); }

static inline void press_slow(SG *g, int vk, int holdMs) { press_ms(g, vk, holdMs, 400); }

static inline SG *open_game(const char *dir, const char *saveDir) {
    VNSmileGameConfig cfg = {.gameDir = dir, .saveDir = saveDir, .audioRate = 44100};
    char err[512];
    SG *g = (SG *)vnsmilegame_open(&cfg, err, sizeof err);
    if (!g) fprintf(stderr, "open %s: %s\n", dir, err);
    return g;
}

static inline SG *open_title(const char *dir, const char *saveDir) {
    SG *g = open_game(dir, saveDir);
    if (!g) return NULL;
    run(g, 16);
    if (g->titleCursor == 1) press(g, VK_UP);
    return g;
}

#ifndef SGTEST_NO_CHECK
static inline SG *new_game(const char *dir, const char *saveDir) {
    SG *g = open_game(dir, saveDir ? saveDir : "/nonexistent-sgtest");
    CHECK(g != NULL);
    if (!g) return NULL;
    run(g, 16);
    if (g->titleCursor == 1) press(g, VK_UP);
    press(g, VK_OK);
    run(g, 200);
    interp_free(&g->interp);
    return g;
}
#endif

static inline const HeroDef *hero_named(const Tables *t, const char *name) {
    for (int i = 0; i < t->heroCount; i++)
        if (strcmp(t->heroes[i].name, name) == 0) return &t->heroes[i];
    return NULL;
}

static inline const ItemDef *item_named(const Tables *t, const char *name) {
    for (int i = 0; i < t->itemCount; i++)
        if (t->items[i].name && strcmp(t->items[i].name, name) == 0) return &t->items[i];
    return NULL;
}

static inline const SkillDef *skill_named(const Tables *t, const char *name) {
    for (int i = 0; i < t->skillCount; i++)
        if (strcmp(t->skills[i].name, name) == 0) return &t->skills[i];
    return NULL;
}

static inline const MonsterDef *monster_named(const Tables *t, const char *name) {
    for (int i = 0; i < t->monsterCount; i++)
        if (strcmp(t->monsters[i].name, name) == 0) return &t->monsters[i];
    return NULL;
}

static inline Member *member_named(SG *g, const char *name) {
    Party *p = &sgb(g)->party;
    for (int i = 0; i < p->count + p->reserveCount; i++) {
        Member *m = i < p->count ? &p->members[i] : &p->reserve[i - p->count];
        const HeroDef *h = hero_def(&sgb(g)->tables, m->hero);
        if (h && strcmp(h->name, name) == 0) return m;
    }
    return NULL;
}

#ifndef SGTEST_NO_CHECK
static inline Member *join_hero(SG *g, const char *name, int level) {
    Party *p = &sgb(g)->party;
    const HeroDef *h = hero_named(&sgb(g)->tables, name);
    CHECK(h != NULL);
    if (!h) return NULL;
    if (!party_has_hero(p, h->id)) party_add_hero(g, h->id);
    for (int i = 0; i < p->count; i++)
        if (guid_eq(p->members[i].hero, h->id)) {
            member_set_level(&sgb(g)->tables, &p->members[i], level);
            p->members[i].hp = member_max_hp(&sgb(g)->tables, &p->members[i]);
            return &p->members[i];
        }
    return NULL;
}
#endif

static inline Guid map_named(SG *g, const char *name) {
    for (int f = 0; f < g->data.mapCount; f++)
        for (int i = 0; i < g->data.maps[f].count; i++) {
            const SgrRec *r = &g->data.maps[f].recs[i];
            if (r->type != SGR_MAP) continue;
            Map m;
            memset(&m, 0, sizeof m);
            bool ok = map_parse(&m, r) && strcmp(m.name, name) == 0;
            Guid id = m.id;
            map_free(&m);
            if (ok) return id;
        }
    return (Guid){{0}};
}

static inline bool find_battle_script(SG *g, const char *prefix, BattleSetup *out) {
    for (int f = 0; f < g->data.mapCount; f++)
        for (int i = 0; i < g->data.maps[f].count; i++) {
            const SgrRec *r = &g->data.maps[f].recs[i];
            if (r->type != SGR_EVENT || r->sub != 16 || r->size < 16) continue;
            char str[33];
            for (int k = 0; k < 16; k++) snprintf(str + k * 2, 3, "%02x", r->body[k]);
            if (strncmp(str, prefix, strlen(prefix)) != 0) continue;
            Script sc;
            if (!script_parse(&sc, r)) continue;
            bool ok = false;
            for (int k = 0; k < sc.count && !ok; k++)
                if (sc.cmds[k].type == 65) ok = battle_setup_cmd(out, &sc.cmds[k]);
            script_free(&sc);
            if (ok) return true;
        }
    return false;
}

static inline int event_named(SG *g, const char *name) {
    for (int i = 0; i < g->field.npcCount; i++)
        if (g->field.events[i].name && strcmp(g->field.events[i].name, name) == 0) return i;
    return -1;
}

static inline bool start_event_battle(SG *g, const char *eventName) {
    int ev = event_named(g, eventName);
    if (ev < 0) return false;
    const EventDef *e = &g->field.events[ev];
    bool ok = false;
    for (int sh = 0; sh < e->sheetCount && !ok; sh++) {
        const SgrRec *sr = game_record(&g->data, SGR_EVENT, 16, e->sheets[sh].script, NULL);
        Script sc;
        BattleSetup setup = {0};
        if (!sr || !script_parse(&sc, sr)) continue;
        for (int k = 0; k < sc.count && !ok; k++)
            if (sc.cmds[k].type == 65) ok = battle_setup_cmd(&setup, &sc.cmds[k]);
        script_free(&sc);
        if (ok) sg_battle_start(g, &setup);
    }
    for (int t = 0; ok && t < 15000 && strcmp(battle_phase(g), "command") != 0; t += 16) vnsmilegame_frame((VNSmileGame *)g, 16);
    return ok;
}

static inline bool read_saved(SG *g, int slot, SaveData *d) {
    char *path = sg_save_path(g, slot);
    size_t n = 0;
    u8 *data = sg_read_file(path, &n);
    free(path);
    memset(d, 0, sizeof *d);
    bool ok = data && save_parse(d, data, n);
    free(data);
    return ok;
}

static inline Cmd mk(int type, int nest, int n, const i32 *ints) {
    Cmd c = {type, nest, sg_alloc(sizeof(CmdArg) * (size_t)(n ? n : 1)), n};
    for (int i = 0; i < n; i++) c.args[i] = (CmdArg){ARG_INT, ints[i], {{0}}, NULL};
    return c;
}

static inline bool showing(SG *g, const char *text) {
    Interp *ip = &g->interp;
    return ip->active && ip->state == 1 && ip->page < ip->pageCount && strstr(ip->pages[ip->page], text);
}

static inline void warp(SG *g, const char *map, int x, int z, int dir) {
    sg_debug_warp((VNSmileGame *)g, map, x, z, dir);
    run(g, 1500);
}

static inline void walk_step(SG *g, int vk) {
    vnsmilegame_key((VNSmileGame *)g, vk, true);
    for (int t = 0; t < 1000 && !g->field.player.moving; t += 16) run(g, 16);
    vnsmilegame_key((VNSmileGame *)g, vk, false);
    for (int t = 0; t < 1000 && g->field.player.moving; t += 16) run(g, 16);
    run(g, 100);
}

static inline bool at(SG *g, int x, int z) { return (int)g->field.player.x == x && (int)g->field.player.z == z; }

static inline int cell_x(SG *g) { return (int)floorf(g->field.player.x); }

static inline int cell_z(SG *g) { return (int)floorf(g->field.player.z); }

static inline void box_mean(SG *g, int x0, int y0, int w, int h, float out[3]) {
    double s[3] = {0};
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) {
            u32 p = g->fb[(size_t)y * (size_t)g->w + (size_t)x];
            s[0] += p & 255;
            s[1] += (p >> 8) & 255;
            s[2] += (p >> 16) & 255;
        }
    for (int i = 0; i < 3; i++) out[i] = (float)(s[i] / ((double)w * h));
}

static inline int vk_of(char d) {
    switch (d) {
    case 'U': return VK_UP;
    case 'D': return VK_DOWN;
    case 'L': return VK_LEFT;
    default: return VK_RIGHT;
    }
}

static inline bool blocked_by_npc(SG *g, int x, int z) {
    for (int i = 0; i < g->field.npcCount; i++)
        if (g->field.npcs[i].visible && (int)floorf(g->field.npcs[i].x) == x && (int)floorf(g->field.npcs[i].z) == z) return true;
    return false;
}

static inline bool step_ok(SG *g, int x0, int z0, int x1, int z1) {
    return sgi_cell_free(g, x0, z0, x1, z1, -1) && !blocked_by_npc(g, x1, z1);
}

static inline bool walk_to(SG *g, int tx, int tz, bool dry) {
    const Map *m = &g->field.map;
    int n = m->w * m->h;
    int *prev = malloc(sizeof(int) * (size_t)n), *q = malloc(sizeof(int) * (size_t)n), qh = 0, qt = 0;
    for (int i = 0; i < n; i++) prev[i] = -2;
    int sx = (int)floorf(g->field.player.x), sz = (int)floorf(g->field.player.z);
    prev[sz * m->w + sx] = -1;
    q[qt++] = sz * m->w + sx;
    static const int dx[4] = {0, 1, 0, -1}, dz[4] = {-1, 0, 1, 0};
    while (qh < qt) {
        int c = q[qh++], cx = c % m->w, cz = c / m->w;
        if (cx == tx && cz == tz) break;
        for (int d = 0; d < 4; d++) {
            int nx = cx + dx[d], nz = cz + dz[d];
            if (nx < 0 || nz < 0 || nx >= m->w || nz >= m->h || prev[nz * m->w + nx] != -2) continue;
            if (!step_ok(g, cx, cz, nx, nz)) continue;
            prev[nz * m->w + nx] = c;
            q[qt++] = nz * m->w + nx;
        }
    }
    bool ok = prev[tz * m->w + tx] != -2;
    if (ok && dry) {
        int path[4096], len = 0, px = sx, pz = sz;
        for (int c = tz * m->w + tx; c != sz * m->w + sx && len < 4096; c = prev[c]) path[len++] = c;
        for (int i = len - 1; i >= 0; i--) {
            int nx = path[i] % m->w, nz = path[i] / m->w;
            putchar(nx > px ? 'R' : nx < px ? 'L' : nz > pz ? 'D' : 'U');
            px = nx, pz = nz;
        }
        putchar('\n');
    } else if (ok) {
        int path[4096], len = 0;
        for (int c = tz * m->w + tx; c != sz * m->w + sx && len < 4096; c = prev[c]) path[len++] = c;
        for (int i = len - 1; i >= 0 && ok; i--) {
            int nx = path[i] % m->w, nz = path[i] / m->w;
            int px = (int)floorf(g->field.player.x), pz = (int)floorf(g->field.player.z);
            int vk = nx > px ? VK_RIGHT : nx < px ? VK_LEFT : nz > pz ? VK_DOWN : VK_UP;
            vnsmilegame_key((VNSmileGame *)g, vk, true);
            int t = 0;
            for (; t < 2000; t += 16) {
                run(g, 16);
                if (g->interp.active || sg_battle_active(g)) break;
                if ((int)floorf(g->field.player.x) == nx && (int)floorf(g->field.player.z) == nz && !g->field.player.moving) break;
            }
            vnsmilegame_key((VNSmileGame *)g, vk, false);
            run(g, 16);
            if (g->interp.active || sg_battle_active(g)) break;
            if (t >= 2000) ok = false;
        }
    }
    free(prev);
    free(q);
    return ok;
}

#endif
