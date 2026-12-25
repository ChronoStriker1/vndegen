#include "sa.h"

#include <limits.h>

enum {
    ART_BAR,
    ART_BACKS,
    ART_FORWARD,
    ART_START,
    ART_AUTO,
    ART_GAUGE,
    ART_LOG,
    ART_NONE_ACTION,
    ART_NONE_TARGET,
    ART_HP,
    ART_MP,
    ART_SLOT,
    ART_EXP,
    ART_ACT_HEAD,
    ART_ACT_BOTTOM,
    ART_ACT_ROW,
    ART_AIM_HEAD,
    ART_AIM_BOTTOM,
    ART_AIM_ROW,
    ART_ICONS,
    ART_GAUGE_OFF,
    ART_GAUGE_VARY,
    ART_DIGITS,
    ART_BADGES,
    ART_NAMED,
    ART_MODE0 = ART_NAMED,
    ART_AIM0 = ART_MODE0 + 7,
    ART_SIDE0 = ART_AIM0 + AIM_COUNT,
    ART_COUNT = ART_SIDE0 + 12,
};

static const char *const artNames[ART_NAMED] = {
    "bat_a00.agf", "bat_j01.agf", "bat_j00.agf", "bat_l00.agf", "bat_l01.agf", "bat_p00.agf", "bat_m00.agf",
    "bat_f99.agf", "bat_h99.agf", "bat_k01.agf", "bat_k02.agf", "bat_j02.agf", "bat_k03.agf", "bat_e01.agf",
    "bat_e02.agf", "bat_e03.agf", "bat_g01.agf", "bat_g02.agf", "bat_g03.agf", "pun_d00.agf", "bat_p01.agf", "bat_p02.agf",
    "bat_n00.agf", "bat_k00.agf",
};

static const char *const iconOrder[] = {"斬", "打", "射", "無", "光", "闇", "火", "水", "土", "風", "雷", "回", "異"};

static const int pickModes[] = {ORDER_FREE, ORDER_ATTACK, ORDER_DEFEND, ORDER_SUPPORT, ORDER_SWAP, ORDER_FLEE};
static const int pickAims[] = {AIM_FRONT, AIM_MIDDLE, AIM_BACK, AIM_RIGHT, AIM_CENTRE, AIM_LEFT};

enum {
    PARTY_BOARD_X = 193,
    PARTY_BOARD_Y = 299,
    GRID_X = 627,
    GRID_Y = 202,
    STEP_X = 57,
    STEP_Y = 29,
    ROW_X = -81,
    ROW_Y = 41,
    PARTY_ANCHOR_DX = 1,
    ENEMY_ANCHOR_DX = 1,
    ENEMY_ANCHOR_DY = 1,
    RESERVE_ROW_X = 41,
    RESERVE_ROW_Y = -20,
    GRID_ROWS = 3,
    GRID_COLS = 5,
    BACKS_X = 103,
    FORWARD_X = 603,
    PANEL_Y = 541,
    SLOT_X = 13,
    BOX_X = 6,
    BOX_Y = 563,
    SLOT_PITCH = 163,
    LABEL_Y = 569,
    TARGET_Y = 595,
    LABEL_W = 148,
    LABEL_H = 20,
    HP_X = 47,
    HP_Y = 634,
    MP_Y = 658,
    EXP_Y = 674,
    EXP_W = 100,
    LV_RIGHT = 46,
    LV_Y = 669,
    POINTS_RIGHT = 146,
    HP_DIGITS_Y = 620,
    MP_DIGITS_Y = 645,
    DIGIT_W = 10,
    DIGIT_H = 13,
    DIGITS_LOW = 1,
    UNIT_NAME_X = 23,
    UNIT_NAME_Y = 688,
    UNIT_NAME_SPACING = 4,
    BADGE = 19,
    BADGE_COLS = 10,
    BADGE_CELLS = 30,
    BADGE_FALLEN = 9,
    BADGE_X = -1,
    BADGE_Y = 684,
    NAME_X = 76,
    FLOOR_NAME_X = 300,
    NAME_Y = 15,
    NAME_SIZE = 16,
    START_X = 500,
    START_Y = 497,
    START_W = 204,
    START_H = 44,
    AUTO_X = 706,
    GAUGE_X = 998,
    TOGGLE_Y = 510,
    TOGGLE_W = 104,
    TOGGLE_H = 29,
    LOG_X = 1105,
    LOG_Y = 270,
    LOG_TEXT_X = 1113,
    LOG_TEXT_Y = 302,
    LOG_PITCH = 18,
    LOG_INDENT = 16,
    LOG_LINES = 23,
    LOG_SIZE = 12,
    SIDE_X = 0,
    SIDE_W = 100,
    SIDE_H = 19,
    PICK_OFFSET = 158,
    PICK_W = 164,
    PICK_ROW = 29,
    PICK_BOTTOM = 716,
    PICK_HEAD = 23,
    PICK_INSET_X = 7,
    PICK_INSET_Y = 4,
    ICON = 20,
    SKILL_SIZE = 12,
    BATTLE_FADE_MS = 400,
    LOSS_MS = 2000,
    SUBSTITUTE_CHANCE = 50,
    SUMMARY_HITS = 3,
    GUARD_DEFENCE = 10,
    LOG_RIGHT = 1276,
    TILE_PLAIN = 0,
    TILE_BLUE = 2,
    TILE_YELLOW = 3,
    HOVER_START = 1,
    HOVER_AUTO = 2,
    HOVER_GAUGE = 3,
    HOVER_SIDE = 100,
    HOVER_PICK = 200,
    HOVER_LABEL = 300,
    HOVER_TILE = 400,
    TILE_HALF_W = 32,
    TILE_HALF_H = 16,
    PLACE_SIZE = 12,
    PLACE_SMALL = 10,
    PLACE_FIT = 125,
};

#define NO_EDGE 0xffffffffu

static const int sideY[12] = {414, 434, 474, 494, 514, 554, 574, 594, 634, 654, 674, 694};

static const struct {
    int x, y;
} boards[4] = {{0, 0}, {406, 116}, {326, 130}, {250, 80}};

static const struct {
    int x, y;
} reserveTiles[4] = {{0, 0}, {765, 190}, {0, 0}, {0, 0}};

typedef struct Opener {
    const char *name, *ability;
    bool enemy;
    int speed;
} Opener;

typedef struct Note {
    int who, damage;
} Note;

static void roll_order(Battle *b);
static void opening(Battle *b);
static void finish_check(Battle *b);

static const char *text_of(const Table *t, int row, int col) { return sa_table_text(t, row, col); }

static int row_by_text(const Table *t, int col, const char *s) {
    for (int r = 0; r < t->rows; r++)
        if (!strcmp(text_of(t, r, col), s)) return r;
    return -1;
}

static int ability_extra(const Table *abilities, const char *name) {
    for (int r = 0; r < abilities->rows; r++)
        if (!strcmp(sa_table_text(abilities, r, 1), name)) return sa_table_int(abilities, r, 5);
    return 0;
}

void sa_battle_unit_stats(const Battle *b, int row, int level, int *out) { sa_party_unit_stats(b->party, row, level, out); }

static int ability_value(const Table *abilities, const char *name) {
    for (int r = 0; r < abilities->rows; r++)
        if (!strcmp(sa_table_text(abilities, r, 1), name)) return sa_table_int(abilities, r, 4);
    return 0;
}

void sa_battle_position_bonus(const Battle *b, int n, const int *unitRow, const int *gridRow, const int *gridCol, int (*delta)[10]) {
    static const struct {
        const char *stat;
        int first, count;
    } kinds[] = {{"攻撃強化", 2 + STAT_ATTACK, 2}, {"防御強化", 2 + STAT_DEFENCE, 2}, {"速度強化", 2 + STAT_SPEED, 1}, {"回避強化", 2 + STAT_EVASION, 1}};
    const Table *u = &b->party->units, *a = &b->party->abilities;
    for (int i = 0; i < n; i++) memset(delta[i], 0, sizeof delta[i]);
    for (int i = 0; i < n; i++) {
        const char *name = text_of(u, unitRow[i], 34), *slash = strstr(name, "／");
        if (!slash) continue;
        int value = ability_value(a, name);
        const char *range = slash + strlen("／");
        for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
            if (strncmp(name, kinds[k].stat, strlen(kinds[k].stat))) continue;
            for (int j = 0; j < n; j++) {
                bool hit = !strcmp(range, "全") || (!strcmp(range, "前") && gridRow[j] == 0) || (!strcmp(range, "後") && gridRow[j] == 2) ||
                           (!strcmp(range, "縦") && gridCol[j] == gridCol[i]) || (!strcmp(range, "横") && gridRow[j] == gridRow[i]);
                if (hit)
                    for (int c = 0; c < kinds[k].count; c++) delta[j][kinds[k].first + c] += value;
            }
        }
    }
}

