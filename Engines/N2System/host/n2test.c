#include <assert.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "n2.h"
#include "vnfont.h"
#include "vnn2.h"

static void mkdirs(const char *path) {
    char buf[1024];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(buf, 0755);
            *p = '/';
        }
    }
    mkdir(buf, 0755);
}

static void write_text(const char *dir, const char *rel, const char *content) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, rel);
    char *slash = strrchr(path, '/');
    if (slash) {
        *slash = 0;
        mkdirs(path);
        *slash = '/';
    }
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(content, 1, strlen(content), f) == strlen(content));
    assert(fclose(f) == 0);
}

static void copy_testdata(const char *dir, const char *rel, const char *fixture) {
    char srcPath[1024], dstPath[1024];
    snprintf(srcPath, sizeof srcPath, "%s/%s", N2_TESTDATA_DIR, fixture);
    snprintf(dstPath, sizeof dstPath, "%s/%s", dir, rel);
    char *slash = strrchr(dstPath, '/');
    if (slash) {
        *slash = 0;
        mkdirs(dstPath);
        *slash = '/';
    }
    FILE *in = fopen(srcPath, "rb");
    assert(in != NULL);
    FILE *out = fopen(dstPath, "wb");
    assert(out != NULL);
    u8 buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) assert(fwrite(buf, 1, n, out) == n);
    assert(fclose(out) == 0);
    assert(fclose(in) == 0);
}

static void rm_tree(const char *path) {
    DIR *d = opendir(path);
    if (!d) {
        unlink(path);
        return;
    }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char child[1024];
        snprintf(child, sizeof child, "%s/%s", path, de->d_name);
        struct stat st;
        if (lstat(child, &st) == 0 && S_ISDIR(st.st_mode)) rm_tree(child);
        else unlink(child);
    }
    closedir(d);
    rmdir(path);
}

typedef struct TestGame {
    char root[256];
    char gameDir[512];
    char saveDir[512];
    VNN2 *n;
} TestGame;

static void init_game_dir(TestGame *g, const char *iniExtra, const char *bootNss) {
    memset(g, 0, sizeof *g);
    snprintf(g->root, sizeof g->root, "/tmp/n2test-XXXXXX");
    assert(mkdtemp(g->root) != NULL);
    snprintf(g->gameDir, sizeof g->gameDir, "%s/game", g->root);
    snprintf(g->saveDir, sizeof g->saveDir, "%s/save", g->root);
    mkdirs(g->gameDir);
    mkdirs(g->saveDir);
    char ini[2048];
    snprintf(ini, sizeof ini,
             "[プロダクト]\r\nname=TestGame\r\nversion=1.0\r\n"
             "[ウィンドウ]\r\ntitle=TestGame\r\n"
             "[スクリプト]\r\nstart=nss/boot.nss\r\n"
             "[フォント]\r\nface=Tahoma\r\nsize=18\r\n%s",
             iniExtra ? iniExtra : "");
    size_t sl = 0;
    char *sjis = n2_utf8_to_sjis(ini, &sl);
    char iniPath[1024];
    snprintf(iniPath, sizeof iniPath, "%s/system/system.ini", g->gameDir);
    char *slash = strrchr(iniPath, '/');
    *slash = 0;
    mkdirs(iniPath);
    *slash = '/';
    FILE *f = fopen(iniPath, "wb");
    assert(f != NULL);
    assert(fwrite(sjis, 1, sl, f) == sl);
    assert(fclose(f) == 0);
    free(sjis);
    write_text(g->gameDir, "nss/boot.nss", bootNss);
}

static VNN2 *open_game(TestGame *g, int audioRate) {
    VNN2Config cfg = {.gameDir = g->gameDir, .saveDir = g->saveDir, .audioRate = audioRate ? audioRate : 44100, .startTime = 1700000000};
    char err[512] = "";
    VNN2 *n = vnn2_open(&cfg, err, sizeof err);
    if (!n) fprintf(stderr, "vnn2_open failed: %s\n", err);
    assert(n != NULL);
    g->n = n;
    return n;
}

static void close_game(TestGame *g, bool removeFiles) {
    if (g->n) {
        vnn2_close(g->n);
        g->n = NULL;
    }
    if (removeFiles && g->root[0]) rm_tree(g->root);
}

static void step_frames(VNN2 *n, int count, u32 dt) {
    for (int i = 0; i < count; i++) vnn2_frame(n, dt);
}

