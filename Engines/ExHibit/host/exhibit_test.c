#include "ex.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;
static char default_save_dir[128];

static void check(bool ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        failures++;
    }
}

static bool feq(float a, float b) { return fabsf(a - b) < 0.01f; }

static EX *make_ex(void) {
    EX *e = ex_alloc(sizeof *e);
    e->nR = 2048;
    e->nS = 10240;
    e->R = ex_alloc(sizeof(i32) * (size_t)e->nR);
    e->S = ex_alloc(sizeof(i32) * (size_t)e->nS);
    e->screen = ex_alloc(sizeof(u32) * EX_W * EX_H);
    e->cam.w = EX_W;
    e->cam.h = EX_H;
    e->msg.tempA = 255;
    e->audioRate = 44100;
    e->mixer = mixer_new(e->audioRate);
    e->volMaster = e->volBgm = e->volSe = e->volVoice = e->volEnv = e->volLoop = e->volUi = 100;
    e->gameDir = ex_strdup(".");
    e->saveDir = ex_strdup(default_save_dir);
    return e;
}

static void free_ex(EX *e) { vnexhibit_close((VNExHibit *)e); }

static void step_to_end(EX *e, int maxFrames) {
    for (int i = 0; i < maxFrames; i++) {
        e->now += 16;
        gfx_frame(e);
        if (!gfx_busy(e) && !e->msg.fade.active && !e->msg.tempFade.active && !e->fadeoutPending) break;
    }
}

static void setup_scene(EX *e) {
    char bbSpec[] = "1,10,0,255,100,200,300,400,0,0,16";
    gfx_billboard(e, bbSpec);
    i32 v[5] = {1, 10, 0, 50, 0};
    Op op = {.op = 37, .nv = 5, .v = v};
    chara_enter(e, &op);
    view_prepare(e, "layer.500.create=0,20,30,100,100\n");
    view_show(e, NULL);
}