static void fighter_stats(Battle *b, Fighter *f) {
    int v[10];
    sa_battle_unit_stats(b, f->row, f->level, v);
    f->maxHp = v[0];
    f->maxMp = v[1];
    for (int i = 0; i < 8; i++) f->stat[i] = v[2 + i];
}

static Image *enemy_sprite(Vfs *vfs, int number, SpriteSheet *sheet) {
    char name[24];
    snprintf(name, sizeof name, "u%04da2.agf", number);
    Image *im = sa_sheet_load(vfs, name, sheet);
    if (!im) {
        snprintf(name, sizeof name, "u%04da0.agf", number);
        im = sa_sheet_load(vfs, name, sheet);
    }
    return im;
}

bool sa_battle_init(Battle *b, Vfs *vfs, Party *party) {
    memset(b, 0, sizeof *b);
    b->party = party;
    if (!sa_table_load(&b->groups, vfs, "party.obj") || !sa_table_load(&b->skills, vfs, "skill.obj") ||
        !sa_table_load(&b->lvup, vfs, "lvup.obj") || !sa_table_load(&b->items, vfs, "item.obj"))
        return false;
    party->lvup = &b->lvup;
    sa_popup_load(b->pop, vfs);
    for (int i = 0; i < ART_NAMED; i++) b->art[i] = sa_load_image(vfs, artNames[i]);
    char name[16];
    for (int i = 0; i < 7; i++) {
        snprintf(name, sizeof name, "bat_f%02d.agf", i);
        b->art[ART_MODE0 + i] = sa_load_image(vfs, name);
    }
    for (int i = 0; i < AIM_COUNT; i++) {
        snprintf(name, sizeof name, "bat_h%02d.agf", i);
        b->art[ART_AIM0 + i] = sa_load_image(vfs, name);
    }
    for (int i = 0; i < 12; i++) {
        snprintf(name, sizeof name, "bat_d%02d.agf", i);
        b->art[ART_SIDE0 + i] = sa_load_image(vfs, name);
    }
    return true;
}

static void clear_fighters(Battle *b) {
    for (int i = 0; i < b->count; i++) sa_image_free(b->f[i].sprite);
    memset(b->f, 0, sizeof b->f);
    b->count = 0;
    for (int i = 0; i < b->logCount; i++) free(b->log[i].text);
    b->logCount = 0;
}

void sa_battle_free(Battle *b) {
    clear_fighters(b);
    for (int i = 0; i < BATTLE_ART; i++) sa_image_free(b->art[i]);
    for (int i = 0; i < 4; i++) sa_image_free(b->board[i]);
    for (int i = 0; i < 4; i++) sa_image_free(b->pop[i]);
    sa_image_free(b->back);
    sa_image_free(b->from);
    sa_table_free(&b->groups);
    sa_table_free(&b->skills);
    sa_table_free(&b->lvup);
    sa_table_free(&b->items);
    memset(b, 0, sizeof *b);
}

static u32 rnd(Battle *b) {
    b->rng ^= b->rng << 13;
    b->rng ^= b->rng >> 17;
    b->rng ^= b->rng << 5;
    return b->rng;
}

static int range(Battle *b, int lo, int hi) { return hi <= lo ? lo : lo + (int)(rnd(b) % (u32)(hi - lo + 1)); }

static bool board_has(const Battle *b, int col) { return b->boardSize != 1 || (col >= 1 && col <= 3); }

static void add_enemy(Battle *b, Vfs *vfs, int r, int row, int col) {
    if (b->count >= BATTLE_FIGHTERS || r < 0) return;
    Fighter *f = &b->f[b->count++];
    f->enemy = true;
    f->row = r;
    f->id = sa_table_int(&b->party->units, r, 0);
    f->level = sa_table_int(&b->party->units, r, 17) + b->levelBonus;
    f->gridRow = row;
    f->gridCell = col;
    fighter_stats(b, f);
    f->hp = f->maxHp;
    f->mp = f->maxMp;
    f->sprite = enemy_sprite(vfs, sa_table_int(&b->party->units, r, 11), &f->sheet);
}

static void pick_from_list(Battle *b, const char *list, char *out, size_t size) {
    int n = 1;
    for (const char *p = list; *p; p++) n += *p == '|';
    int k = (int)(rnd(b) % (u32)n);
    const char *p = list;
    while (k-- > 0) p = strchr(p, '|') + 1;
    const char *e = strchr(p, '|');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    if (len >= size) len = size - 1;
    memcpy(out, p, len);
    out[len] = 0;
}

static int board_size(const Battle *b, int g) {
    int size = sa_table_int(&b->groups, g, 17);
    return size == 1 ? 1 : size == 2 ? 2 : 3;
}

static void roll_cells(Battle *b, int g, int *cells) {
    for (int i = 0; i < BATTLE_CELLS; i++) cells[i] = -1;
    for (int i = 0; i < GRID_ROWS; i++) {
        int base = 18 + i * 8;
        bool used[GRID_COLS] = {false};
        for (int c = 0; c < GRID_COLS; c++) {
            const char *k = text_of(&b->groups, g, base + c);
            int r = *k && strcmp(k, "*") ? row_by_text(&b->party->units, 1, k) : -1;
            if (r < 0) continue;
            cells[i * GRID_COLS + c] = sa_table_int(&b->party->units, r, 0);
            used[c] = true;
        }
        const char *list = text_of(&b->groups, g, base + 5);
        if (!*list || !strcmp(list, "*")) continue;
        int n = range(b, sa_table_int(&b->groups, g, base + 6), sa_table_int(&b->groups, g, base + 7));
        for (int j = 0; j < n; j++) {
            int avail[GRID_COLS], count = 0;
            for (int c = 0; c < GRID_COLS; c++)
                if (!used[c] && board_has(b, c)) avail[count++] = c;
            if (!count) break;
            int c = avail[rnd(b) % (u32)count];
            used[c] = true;
            char key[64];
            pick_from_list(b, list, key, sizeof key);
            int r = row_by_text(&b->party->units, 1, key);
            if (r >= 0) cells[i * GRID_COLS + c] = sa_table_int(&b->party->units, r, 0);
        }
    }
}

int sa_battle_board_size(const Battle *b, int party) {
    for (int r = 0; r < b->groups.rows; r++)
        if (sa_table_int(&b->groups, r, 0) == party) return board_size(b, r);
    return 3;
}

bool sa_battle_roll(Battle *b, const char *group, u32 seed, int *cells) {
    int g = row_by_text(&b->groups, 2, group);
    if (g < 0) return false;
    u32 keepRng = b->rng;
    int keepSize = b->boardSize;
    b->rng = seed ? seed : 0x9e3779b9u;
    b->fadeMs = BATTLE_FADE_MS;
    b->boardSize = board_size(b, g);
    roll_cells(b, g, cells);
    b->rng = keepRng;
    b->boardSize = keepSize;
    return true;
}

static void place_group(Battle *b, Vfs *vfs, int g, const int *preset) {
    int cells[BATTLE_CELLS];
    if (preset) memcpy(cells, preset, sizeof cells);
    else roll_cells(b, g, cells);
    for (int i = 0; i < BATTLE_CELLS; i++)
        if (cells[i] >= 0) add_enemy(b, vfs, sa_party_unit_row(b->party, cells[i]), GRID_ROWS - 1 - i / GRID_COLS, i % GRID_COLS);
}

bool sa_battle_start(Battle *b, Vfs *vfs, const char *group, const char *backdrop, u32 seed) {
    return sa_battle_begin(b, vfs, group, NULL, backdrop ? sa_load_image(vfs, backdrop) : NULL, 0, seed);
}

void sa_battle_set_names(Battle *b, const char *dungeon, const char *floor) {
    snprintf(b->dungeonName, sizeof b->dungeonName, "%s", dungeon);
    snprintf(b->floorName, sizeof b->floorName, "%s", floor);
}

void sa_battle_shade(u32 *px, int n) {
    for (int i = 0; i < n; i++) px[i] = (px[i] >> 1 & 0x7f7f7fu) | (px[i] & 0xff000000u);
}

