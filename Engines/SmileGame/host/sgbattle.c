#include "hostpng.h"
#define SGTEST_NO_CHECK
#include "sgtest.h"

#ifdef SG_SDL
#include "sgplay.h"
#endif

static bool set_party(SG *g, const char *spec) {
    Party *p = &sgb(g)->party;
    p->count = 0;
    char buf[512];
    snprintf(buf, sizeof buf, "%s", spec);
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        int level = 0;
        char *at = strchr(tok, '@');
        if (at) {
            *at = 0;
            level = atoi(at + 1);
        }
        const HeroDef *h = hero_named(&sgb(g)->tables, tok);
        if (!h) {
            fprintf(stderr, "no hero %s\n", tok);
            return false;
        }
        party_add_hero(g, h->id);
        Member *m = &p->members[p->count - 1];
        if (level > 0) {
            m->level = level;
            m->exp = battle_exp_for_level(level);
        }
        m->hp = member_max_hp(&sgb(g)->tables, m);
        m->mp = member_max_mp(&sgb(g)->tables, m);
    }
    return p->count > 0;
}

static bool find_monsters(SG *g, const char *spec, BattleSetup *out) {
    memset(out, 0, sizeof *out);
    char buf[512];
    snprintf(buf, sizeof buf, "%s", spec);
    Tables *t = &sgb(g)->tables;
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        bool found = false;
        for (int i = 0; i < t->monsterCount && !found; i++)
            if (strcmp(t->monsters[i].name, tok) == 0 && out->count < BATTLE_MAX_MONSTERS) {
                out->monsters[out->count++] = t->monsters[i].id;
                found = true;
            }
        if (!found) {
            fprintf(stderr, "no monster %s\n", tok);
            return false;
        }
    }
    return out->count > 0;
}

static bool shot(SG *g, const char *dir, const char *name) {
    char path[1400];
    snprintf(path, sizeof path, "%s/%s.png", dir, name);
    if (!write_png(path, g->fb, g->w, g->h, 1, 1)) {
        fprintf(stderr, "can't write %s\n", path);
        return false;
    }
    printf("shot %s phase %s\n", path, battle_phase(g));
    return true;
}

static int usage(void) {
    fprintf(stderr, "usage: sgbattle <game> <out|-> [seed:n] party:Name[@lv],... troop:<script guid prefix>|monsters:Name,... [bg:<map name>]\n"
                    "       [wait:ms] [key:vk] [shot:name] [attack:n] [until:phase]\n");
    return 2;
}

int main(int argc, char **argv) {
    if (argc < 4) return usage();
    const char *out = argv[2];
    bool play = strcmp(out, "-") == 0;
    char log[1024];
    snprintf(log, sizeof log, "%s/sgbattle.log", play ? "." : out);
    VNSmileGameConfig cfg = {.gameDir = argv[1], .saveDir = play ? NULL : out, .logPath = play ? "/dev/stderr" : log, .audioRate = 44100};
    char err[512];
    SG *g = (SG *)vnsmilegame_open(&cfg, err, sizeof err);
    if (!g) {
        fprintf(stderr, "open failed: %s\n", err);
        return 1;
    }
    BattleSetup setup = {0};
    bool haveTroop = false;
    int i = 3;
    for (; i < argc; i++) {
        const char *c = argv[i];
        if (strncmp(c, "seed:", 5) == 0) battle_seed(g, (u32)strtoul(c + 5, NULL, 0));
        else if (strncmp(c, "party:", 6) == 0) {
            press(g, 0x0d);
            interp_free(&g->interp);
            g->fadeLevel = g->fadeTo = 0;
            g->fadeTotal = 0;
            if (!set_party(g, c + 6)) return 1;
        } else if (strncmp(c, "troop:", 6) == 0) {
            haveTroop = find_battle_script(g, c + 6, &setup);
            if (!haveTroop) fprintf(stderr, "no battle command in script %s\n", c + 6);
        } else if (strncmp(c, "monsters:", 9) == 0) {
            haveTroop = find_monsters(g, c + 9, &setup);
        } else if (strncmp(c, "bg:", 3) == 0) {
            for (int f = 0; f < g->data.mapCount; f++) {
                Map m;
                const SgrRec *r = NULL;
                for (int k = 0; k < g->data.maps[f].count && !r; k++)
                    if (g->data.maps[f].recs[k].type == SGR_MAP) r = &g->data.maps[f].recs[k];
                if (r && map_parse(&m, r)) {
                    if (strcmp(m.name, c + 3) == 0) setup.background = m.id;
                    map_free(&m);
                }
            }
        } else {
            break;
        }
    }
    if (!haveTroop) return usage();
    sg_battle_start(g, &setup);
#ifdef SG_SDL
    if (play) {
        sgplay_loop((VNSmileGame *)g, "sgbattle", false);
        vnsmilegame_close((VNSmileGame *)g);
        return 0;
    }
#endif
    run(g, 16);
    for (; i < argc; i++) {
        const char *c = argv[i];
        int k, ms;
        char name[256];
        if (sscanf(c, "wait:%d", &ms) == 1) run(g, ms);
        else if (sscanf(c, "key:%i", &k) == 1) press(g, k);
        else if (sscanf(c, "shot:%255s", name) == 1) {
            if (!shot(g, out, name)) {
                vnsmilegame_close((VNSmileGame *)g);
                return 1;
            }
        } else if (sscanf(c, "attack:%d", &k) == 1) {
            for (int n = 0; n < k && sg_battle_active(g); n++) {
                for (int t = 0; t < 400 && sg_battle_active(g) && strcmp(battle_phase(g), "command") != 0 &&
                                strcmp(battle_phase(g), "result") != 0 && strcmp(battle_phase(g), "gameover") != 0;
                     t++)
                    run(g, 16);
                if (strcmp(battle_phase(g), "command") != 0) break;
                press(g, 0x0d);
                press(g, 0x0d);
            }
        } else if (sscanf(c, "until:%255s", name) == 1) {
            for (int t = 0; t < 4000 && sg_battle_active(g) && strcmp(battle_phase(g), name) != 0; t++) run(g, 16);
        } else {
            fprintf(stderr, "unknown command %s\n", c);
        }
    }
    printf("phase %s result %d active %d\n", battle_phase(g), sg_battle_result(g), sg_battle_active(g));
    Party *p = &sgb(g)->party;
    for (int m = 0; m < p->count; m++) {
        const HeroDef *h = hero_def(&sgb(g)->tables, p->members[m].hero);
        printf("member %s lv %d exp %d hp %d mp %d\n", h ? h->name : "?", p->members[m].level, p->members[m].exp, p->members[m].hp,
               p->members[m].mp);
    }
    printf("money %d\n", p->money);
    vnsmilegame_close((VNSmileGame *)g);
    return 0;
}