static void test_backlog_reopen(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "chapter main\n{\n"
                  "  SetBacklog(\"Line one\", null);\n"
                  "  SetBacklog(\"Line two\", null);\n"
                  "  CreateBacklog(\"bl_view\", 100);\n"
                  "  CreateScrollbar(\"bl_bar\", 110, 700, 500, 700, 100, 0, VERTICAL, \"\");\n"
                  "  SetScrollbar(\"bl_bar\", \"bl_view\");\n"
                  "  Draw();\n"
                  "  Delete(\"bl_*\");\n"
                  "  Draw();\n"
                  "  CreateBacklog(\"bl_view\", 100);\n"
                  "  CreateScrollbar(\"bl_bar\", 110, 700, 500, 700, 100, 0, VERTICAL, \"\");\n"
                  "  SetScrollbar(\"bl_bar\", \"bl_view\");\n"
                  "  $done = 1;\n"
                  "  WaitKey();\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 6, 16);
    Value *done = var_get(n, "$done");
    assert(done && v_tonum(done) == 1);
    vnn2_wheel(n, 1);
    step_frames(n, 2, 16);
    close_game(&g, true);
}

static void test_backlog_bar_deleted_while_open(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "chapter main\n{\n"
                  "  SetBacklog(\"Row 1\", null);\n"
                  "  SetBacklog(\"Row 2\", null);\n"
                  "  CreateBacklog(\"bl_view\", 100);\n"
                  "  CreateScrollbar(\"bl_bar\", 110, 700, 500, 700, 100, 0, VERTICAL, \"\");\n"
                  "  SetScrollbar(\"bl_bar\", \"bl_view\");\n"
                  "  Draw();\n"
                  "  Delete(\"bl_bar\");\n"
                  "  WaitKey();\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 4, 16);
    vnn2_wheel(n, 1);
    step_frames(n, 2, 16);
    vnn2_wheel(n, -1);
    step_frames(n, 2, 16);
    close_game(&g, true);
}

static void destroy_visit(N2 *n, Obj *o, void *ctx) {
    int *hits = ctx;
    (*hits)++;
    obj_destroy(n, o);
}

static void test_obj_query_delete_during_walk(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "chapter main\n{\n"
                  "  CreateColor(\"grp\", 10, 0, 0, 10, 10, \"RED\");\n"
                  "  SetAlias(\"grp\", \"item_p\");\n"
                  "  CreateColor(\"grp/child\", 11, 0, 0, 10, 10, \"BLUE\");\n"
                  "  SetAlias(\"grp/child\", \"item_c\");\n"
                  "  CreateColor(\"grp2\", 10, 0, 0, 10, 10, \"RED\");\n"
                  "  SetAlias(\"grp2\", \"del_p\");\n"
                  "  CreateColor(\"grp2/child\", 11, 0, 0, 10, 10, \"BLUE\");\n"
                  "  SetAlias(\"grp2/child\", \"del_c\");\n"
                  "  Delete(\"@del*\");\n"
                  "  CreateColor(\"grp3\", 10, 0, 0, 10, 10, \"RED\");\n"
                  "  SetAlias(\"grp3\", \"dis_p\");\n"
                  "  CreateColor(\"grp3/child\", 11, 0, 0, 10, 10, \"BLUE\");\n"
                  "  SetAlias(\"grp3/child\", \"dis_c\");\n"
                  "  Request(\"@dis*\", Disused);\n"
                  "  $done = 1;\n"
                  "  WaitKey();\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 2, 16);
    Value *done = var_get(n, "$done");
    assert(done && v_tonum(done) == 1);
    assert(obj_find(n, "@del_p") == NULL);
    assert(obj_find(n, "@del_c") == NULL);
    assert(obj_find(n, "@dis_p") == NULL);
    assert(obj_find(n, "@dis_c") == NULL);
    int hits = 0;
    obj_query(n, "@item*", destroy_visit, &hits);
    assert(hits == 1);
    assert(obj_find(n, "@item_p") == NULL);
    assert(obj_find(n, "@item_c") == NULL);
    close_game(&g, true);
}