bool sa_battle_begin(Battle *b, Vfs *vfs, const char *group, const int *cells, Image *backdrop, int boardSet, u32 seed) {
    clear_fighters(b);
    b->dungeonName[0] = b->floorName[0] = 0;
    b->rng = seed ? seed : 0x9e3779b9u;
    b->fadeMs = BATTLE_FADE_MS;
    int g = row_by_text(&b->groups, 2, group);
    if (g < 0) {
        sa_image_free(backdrop);
        return false;
    }
    for (int s = 0; s < PARTY_SLOTS; s++) {
        if (!b->party->unit[s]) continue;
        Fighter *f = &b->f[b->count++];
        f->row = sa_party_unit_row(b->party, b->party->unit[s]);
        f->id = b->party->unit[s];
        f->slot = s;
        f->level = b->party->level[s] > 0 ? b->party->level[s] : 1;
        fighter_stats(b, f);
        for (int k = 0; k < 8; k++) f->stat[k] += b->party->trained[s][2 + k];
        f->maxHp += b->party->trained[s][0];
        f->maxMp += b->party->trained[s][1];
        f->hp = b->party->hp[s];
        f->mp = b->party->mp[s];
    }
    b->group = g;
    b->boardSize = board_size(b, g);
    memset(b->reward.gain, 0, sizeof b->reward.gain);
    b->reward.exp = 0;
    b->gainItem[0] = 0;
    place_group(b, vfs, g, cells);
    for (int side = 0; side < 2; side++) {
        int idx[BATTLE_FIGHTERS], rows[BATTLE_FIGHTERS], gr[BATTLE_FIGHTERS], gc[BATTLE_FIGHTERS], n = 0;
        for (int i = 0; i < b->count; i++) {
            const Fighter *f = &b->f[i];
            if (f->enemy != (side == 1)) continue;
            idx[n] = i;
            rows[n] = f->row;
            gr[n] = f->enemy ? GRID_ROWS - 1 - f->gridRow : f->slot >= PARTY_FRONT ? 0 : 2;
            gc[n] = f->enemy ? f->gridCell : f->slot % PARTY_FRONT;
            n++;
        }
        int delta[BATTLE_FIGHTERS][10];
        sa_battle_position_bonus(b, n, rows, gr, gc, delta);
        for (int k = 0; k < n; k++) {
            Fighter *f = &b->f[idx[k]];
            for (int i = 0; i < 8; i++) f->stat[i] += delta[k][2 + i];
        }
    }
    if (b->boardSet != boardSet)
        for (int i = 0; i < 4; i++) {
            sa_image_free(b->board[i]);
            b->board[i] = NULL;
        }
    b->boardSet = boardSet;
    char name[24];
    if (!b->board[0]) {
        snprintf(name, sizeof name, "m%03dbt1a.agf", boardSet);
        b->board[0] = sa_load_image(vfs, name);
    }
    if (!b->board[b->boardSize]) {
        snprintf(name, sizeof name, "m%03dbt2%c.agf", boardSet, "?abc"[b->boardSize]);
        b->board[b->boardSize] = sa_load_image(vfs, name);
    }
    sa_image_free(b->back);
    b->back = backdrop;
    if (backdrop) sa_battle_shade(backdrop->px, backdrop->w * backdrop->h);
    b->open = true;
    b->result = BATTLE_RUNNING;
    b->acting = false;
    b->autoBattle = false;
    b->picker = PICK_NONE;
    b->hover = 0;
    b->round = 0;
    memcpy(b->startUnit, b->party->unit, sizeof b->startUnit);
    opening(b);
    finish_check(b);
    roll_order(b);
    return true;
}

static void log_line(Battle *b, const char *who, bool enemy, const char *rest, bool indent) {
    if (b->logCount == BATTLE_LOG) {
        free(b->log[0].text);
        memmove(b->log, b->log + 1, sizeof b->log[0] * (BATTLE_LOG - 1));
        b->logCount--;
    }
    BattleLine *l = &b->log[b->logCount++];
    if (b->queueing) b->hidden++;
    l->text = sa_fmt("%s\t%s", who, rest);
    l->enemy = enemy;
    l->indent = indent;
}

static void log_wrapped(Battle *b, const char *who, bool enemy, const char *rest) {
    sa_font_set_spacing(0);
    sa_font_set_plain(true);
    int room = LOG_RIGHT - LOG_TEXT_X - LOG_INDENT - sa_text_width(who, -1, LOG_SIZE);
    const char *cut = rest;
    for (int k = 1; *cut && sa_text_width(rest, k, LOG_SIZE) <= room; k++) {
        u32 cp;
        cut += sa_utf8_decode(cut, &cp);
    }
    sa_font_set_plain(false);
    sa_font_set_spacing(1);
    char *head = sa_fmt("%.*s", (int)(cut - rest), rest);
    log_line(b, who, enemy, head, true);
    free(head);
    if (*cut) log_line(b, "", enemy, cut, false);
}

static const char *name_of(Battle *b, const Fighter *f) { return text_of(&b->party->units, f->row, 2); }

static bool alive(const Fighter *f) { return f->hp > 0; }

static int count_side(Battle *b, bool enemy) {
    int n = 0;
    for (int i = 0; i < b->count; i++)
        if (b->f[i].enemy == enemy && alive(&b->f[i])) n++;
    return n;
}

static bool in_area(Battle *b, const Fighter *f, int aim) {
    if (f->enemy) {
        int edge = -1;
        for (int i = 0; i < b->count; i++) {
            const Fighter *o = &b->f[i];
            if (!o->enemy || !alive(o)) continue;
            if (aim == AIM_RIGHTMOST && o->gridCell > edge) edge = o->gridCell;
            if (aim == AIM_LEFTMOST && (edge < 0 || o->gridCell < edge)) edge = o->gridCell;
        }
        switch (aim) {
        case AIM_FRONT: return f->gridRow == 2;
        case AIM_MIDDLE: return f->gridRow == 1;
        case AIM_BACK: return f->gridRow == 0;
        case AIM_RIGHT: return f->gridCell >= 3;
        case AIM_CENTRE: return f->gridCell == 2;
        case AIM_LEFT: return f->gridCell <= 1;
        case AIM_RIGHTMOST:
        case AIM_LEFTMOST: return f->gridCell == edge;
        default: return true;
        }
    }
    int k = f->slot % 3;
    switch (aim) {
    case AIM_FRONT: return f->slot >= PARTY_FRONT;
    case AIM_MIDDLE: return false;
    case AIM_BACK: return f->slot < PARTY_FRONT;
    case AIM_RIGHT:
    case AIM_RIGHTMOST: return k == 2;
    case AIM_CENTRE: return k == 1;
    case AIM_LEFT:
    case AIM_LEFTMOST: return k == 0;
    default: return true;
    }
}

static int candidates(Battle *b, bool enemySide, int aim, const bool *taken, int *list) {
    int n = 0;
    for (int pass = 0; pass < 2 && !n; pass++)
        for (int i = 0; i < b->count; i++) {
            Fighter *f = &b->f[i];
            if (f->enemy != enemySide || !alive(f) || (taken && taken[i])) continue;
            if (!pass && !in_area(b, f, aim)) continue;
            list[n++] = i;
        }
    return n;
}

static int pick_target(Battle *b, bool enemySide, int aim, const bool *taken) {
    int list[BATTLE_FIGHTERS];
    int n = candidates(b, enemySide, aim, taken, list);
    return n ? list[rnd(b) % (u32)n] : -1;
}

static int most_hurt(Battle *b, bool enemySide, int aim) {
    int list[BATTLE_FIGHTERS], best = -1;
    int n = candidates(b, enemySide, aim, NULL, list);
    for (int j = 0; j < n; j++) {
        Fighter *f = &b->f[list[j]];
        if (f->maxHp <= 0) continue;
        if (best < 0 || f->hp * b->f[best].maxHp < b->f[best].hp * f->maxHp) best = list[j];
    }
    return best;
}

static bool wounded(Battle *b, bool enemySide) {
    int i = most_hurt(b, enemySide, AIM_FREE);
    return i >= 0 && b->f[i].hp * 2 <= b->f[i].maxHp;
}

static int skill_row(Battle *b, const char *name) {
    int r = row_by_text(&b->skills, 1, name);
    return r >= 0 ? r : row_by_text(&b->skills, 2, name);
}

static bool for_allies(Battle *b, int s) { return !strncmp(text_of(&b->skills, s, 15), "味", strlen("味")); }

static bool supportive(Battle *b, int s) { return !strcmp(text_of(&b->skills, s, 14), "回復") || for_allies(b, s); }

static int unit_skills(Battle *b, int unitRow, int level, int *rows, int *weights) {
    const Table *u = &b->party->units;
    int n = 0;
    for (int k = 0; k < 8; k++) {
        const char *name = text_of(u, unitRow, 41 + k * 3);
        if (!*name || !strcmp(name, "*") || !sa_party_unit_knows(b->party, unitRow, level, k)) continue;
        int r = skill_row(b, name);
        if (r < 0) continue;
        rows[n] = r;
        weights[n++] = sa_table_int(u, unitRow, 42 + k * 3);
    }
    return n;
}

static int choose_skill(Battle *b, Fighter *f, int mode) {
    int all[8], w[8], rows[8], weights[8], n = 0, total = 0;
    int count = unit_skills(b, f->row, f->enemy ? f->level : sa_party_skill_level(b->party, f->id, f->level), all, w);
    for (int k = 0; k < count; k++) {
        int r = all[k];
        if (sa_table_int(&b->skills, r, 13) > f->mp) continue;
        bool support = supportive(b, r);
        if (mode == ORDER_ATTACK && support) continue;
        if (mode == ORDER_SUPPORT && !support) continue;
        if (!strcmp(text_of(&b->skills, r, 14), "回復") && !wounded(b, f->enemy)) continue;
        rows[n] = r;
        weights[n] = w[k] > 0 ? w[k] : 1;
        total += weights[n++];
    }
    if (!n) return mode == ORDER_SUPPORT ? choose_skill(b, f, ORDER_FREE) : -1;
    int pick = (int)(rnd(b) % (u32)total);
    for (int i = 0; i < n; i++) {
        if (pick < weights[i]) return rows[i];
        pick -= weights[i];
    }
    return rows[0];
}