static void test_entry1_mode(bool useCtrl) {
    EX *play = make_ex();
    EX *skip = make_ex();
    if (useCtrl) skip->ctrlHeld = true;
    else skip->skipping = true;

    char bbIn1[] = "1,20,0,255,10,20,100,100,300,8,12";
    char bbIn2[] = "1,20,0,255,10,20,100,100,300,8,12";
    gfx_billboard(play, bbIn1);
    gfx_billboard(skip, bbIn2);
    step_to_end(play, 100);
    check(feq(play->bb[0].a, 191.25f), "entry1 billboard fade-in play");
    check(feq(skip->bb[0].a, play->bb[0].a) && !skip->bb[0].alpha.active, "entry1 billboard fade-in skip");

    char bbRm1[] = "20,300,8";
    char bbRm2[] = "20,300,8";
    gfx_remove_billboard(play, bbRm1);
    gfx_remove_billboard(skip, bbRm2);
    step_to_end(play, 100);
    check(!play->bb[0].used && !skip->bb[0].used, "entry1 billboard remove skip");

    char fu1[128] = "0,0,0,0,0,0,0,0,0,0,0,0,21,0,0,0,0,0,0,0,0,0,0,0,300,*";
    char fu2[128] = "0,0,0,0,0,0,0,0,0,0,0,0,21,0,0,0,0,0,0,0,0,0,0,0,300,*";
    gfx_faceup(play, fu1);
    gfx_faceup(skip, fu2);
    step_to_end(play, 100);
    check(feq(play->bb[0].a, 255.0f) && feq(skip->bb[0].a, play->bb[0].a) && !skip->bb[0].alpha.active, "entry1 faceup skip");

    gfx_draw_cg(play, -0x001122, 0);
    gfx_draw_cg(skip, -0x001122, 0);
    gfx_draw_cg(play, -0x003344, 300);
    gfx_draw_cg(skip, -0x003344, 300);
    step_to_end(play, 100);
    check(!skip->cgPrev && !skip->cgFade.active && skip->cgColor == play->cgColor && skip->cgId == play->cgId, "entry1 cg crossfade skip");

    gfx_camera(play, 120, 60, 960, 540, 300, 3);
    gfx_camera(skip, 120, 60, 960, 540, 300, 3);
    step_to_end(play, 100);
    check(feq(skip->cam.x, play->cam.x) && feq(skip->cam.y, play->cam.y) && feq(skip->cam.w, play->cam.w) && feq(skip->cam.h, play->cam.h), "entry1 camera skip");
    check(!skip->cam.ax.active && !skip->cam.ay.active && !skip->cam.aw.active && !skip->cam.ah.active, "entry1 camera inactive");

    i32 ev1[5] = {2, 10, 0, 40, 9};
    Op eop = {.op = 37, .nv = 5, .v = ev1};
    chara_enter(play, &eop);
    chara_enter(skip, &eop);
    step_to_end(play, 100);
    Actor *pa = chara_actor(play, 1002), *sa = chara_actor(skip, 1002);
    check(pa && sa && feq(pa->a, 255.0f) && feq(sa->a, pa->a) && !sa->fade.active, "entry1 chara enter mode 9 skip");

    chara_move(play, 2, -150, 300, 2);
    chara_move(skip, 2, -150, 300, 2);
    step_to_end(play, 100);
    check(feq(pa->x, (float)(EX_W / 2 - 150)) && feq(sa->x, pa->x) && !sa->mx.active, "entry1 chara move skip");

    chara_leave(play, 2, 300);
    chara_leave(skip, 2, 300);
    step_to_end(play, 100);
    check(!chara_actor(play, 1002) && !chara_actor(skip, 1002), "entry1 chara leave skip");

    setup_scene(play);
    setup_scene(skip);

    char mvAbs1[] = "0,300,0,0,10,400,500,1,1001,600,70,2,500,80,90,3";
    char mvAbs2[] = "0,300,0,0,10,400,500,1,1001,600,70,2,500,80,90,3";
    gfx_move(play, mvAbs1);
    gfx_move(skip, mvAbs2);
    step_to_end(play, 100);
    check(play->bb[1].x == 400 && play->bb[1].y == 500 && skip->bb[1].x == play->bb[1].x && skip->bb[1].y == play->bb[1].y, "entry1 gfx_move abs billboard");
    check(feq(chara_actor(play, 1001)->x, 600) && feq(chara_actor(skip, 1001)->x, chara_actor(play, 1001)->x) && feq(chara_actor(skip, 1001)->y, chara_actor(play, 1001)->y), "entry1 gfx_move abs actor");
    check(view_layer(play, 500)->x == 80 && view_layer(skip, 500)->x == view_layer(play, 500)->x && view_layer(skip, 500)->y == view_layer(play, 500)->y, "entry1 gfx_move abs layer");

    char mvRel1[] = "0,300,0,1,10,15,-25,0,1001,-30,45,0,500,10,-5,0";
    char mvRel2[] = "0,300,0,1,10,15,-25,0,1001,-30,45,0,500,10,-5,0";
    gfx_move(play, mvRel1);
    gfx_move(skip, mvRel2);
    step_to_end(play, 100);
    check(skip->bb[1].x == play->bb[1].x && skip->bb[1].y == play->bb[1].y, "entry1 gfx_move rel billboard");
    check(feq(chara_actor(skip, 1001)->x, chara_actor(play, 1001)->x) && feq(chara_actor(skip, 1001)->y, chara_actor(play, 1001)->y), "entry1 gfx_move rel actor");
    check(view_layer(skip, 500)->x == view_layer(play, 500)->x && view_layer(skip, 500)->y == view_layer(play, 500)->y, "entry1 gfx_move rel layer");

    char trk1[] = "0,-1,10,0.0.0.5.3.100.10.20.0.3.100.-4.5.0.6.1,1001,0.0.0.3.100.12.-8.0.3.100.8.3.0,500,0.0.0.3.100.5.7.0.3.100.-2.3.0";
    char trk2[] = "0,-1,10,0.0.0.5.3.100.10.20.0.3.100.-4.5.0.6.1,1001,0.0.0.3.100.12.-8.0.3.100.8.3.0,500,0.0.0.3.100.5.7.0.3.100.-2.3.0";
    gfx_move(play, trk1);
    gfx_move(skip, trk2);
    step_to_end(play, 200);
    check(skip->bb[1].x == play->bb[1].x && skip->bb[1].y == play->bb[1].y, "entry1 track billboard");
    check(feq(chara_actor(skip, 1001)->x, chara_actor(play, 1001)->x) && feq(chara_actor(skip, 1001)->y, chara_actor(play, 1001)->y), "entry1 track actor");
    check(view_layer(skip, 500)->x == view_layer(play, 500)->x && view_layer(skip, 500)->y == view_layer(play, 500)->y, "entry1 track layer");
    check(!gfx_busy(skip), "entry1 tracks finished immediately on skip");

    char fd1[] = "0,0,10,8,300,0,1001,4,300,0,500,12,300,0";
    char fd2[] = "0,0,10,8,300,0,1001,4,300,0,500,12,300,0";
    gfx_fade(play, fd1);
    gfx_fade(skip, fd2);
    step_to_end(play, 100);
    check(feq(skip->bb[1].a, play->bb[1].a) && !skip->bb[1].alpha.active, "entry1 gfx_fade billboard");
    check(feq(chara_actor(skip, 1001)->a, chara_actor(play, 1001)->a) && !chara_actor(skip, 1001)->fade.active, "entry1 gfx_fade actor");
    check(feq(view_layer(skip, 500)->a, view_layer(play, 500)->a) && !view_layer(skip, 500)->fade.active, "entry1 gfx_fade layer");

    msg_show(play, true, 300);
    msg_show(skip, true, 300);
    step_to_end(play, 100);
    check(feq(play->msg.a, 255.0f) && feq(skip->msg.a, play->msg.a) && !skip->msg.fade.active, "entry1 msg_show on skip");

    msg_temp_hide(play, true, 300);
    msg_temp_hide(skip, true, 300);
    step_to_end(play, 100);
    check(feq(play->msg.tempA, 0.0f) && feq(skip->msg.tempA, play->msg.tempA) && !skip->msg.tempFade.active, "entry1 msg_temp_hide skip");

    char fo1[] = "0,0,300,0,0x112233";
    char fo2[] = "0,0,300,0,0x112233";
    gfx_fadeout(play, fo1);
    gfx_fadeout(skip, fo2);
    step_to_end(play, 100);
    check(!skip->fadeoutPending && skip->cgColor == play->cgColor && !chara_actor(skip, 1001), "entry1 fadeout skip");

    free_ex(play);
    free_ex(skip);
}