static void test_scrollbar_drag(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "chapter main\n{\n"
                  "  CreateScrollbar(\"sb\", 10, 100, 200, 300, 200, 0, HORIZONTAL, \"\");\n"
                  "  CreateScrollbar(\"vb\", 11, 700, 500, 700, 100, 0, VERTICAL, \"\");\n"
                  "  while (1) {\n"
                  "    $hval = ScrollbarValue(\"sb\");\n"
                  "    $vval = ScrollbarValue(\"vb\");\n"
                  "    Draw();\n"
                  "  }\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 2, 16);
    assert(fabs(v_tonum(var_get(n, "$hval")) - 0.0) < 1e-6);

    vnn2_mouse_move(n, 100, 200);
    vnn2_mouse_button(n, VNN2_MOUSE_LEFT, true);
    step_frames(n, 1, 16);
    vnn2_mouse_move(n, 200, 200);
    step_frames(n, 2, 16);
    assert(fabs(v_tonum(var_get(n, "$hval")) - 0.5) < 1e-6);

    vnn2_mouse_move(n, 360, 200);
    step_frames(n, 2, 16);
    assert(fabs(v_tonum(var_get(n, "$hval")) - 1.0) < 1e-6);

    vnn2_mouse_button(n, VNN2_MOUSE_LEFT, false);
    step_frames(n, 2, 16);
    vnn2_mouse_move(n, 120, 200);
    step_frames(n, 2, 16);
    assert(fabs(v_tonum(var_get(n, "$hval")) - 1.0) < 1e-6);

    vnn2_mouse_move(n, 700, 500);
    vnn2_mouse_button(n, VNN2_MOUSE_LEFT, true);
    step_frames(n, 1, 16);
    vnn2_mouse_move(n, 700, 300);
    step_frames(n, 2, 16);
    assert(fabs(v_tonum(var_get(n, "$vval")) - 0.5) < 1e-6);
    vnn2_mouse_button(n, VNN2_MOUSE_LEFT, false);
    step_frames(n, 1, 16);
    close_game(&g, true);
}

static void test_transition_skip_hide(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "chapter main\n{\n"
                  "  CreateColor(\"a\", 10, 0, 0, 100, 100, \"RED\");\n"
                  "  CreateColor(\"b\", 10, 200, 0, 100, 100, \"RED\");\n"
                  "  Fade(\"b\", 0, 0, null, true);\n"
                  "  $SYSTEM_skip = true;\n"
                  "  DrawTransition(\"a\", 500, 1000, 0, 100, null, \"\", true);\n"
                  "  DrawTransition(\"b\", 500, 0, 1000, 100, null, \"\", true);\n"
                  "  WaitKey();\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 3, 16);
    Obj *a = obj_find(n, "a");
    Obj *b = obj_find(n, "b");
    assert(a != NULL && b != NULL);
    assert(a->opacity == 0);
    assert(a->transition == -1);
    assert(b->opacity == 1000);
    assert(b->transition == -1);
    int w, h;
    const uint32_t *px = vnn2_pixels(n, &w, &h);
    assert(px[50 * w + 50] == 0xff000000u);
    assert((px[50 * w + 250] & 0xff) == 0xff);
    close_game(&g, true);
}

static void test_move_centered(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "chapter main\n{\n"
                  "  CreateColor(\"a\", 200, center, middle, 100, 100, \"RED\");\n"
                  "  Position(\"a\", $x0, $y0);\n"
                  "  Move(\"a\", 0, @200, @0, null, true);\n"
                  "  Position(\"a\", $x1, $y1);\n"
                  "  Draw();\n"
                  "  WaitKey();\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 3, 16);
    assert(v_tonum(var_get(n, "$x0")) == 350);
    assert(v_tonum(var_get(n, "$y0")) == 250);
    assert(v_tonum(var_get(n, "$x1")) == 550);
    assert(v_tonum(var_get(n, "$y1")) == 250);
    int w, h;
    const uint32_t *px = vnn2_pixels(n, &w, &h);
    assert(px[300 * w + 400] == 0xff000000u);
    assert((px[300 * w + 600] & 0xff) == 0xff);
    close_game(&g, true);
}