static bool physical(const char *attribute) {
    return !strcmp(attribute, "斬撃") || !strcmp(attribute, "打撃") || !strcmp(attribute, "射撃");
}

static int hits_of(const char *target) {
    if (!strcmp(target, "敵２")) return 2;
    if (!strcmp(target, "敵３")) return 3;
    if (!strcmp(target, "敵４")) return 4;
    if (!strcmp(target, "敵５")) return 5;
    if (!strcmp(target, "敵７")) return 7;
    if (!strcmp(target, "敵９")) return 9;
    return 1;
}

static int hit_count(Battle *b, const char *target) {
    int n = hits_of(target);
    return n > 1 ? range(b, n > 3 ? n - 2 : 1, n) : 1;
}

static bool behind(const Battle *b, const Fighter *t) {
    for (int i = 0; i < b->count; i++) {
        const Fighter *o = &b->f[i];
        if (o->enemy != t->enemy || !alive(o)) continue;
        if (t->enemy ? o->gridRow > t->gridRow : o->slot >= PARTY_FRONT && t->slot < PARTY_FRONT) return true;
    }
    return false;
}

static int equip_bonus(Battle *b, const Fighter *f, const char *attribute) {
    int id = b->party->equip[f->slot];
    if (!id) return 0;
    int r = -1;
    for (int i = 0; i < b->items.rows && r < 0; i++)
        if (sa_table_int(&b->items, i, 0) == id) r = i;
    if (r < 0) return 0;
    char key[16];
    snprintf(key, sizeof key, "%.3s補正", physical(attribute) ? attribute : "魔");
    int bonus = 0;
    for (int col = 15; col <= 22; col++) {
        const char *t = text_of(&b->items, r, col);
        const char *p = strstr(t, key);
        if (p) bonus += atoi(p + strlen(key));
    }
    return bonus;
}

static int substitute(Battle *b, int target) {
    const Fighter *t = &b->f[target];
    for (int i = 0; i < b->count; i++) {
        const Fighter *c = &b->f[i];
        if (i == target || c->enemy != t->enemy || !alive(c) || c->hp <= t->hp) continue;
        if (strcmp(text_of(&b->party->units, c->row, 34), "身代わり")) continue;
        if ((int)(rnd(b) % 100) < SUBSTITUTE_CHANCE) return i;
    }
    return -1;
}

static void use_skill(Battle *b, int who, int s, int aim) {
    Fighter *f = &b->f[who];
    char line[128];
    snprintf(line, sizeof line, "の%s", text_of(&b->skills, s, 2));
    log_line(b, name_of(b, f), f->enemy, line, false);
    f->mp -= sa_table_int(&b->skills, s, 13);
    const char *attribute = text_of(&b->skills, s, 14);
    const char *target = text_of(&b->skills, s, 15);
    int lo = sa_table_int(&b->skills, s, 17), hi = sa_table_int(&b->skills, s, 18);
    if (!strcmp(attribute, "回復")) {
        int t = most_hurt(b, f->enemy, aim);
        if (t < 0) t = who;
        int heal = range(b, lo, hi);
        Fighter *tf = &b->f[t];
        tf->hp = tf->hp + heal > tf->maxHp ? tf->maxHp : tf->hp + heal;
        snprintf(line, sizeof line, "の体力が%d回復", heal);
        log_line(b, name_of(b, tf), tf->enemy, line, true);
        return;
    }
    int hits = hit_count(b, target), landed = 0, most = 0, first = -1, fallen[BATTLE_FIGHTERS], falls = 0;
    bool taken[BATTLE_FIGHTERS] = {false};
    Note notes[BATTLE_FIGHTERS * 3];
    int n = 0;
    for (int h = 0; h < hits; h++) {
        int t = pick_target(b, !f->enemy, aim, taken);
        if (t < 0) break;
        taken[t] = true;
        Fighter *tf = &b->f[t];
        int accuracy = sa_table_int(&b->skills, s, 16) - tf->stat[STAT_EVASION];
        if ((int)(rnd(b) % 100) >= accuracy) {
            notes[n++] = (Note){t, -1};
            continue;
        }
        bool phys = physical(attribute);
        int raw = range(b, lo, hi) + f->stat[phys ? STAT_ATTACK : STAT_MAGIC];
        if (!f->enemy) raw = raw * (100 + equip_bonus(b, f, attribute)) / 100;
        int damage = raw - (phys ? tf->stat[STAT_DEFENCE] + (tf->guard ? GUARD_DEFENCE : 0) : tf->stat[STAT_RESIST]);
        if (behind(b, tf)) damage /= 2;
        int cover = substitute(b, t);
        if (cover >= 0) {
            notes[n++] = (Note){cover, -2};
            notes[n++] = (Note){t, 0};
            tf = &b->f[cover];
        }
        if (damage < 1) damage = 1;
        bool was = alive(tf);
        tf->hp = tf->hp > damage ? tf->hp - damage : 0;
        notes[n++] = (Note){(int)(tf - b->f), damage};
        if (first < 0) first = (int)(tf - b->f);
        if (damage > most) most = damage;
        landed++;
        if (was && !alive(tf)) fallen[falls++] = (int)(tf - b->f);
    }
    bool summary = landed >= SUMMARY_HITS;
    for (int i = 0; i < n; i++) {
        const Fighter *tf = &b->f[notes[i].who];
        if (notes[i].damage == -1) log_line(b, name_of(b, tf), tf->enemy, "は回避した", true);
        else if (notes[i].damage == -2) log_line(b, name_of(b, tf), tf->enemy, "が身代わりになった", true);
        else if (!summary || notes[i].damage == 0) {
            snprintf(line, sizeof line, "に%dダメージ", notes[i].damage);
            log_line(b, name_of(b, tf), tf->enemy, line, true);
        } else if (notes[i].who == first) {
            snprintf(line, sizeof line, "たち%d体に最大%dのダメージ", landed, most);
            log_wrapped(b, name_of(b, tf), tf->enemy, line);
            first = -1;
        }
    }
    for (int i = 0; i < falls; i++) {
        const Fighter *tf = &b->f[fallen[i]];
        log_line(b, name_of(b, tf), tf->enemy, tf->enemy ? "を倒した" : "が倒された", false);
    }
}

static int opening_blocker(Battle *b, bool targetEnemy, int *cut) {
    for (int i = 0; i < b->count; i++) {
        const Fighter *f = &b->f[i];
        if (f->enemy != targetEnemy || !alive(f)) continue;
        const char *name = text_of(&b->party->units, f->row, 34);
        if (!strcmp(name, "先制攻撃無効化")) {
            *cut = 100;
            return i;
        }
        if (!strcmp(name, "先制攻撃迎撃") && (int)(rnd(b) % 100) < ability_value(&b->party->abilities, name)) {
            *cut = ability_extra(&b->party->abilities, name);
            return i;
        }
    }
    return -1;
}

static void opening_hit(Battle *b, const Opener *o) {
    int power = ability_value(&b->party->abilities, o->ability);
    if (power <= 0 || !count_side(b, !o->enemy)) return;
    log_line(b, o->name, o->enemy, "の自動攻撃", false);
    int cut = 0, blocker = opening_blocker(b, !o->enemy, &cut);
    if (blocker >= 0) {
        const Fighter *bf = &b->f[blocker];
        log_line(b, name_of(b, bf), bf->enemy, strcmp(text_of(&b->party->units, bf->row, 34), "先制攻撃無効化") ? "が迎撃" : "が無効化", true);
        power -= power * cut / 100;
    }
    int targets[BATTLE_FIGHTERS], n = 0, fallen[BATTLE_FIGHTERS], falls = 0;
    if (!strcmp(o->ability, "先制全体攻撃")) n = candidates(b, !o->enemy, AIM_FREE, NULL, targets);
    else targets[n++] = pick_target(b, !o->enemy, AIM_FREE, NULL);
    char line[64];
    snprintf(line, sizeof line, "に%dダメージ", power);
    for (int i = 0; i < n; i++) {
        Fighter *tf = &b->f[targets[i]];
        tf->hp = tf->hp > power ? tf->hp - power : 0;
        log_line(b, name_of(b, tf), tf->enemy, line, true);
        if (!alive(tf)) fallen[falls++] = targets[i];
    }
    for (int i = 0; i < falls; i++) {
        Fighter *tf = &b->f[fallen[i]];
        log_line(b, name_of(b, tf), tf->enemy, tf->enemy ? "を倒した" : "が倒された", false);
    }
}

