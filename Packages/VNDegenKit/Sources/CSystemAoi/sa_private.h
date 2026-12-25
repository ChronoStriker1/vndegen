#ifndef SA_PRIVATE_H
#define SA_PRIVATE_H

#include "sa.h"
#include <pthread.h>

#define STD_SLOTS 9
#define EXP_HOOKS 8
#define EXP_DUNGEONS 12
#define EXP_FLOORS 24

#define POLICY_CATEGORIES 3
#define POLICY_ROWS 16

typedef struct Policy {
    Table events;
    Image *bg, *art[19], **pictures;
    int category, hover, pick;
} Policy;

#define EQUIP_ICONS 100

typedef struct Equip {
    Table items;
    Image *bg, *art[20], *icon[EQUIP_ICONS], *label[21];
    int unit, item, hover, unitScroll, itemScroll;
} Equip;

#define SHOP_ICONS 100
#define SHOP_ROWS 256

typedef struct Shop {
    Image *art[22], *icon[SHOP_ICONS], *bigIcon[SHOP_ICONS];
    int trade[SHOP_ROWS];
    int hover, focus, scroll;
} Shop;

#define MISSION_LOG 64

typedef struct Missions {
    Table table;
    Image *art[8];
    int log[MISSION_LOG][3], logCount;
    int hover;
    bool confirm;
} Missions;

enum { MAZE_FLOORS = 7, MAZE_SIZES = 5 };

typedef struct Recent {
    int parties, deepest;
    int fights[2], chests[2], traps[2], lost[2];
    int repelled, opened, broken;
    int flow[3][4];
} Recent;

typedef struct MazeView {
    Image *art[8];
    Image *piece[MAZE_FLOORS][MAZE_SIZES][4];
    Table rules, areas;
    Image *icon[13];
    int size[MAZE_FLOORS];
    int hover;
    bool hideRecent;
    Image *holder[11];
    int holderX[11], holderFloor[11], holderFrames[11];
    u32 ms;
} MazeView;

typedef struct Camp {
    Image *art[32], *backdrop;
    Table sgp;
    bool active, sgpOpen, skillPage;
    int hover, confirm, skillPick, floatSlot, floatValue, floatMs;
} Camp;

typedef struct Card {
    Image *frame, *digits, *label[22], *desc, *detail, *toggle, *icons, *portrait;
    int portraitNumber;
    bool showDetail, toggleHover;
} Card;

typedef struct Train {
    Table costs;
    Image *art[16];
    int member, pick, hover;
} Train;

typedef struct Deploy {
    Image *art[64], *postRow[20];
    int hover, picked, heldX, heldY, tab;
    bool overRank;
} Deploy;

#define COMMENT_CHARS 16

typedef struct SaveSummary {
    bool used;
    u32 time;
    int turn, town[4], level, count, play, steps;
    char place[2][48], weapon[48];
    char comment[COMMENT_CHARS * 4 + 1];
} SaveSummary;

#define SAVE_SLOTS 100
#define SAVE_AUTOS 10
#define SAVESCREEN_ART 52

typedef struct SaveScreen {
    Image *art[SAVESCREEN_ART];
    SaveSummary sum[SAVE_SLOTS + SAVE_AUTOS];
    bool saving;
    int page, hover, confirm, ask, picked, latest, autoLatest, back;
    SaveSummary now;
    char comment[COMMENT_CHARS * 4 + 1];
} SaveScreen;

enum {
    OPT_SCREEN,
    OPT_ALPHA,
    OPT_EFFECT,
    OPT_FRAME,
    OPT_CONFIRM,
    OPT_POPUP,
    OPT_CLICK,
    OPT_RIGHT,
    OPT_CURSOR,
    OPT_AUTOMOUSE,
    OPT_TEXT_SPEED,
    OPT_AUTO_SPEED,
    OPT_AUTO_VOICE,
    OPT_SKIP,
    OPT_3D,
    OPT_BRIGHTNESS,
    OPT_CAMERA,
    OPT_GAME_SPEED,
    OPT_BATTLE_FX,
    OPT_RANKS,
    OPT_AUTOSAVE,
    OPT_BGM_ON,
    OPT_SE_ON,
    OPT_VE_ON,
    OPT_TALK_ON,
    OPT_INACTIVE,
    OPT_PAGE_VOICE,
    OPT_BGM,
    OPT_SE,
    OPT_VE,
    OPT_TALK,
    OPT_COUNT,
    OPT_SAVE_PAGE = OPT_COUNT
};