static void test_entry1_mid_skip(void) {
    EX *e = make_ex();
    char bbIn[] = "1,30,0,255,0,0,100,100,400,8,16";
    gfx_billboard(e, bbIn);
    gfx_camera(e, 50, 60, 800, 450, 400, 0);
    e->now += 100;
    gfx_frame(e);
    check(e->bb[0].alpha.active && e->cam.ax.active, "entry1 mid-skip active before ctrl");
    e->ctrlHeld = true;
    e->now += 16;
    gfx_frame(e);
    check(feq(e->bb[0].a, 255.0f) && !e->bb[0].alpha.active, "entry1 mid-skip billboard finished");
    check(feq(e->cam.x, 50.0f) && feq(e->cam.w, 800.0f) && !e->cam.ax.active, "entry1 mid-skip camera finished");
    free_ex(e);
}

static void test_entry7(void) {
    EX *e = make_ex();
    extra_open(e, 0);
    check(extra_active(e), "entry7 extra active");
    char bbSpec[] = "2,5,0,0,0,0,10,10,0,0,16,0,0,0,0,0,0,0,0,0,res/g/missing.gyu";
    gfx_billboard(e, bbSpec);
    free_ex(e);
}

static void make_temp_dir(char *buf, size_t n) {
    snprintf(buf, n, "/tmp/exhibit-test-XXXXXX");
    if (!mkdtemp(buf)) abort();
}

static void write_solid_gyu(const char *path, int w, int h, u32 color) {
    u32 *px = ex_alloc(sizeof(u32) * (size_t)w * (size_t)h);
    for (int i = 0; i < w * h; i++) px[i] = color;
    size_t n = 0;
    u8 *g = gyu_encode(px, w, h, &n);
    ex_write_file(path, g, n);
    free(g);
    free(px);
}

static void test_entry8(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    char evdir[256], p1[300], p2[300];
    snprintf(evdir, sizeof evdir, "%s/res/g/ev/00", dir);
    ex_mkdirs(evdir);
    snprintf(p1, sizeof p1, "%s/0001.gyu", evdir);
    snprintf(p2, sizeof p2, "%s/0002.gyu", evdir);
    write_solid_gyu(p1, 16, 16, 0xff0000ffu);
    write_solid_gyu(p2, 16, 16, 0xff00ff00u);

    EX *e = make_ex();
    free(e->gameDir);
    e->gameDir = ex_strdup(dir);
    e->focus = 2;
    gfx_draw_cg(e, 1, 0);
    gfx_frame(e);
    check((e->screen[0] & 0xffffff) == 0x0000ffu, "entry8 first cg red");
    gfx_draw_cg(e, 2, 0);
    check(e->cgBlurSrc == NULL, "entry8 blur cache cleared on cg change");
    gfx_frame(e);
    check((e->screen[0] & 0xffffff) == 0x00ff00u, "entry8 second cg green");
    free_ex(e);

    unlink(p1);
    unlink(p2);
    rmdir(evdir);
    snprintf(evdir, sizeof evdir, "%s/res/g/ev", dir); rmdir(evdir);
    snprintf(evdir, sizeof evdir, "%s/res/g", dir); rmdir(evdir);
    snprintf(evdir, sizeof evdir, "%s/res", dir); rmdir(evdir);
    rmdir(dir);
}