static void opening(Battle *b) {
    static const char *const field[] = {"先制攻撃", "先制暗殺攻撃", "先制全体攻撃"};
    const Table *u = &b->party->units;
    Opener list[BATTLE_FIGHTERS + PARTY_BENCH];
    int n = 0;
    for (int i = 0; i < b->count; i++) {
        const Fighter *f = &b->f[i];
        const char *name = text_of(u, f->row, 34);
        for (size_t k = 0; k < sizeof field / sizeof field[0]; k++)
            if (alive(f) && !strcmp(name, field[k])) list[n++] = (Opener){name_of(b, f), name, f->enemy, f->stat[STAT_SPEED]};
    }
    for (int i = 0; i < b->party->benchCount; i++) {
        const Bench *m = &b->party->bench[i];
        int r = m->tile >= 0 && m->hp > 0 ? sa_party_unit_row(b->party, m->unit) : -1;
        if (r < 0 || strcmp(text_of(u, r, 35), "忍び寄る者")) continue;
        int v[10];
        sa_party_unit_stats(b->party, r, m->level > 0 ? m->level : 1, v);
        list[n++] = (Opener){text_of(u, r, 2), "忍び寄る者", false, v[2 + STAT_SPEED] + m->trained[2 + STAT_SPEED]};
    }
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && list[j].speed > list[j - 1].speed; j--) {
            Opener t = list[j];
            list[j] = list[j - 1];
            list[j - 1] = t;
        }
    for (int i = 0; i < n; i++) opening_hit(b, &list[i]);
}

static void move_to(Battle *b, Fighter *f, int slot) {
    if (slot == f->slot) return;
    for (int i = 0; i < b->count; i++)
        if (!b->f[i].enemy && b->f[i].slot == slot) b->f[i].slot = f->slot;
    sa_party_swap(b->party, f->slot, slot);
    f->slot = slot;
}

static void restore_ranks(Battle *b) {
    if (b->keepRanks) return;
    for (int s = 0; s < PARTY_SLOTS; s++) {
        if (!b->startUnit[s] || b->party->unit[s] == b->startUnit[s]) continue;
        for (int i = 0; i < b->count; i++)
            if (!b->f[i].enemy && b->f[i].id == b->startUnit[s]) move_to(b, &b->f[i], s);
    }
}

static void close_battle(Battle *b) {
    restore_ranks(b);
    b->open = false;
}

void sa_battle_set_ranks(Battle *b, int keep) { b->keepRanks = keep != 0; }

static void act(Battle *b, int who) {
    Fighter *f = &b->f[who];
    if (!alive(f)) return;
    f->guard = false;
    if (f->enemy) {
        int s = choose_skill(b, f, ORDER_FREE);
        if (s >= 0) use_skill(b, who, s, AIM_FREE);
        return;
    }
    const Order *o = &b->party->order[f->slot];
    int s = -1;
    switch (o->mode) {
    case ORDER_FLEE:
        log_line(b, name_of(b, f), false, "は逃走した", false);
        b->result = BATTLE_FLED;
        return;
    case ORDER_DEFEND:
        f->guard = true;
        log_line(b, name_of(b, f), false, "は防御した", false);
        return;
    case ORDER_SWAP:
        move_to(b, f, o->skill >= 0 && o->skill < PARTY_SLOTS ? o->skill : f->slot);
        log_line(b, name_of(b, f), false, "が位置を移動", false);
        return;
    case ORDER_INTRUDE: return;
    case ORDER_SKILL:
        s = o->skill >= 0 && sa_table_int(&b->skills, o->skill, 13) <= f->mp ? o->skill : choose_skill(b, f, ORDER_FREE);
        break;
    default: s = choose_skill(b, f, o->mode); break;
    }
    if (s >= 0) use_skill(b, who, s, o->aim);
}

static void roll_order(Battle *b) {
    b->orderCount = 0;
    for (int i = 0; i < b->count; i++)
        if (alive(&b->f[i])) b->order[b->orderCount++] = i;
    for (int i = 0; i < b->orderCount; i++)
        for (int j = i + 1; j < b->orderCount; j++) {
            int a = b->order[i], c = b->order[j];
            int sa = b->f[a].stat[STAT_SPEED] * 4 + (int)(rnd(b) % 4), sc = b->f[c].stat[STAT_SPEED] * 4 + (int)(rnd(b) % 4);
            if (sc > sa) {
                b->order[i] = c;
                b->order[j] = a;
            }
        }
}

void sa_battle_roll_order(Battle *b) { roll_order(b); }

static const u32 lineMs[3] = {906, 520, 340}, firstMs[3] = {500, 370, 300};

void sa_battle_set_speed(Battle *b, int speed) { b->speed = speed >= 0 && speed < 3 ? speed : 0; }

static void plan_round(Battle *b) {
    b->next = 0;
    b->ms = lineMs[b->speed] - firstMs[b->speed];
    b->hidden = 0;
    b->acting = true;
    b->picker = PICK_NONE;
    b->round++;
}

static bool has_tag(const char *list, const char *tag) {
    size_t n = strlen(tag);
    for (const char *p = list; p; p = strchr(p, '|') ? strchr(p, '|') + 1 : NULL)
        if (!strncmp(p, tag, n) && (p[n] == '|' || !p[n])) return true;
    return false;
}

int sa_item_pick(const Table *items, const char *table, u32 roll) {
    int total = 0;
    for (int r = 0; r < items->rows; r++)
        if (has_tag(text_of(items, r, 30), table)) total += sa_table_int(items, r, 31);
    if (total <= 0) return -1;
    int pick = (int)(roll % (u32)total);
    for (int r = 0; r < items->rows; r++) {
        if (!has_tag(text_of(items, r, 30), table)) continue;
        pick -= sa_table_int(items, r, 31);
        if (pick < 0) return r;
    }
    return -1;
}

static void drop_item(Battle *b, const char *table) {
    int r = sa_item_pick(&b->items, table, rnd(b));
    if (r < 0) return;
    snprintf(b->gainItem, sizeof b->gainItem, "%s", text_of(&b->items, r, 1));
    sa_party_add_item(b->party, sa_table_int(&b->items, r, 0), 1);
}

int sa_battle_exp_needed(const Battle *b, int unitRow, int level) {
    int r = row_by_text(&b->lvup, 1, text_of(&b->party->units, unitRow, 19));
    int base = r >= 0 ? sa_table_int(&b->lvup, r, 2) : 0;
    return base > 0 ? base + sa_table_int(&b->lvup, r, 3) * level * (level - 1) : 0;
}

static void reward(Battle *b) {
    const Table *g = &b->groups;
    int rows[BATTLE_FIGHTERS], n = 0;
    for (int i = 0; i < b->count; i++)
        if (b->f[i].enemy) rows[n++] = b->f[i].row;
    sa_reward_roll(&b->reward, g, b->group, &b->party->units, rows, n, &b->rng);
    b->gainItem[0] = 0;
    if ((int)(rnd(b) % 100) < sa_table_int(g, b->group, 65)) drop_item(b, text_of(g, b->group, 67));
    for (int i = 0; i < b->count; i++) {
        Fighter *f = &b->f[i];
        if (f->enemy || !alive(f)) continue;
        int s = f->slot;
        b->party->exp[s] += sa_reward_member_exp(&b->reward, b->party, s);
        int need;
        while ((need = sa_battle_exp_needed(b, f->row, b->party->level[s])) > 0 && b->party->exp[s] >= need) {
            b->party->exp[s] -= need;
            b->party->level[s]++;
            b->reward.leveled[s] = true;
        }
    }
}

static void finish_check(Battle *b) {
    if (b->result == BATTLE_RUNNING) {
        if (!count_side(b, true)) {
            b->result = BATTLE_WON;
            reward(b);
        } else if (!count_side(b, false)) {
            b->result = BATTLE_LOST;
        }
    }
    for (int i = 0; i < b->count; i++)
        if (!b->f[i].enemy) {
            b->party->hp[b->f[i].slot] = b->f[i].hp;
            b->party->mp[b->f[i].slot] = b->f[i].mp;
        }
}

bool sa_battle_tick(Battle *b, u32 ms) {
    b->animMs += ms;
    bool changed = b->animMs / PARTY_CELL_MS != (b->animMs - ms) / PARTY_CELL_MS;
    if (b->fadeMs < BATTLE_FADE_MS) {
        b->fadeMs += ms;
        changed = true;
    }
    if (b->result == BATTLE_LOST && b->open && !b->acting) {
        b->ms += ms;
        if (b->ms < LOSS_MS) return changed;
        close_battle(b);
        return true;
    }
    if (!b->acting) {
        if (b->autoBattle && b->result == BATTLE_RUNNING) {
            plan_round(b);
            return true;
        }
        return changed;
    }
    b->ms += ms;
    while (b->acting && b->ms >= lineMs[b->speed]) {
        b->ms -= lineMs[b->speed];
        changed = true;
        if (b->hidden) {
            b->hidden = 0;
            continue;
        }
        if (b->result != BATTLE_RUNNING) {
            b->acting = false;
            b->ms = 0;
            break;
        }
        while (b->next < b->orderCount && !alive(&b->f[b->order[b->next]])) b->next++;
        if (b->next >= b->orderCount) {
            b->acting = false;
            roll_order(b);
            break;
        }
        b->queueing = true;
        act(b, b->order[b->next++]);
        b->queueing = false;
        if (b->hidden) b->hidden--;
        finish_check(b);
    }
    return changed;
}