#define OPTION_ART 104
#define OPTION_BYTES 32

typedef struct OptionScreen {
    Image *bg, *art[OPTION_ART];
    u8 value[OPTION_BYTES];
    int hover, back, ask;
} OptionScreen;

#define EXTRA_CG 384
#define EXTRA_SCENES 256
#define EXTRA_SCENARIOS 64
#define EXTRA_ART 128

typedef struct SampleEntry {
    char name[16];
    u32 offset, size;
} SampleEntry;

#define REC_UNITS 512
#define REC_FLOORS 150
#define REC_ITEMS 290

typedef struct UnitRecord {
    int id, level, kills, extra[2];
} UnitRecord;

typedef struct Records {
    UnitRecord unit[REC_UNITS];
    int unitCount;
    int floorKey[REC_FLOORS], floorPct[REC_FLOORS];
    int floorCount;
    int item[REC_ITEMS];
    int itemCount;
    int floorCells[EXP_DUNGEONS][EXP_FLOORS];
    u32 battleMark[3];
    bool dirty;
} Records;

#define BOOK_ART 32
#define BOOK_ROWS 512

typedef struct BookScreen {
    Image *art[BOOK_ART], *icon[100], *bigIcon[100], *sprite, *mapIcon[24];
    Table items;
    int order[BOOK_ROWS], count, sortKey, sortDir, pick, motion, spriteUnit, frames;
    int pickPos;
    bool shown;
    u32 ms;
} BookScreen;

typedef struct ExtraScreen {
    Records records;
    BookScreen book;
    Image *art[EXTRA_ART];
    Table cg, scenes, scenarios, hints;
    u8 viewedCg[EXTRA_CG], viewedScene[EXTRA_SCENES], viewedScenario[EXTRA_SCENARIOS];
    int page, hover, scroll, track, playing, hint;
    bool resume;
    Image *view, *thumb[30];
    int thumbFor[30];
    SampleEntry *samples;
    int sampleCount;
    FILE *sampleFile;
} ExtraScreen;

#define EXP_GROUPS 12
#define EXP_TARGETS 5

typedef struct ExpGroup {
    bool alive;
    int party, number, x, y, dir, flags, clock, fought, extra;
    bool stay, retarget;
    int cells[BATTLE_CELLS];
    int target[EXP_TARGETS][2];
} ExpGroup;

#define EXP_SPECIALS 12
#define EXP_NOTICE_LINES 3

typedef struct Expedition {
    bool active;
    int dungeon, floor, row;
    int steps, areaStart, fighting;
    int arriveSide, arriveAlong, resumeX, resumeY, resumeDir;
    int last[4], entry[4];
    bool keepGroups, resuming, stepHook, trapHook;
    ExpGroup group[EXP_GROUPS];
    int groupCount;
    int hooks[EXP_HOOKS], hookCount, after;
    Table floors, dungeons;
    Image *hall, *plate[12], *areaPlate[11], *back, *badge, *seen, *platform;
    int hover, picked;
    bool (*explored)[EXP_FLOORS][DUN_CELLS];
    u8 (*passages)[EXP_FLOORS][DUN_CELLS];
    int (*floorInfo)[EXP_FLOORS][4];
    int special[EXP_SPECIALS], specialValue[EXP_SPECIALS];
    int blindSteps, supportSteps, curse[2];
    bool alarm, noResidents, cancelled, lifted, calm;
    char notice[EXP_NOTICE_LINES][128];
    int noticeCount;
    char groupScript[32], chain[64];
    int groupEntry, nextRoute;
    int opening, hiddenDoor;
    bool backdrop, fadeBattle;
    u32 fadeMs, fadeDur;
} Expedition;
#define MSG_LINES 4