static void test_entry9(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    EX *e = make_ex();
    free(e->saveDir);
    e->saveDir = ex_strdup(dir);
    cfg_defaults(e);
    cfg_apply(e);
    e->msg.ctrlShown = true;
    e->msg.a = 255;
    e->msg.tempA = 255;
    e->msg.ctrlCount = 1;
    Ctrl *c = &e->msg.ctrls[0];
    c->id = 1;
    c->x = 100;
    c->y = 100;
    c->img = image_new(200, 20);
    c->knob = image_new(20, 20);
    c->slider = true;
    c->states = 1;
    c->value = e->windowAlpha;

    e->mouseX = 150;
    e->mouseY = 110;
    e->lDown = true;
    e->lPress = true;
    msg_input(e);
    e->mouseX = 300;
    msg_input(e);
    e->lDown = false;
    msg_input(e);

    check(e->windowAlpha == 255, "entry9 windowAlpha opaque after drag");
    check(e->cfg.windowT == 0, "entry9 cfg.windowT updated to 0");
    cfg_apply(e);
    check(e->windowAlpha == 255, "entry9 windowAlpha survives cfg_apply");

    EX *e2 = make_ex();
    free(e2->saveDir);
    e2->saveDir = ex_strdup(dir);
    cfg_load(e2);
    check(e2->cfg.windowT == 0 && e2->windowAlpha == 255, "entry9 persisted across cfg_load");

    free_ex(e);
    free_ex(e2);
    char cfgPath[256], vdir[256];
    snprintf(cfgPath, sizeof cfgPath, "%s/vndegen/config.txt", dir);
    snprintf(vdir, sizeof vdir, "%s/vndegen", dir);
    unlink(cfgPath);
    rmdir(vdir);
    rmdir(dir);
}

static void put_u32le(u8 **buf, size_t *n, size_t *cap, u32 v) {
    if (*n + 4 > *cap) {
        *cap = (*n + 4) * 2 + 64;
        *buf = ex_realloc(*buf, *cap);
    }
    (*buf)[(*n)++] = (u8)v;
    (*buf)[(*n)++] = (u8)(v >> 8);
    (*buf)[(*n)++] = (u8)(v >> 16);
    (*buf)[(*n)++] = (u8)(v >> 24);
}

static void put_cstr(u8 **buf, size_t *n, size_t *cap, const char *s) {
    size_t l = strlen(s) + 1;
    if (*n + l > *cap) {
        *cap = (*n + l) * 2 + 64;
        *buf = ex_realloc(*buf, *cap);
    }
    memcpy(*buf + *n, s, l);
    *n += l;
}

static void put_op(u8 **buf, size_t *n, size_t *cap, u16 op, const i32 *v, u8 nv, const char *const *s, u8 ns) {
    u32 w = (u32)op | ((u32)nv << 16) | ((u32)(ns & 0xf) << 24);
    put_u32le(buf, n, cap, w);
    for (int i = 0; i < nv; i++) put_u32le(buf, n, cap, (u32)v[i]);
    for (int i = 0; i < ns; i++) put_cstr(buf, n, cap, s[i]);
}