static bool inside(int x, int y, int rx, int ry, int w, int h) { return x >= rx && x < rx + w && y >= ry && y < ry + h; }

static int label_x(int slot) { return (slot >= PARTY_FRONT ? FORWARD_X : BACKS_X) + SLOT_X + slot % 3 * SLOT_PITCH; }

static int box_x(int slot) { return (slot >= PARTY_FRONT ? FORWARD_X : BACKS_X) + BOX_X + slot % 3 * SLOT_PITCH; }

static int pick_x(const Battle *b) {
    int x = box_x(b->pickSlot) + PICK_OFFSET;
    return x + PICK_W > SA_W ? SA_W - PICK_W : x;
}

static int pick_top(const Battle *b) { return PICK_BOTTOM - b->pickCount * PICK_ROW; }

static int first_aim(Battle *b, const Order *o) {
    if (o->mode != ORDER_SKILL || o->skill < 0) return AIM_FREE;
    return for_allies(b, o->skill) ? AIM_ALLY : AIM_ENEMY;
}

static void open_picker(Battle *b, int slot, int kind) {
    b->picker = kind;
    b->pickSlot = slot;
    b->pickCount = 0;
    if (kind == PICK_ACTION) {
        int rows[8], weights[8];
        int n = unit_skills(b, sa_party_unit_row(b->party, b->party->unit[slot]), sa_party_skill_level(b->party, b->party->unit[slot], b->party->level[slot]), rows, weights);
        for (int i = 0; i < n; i++) b->pick[b->pickCount++] = (Order){ORDER_SKILL, rows[i], 0};
        for (size_t i = 0; i < sizeof pickModes / sizeof pickModes[0]; i++) b->pick[b->pickCount++] = (Order){pickModes[i], -1, 0};
        return;
    }
    b->pick[b->pickCount++] = (Order){0, -1, first_aim(b, &b->party->order[slot])};
    for (size_t i = 0; i < sizeof pickAims / sizeof pickAims[0]; i++) b->pick[b->pickCount++] = (Order){0, -1, pickAims[i]};
}

static void choose(Battle *b, int i) {
    Order *o = &b->party->order[b->pickSlot];
    if (b->picker == PICK_ACTION) {
        o->mode = b->pick[i].mode;
        o->skill = o->mode == ORDER_SWAP ? b->pickSlot : b->pick[i].skill;
        if (o->aim == AIM_FREE || o->aim == AIM_ENEMY || o->aim == AIM_ALLY) o->aim = first_aim(b, o);
    } else
        o->aim = b->pick[i].aim;
    b->picker = PICK_NONE;
}

static void side_button(Battle *b, int i) {
    Party *p = b->party;
    for (int s = 0; s < PARTY_SLOTS; s++) {
        if (!p->unit[s]) continue;
        Order *o = &p->order[s];
        if (i == 0 || i == 1) {
            o->mode = i ? ORDER_FLEE : ORDER_FREE;
            o->skill = -1;
            if (o->aim == AIM_ENEMY || o->aim == AIM_ALLY) o->aim = AIM_FREE;
        } else if (i >= 8)
            o->aim = i == 8 ? first_aim(b, o) : i == 9 ? AIM_FRONT : i == 10 ? AIM_MIDDLE : AIM_BACK;
    }
    if (i >= 2 && i <= 4) {
        memcpy(p->preset[i - 2], p->order, sizeof p->order);
        p->presetSaved[i - 2] = true;
    }
    if (i >= 5 && i <= 7 && p->presetSaved[i - 5]) memcpy(p->order, p->preset[i - 5], sizeof p->order);
}

static int hit(Battle *b, int x, int y) {
    if (b->result != BATTLE_RUNNING) return 0;
    if (b->picker == PICK_TILE) {
        for (int s = 0; s < PARTY_SLOTS; s++) {
            int cx, cy;
            sa_party_tile_center(s, PARTY_BOARD_X, PARTY_BOARD_Y, &cx, &cy);
            int dx = abs(x - cx), dy = abs(y - cy);
            if (dx * TILE_HALF_H + dy * TILE_HALF_W <= TILE_HALF_W * TILE_HALF_H) return HOVER_TILE + s;
        }
        return 0;
    }
    if (b->picker) {
        int px = pick_x(b), top = pick_top(b);
        for (int i = 0; i < b->pickCount; i++)
            if (inside(x, y, px, top + i * PICK_ROW, PICK_W, PICK_ROW)) return HOVER_PICK + i;
        return 0;
    }
    if (b->acting) return 0;
    if (inside(x, y, START_X, START_Y, START_W, START_H)) return HOVER_START;
    if (inside(x, y, AUTO_X, TOGGLE_Y, TOGGLE_W, TOGGLE_H)) return HOVER_AUTO;
    if (inside(x, y, GAUGE_X, TOGGLE_Y, TOGGLE_W, TOGGLE_H)) return HOVER_GAUGE;
    for (int i = 0; i < 12; i++)
        if (inside(x, y, SIDE_X, sideY[i], SIDE_W, SIDE_H)) return HOVER_SIDE + i;
    for (int s = 0; s < PARTY_SLOTS; s++) {
        if (!b->party->unit[s]) continue;
        if (inside(x, y, label_x(s), LABEL_Y, LABEL_W, LABEL_H)) return HOVER_LABEL + s * 2;
        if (inside(x, y, label_x(s), TARGET_Y, LABEL_W, LABEL_H)) return HOVER_LABEL + s * 2 + 1;
    }
    return 0;
}

int sa_battle_click(Battle *b, int x, int y) {
    if (b->result != BATTLE_RUNNING) {
        close_battle(b);
        return b->result;
    }
    int h = hit(b, x, y);
    if (b->picker == PICK_TILE) {
        if (h >= HOVER_TILE) b->party->order[b->pickSlot].skill = h - HOVER_TILE;
        b->picker = PICK_NONE;
        return BATTLE_RUNNING;
    }
    if (b->picker) {
        if (h >= HOVER_PICK) choose(b, h - HOVER_PICK);
        else b->picker = PICK_NONE;
        return BATTLE_RUNNING;
    }
    if (h == HOVER_AUTO) b->autoBattle = !b->autoBattle;
    else if (h == HOVER_GAUGE) b->gaugeMode = (b->gaugeMode + 1) % 3;
    else if (h == HOVER_START) plan_round(b);
    else if (h >= HOVER_LABEL && (h - HOVER_LABEL) % 2 && b->party->order[(h - HOVER_LABEL) / 2].mode == ORDER_SWAP) {
        b->picker = PICK_TILE;
        b->pickSlot = (h - HOVER_LABEL) / 2;
    } else if (h >= HOVER_LABEL) open_picker(b, (h - HOVER_LABEL) / 2, (h - HOVER_LABEL) % 2 ? PICK_TARGET : PICK_ACTION);
    else if (h >= HOVER_SIDE) side_button(b, h - HOVER_SIDE);
    return BATTLE_RUNNING;
}

void sa_battle_cancel(Battle *b) { b->picker = PICK_NONE; }

bool sa_battle_hover(Battle *b, int x, int y) {
    int h = hit(b, x, y);
    if (h == b->hover) return false;
    b->hover = h;
    return true;
}

static void tile_center(const Fighter *f, int *x, int *y) {
    if (f->enemy) {
        *x = GRID_X + f->gridCell * STEP_X + f->gridRow * ROW_X;
        *y = GRID_Y + f->gridCell * STEP_Y + f->gridRow * ROW_Y;
        return;
    }
    sa_party_tile_center(f->slot, PARTY_BOARD_X, PARTY_BOARD_Y, x, y);
}

static void draw_fighter(Battle *b, u32 *fb, Fighter *f) {
    if (!alive(f)) return;
    const Image *im = f->enemy ? f->sprite : b->party->sprite[f->slot];
    const SpriteSheet *sheet = f->enemy ? &f->sheet : &b->party->sheet[f->slot];
    if (!im) return;
    int cx, cy;
    tile_center(f, &cx, &cy);
    int dy = f->enemy ? ENEMY_ANCHOR_DY : 0;
    sa_sheet_draw(fb, im, sheet, (int)(b->animMs / PARTY_CELL_MS), cx + (f->enemy ? ENEMY_ANCHOR_DX : PARTY_ANCHOR_DX), cy + dy);
    if (b->gaugeMode == 0 || (b->gaugeMode == 2 && b->acting)) sa_party_draw_bars(b->party, fb, cx - 22, cy + dy - PARTY_BARS_DY, f->hp, f->maxHp, f->mp, f->maxMp);
}