enum { UI_CLOSE, UI_LEAF, UI_SKIP, UI_LOG, UI_REPEAT, UI_OPTION, UI_AUTO, UI_FEATHER, UI_CHOICE_TOP, UI_CHOICE_ROW, UI_CHOICE_BOTTOM, UI_COUNT };
enum { MODE_TITLE, MODE_STORY, MODE_TOWN, MODE_BATTLE, MODE_DUNGEON, MODE_SELECT, MODE_POLICY, MODE_EQUIP, MODE_SHOP, MODE_TRAIN, MODE_DEPLOY, MODE_SAVES, MODE_SUBMIT, MODE_MAZE, MODE_CAMP, MODE_OPTION, MODE_EXTRA };
enum { TITLE_PROLOGUE, TITLE_START, TITLE_LOAD, TITLE_OPTION, TITLE_EXTRA, TITLE_END, TITLE_ITEMS };

typedef struct BgmDef {
    int id;
    char file[40];
    double loopTo, loopFrom;
} BgmDef;

typedef struct Picture {
    char name[40];
    Image *img;
    int xslot, yslot;
} Picture;

struct SA {
    bool endTurnAfterDialog;
    bool turnAdvance;
    bool gameOver;
    char joined[DIALOG_UNITS][48];
    int joinedCount;
    char *gameDir, *saveDir;
    FILE *logFile;
    Vfs vfs;
    VM vm;
    VMHost host;
    Mixer *mix;
    u32 *fb;
    u32 serial;
    bool dirty, quit, paused;
    Picture bg;
    int bgX, bgY, panFromX, panFromY, panToX, panToY;
    u32 panMs, panDur;
    bool panWait;
    Picture std[STD_SLOTS];
    Image *msgFrame;
    Image *ui[UI_COUNT];
    int hoverButton;
    bool autoMode, skipMode, windowHidden;
    u32 featherMs, autoMs;
    bool forceSkip, rightClicked;
    int mode, titleHover;
    VNSystemAoiMovies movies;
    bool haveMovies;
    pthread_mutex_t movieLock;
    void *movie;
    FILE *movieFile;
    double movieTime;
    int movieW, movieH;
    char *faceName[64], *facePrefix[64];
    int faceCount;
    char faceExpr[64][4];
    Picture face;
    char nextBox[32];
    int nextEntry;
    Image *titleBg, *titleItem[TITLE_ITEMS];
    char lastVoice[40];
    char pageVoice[40];
    Backlog log;
    Town town;
    Party party;
    Battle battle;
    BuildScreen build;
    Dialog dialog;
    Dungeon dungeon;
    Expedition exp;
    Policy policy;
    Equip equip;
    Shop shop;
    Missions missions;
    Maze maze;
    MazeView mazeView;
    Camp camp;
    Card card;
    Train train;
    Deploy deploy;
    SaveScreen saves;
    OptionScreen opt;
    ExtraScreen extra;
    bool turnPending, autosaveTurn;
    u32 playMs;
    bool inGame;
    int afterScript;
    char name[96];
    char *lines[MSG_LINES];
    int lineCount;
    int shown, total;
    u32 textMs;
    char voice[32];
    int mouseX, mouseY;
    bool clicked;
    int hover;
    u32 waitMs;
    bool waitClick;
    BgmDef *bgm;
    int bgmCount;
    Image *msgBand;
    u32 *from;
    u32 transMs, transDur;
};