static void test_entry10(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    char rldDir[256], rldPath[300], saveDir[256];
    snprintf(rldDir, sizeof rldDir, "%s/rld", dir);
    snprintf(saveDir, sizeof saveDir, "%s/userdata", dir);
    ex_mkdirs(rldDir);
    ex_mkdirs(saveDir);
    snprintf(rldPath, sizeof rldPath, "%s/scene1.rld", rldDir);

    u8 *b = NULL;
    size_t bn = 0, bcap = 0;
    put_u32le(&b, &bn, &bcap, 0x524c4400u);
    put_u32le(&b, &bn, &bcap, 2);
    put_u32le(&b, &bn, &bcap, 16);
    put_u32le(&b, &bn, &bcap, 9);

    const char *r200_11[] = {"0,200,0,11"};
    put_op(&b, &bn, &bcap, 6, NULL, 0, r200_11, 1);
    i32 cg101[2] = {101, 1};
    put_op(&b, &bn, &bcap, 74, cg101, 2, NULL, 0);
    const char *blk1[] = {"1,0,0,*"};
    put_op(&b, &bn, &bcap, 5, NULL, 0, blk1, 1);
    const char *r200_12[] = {"0,200,0,12"};
    put_op(&b, &bn, &bcap, 6, NULL, 0, r200_12, 1);
    i32 msg1v[2] = {1, 100};
    const char *msg1s[2] = {"A", "Line1"};
    put_op(&b, &bn, &bcap, 28, msg1v, 2, msg1s, 2);

    const char *r200_99[] = {"0,200,0,99"};
    put_op(&b, &bn, &bcap, 6, NULL, 0, r200_99, 1);
    i32 cg202[2] = {202, 1};
    put_op(&b, &bn, &bcap, 74, cg202, 2, NULL, 0);
    const char *blk2[] = {"2,0,0,*"};
    put_op(&b, &bn, &bcap, 5, NULL, 0, blk2, 1);
    i32 msg2v[2] = {1, 101};
    const char *msg2s[2] = {"A", "Line2"};
    put_op(&b, &bn, &bcap, 28, msg2v, 2, msg2s, 2);
    ex_write_file(rldPath, b, bn);
    free(b);

    EX *e = make_ex();
    free(e->gameDir);
    free(e->saveDir);
    e->gameDir = ex_strdup(dir);
    e->saveDir = ex_strdup(saveDir);
    rld_init(e);
    vm_goto_script(e, "scene1");
    vm_run(e);
    check(e->wait == W_TEXT && e->R[200] == 12 && e->blockR && e->blockR[200] == 11 && e->blockCg == 101, "entry10 at line 1");
    e->F[3] = 7;
    e->Q[2] = 9;
    check(save_slot(e, 0), "entry10 save slot 0");
    size_t legacyLen = 0;
    char *legacyState = ex_strdup("EXHIBIT-VNDEGEN 1\nscript scene1 4\nstack 0\nR 200=12\nF 3=7\nQ 2=9\ncg 101 0 0 0 1920 1080\nmsg 0 1 0 0\nsound -1 -1 -1\ntext 100\n");
    legacyLen = strlen(legacyState);

    msg_finish(e);
    e->lPress = true;
    vm_run(e);
    check(e->wait == W_TEXT && e->R[200] == 99 && e->blockR[200] == 99 && e->blockCg == 202, "entry10 at line 2");

    check(load_slot(e, 0), "entry10 load slot 0");
    vm_run(e);
    check(save_slot(e, 1), "entry10 save slot 1 after load");

    char scName[64] = {0};
    i32 *regs = NULL;
    int rcount = 0;
    check(pc_save_read(e, 1, scName, sizeof scName, &regs, &rcount), "entry10 read pc slot 1");
    check(regs && !strcmp(scName, "scene1") && regs[5] == 3 && regs[10] == 101 && regs[200] == 11, "entry10 pc slot 1 has earlier block regs and cg");
    free(regs);

    check(save_slot(e, 3), "entry10 save slot 3 for round-trip");
    EX *e2 = make_ex();
    free(e2->gameDir);
    free(e2->saveDir);
    e2->gameDir = ex_strdup(dir);
    e2->saveDir = ex_strdup(saveDir);
    rld_init(e2);
    check(load_slot(e2, 3), "entry10 round-trip load slot 3");
    check(e2->sc && !strcmp(e2->sc->name, "scene1") && e2->pc == 4, "entry10 round-trip script and pc");
    check(e2->R[200] == 12 && e2->F[3] == 7 && e2->Q[2] == 9 && e2->cgId == 101, "entry10 round-trip regs and cg");
    check(e2->blockR && e2->blockR[200] == 11 && e2->blockCg == 101, "entry10 round-trip blockR and blockCg");
    check(save_slot(e2, 4), "entry10 round-trip re-save slot 4");
    regs = NULL;
    rcount = 0;
    check(pc_save_read(e2, 4, scName, sizeof scName, &regs, &rcount), "entry10 round-trip pc read slot 4");
    check(regs && !strcmp(scName, "scene1") && regs[5] == 3 && regs[10] == 101 && regs[200] == 11, "entry10 round-trip pc slot 4 matches");
    free(regs);

    e->blockR[200] = 99;
    e->blockCg = 202;
    check(load_state(e, legacyState, legacyLen), "entry10 load legacy sav");
    check(save_slot(e, 2), "entry10 save slot 2 after legacy load");
    regs = NULL;
    rcount = 0;
    check(pc_save_read(e, 2, scName, sizeof scName, &regs, &rcount), "entry10 read pc slot 2");
    check(regs && regs[200] == 12 && regs[10] == 101, "entry10 legacy load clears stale blockR");
    free(regs);
    free(legacyState);

    free_ex(e);
    free_ex(e2);
    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd) != 0) abort();
}

static void test_entry22(void) {
    EX *e = make_ex();
    i32 v[5] = {3, 10, 0, 0, 0};
    Op op = {.op = 37, .nv = 5, .v = v};
    chara_enter(e, &op);
    Actor *a = chara_actor(e, 1003);
    check(a && feq(a->a, 255.0f), "entry22 entered");
    chara_leave(e, 3, 300);
    e->now += 100;
    gfx_frame(e);
    check(a->leaving && a->fade.active, "entry22 mid fade-out");
    chara_enter(e, &op);
    step_to_end(e, 100);
    a = chara_actor(e, 1003);
    check(a && feq(a->a, 255.0f) && !a->fade.active, "entry22 visible after re-enter during fade-out");
    free_ex(e);
}