static void test_self_kill_process(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "chapter main\n{\n"
                  "  $del_ran = 0;\n"
                  "  $stop_ran = 0;\n"
                  "  $dis_ran = 0;\n"
                  "  $re_count = 0;\n"
                  "  CreateProcess(\"p_del\", 10, 0, 0, \"fn_del\");\n"
                  "  Request(\"p_del\", Start);\n"
                  "  CreateProcess(\"p_stop\", 10, 0, 0, \"fn_stop\");\n"
                  "  Request(\"p_stop\", Start);\n"
                  "  CreateProcess(\"p_dis\", 10, 0, 0, \"fn_dis\");\n"
                  "  Request(\"p_dis\", Start);\n"
                  "  CreateProcess(\"p_re\", 10, 0, 0, \"fn_re\");\n"
                  "  Request(\"p_re\", Start);\n"
                  "  WaitKey();\n"
                  "}\n"
                  "function fn_del()\n{\n"
                  "  $del_ran = 1;\n"
                  "  Delete(\"p_del\");\n"
                  "  $del_ran = 2;\n"
                  "}\n"
                  "function fn_stop()\n{\n"
                  "  $stop_ran = 1;\n"
                  "  Request(\"p_stop\", Stop);\n"
                  "  $stop_ran = 2;\n"
                  "}\n"
                  "function fn_dis()\n{\n"
                  "  $dis_ran = 1;\n"
                  "  Request(\"p_dis\", Disused);\n"
                  "  $dis_ran = 2;\n"
                  "}\n"
                  "function fn_re()\n{\n"
                  "  $re_count += 1;\n"
                  "  if ($re_count < 2) { Request(\"p_re\", Start); }\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 4, 16);
    assert(v_tonum(var_get(n, "$del_ran")) == 1);
    assert(v_tonum(var_get(n, "$stop_ran")) == 1);
    assert(v_tonum(var_get(n, "$dis_ran")) == 1);
    assert(v_tonum(var_get(n, "$re_count")) == 2);
    assert(obj_find(n, "p_del") == NULL);
    assert(obj_find(n, "p_dis") == NULL);
    close_game(&g, true);
}