bool sa_start_script(SA *s, const char *box, int entry);
void sa_policy_init(Policy *p, Vfs *vfs);
void sa_policy_free(Policy *p);
void sa_policy_open(SA *s);
bool sa_policy_frame(SA *s);
void sa_equip_init(Equip *e, Vfs *vfs);
void sa_equip_free(Equip *e);
void sa_equip_open(SA *s);
bool sa_equip_frame(SA *s);
void sa_equip_wheel(SA *s, int notches);
void sa_shop_init(Shop *p, Vfs *vfs);
void sa_shop_free(Shop *p);
void sa_shop_open(SA *s);
bool sa_shop_frame(SA *s);
void sa_shop_wheel(SA *s, int notches);
Image *sa_item_icon(Vfs *vfs, Image **cache, int cap, int n, int size);
void sa_card_init(Card *c, Vfs *vfs);
void sa_card_free(Card *c);
void sa_card_draw(SA *s, u32 *fb, const Member *m, int x, int y);
void sa_card_input(SA *s);
void sa_card_value(const Card *c, u32 *fb, int v, int right, int y);
void sa_card_pair(const Card *c, u32 *fb, int a, int b, int right, int y);
int sa_card_wrap(u32 *fb, const char *d, int x, int y, int width, int size, int pitch, int lines);
const char *sa_card_ability_text(const SA *s, const char *name);
void sa_card_draw_skills(SA *s, u32 *fb, int r, int x, int y, const char *item);
void sa_train_init(Train *t, Vfs *vfs);
void sa_train_free(Train *t);
void sa_train_open(SA *s);
bool sa_train_frame(SA *s);
void sa_deploy_init(Deploy *d, Vfs *vfs);
void sa_deploy_free(Deploy *d);
void sa_deploy_open(SA *s);
bool sa_deploy_frame(SA *s, u32 ms);
enum { GOVERN_PLAIN, GOVERN_CAPPED, GOVERN_RAISED };
void sa_deploy_govern(const Party *p, int unit, int post, int value[2], int tone[2]);
u32 sa_deploy_govern_color(int tone);
#define C_SINCE_BATTLE 0x40
bool sa_encounter_due(int sinceBattle, int areaSteps, bool alarm, int percent, u32 roll);
bool sa_save_write(SA *s, int slot, int count);
void sa_save_current(SA *s, SaveSummary *out);
bool sa_save_read(SA *s, int slot);
void sa_save_delete(SA *s, int slot);
bool sa_save_summary(SA *s, int slot, SaveSummary *out);
void sa_load_into_town(SA *s, int slot);
void sa_enter_loaded(SA *s);
bool sa_pcsave_read(SA *s, const char *path);
bool sa_pcsave_write(SA *s, const char *path);
bool sa_pcsave_summary(SA *s, const char *path, SaveSummary *out);
char *sa_pcsave_path(const SA *s, int slot);
u8 *sa_unpack_sized(const char *path, size_t wanted, bool *wrongSize);
void sa_savescreen_init(SaveScreen *v, Vfs *vfs);
void sa_savescreen_free(SaveScreen *v);
void sa_savescreen_open(SA *s, bool saving);
bool sa_savescreen_frame(SA *s);
void sa_save_comment_put(const SA *s, u8 *img);
void sa_save_comment_get(const u8 *img, SaveSummary *out);
void sa_savescreen_text(SA *s, const char *utf8);
void sa_savescreen_key(SA *s, int key);
void sa_option_init(OptionScreen *o, Vfs *vfs);
void sa_option_free(OptionScreen *o);
void sa_option_defaults(OptionScreen *o);
void sa_option_open(SA *s);
bool sa_option_frame(SA *s);
void sa_option_apply(SA *s);
int sa_option(const SA *s, int which);
u32 sa_option_text_ms(const SA *s);
u32 sa_option_auto_ms(const SA *s, int chars, int lines);
u32 sa_option_window_alpha(const SA *s);
void sa_global_load(SA *s);
void sa_global_save(SA *s);
void sa_extra_init(SA *s);
void sa_extra_free(SA *s);
void sa_extra_open(SA *s);
bool sa_extra_frame(SA *s);
void sa_extra_tick(SA *s, u32 elapsedMs);
bool sa_extra_script_done(SA *s);
void sa_extra_wheel(SA *s, int notches);
void sa_extra_seen_picture(SA *s, const char *name);
void sa_records_load(SA *s);
void sa_records_flush(SA *s);
void sa_records_sync(SA *s);
void sa_records_join(SA *s, const char *key);
void sa_records_item(SA *s, int id);
void sa_records_battle(SA *s);
const UnitRecord *sa_records_unit(const SA *s, int id);
int sa_records_floor(const SA *s, int dungeon, int floor);
bool sa_records_has_item(const SA *s, int id);
int sa_records_floor_cells(SA *s, int dungeon, int floor);
u8 *sa_records_opt_read(const SA *s);
void sa_records_opt_write(const SA *s, const u8 *img);