static void test_entry23(void) {
    EX *e = make_ex();
    char b1[] = "1,1,0,255,100,100,10,10,0,0,16";
    char b5[] = "1,5,0,255,100,100,10,10,0,0,16";
    gfx_billboard(e, b1);
    gfx_billboard(e, b5);
    char t1[] = "0,-1,1,0.0.0.3.32.10.0.0";
    char t5a[] = "0,-1,5,0.0.0.3.200.10.0.0.3.200.100.0.0";
    gfx_move(e, t1);
    gfx_move(e, t5a);
    for (int i = 0; i < 4; i++) {
        e->now += 16;
        gfx_frame(e);
    }
    check(!e->tracks[0].used && e->tracks[1].used && e->tracks[1].id == 5, "entry23 slot 0 free and slot 1 holds id 5");
    char t5b[] = "0,-1,5,0.0.0.3.100.5.0.0";
    gfx_move(e, t5b);
    int count5 = 0;
    for (int i = 0; i < EX_TRACKS; i++)
        if (e->tracks[i].used && e->tracks[i].id == 5) count5++;
    check(count5 == 1, "entry23 only one track for id 5");
    step_to_end(e, 100);
    check(e->bb[1].x < 150, "entry23 old track did not keep adding +100");
    free_ex(e);
}

static void test_entry24(void) {
    EX *e = make_ex();
    char b1[] = "1,7,0,255,0,0,10,10,0,0,16";
    gfx_billboard(e, b1);
    char t1[] = "0,-1,7,0.0.0.3.50.10.20.0.6.1";
    gfx_move(e, t1);
    check(e->tracks[0].count == 2 && e->tracks[0].steps[1].ms == 50 && e->tracks[0].steps[1].dx == 10 && e->tracks[0].steps[1].dy == 20, "entry24 loop end without start repeats from step 0");
    free_ex(e);
}

static void test_entry25(void) {
    EX *e = make_ex();
    Image *im = image_new(EX_W, EX_H);
    for (int y = 0; y < EX_H; y++)
        for (int x = 0; x < EX_W; x++)
            im->px[(size_t)y * EX_W + (size_t)x] = x < EX_W / 2 ? 0xff0000ffu : 0xffff0000u;
    e->cg = im;
    gfx_camera(e, (float)(EX_W / 2), 0, (float)(EX_W / 2), (float)EX_H, 0, 0);
    gfx_draw_cg(e, -1, 300);
    gfx_camera(e, 0, 0, EX_W, EX_H, 0, 0);
    gfx_frame(e);
    check((e->screen[10] & 0xffffff) == 0xff0000u, "entry25 crossfade draws cgPrev with camPrev");
    free_ex(e);
}

static void test_entry26(void) {
    size_t len = 0x24 + 8 + 4;
    u8 *d = ex_alloc(len);
    memcpy(d, "GYU\x1a", 4);
    d[6] = 0x00;
    d[7] = 0x01;
    u32 hdr[7] = {0xffffffffu, 8, 4, 1, 4, 0, 2};
    for (int i = 0; i < 7; i++) {
        d[8 + i * 4] = (u8)hdr[i];
        d[9 + i * 4] = (u8)(hdr[i] >> 8);
        d[10 + i * 4] = (u8)(hdr[i] >> 16);
        d[11 + i * 4] = (u8)(hdr[i] >> 24);
    }
    d[0x24 + 0] = 0x10; d[0x24 + 1] = 0x20; d[0x24 + 2] = 0x30;
    d[0x24 + 8] = 0;
    d[0x24 + 9] = 255;
    d[0x24 + 10] = 2;
    d[0x24 + 11] = 200;
    Image *im = gyu_decode(d, len);
    check(im != NULL, "entry26 short palette decodes safely");
    if (im) {
        check(im->px[0] == (0x30u | 0x20u << 8 | 0x10u << 16 | 0xff000000u), "entry26 valid index 0 decoded");
        check(im->px[1] == 0xff000000u && im->px[2] == 0xff000000u, "entry26 out-of-range palette index gives black");
        image_free(im);
    }
    free(d);

    u8 bad[0x24] = {0};
    memcpy(bad, "GYU\x1a", 4);
    bad[7] = 0x01;
    u32 bhdr[7] = {0xffffffffu, 8, 1, 1, 0, 0, 100};
    for (int i = 0; i < 7; i++) {
        bad[8 + i * 4] = (u8)bhdr[i];
        bad[9 + i * 4] = (u8)(bhdr[i] >> 8);
        bad[10 + i * 4] = (u8)(bhdr[i] >> 16);
        bad[11 + i * 4] = (u8)(bhdr[i] >> 24);
    }
    check(gyu_decode(bad, sizeof bad) == NULL, "entry26 palette past file rejected");
}