static void draw_log(Battle *b, u32 *fb) {
    sa_blit_rect(fb, b->art[ART_LOG], 0, 0, b->art[ART_LOG] ? b->art[ART_LOG]->w : 0, 450, LOG_X, LOG_Y);
    int shown = b->logCount - b->hidden, first = shown > LOG_LINES ? shown - LOG_LINES : 0;
    sa_font_set_spacing(0);
    sa_font_set_plain(true);
    for (int i = first; i < shown; i++) {
        BattleLine *l = &b->log[i];
        int y = LOG_TEXT_Y + (i - first) * LOG_PITCH;
        char *tab = strchr(l->text, '\t');
        int x = LOG_TEXT_X + (l->indent ? LOG_INDENT : 0);
        int nameLen = 0;
        for (const char *q = l->text; q < tab; nameLen++) {
            u32 cp;
            q += sa_utf8_decode(q, &cp);
        }
        u32 nameColor = l->enemy ? 0xff0000u : 0x0000ffu;
        x += sa_text_draw(fb, SA_W, SA_H, l->text, nameLen, x, y, LOG_SIZE, nameColor, NO_EDGE);
        sa_text_draw(fb, SA_W, SA_H, tab + 1, -1, x, y, LOG_SIZE, 0x000000, NO_EDGE);
    }
    sa_font_set_plain(false);
    sa_font_set_spacing(1);
}

static int icon_of(Battle *b, int skill) {
    const char *a = text_of(&b->skills, skill, 14);
    for (size_t i = 0; i < sizeof iconOrder / sizeof iconOrder[0]; i++)
        if (!strncmp(a, iconOrder[i], strlen(iconOrder[i]))) return (int)i;
    return 3;
}

static void label_text(u32 *fb, const char *name, int x, int y) {
    sa_font_set_spacing(4);
    int w = sa_text_width(name, -1, SKILL_SIZE);
    sa_text_draw(fb, SA_W, SA_H, name, -1, x + (LABEL_W - w) / 2, y + 4, SKILL_SIZE, 0xffffff, 0x000000);
    sa_font_set_spacing(1);
}

static void draw_skill_button(Battle *b, u32 *fb, int skill, int x, int y, bool lit) {
    sa_blit_rect(fb, b->art[ART_NONE_ACTION], 0, lit ? LABEL_H : 0, LABEL_W, LABEL_H, x, y);
    sa_blit_rect(fb, b->art[ART_ICONS], 0, icon_of(b, skill) * ICON, ICON, ICON, x - 1, y - 1);
    label_text(fb, text_of(&b->skills, skill, 2), x, y);
    char n[8];
    snprintf(n, sizeof n, "%d", sa_table_int(&b->skills, skill, 13));
    sa_text_draw(fb, SA_W, SA_H, n, -1, x + LABEL_W - 4 - sa_text_width(n, -1, 14), y + 3, 14, 0xc0c0c0, NO_EDGE);
}

static void draw_order(Battle *b, u32 *fb, const Order *o, int x, int y, bool lit) {
    if (o->mode == ORDER_SKILL && o->skill >= 0) draw_skill_button(b, fb, o->skill, x, y, lit);
    else sa_blit_rect(fb, b->art[ART_MODE0 + o->mode], 0, lit ? LABEL_H : 0, LABEL_W, LABEL_H, x, y);
}

static void digits(const Battle *b, u32 *fb, const char *s, int right, int y) { sa_draw_number(fb, b->art[ART_DIGITS], s, right, y, 0, DIGIT_W, DIGIT_H); }

static bool low(int value, int max) { return value * 4 <= max; }

static void points(const Battle *b, u32 *fb, int value, int max, int right, int y) {
    char n[16];
    snprintf(n, sizeof n, "/%3d", max);
    digits(b, fb, n, right, y);
    snprintf(n, sizeof n, "%3d", value);
    sa_draw_number(fb, b->art[ART_DIGITS], n, right - 4 * DIGIT_W, y, low(value, max) ? DIGITS_LOW : 0, DIGIT_W, DIGIT_H);
}

static int swap_target(const Battle *b, int slot) {
    int s = b->party->order[slot].skill;
    return s >= 0 && s < PARTY_SLOTS ? s : slot;
}

static void draw_place(Battle *b, u32 *fb, int slot, int x, bool lit) {
    static const char *const sides[3] = {"左", "中央", "右"};
    sa_blit_rect(fb, b->art[ART_NONE_ACTION], 0, lit ? LABEL_H : 0, LABEL_W, LABEL_H, x, TARGET_Y);
    const char *who = "";
    for (int i = 0; i < b->count; i++)
        if (!b->f[i].enemy && b->f[i].slot == slot) who = name_of(b, &b->f[i]);
    char text[96];
    snprintf(text, sizeof text, "味方%s%s%s%s", slot >= PARTY_FRONT ? "前衛" : "後衛", sides[slot % 3], *who ? "：" : "", who);
    sa_font_set_spacing(0);
    sa_font_set_plain(true);
    int size = sa_text_width(text, -1, PLACE_SIZE) > PLACE_FIT ? PLACE_SMALL : PLACE_SIZE;
    int w = sa_text_width(text, -1, size);
    sa_text_draw(fb, SA_W, SA_H, text, -1, x + (LABEL_W - w) / 2, TARGET_Y + (LABEL_H - size) / 2, size, 0xffffff, 0x000000);
    sa_font_set_plain(false);
    sa_font_set_spacing(1);
}

static void draw_slot(Battle *b, u32 *fb, int slot) {
    int x = label_x(slot);
    const Fighter *f = NULL;
    for (int i = 0; i < b->count; i++)
        if (!b->f[i].enemy && b->f[i].slot == slot) f = &b->f[i];
    sa_blit(fb, b->art[ART_SLOT], box_x(slot), BOX_Y);
    if (!f) {
        sa_blit_rect(fb, b->art[ART_NONE_ACTION], 0, 0, LABEL_W, LABEL_H, x, LABEL_Y);
        label_text(fb, "ー", x, LABEL_Y);
        digits(b, fb, "---/---", x + POINTS_RIGHT, HP_DIGITS_Y);
        digits(b, fb, "---/---", x + POINTS_RIGHT, MP_DIGITS_Y);
        digits(b, fb, "---", x + LV_RIGHT, LV_Y);
        return;
    }
    const Order *o = &b->party->order[slot];
    bool running = b->result == BATTLE_RUNNING && !b->acting;
    bool litAction = running && (b->hover == HOVER_LABEL + slot * 2 || (b->picker == PICK_ACTION && b->pickSlot == slot));
    bool litTarget = running && (b->hover == HOVER_LABEL + slot * 2 + 1 || ((b->picker == PICK_TARGET || b->picker == PICK_TILE) && b->pickSlot == slot));
    draw_order(b, fb, o, x, LABEL_Y, litAction);
    if (o->mode == ORDER_SWAP) draw_place(b, fb, swap_target(b, slot), x, litTarget);
    else sa_blit_rect(fb, b->art[ART_AIM0 + o->aim], 0, litTarget ? LABEL_H : 0, LABEL_W, LABEL_H, x, TARGET_Y);
    int hpw = f->maxHp > 0 ? f->hp * 100 / f->maxHp : 0, mpw = f->maxMp > 0 ? f->mp * 100 / f->maxMp : 0;
    int band = f->hp >= f->maxHp ? 0 : low(f->hp, f->maxHp) ? 2 : 1;
    sa_blit_rect(fb, b->art[ART_HP], 0, band * 7, hpw, 7, x + HP_X, HP_Y);
    sa_blit_rect(fb, b->art[ART_MP], 0, 0, mpw, 7, x + HP_X, MP_Y);
    points(b, fb, f->hp, f->maxHp, x + POINTS_RIGHT, HP_DIGITS_Y);
    points(b, fb, f->mp, f->maxMp, x + POINTS_RIGHT, MP_DIGITS_Y);
    char n[32];
    int need = sa_battle_exp_needed(b, f->row, b->party->level[slot]);
    int expw = need > 0 ? b->party->exp[slot] * EXP_W / need : 0;
    sa_blit_rect(fb, b->art[ART_EXP], 0, 0, expw > EXP_W ? EXP_W : expw, 7, x + HP_X, EXP_Y);
    snprintf(n, sizeof n, "%3d", f->level);
    digits(b, fb, n, x + LV_RIGHT, LV_Y);
    int badge = BADGE_FALLEN;
    for (int i = 0; i < b->orderCount && alive(f); i++)
        if (&b->f[b->order[i]] == f) badge = i < BADGE_CELLS ? i : BADGE_CELLS - 1;
    sa_blit_rect(fb, b->art[ART_BADGES], badge % BADGE_COLS * BADGE, badge / BADGE_COLS * BADGE, BADGE, BADGE, x + BADGE_X, BADGE_Y);
    sa_font_set_spacing(UNIT_NAME_SPACING);
    sa_font_set_plain(true);
    sa_text_draw(fb, SA_W, SA_H, name_of(b, f), -1, x + UNIT_NAME_X, UNIT_NAME_Y, SKILL_SIZE, 0xffffff, 0x000000);
    sa_font_set_plain(false);
    sa_font_set_spacing(1);
}