static void test_conquest_persist(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "\nchapter main\n{\n"
                  "  CreateWindow(\"box\", 100, 20, 400, 760, 180, false);\n"
                  "  SetAlias(\"box\", \"box\");\n"
                  "  CreateColor(\"bg\", 10, 40, 60, 120, 80, \"RED\");\n"
                  "  SetAlias(\"bg\", \"bg_alias\");\n"
                  "  Fade(\"bg\", 0, 500, null, true);\n"
                  "  Zoom(\"bg\", 0, 1500, 1200, null, true);\n"
                  "  Rotate(\"bg\", 0, 0, 0, 45, null, true);\n"
                  "  Request(\"bg\", Lock);\n"
                  "  Request(\"bg\", Hideable);\n"
                  "  Request(\"bg\", AddRender);\n"
                  "  $flag_num = 42;\n"
                  "  $flag_str = \"hello\";\n"
                  "  #glob_num = 99;\n"
                  "  SetBacklog(\"First line\", null);\n"
                  "  SetBacklog(\"Second line\", null);\n"
                  "  if ($read_now == 1) {\n"
                  "    call_scene nss/ch1.nss->scene_a;\n"
                  "  }\n"
                  "  WaitKey();\n"
                  "}\n");
    write_text(g.gameDir, "nss/ch1.nss",
               "\nscene scene_a\n{\n"
               "  <PRE @box>[text0010]\nHello one.\n</PRE>\n"
               "  LoadText(\"\", \"@box\", \"text0010\", 700, 150, 0, 24);\n"
               "  Request(\"@text0010\", Enter);\n"
               "  <PRE @box>[text0020]\nHello two.\n</PRE>\n"
               "  LoadText(\"\", \"@box\", \"text0020\", 700, 150, 0, 24);\n"
               "  Request(\"@text0020\", Enter);\n"
               "}\n");
    write_text(g.gameDir, "nss/ch2.nss",
               "\nscene scene_b\n{\n"
               "  <PRE @box>[text0030]\nUnread.\n</PRE>\n"
               "}\n");

    VNN2 *n = open_game(&g, 44100);
    Value one = v_num(1);
    var_set(n, "$read_now", &one);
    step_frames(n, 4, 16);
    assert(conquest_read(n, "nss/ch1.nss", NULL) == true);
    assert(conquest_read(n, "nss/ch2.nss", NULL) == false);
    assert(save_slot(n, 1));
    close_game(&g, false);

    n = open_game(&g, 44100);
    assert(conquest_read(n, "nss/ch1.nss", NULL) == true);
    assert(conquest_read(n, "nss/ch2.nss", NULL) == false);
    assert(load_slot(n, 1));
    assert(v_tonum(var_get(n, "$flag_num")) == 42);
    assert(strcmp(var_get(n, "$flag_str")->s->s, "hello") == 0);
    assert(v_tonum(var_get(n, "#glob_num")) == 99);
    Obj *bg1 = obj_find(n, "bg");
    assert(bg1 != NULL);
    assert(bg1->prio == 10 && bg1->x == 40 && bg1->y == 60 && bg1->w == 120 && bg1->h == 80);
    assert(fabs(bg1->opacity - 498.0) <= 5.0);
    assert(bg1->zoomX == 1500 && bg1->zoomY == 1200 && bg1->rotZ == 45);
    assert(bg1->locked && bg1->hideable && bg1->blend == 1);
    assert(bg1->alias && strcmp(bg1->alias, "bg_alias") == 0);
    int logCount1 = backlog_count(n);
    Buf logBuf1 = backlog_save(n, false);
    int fp1 = n->main->fp;
    int pc1 = n->main->frames[fp1 - 1].pc;
    step_frames(n, 1, 16);
    assert(save_slot(n, 2));
    close_game(&g, false);

    n = open_game(&g, 44100);
    assert(conquest_read(n, "nss/ch1.nss", NULL) == true);
    assert(conquest_read(n, "nss/ch2.nss", NULL) == false);
    assert(load_slot(n, 2));
    assert(v_tonum(var_get(n, "$flag_num")) == 42);
    assert(strcmp(var_get(n, "$flag_str")->s->s, "hello") == 0);
    assert(v_tonum(var_get(n, "#glob_num")) == 99);
    Obj *bg2 = obj_find(n, "bg");
    assert(bg2 != NULL);
    assert(bg2->prio == 10 && bg2->x == 40 && bg2->y == 60 && bg2->w == 120 && bg2->h == 80);
    assert(fabs(bg2->opacity - 498.0) <= 5.0);
    assert(bg2->zoomX == 1500 && bg2->zoomY == 1200 && bg2->rotZ == 45);
    assert(bg2->locked && bg2->hideable && bg2->blend == 1);
    assert(bg2->alias && strcmp(bg2->alias, "bg_alias") == 0);
    assert(backlog_count(n) == logCount1);
    Buf logBuf2 = backlog_save(n, false);
    assert(logBuf1.len == logBuf2.len && memcmp(logBuf1.data, logBuf2.data, logBuf1.len) == 0);
    assert(n->main->fp == fp1);
    assert(n->main->frames[n->main->fp - 1].pc == pc1);
    buf_free(&logBuf1);
    buf_free(&logBuf2);

    Script *ch2 = n2_load_script(n, "nss/ch2.nss");
    assert(ch2 != NULL && ch2->blockCount == 1);
    conquest_mark(n, ch2, &ch2->blocks[0]);
    assert(conquest_read(n, "nss/ch2.nss", NULL) == true);
    close_game(&g, false);

    n = open_game(&g, 44100);
    assert(conquest_read(n, "nss/ch1.nss", NULL) == true);
    assert(conquest_read(n, "nss/ch2.nss", NULL) == true);
    close_game(&g, true);
}

static void test_slot_cyclic_ret_overflow(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "\nchapter main\n{\n"
                  "  call_chapter nss/sub.nss;\n"
                  "}\n"
                  "function f1(){}\nfunction f2(){}\nfunction f3(){}\n"
                  "function f4(){}\nfunction f5(){}\nfunction f6(){}\n");
    write_text(g.gameDir, "nss/sub.nss",
               "\nchapter main\n{\n"
               "  WaitKey();\n"
               "}\n"
               "function g1(){}\nfunction g2(){}\nfunction g3(){}\n"
               "function g4(){}\nfunction g5(){}\nfunction g6(){}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 3, 16);
    int procs = 0;
    bool drop = false;
    Buf script = slot_script_write(n, &procs, &drop);
    assert(procs == 2 && script.len > 64);
    u8 needle[4] = {0x01, 0x00, 0x00, 0x01};
    size_t patched = 0;
    for (size_t i = 16; i + 40 <= script.len; i++) {
        if (memcmp(script.data + i, needle, 4) == 0 && script.data[i + 4] == 1 && script.data[i + 5] == 0 &&
            script.data[i + 6] == 0 && script.data[i + 7] == 0) {
            size_t retOff = i + 32 + 16 * 4 + 32;
            assert(retOff + 4 <= script.len);
            memcpy(script.data + retOff, needle, 4);
            patched = 1;
            break;
        }
    }
    assert(patched == 1);
    assert(slot_script_read(n, script.data, script.len, false) == false);
    buf_free(&script);
    close_game(&g, true);
}