static void test_entry27(void) {
    EX *e = make_ex();
    char shortSpec[] = "1,2,3";
    msg_ctrl_define(e, shortSpec);
    e->msg.ctrlCount = EX_CTRLS;
    char fullSpec[] = "1,0,0,*,0,0,*";
    msg_ctrl_define(e, fullSpec);
    e->msg.ctrlCount = 0;
    free_ex(e);
}

static void test_entry28(void) {
    EX *e = make_ex();
    i32 v[2] = {1, 10};
    char *s[3] = {"Name", "Hello", "1,2,100,0,1,0,0,0,0,payload"};
    Op op = {.op = 28, .nv = 2, .ns = 3, .v = v, .s = s};
    msg_start(e, &op);
    check(e->msg.embCount == 1 && e->msg.emb[0].str != NULL, "entry28 embedded string allocated");
    msg_clear(e);
    free_ex(e);
}

static void test_entry29(void) {
    EX *e = make_ex();
    char *txt = ex_alloc(4);
    memcpy(txt, "{I:", 4);
    i32 v[2] = {1, 11};
    char *s[2] = {"*", txt};
    Op op = {.op = 28, .nv = 2, .ns = 2, .v = v, .s = s};
    msg_start(e, &op);
    check(e->msg.count == 3, "entry29 truncated italic tag decoded as literals");
    free(txt);
    free_ex(e);
}

static void test_entry30(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    char rldDir[256], p1[300], p2[300];
    snprintf(rldDir, sizeof rldDir, "%s/rld", dir);
    ex_mkdirs(rldDir);
    snprintf(p1, sizeof p1, "%s/trunc_func.rld", rldDir);
    snprintf(p2, sizeof p2, "%s/trunc_blk.rld", rldDir);

    u8 *b = NULL;
    size_t bn = 0, bcap = 0;
    put_u32le(&b, &bn, &bcap, 0x524c4400u);
    put_u32le(&b, &bn, &bcap, 2);
    put_u32le(&b, &bn, &bcap, 16);
    put_u32le(&b, &bn, &bcap, 1);
    put_u32le(&b, &bn, &bcap, 47u | (1u << 16));
    ex_write_file(p1, b, bn);
    free(b);

    b = NULL;
    bn = bcap = 0;
    put_u32le(&b, &bn, &bcap, 0x524c4400u);
    put_u32le(&b, &bn, &bcap, 2);
    put_u32le(&b, &bn, &bcap, 16);
    put_u32le(&b, &bn, &bcap, 1);
    put_u32le(&b, &bn, &bcap, 5u | (1u << 24));
    u8 raw[3] = {'1', '2', '3'};
    b = ex_realloc(b, bn + 3);
    memcpy(b + bn, raw, 3);
    bn += 3;
    ex_write_file(p2, b, bn);
    free(b);

    EX *e = make_ex();
    free(e->gameDir);
    e->gameDir = ex_strdup(dir);
    rld_init(e);
    Script *s1 = rld_get(e, "trunc_func");
    Script *s2 = rld_get(e, "trunc_blk");
    check(s1 && s1->count == 0 && s1->funcCount == 0, "entry30 truncated op 47 drops incomplete op");
    check(s2 && s2->count == 0 && s2->labelCount == 0, "entry30 truncated op 5 drops incomplete op");
    free_ex(e);

    unlink(p1);
    unlink(p2);
    rmdir(rldDir);
    rmdir(dir);
}

static void test_entry31(void) {
    EX *e = make_ex();
    char bbSpec[] = "2,9,0,0,0,0,10,10,0,0,16,0,0,0,0,0,0,0,0,0,res/g/bb_reset.gyu";
    gfx_billboard(e, bbSpec);
    state_reset(e);
    free_ex(e);
}

static float mix_peak(EX *e, int frames) {
    float *buf = ex_alloc(sizeof(float) * (size_t)frames * 2);
    mixer_mix(e->mixer, buf, frames, false);
    float peak = 0;
    for (int i = 0; i < frames * 2; i++) {
        float a = fabsf(buf[i]);
        if (a > peak) peak = a;
    }
    free(buf);
    return peak;
}

static void test_entry32(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    char vdir[256], vpath[300];
    snprintf(vdir, sizeof vdir, "%s/res/s/v/00", dir);
    ex_mkdirs(vdir);
    snprintf(vpath, sizeof vpath, "%s/00001.v", vdir);
    size_t sz = 0;
    u8 *ogg = ex_read_file(EX_TEST_OGG, &sz);
    check(ogg && sz > 0, "entry32 read test ogg");
    ex_write_file(vpath, ogg, sz);
    free(ogg);

    EX *e = make_ex();
    free(e->gameDir);
    e->gameDir = ex_strdup(dir);
    snd_play_env(e, 1, 100);
    float p100 = mix_peak(e, 1024);
    snd_play_env(e, 1, 50);
    float p50 = mix_peak(e, 1024);
    snd_play_env(e, 1, 0);
    float p0 = mix_peak(e, 1024);
    check(p100 > 0.05f, "entry32 env at 100 audible");
    check(p100 > 0.05f && fabsf(p50 / p100 - 0.5f) < 0.02f, "entry32 env at 50 is half amplitude");
    check(p0 == 0.0f, "entry32 env at 0 is silent");
    free_ex(e);

    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd) != 0) abort();
}