enum { CARRY_LEVEL = 4, CARRY_SP = 12, CARRY_TRAINED = 16, CARRY_EQUIP = 56, CARRY_FIELD = 128, CARRY_USED = 132, CARRY_FLAG = 2 };
enum { C_ENEMY_LEVEL = 391, C_REWARD_BONUS = 392 };
void sa_carry_register(SA *s);
void sa_carry_restore(SA *s);
void sa_carry_join(SA *s, const char *key);
void sa_carry_refresh_skills(SA *s);
void sa_carry_load_flags(SA *s);
u8 *sa_carry_block(const SA *s);
const u8 *sa_carry_unit(const u8 *block, int unit);
void sa_pcsave_carry_units(SA *s, u8 *out, int count, int size);
void sa_go_title(SA *s);
void sa_mission_init(SA *s);
void sa_mission_free(SA *s);
void sa_mission_reset(SA *s);
int sa_mission_available(SA *s);
int sa_mission_start(SA *s);
bool sa_mission_target(SA *s, int *out);
void sa_mission_check(SA *s);
void sa_mission_end(SA *s, int result);
void sa_mission_open(SA *s);
void sa_mission_draw_confirm(SA *s, u32 *fb);
bool sa_mission_confirm_input(SA *s);
bool sa_mission_frame(SA *s);
void sa_camp_init(SA *s);
void sa_camp_free(SA *s);
void sa_camp_open(SA *s);
void sa_camp_return(SA *s);
bool sa_camp_frame(SA *s);
int sa_camp_points(const SA *s);
void sa_camp_draw_backdrop(SA *s, u32 *fb);
int sa_back_mode(const SA *s);
bool sa_exp_special(SA *s, int id, int a, int b);
bool sa_exp_special_active(const SA *s, int id);
bool sa_exp_support_cut(const SA *s);
void sa_exp_notice(SA *s, const char *text);
void sa_exp_cancel_encounter(SA *s);
int sa_exp_special_value(const SA *s, int id);
void sa_maze_init(SA *s);
void sa_maze_free(SA *s);
void sa_maze_reset(SA *s);
void sa_maze_open(SA *s);
void sa_maze_update(SA *s);
bool sa_maze_turn(SA *s, int net[3]);
void sa_maze_summary(const SA *s, Recent *r);
void sa_maze_draw_scene(SA *s, u32 *fb);
bool sa_maze_frame(SA *s, u32 elapsedMs);
void sa_exp_init(SA *s);
void sa_exp_free(SA *s);
void sa_exp_open_select(SA *s);
bool sa_exp_frame(SA *s, u32 ms);
bool sa_exp_script_done(SA *s);
void sa_exp_key(SA *s, int key);
void sa_exp_battle_over(SA *s, int result);
void sa_exp_gain(SA *s, const int gain[4]);
void sa_exp_enter(SA *s, int dungeon, int floor);
void sa_exp_resume(SA *s, int dungeon, int floor, int x, int y, int dir, bool keepGroups);
void sa_exp_add_group(SA *s, const char *name);
void sa_exp_add_group_at(SA *s, const char *name, int x, int y);
int sa_exp_area_registered(SA *s);
int sa_exp_place_code(SA *s);
void sa_exp_place_names(SA *s, const char **dungeon, const char **floor);
void sa_exp_names(SA *s, int dungeon, int floor, const char **dungeonName, const char **floorName);
void sa_exp_force_battle(SA *s);
int sa_exp_floors_reached(const SA *s, int dungeon);
void sa_exp_draw_view(SA *s, u32 *fb);
void sa_exp_debug_place(SA *s, int x, int y, int dir);
void sa_exp_chain_battle(SA *s, const char *name);
const char *sa_exp_backdrop(SA *s, int dungeon, int floor);
int sa_exp_group_slot(SA *s, const ExpGroup *g);
void sa_exp_warp(SA *s, int dungeon, int floor, int x, int y, int dir);
void sa_reset_scene(SA *s);
void sa_end_turn(SA *s);
void sa_show_frame_as_bg(SA *s, const u32 *px, const char *name);
void sa_actions_enter(SA *s);
void sa_actions_open(SA *s);
void sa_actions_settle(SA *s);

typedef struct StoryWarp {
    int dungeon, floor, x, y, dir;
} StoryWarp;

int sa_story_scene(const SA *s);
bool sa_story_arm(SA *s);
void sa_story_act(SA *s);
void sa_story_trap(SA *s, bool sprung);
bool sa_story_collapse(const int *v, int count, StoryWarp *to);

#endif