static void test_system_script_sound(void) {
    TestGame g;
    init_game_dir(&g, "[スクリプト]\r\nmenu=nss/menu.nss\r\n",
                  "\nchapter main\n{\n"
                  "  WaitKey();\n"
                  "}\n");
    write_text(g.gameDir, "nss/menu.nss",
               "\nchapter main\n{\n"
               "  CreateSound(\"ms\", SE, \"sound/se/tone.ogg\");\n"
               "  Request(\"ms\", Play);\n"
               "  WaitKey();\n"
               "}\n");
    copy_testdata(g.gameDir, "sound/se/tone.ogg", "tone.ogg");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 2, 16);
    vnn2_mouse_button(n, VNN2_MOUSE_RIGHT, true);
    step_frames(n, 3, 16);
    vnn2_mouse_button(n, VNN2_MOUSE_RIGHT, false);
    step_frames(n, 2, 16);
    float pcm[4096];
    vnn2_audio(n, pcm, 2048);
    float peak = 0;
    for (int i = 0; i < 4096; i++) {
        float a = fabsf(pcm[i]);
        if (a > peak) peak = a;
    }
    assert(peak > 0.05f);
    close_game(&g, true);
}

static void test_icon_pattern_format(void) {
    char out[128];
    n2_format_frame(out, sizeof out, "cg/cur_%02d.png", 3);
    assert(strcmp(out, "cg/cur_03.png") == 0);
    n2_format_frame(out, sizeof out, "cg/plain.png", 3);
    assert(strcmp(out, "cg/plain.png") == 0);
    n2_format_frame(out, sizeof out, "cg/a%%b_%d_%d.png", 5);
    assert(strcmp(out, "cg/a%b_5_%d.png") == 0);
    n2_format_frame(out, sizeof out, "cg/%s%s%n.png", 1);
    assert(strcmp(out, "cg/%s%s%n.png") == 0);
    TestGame g;
    init_game_dir(&g, "",
                  "\nchapter main\n{\n"
                  "  $SYSTEM_backlog_icon_voice = \"cg/%s%s%s%s.png#2\";\n"
                  "  $SYSTEM_text_icon_page = \"cg/%s%s%s%s.png#2\";\n"
                  "  $SYSTEM_text_icon_line = \"cg/%s%s%s%s.png#2\";\n"
                  "  SetBacklog(\"Spoken\", \"voice/v1.ogg\");\n"
                  "  CreateBacklog(\"bl\", 100);\n"
                  "  Draw();\n"
                  "  Delete(\"bl\");\n"
                  "  CreateWindow(\"box\", 10, 20, 400, 760, 180, false);\n"
                  "  SetAlias(\"box\", \"box\");\n"
                  "  <PRE @box>[t1]\nHi.\n</PRE>\n"
                  "  LoadText(\"\", \"@box\", \"t1\", 700, 150, 0, 24);\n"
                  "  Request(\"@t1\", PushText);\n"
                  "  Request(\"@t1\", Enter);\n"
                  "  WaitText(\"@t1\");\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 6, 16);
    close_game(&g, true);
}

static void test_shake_zero_duration_clears_offset(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "\nchapter main\n{\n"
                  "  CreateColor(\"a\", 10, 100, 100, 50, 50, \"RED\");\n"
                  "  Shake(\"a\", 1000, 20, 15, 0, 0, 10, null, false);\n"
                  "  Draw();\n"
                  "  Draw();\n"
                  "  $SYSTEM_skip = true;\n"
                  "  Shake(\"a\", 1000, 20, 15, 0, 0, 10, null, false);\n"
                  "  WaitKey();\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 2, 16);
    Obj *a = obj_find(n, "a");
    assert(a != NULL);
    assert(a->shakeX != 0 && a->shakeY != 0);
    step_frames(n, 3, 16);
    assert(!a->anims[ANIM_SHAKE].active);
    assert(a->shakeX == 0 && a->shakeY == 0);
    close_game(&g, true);
}

static void test_slot_truncated_no_leak(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "\nchapter main\n{\n"
                  "  WaitKey();\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    step_frames(n, 2, 16);
    int procs = 0;
    bool drop = false;
    Buf script = slot_script_write(n, &procs, &drop);
    assert(procs == 1 && script.len > 200);
    assert(slot_script_read(n, script.data, 128, false) == false);
    buf_free(&script);
    close_game(&g, true);
}

static void test_sound_position_restore_and_loop(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "\nchapter main\n{\n"
                  "  CreateSound(\"bgm\", BGM, \"sound/bgm/tone.ogg\");\n"
                  "  WaitKey();\n"
                  "}\n");
    copy_testdata(g.gameDir, "sound/bgm/tone.ogg", "tone.ogg");
    VNN2 *n = open_game(&g, 48000);
    step_frames(n, 2, 16);
    Obj *o = obj_find(n, "bgm");
    assert(o != NULL && o->sound != NULL);
    u32 dur = sound_duration_ms(o->sound);
    assert(dur >= 1950 && dur <= 2050);

    SoundState st = {.kind = 0, .playing = true, .loop = false, .volume = 1000, .position = 52920u * 2u};
    sound_set_state(n, o->sound, &st);
    u32 pos = sound_position_ms(o->sound);
    assert(pos >= 1150 && pos <= 1250);
    assert(dur - pos >= 750 && dur - pos <= 850);

    sound_stop(n, o->sound);
    sound_set_loop_points(n, o->sound, 500, 1500);
    sound_play(n, o->sound);
    float pcm[2048];
    for (int i = 0; i < 110; i++) {
        vnn2_frame(n, 20);
        vnn2_audio(n, pcm, 960);
    }
    u32 loopPos = sound_position_ms(o->sound);
    assert(loopPos >= 1000 && loopPos <= 1400);
    assert(dur > loopPos && dur - loopPos >= 500);
    close_game(&g, true);
}