static void test_entry33(void) {
    char dir[128];
    make_temp_dir(dir, sizeof dir);
    char vdir[256], p1[300], p3[300];
    snprintf(vdir, sizeof vdir, "%s/res/s/v/00", dir);
    ex_mkdirs(vdir);
    snprintf(p1, sizeof p1, "%s/00001.v", vdir);
    snprintf(p3, sizeof p3, "%s/00003.v", vdir);
    size_t sz = 0;
    u8 *ogg = ex_read_file(EX_TEST_OGG, &sz);
    ex_write_file(p1, ogg, sz);
    ex_write_file(p3, ogg, sz);
    free(ogg);

    EX *e = make_ex();
    free(e->gameDir);
    e->gameDir = ex_strdup(dir);
    history_add(e, "A", "Past 1", 1);
    history_add(e, "B", "Past 2", -1);
    history_add(e, "C", "Current", 3);
    e->msg.active = true;
    check(ui_open(e, 105), "entry33 backlog opened");

    e->mouseX = 540;
    e->mouseY = 395;
    e->lPress = true;
    ui_input(e);
    check(!snd_playing(e, EX_CH_VOICE), "entry33 empty row for current line does not play voice");

    e->mouseX = 540;
    e->mouseY = 95;
    e->lPress = true;
    ui_input(e);
    check(snd_playing(e, EX_CH_VOICE), "entry33 past row voice mark still plays");

    free_ex(e);
    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd) != 0) abort();
}

static void test_entry11(void) {
    char dir[128], rldDir[256], saveDir[256], missing[256], outFile[256], p[300], cmd[1024];
    make_temp_dir(dir, sizeof dir);
    snprintf(rldDir, sizeof rldDir, "%s/rld", dir);
    snprintf(saveDir, sizeof saveDir, "%s/saves", dir);
    snprintf(missing, sizeof missing, "%s/no-such-out-dir", dir);
    snprintf(outFile, sizeof outFile, "%s/stdout.txt", dir);
    ex_mkdirs(rldDir);
    ex_mkdirs(saveDir);
    snprintf(p, sizeof p, "%s/ExHIBIT.ini", dir);
    const char *ini = "[release]\r\nentry=start\r\n[setting]\r\nTITLE=Test\r\nN_REG=2048\r\n";
    ex_write_file(p, ini, strlen(ini));
    snprintf(p, sizeof p, "%s/resident.dll", dir);
    ex_write_file(p, "x", 1);

    u8 *b = NULL;
    size_t bn = 0, bcap = 0;
    put_u32le(&b, &bn, &bcap, 0x524c4400u);
    put_u32le(&b, &bn, &bcap, 2);
    put_u32le(&b, &bn, &bcap, 16);
    put_u32le(&b, &bn, &bcap, 1);
    i32 wv[1] = {1000};
    put_op(&b, &bn, &bcap, 13, wv, 1, NULL, 0);
    snprintf(p, sizeof p, "%s/start.rld", rldDir);
    ex_write_file(p, b, bn);
    free(b);

    snprintf(cmd, sizeof cmd, "%s %s %s %s shot:title >%s 2>&1", EXRUN_BIN, dir, saveDir, missing, outFile);
    int rc = system(cmd);
    size_t n = 0;
    u8 *out = ex_read_file(outFile, &n);
    check(rc != 0, "entry11 exrun exits non-zero when shot write fails");
    check(out && strstr((const char *)out, "wrote ") == NULL, "entry11 exrun does not print wrote on failure");
    free(out);
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd) != 0) abort();
}

int main(void) {
    make_temp_dir(default_save_dir, sizeof default_save_dir);
    test_entry1_mode(false);
    test_entry1_mode(true);
    test_entry1_mid_skip();
    test_entry7();
    test_entry8();
    test_entry9();
    test_entry10();
    test_entry22();
    test_entry23();
    test_entry24();
    test_entry25();
    test_entry26();
    test_entry27();
    test_entry28();
    test_entry29();
    test_entry30();
    test_entry31();
    test_entry32();
    test_entry33();
    test_entry11();
    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s", default_save_dir);
    if (system(cmd) != 0) abort();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all exhibit tests passed\n");
    return 0;
}