static void draw_picker(Battle *b, u32 *fb) {
    int x = pick_x(b), top = pick_top(b);
    bool action = b->picker == PICK_ACTION;
    sa_blit(fb, b->art[action ? ART_ACT_HEAD : ART_AIM_HEAD], x, top - PICK_HEAD);
    for (int i = 0; i < b->pickCount; i++) {
        int y = top + i * PICK_ROW;
        bool lit = b->hover == HOVER_PICK + i;
        sa_blit(fb, b->art[action ? ART_ACT_ROW : ART_AIM_ROW], x, y);
        if (action) draw_order(b, fb, &b->pick[i], x + PICK_INSET_X, y + PICK_INSET_Y, lit);
        else
            sa_blit_rect(fb, b->art[ART_AIM0 + b->pick[i].aim], 0, lit ? LABEL_H : 0, LABEL_W, LABEL_H, x + PICK_INSET_X,
                         y + PICK_INSET_Y);
    }
    sa_blit(fb, b->art[action ? ART_ACT_BOTTOM : ART_AIM_BOTTOM], x, PICK_BOTTOM);
}

static int aim_shown(const Battle *b) {
    if (b->picker != PICK_TARGET) return -1;
    if (b->hover >= HOVER_PICK && b->hover < HOVER_PICK + b->pickCount) return b->pick[b->hover - HOVER_PICK].aim;
    return b->party->order[b->pickSlot].aim;
}

static void draw_board(Battle *b, u32 *fb) {
    int aim = aim_shown(b);
    bool allySide = b->picker == PICK_TARGET && first_aim(b, &b->party->order[b->pickSlot]) == AIM_ALLY;
    bool ordering = b->result == BATTLE_RUNNING && !b->acting;
    int frames[PARTY_SLOTS];
    for (int s = 0; s < PARTY_SLOTS; s++) {
        Fighter probe = {.slot = s};
        if (!ordering) frames[s] = TILE_PLAIN;
        else if (b->picker == PICK_TARGET) frames[s] = allySide && in_area(b, &probe, aim) ? TILE_YELLOW : TILE_PLAIN;
        else if (b->picker == PICK_ACTION && b->pickSlot == s) frames[s] = TILE_YELLOW;
        else if (b->picker == PICK_TILE) frames[s] = swap_target(b, b->pickSlot) == s ? TILE_YELLOW : TILE_BLUE;
        else frames[s] = TILE_BLUE;
    }
    sa_blit(fb, b->board[b->boardSize], boards[b->boardSize].x, boards[b->boardSize].y);
    sa_blit(fb, b->board[0], PARTY_BOARD_X, PARTY_BOARD_Y);
    sa_party_draw_tiles(b->party, fb, PARTY_BOARD_X, PARTY_BOARD_Y, frames);
    if (reserveTiles[b->boardSize].x)
        for (int r = 0; r < 2; r++)
            for (int k = 0; k < PARTY_RESERVE; k++)
                sa_party_draw_small_tile(b->party, fb, reserveTiles[b->boardSize].x + r * RESERVE_ROW_X + k * STEP_X / 2,
                                         reserveTiles[b->boardSize].y + r * RESERVE_ROW_Y + k * STEP_Y / 2);
    sa_party_draw_reserve(b->party, fb, PARTY_BOARD_X, PARTY_BOARD_Y, b->animMs, b->gaugeMode == 0 || (b->gaugeMode == 2 && b->acting));
    for (int r = 0; r < GRID_ROWS; r++)
        for (int c = 0; c < GRID_COLS; c++) {
            if (!board_has(b, c)) continue;
            Fighter probe = {.enemy = true, .gridRow = r, .gridCell = c};
            int cx, cy;
            tile_center(&probe, &cx, &cy);
            bool lit = ordering && aim >= 0 && !allySide && in_area(b, &probe, aim);
            sa_party_draw_tile(b->party, fb, cx, cy, lit ? TILE_YELLOW : TILE_PLAIN);
        }
    int order[BATTLE_FIGHTERS], ys[BATTLE_FIGHTERS];
    for (int i = 0; i < b->count; i++) {
        int cx;
        tile_center(&b->f[i], &cx, &ys[i]);
        order[i] = i;
    }
    for (int i = 1; i < b->count; i++)
        for (int j = i; j > 0 && ys[order[j]] < ys[order[j - 1]]; j--) {
            int t = order[j];
            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    for (int i = 0; i < b->count; i++) draw_fighter(b, fb, &b->f[order[i]]);
}

static bool side_lit(const Battle *b, int i) {
    if (i > 1) return false;
    int mode = i ? ORDER_FLEE : ORDER_FREE;
    bool any = false;
    for (int s = 0; s < PARTY_SLOTS; s++) {
        if (!b->party->unit[s]) continue;
        if (b->party->order[s].mode != mode) return false;
        any = true;
    }
    return any;
}

static void draw_screen(Battle *b, u32 *fb) {
    for (size_t i = 0; i < (size_t)SA_W * SA_H; i++) fb[i] = 0xff000000u;
    if (b->back) sa_blit(fb, b->back, 0, 0);
    draw_board(b, fb);
    sa_blit_rect(fb, b->art[ART_BAR], 0, 0, 448, 28, 10, 10);
    sa_font_set_spacing(0);
    sa_font_set_plain(true);
    sa_text_draw(fb, SA_W, SA_H, b->dungeonName, -1, NAME_X, NAME_Y, NAME_SIZE, 0x000000, NO_EDGE);
    sa_text_draw(fb, SA_W, SA_H, b->floorName, -1, FLOOR_NAME_X, NAME_Y, NAME_SIZE, 0x000000, NO_EDGE);
    sa_font_set_plain(false);
    sa_font_set_spacing(1);
    for (int i = 0; i < 12; i++)
        sa_blit_rect(fb, b->art[ART_SIDE0 + i], 0, b->hover == HOVER_SIDE + i || side_lit(b, i) ? SIDE_H : 0, SIDE_W, SIDE_H, SIDE_X,
                     sideY[i]);
    sa_blit(fb, b->art[ART_BACKS], BACKS_X, PANEL_Y);
    sa_blit(fb, b->art[ART_FORWARD], FORWARD_X, PANEL_Y);
    for (int s = 0; s < PARTY_SLOTS; s++) draw_slot(b, fb, s);
    if (b->result == BATTLE_RUNNING && !b->acting)
        sa_blit_rect(fb, b->art[ART_START], 0, b->hover == HOVER_START ? START_H : 0, START_W, START_H, START_X, START_Y);
    if (b->result == BATTLE_RUNNING)
        sa_blit_rect(fb, b->art[ART_AUTO], b->autoBattle ? TOGGLE_W : 0, b->hover == HOVER_AUTO ? TOGGLE_H : 0, TOGGLE_W, TOGGLE_H,
                     AUTO_X, TOGGLE_Y);
    static const int gaugeArt[3] = {ART_GAUGE, ART_GAUGE_OFF, ART_GAUGE_VARY};
    sa_blit_rect(fb, b->art[gaugeArt[b->gaugeMode]], 0, b->hover == HOVER_GAUGE ? TOGGLE_H : 0, TOGGLE_W, TOGGLE_H, GAUGE_X, TOGGLE_Y);
    draw_log(b, fb);
    if (b->picker == PICK_ACTION || b->picker == PICK_TARGET) draw_picker(b, fb);
    if (b->result == BATTLE_RUNNING || b->result == BATTLE_LOST) return;
    sa_dim(fb);
    if (b->result != BATTLE_WON) return;
    char *lines[REWARD_KINDS + PARTY_SLOTS + 2];
    int n = sa_reward_lines(&b->reward, b->party, lines, REWARD_KINDS + PARTY_SLOTS + 1);
    if (b->gainItem[0]) lines[n++] = sa_fmt(POP_YELLOW "%s" POP_WHITE "を手に入れた", b->gainItem);
    sa_popup_draw(b->pop, fb, (const char *const *)lines, n);
    for (int i = 0; i < n; i++) free(lines[i]);
}

void sa_battle_draw(Battle *b, u32 *fb) {
    draw_screen(b, fb);
    if (b->from && b->fadeMs < BATTLE_FADE_MS) {
        u32 a = b->fadeMs * 256 / BATTLE_FADE_MS;
        for (size_t i = 0; i < (size_t)SA_W * SA_H; i++) {
            u32 p = fb[i], q = b->from->px[i];
            u32 rb = (((p & 0xff00ff) * a + (q & 0xff00ff) * (256 - a)) >> 8) & 0xff00ff;
            u32 g = (((p & 0xff00) * a + (q & 0xff00) * (256 - a)) >> 8) & 0xff00;
            fb[i] = 0xff000000u | rb | g;
        }
    }
}