static void test_text_wrap_preserves_space(void) {
    TestGame g;
    init_game_dir(&g, "",
                  "\nchapter main\n{\n"
                  "  CreateWindow(\"box\", 10, 20, 400, 760, 180, false);\n"
                  "  SetAlias(\"box\", \"box\");\n"
                  "  <PRE @box>[t1]\nword next\n</PRE>\n"
                  "  LoadText(\"\", \"@box\", \"t1\", $box_w, 150, 0, 24);\n"
                  "  Request(\"@t1\", PushText);\n"
                  "  Request(\"@t1\", Enter);\n"
                  "  WaitKey();\n"
                  "}\n");
    VNN2 *n = open_game(&g, 44100);
    int w = text_width(n, "word");
    assert(w > 0);
    Value bw = v_num(w);
    var_set(n, "$box_w", &bw);
    step_frames(n, 4, 16);
    Value *last = var_get(n, "$SYSTEM_last_text");
    assert(last != NULL && last->t == V_STR);
    assert(strcmp(last->s->s, "word next") == 0);
    close_game(&g, true);
}

typedef struct TestCase {
    const char *name;
    void (*fn)(void);
} TestCase;

static const TestCase tests[] = {
    {"backlog_reopen", test_backlog_reopen},
    {"backlog_bar_deleted_while_open", test_backlog_bar_deleted_while_open},
    {"obj_query_delete_during_walk", test_obj_query_delete_during_walk},
    {"scrollbar_drag", test_scrollbar_drag},
    {"transition_skip_hide", test_transition_skip_hide},
    {"move_centered", test_move_centered},
    {"self_kill_process", test_self_kill_process},
    {"conquest_persist", test_conquest_persist},
    {"slot_cyclic_ret_overflow", test_slot_cyclic_ret_overflow},
    {"system_script_sound", test_system_script_sound},
    {"icon_pattern_format", test_icon_pattern_format},
    {"shake_zero_duration_clears_offset", test_shake_zero_duration_clears_offset},
    {"slot_truncated_no_leak", test_slot_truncated_no_leak},
    {"sound_position_restore_and_loop", test_sound_position_restore_and_loop},
    {"text_wrap_preserves_space", test_text_wrap_preserves_space},
};

int main(int argc, char **argv) {
    const char *dirs[] = {N2_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", N2_FONTS_DIR);
    assert(vnfont_init(table, dirs, 1) == 0);
    int ran = 0;
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
        if (argc > 1 && strcmp(argv[1], tests[i].name) != 0) continue;
        printf("run %s\n", tests[i].name);
        tests[i].fn();
        printf("ok  %s\n", tests[i].name);
        ran++;
    }
    assert(ran > 0);
    printf("all %d tests passed\n", ran);
    return 0;
}
