#include "eagls.h"
#include "vnfont.h"

#include <assert.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

static void rm_tree(const char *path) {
    DIR *d = opendir(path);
    if (!d) {
        unlink(path);
        return;
    }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        char sub[512];
        snprintf(sub, sizeof sub, "%s/%s", path, de->d_name);
        rm_tree(sub);
    }
    closedir(d);
    rmdir(path);
}

static void make_dir(char *out, size_t cap) {
    snprintf(out, cap, "/tmp/eagls-test-XXXXXX");
    assert(mkdtemp(out) != NULL);
}

static void write_bytes(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(data, 1, n, f) == n);
    assert(fclose(f) == 0);
}

static void test_short_pak_index_rejected(void) {
    char dir[256], idx[300], pak[300];
    make_dir(dir, sizeof dir);
    snprintf(idx, sizeof idx, "%s/TEST.idx", dir);
    snprintf(pak, sizeof pak, "%s/TEST.pak", dir);
    write_bytes(pak, "data", 4);

    u8 short_buf[5000];
    memset(short_buf, 0x41, sizeof short_buf);
    write_bytes(idx, short_buf, sizeof short_buf);
    Pak p;
    alarm(2);
    assert(!pak_open(&p, dir, "TEST"));
    alarm(0);
    pak_close(&p);

    size_t tiny_entry_len = 100004;
    u8 *tiny_entry = eg_alloc(tiny_entry_len);
    memset(tiny_entry, 0x41, tiny_entry_len);
    write_bytes(idx, tiny_entry, tiny_entry_len);
    free(tiny_entry);
    assert(!pak_open(&p, dir, "TEST"));
    pak_close(&p);
    rm_tree(dir);
}

static void write_pak(const char *dir, const char *base, const char *name, const u8 *data, size_t len) {
    char p[512];
    snprintf(p, sizeof p, "%s/%s.pak", dir, base);
    write_bytes(p, data, len);
    size_t idxLen = 10000 * 32;
    u8 *idx = eg_alloc(idxLen + 4);
    snprintf((char *)idx, 20, "%s", name);
    wr32(idx + 20, 0);
    wr32(idx + 24, (u32)len);
    static const char key[] = "1qaz2wsx3edc4rfv5tgb6yhn7ujm8ik,9ol.0p;/-@:^[]";
    u32 seed;
    eg_rand_seed(&seed, 0);
    for (size_t i = 0; i < idxLen; i++) idx[i] ^= (u8)key[eg_rand(&seed) % 46];
    snprintf(p, sizeof p, "%s/%s.idx", dir, base);
    write_bytes(p, idx, idxLen + 4);
    free(idx);
}

static u8 *encrypt_script(const char *text, size_t *outLen) {
    size_t n = strlen(text);
    size_t total = 3600 + n + 2;
    u8 *d = eg_alloc(total);
    memcpy(d + 3600, text, n);
    static const char key[] = "EAGLS_SYSTEM";
    u32 seed;
    eg_rand_seed(&seed, 0);
    for (size_t i = 0; i < n; i += 2) d[3600 + i] ^= (u8)key[eg_rand(&seed) % 12];
    *outLen = total;
    return d;
}

static void make_game(const char *dir, const char *scriptText, const char *iniText) {
    char sub[512];
    snprintf(sub, sizeof sub, "%s/CG", dir);
    mkdir(sub, 0755);
    u8 bmp[4] = {0};
    write_pak(sub, "CGPACK", "dummy.bmp", bmp, sizeof bmp);
    snprintf(sub, sizeof sub, "%s/Script", dir);
    mkdir(sub, 0755);
    size_t sn = 0;
    u8 *sc = encrypt_script(scriptText, &sn);
    write_pak(sub, "SCPACK", "IniScriptPri.dat", sc, sn);
    free(sc);
    snprintf(sub, sizeof sub, "%s/EAGLS.ini", dir);
    write_bytes(sub, iniText, strlen(iniText));
}

static void test_load_slot_clears_bgm(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"hello\"\n&2\"world\"\n", "WindowTitle=Test\n");

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;
    assert(vneagls_frame(v, 20));
    assert(e->th[0].wait == W_TEXT);

    e->bgmName[0][0] = 0;
    snprintf(e->bgmName[1], sizeof e->bgmName[1], "WAVE\\02");
    e->bgmLoop[0] = 0;
    e->bgmLoop[1] = 1;
    assert(save_slot(e, 0));

    snprintf(e->bgmName[0], sizeof e->bgmName[0], "WAVE\\01");
    e->bgmName[1][0] = 0;
    e->bgmLoop[0] = 1;
    e->bgmLoop[1] = 0;

    assert(load_slot(e, 0));
    assert(e->bgmName[0][0] == 0);
    assert(e->bgmLoop[0] == 0);
    assert(!strcmp(e->bgmName[1], "WAVE\\02") && e->bgmLoop[1] == 1);

    assert(vneagls_frame(v, 20));
    assert(save_slot(e, 1));
    snprintf(e->bgmName[0], sizeof e->bgmName[0], "WAVE\\09");
    e->bgmLoop[0] = 1;
    assert(load_slot(e, 1));
    assert(e->bgmName[0][0] == 0 && e->bgmLoop[0] == 0);
    assert(!strcmp(e->bgmName[1], "WAVE\\02") && e->bgmLoop[1] == 1);

    vneagls_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_long_global_string_and_truncated_utf8(void) {
    char *trunc = eg_alloc(3);
    trunc[0] = (char)0xe3;
    trunc[1] = (char)0x81;
    trunc[2] = 0;
    char *sj = eg_utf8_to_sjis(trunc);
    free(sj);
    free(trunc);

    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"hello\"\n", "WindowTitle=Test\n");

    char full[221];
    for (int i = 0; i < 110; i++) {
        full[i * 2] = (char)0x82;
        full[i * 2 + 1] = (char)0xa0;
    }
    full[220] = 0;

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;
    vm_set_str_name(e, ":LongStr", full);
    config_save(e);
    vneagls_close(v);

    for (int pass = 0; pass < 2; pass++) {
        VNEAGLS *v2 = vneagls_open(&cfg, err, sizeof err);
        assert(v2 != NULL);
        EG *e2 = (EG *)v2;
        Var *lv = var_find(&e2->vars, ":LongStr");
        assert(lv != NULL && lv->v[0].s != NULL);
        assert(strlen(lv->v[0].s) == 220);
        assert(strcmp(lv->v[0].s, full) == 0);
        if (pass == 0) config_save(e2);
        vneagls_close(v2);
    }
    rm_tree(game);
    rm_tree(save);
}

static void test_indexed_global_string_roundtrip(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"hello\"\n", "WindowTitle=Test\n");

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;
    vm_set_str_name(e, "@Arr[0]", "zero");
    vm_set_str_name(e, "@Arr[2]", "two");
    config_save(e);
    vneagls_close(v);

    for (int pass = 0; pass < 2; pass++) {
        VNEAGLS *v2 = vneagls_open(&cfg, err, sizeof err);
        assert(v2 != NULL);
        EG *e2 = (EG *)v2;
        Var *av = var_find(&e2->vars, "@Arr");
        assert(av != NULL && av->n >= 3);
        assert(av->v[0].s && !strcmp(av->v[0].s, "zero"));
        assert(av->v[2].s && !strcmp(av->v[2].s, "two"));
        if (pass == 0) config_save(e2);
        vneagls_close(v2);
    }
    rm_tree(game);
    rm_tree(save);
}

static void test_log_ini_rect_no_overflow(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    const char *ini =
        "WindowTitle=Test\n"
        "HistoryMesWnd1=0,0,200,100\n"
        "HistorySndBtn1=0,0,20,20\n"
        "HistorySndBtnSrc=1,2,3,4,5,6,7,8\n"
        "HistorySndBtnOverSrc=1,2,3,4,5,6,7,8\n"
        "HistoryScrollBarState=1,2,3,4,5,6,7,8\n"
        "HistoryScrollTip=1,2,3,4,5,6,7,8\n";
    make_game(game, "$Start\n#A=v1\n&1\"one\"\n#B=v2\n&2\"two\"\n", ini);

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;
    msg_name(e, "A", "v1");
    msg_show(e, 1, "one");
    msg_name(e, "B", "v2");
    msg_show(e, 2, "two");
    ui_open(e, UI_LOG);
    ui_draw(e, e->screen);
    ui_update(e);
    vneagls_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_skip_unread_setting(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"line one\"\n&2\"line two\"\n&3\"line three\"\n", "WindowTitle=Test\n");

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;
    assert(e->skipUnread == 0);
    assert(vneagls_frame(v, 20));
    assert(e->th[0].wait == W_TEXT && e->textId == 1);

    var_at(var_get(&e->vars, ":SkipFlg", true), 0)->i = 1;
    vneagls_key(v, 0x11, true);
    assert(vneagls_frame(v, 20));
    assert(e->th[0].wait == W_TEXT && e->textId == 1);
    assert(var_at(var_find(&e->vars, ":SkipFlg"), 0)->i == 0);
    vneagls_key(v, 0x11, false);

    assert(vneagls_frame(v, 200));
    vneagls_key(v, 0x0d, true);
    assert(vneagls_frame(v, 20));
    vneagls_key(v, 0x0d, false);
    assert(e->th[0].wait == W_TEXT && e->textId == 2);
    vneagls_close(v);

    VNEAGLS *v2 = vneagls_open(&cfg, err, sizeof err);
    assert(v2 != NULL);
    EG *e2 = (EG *)v2;
    assert(vneagls_frame(v2, 20));
    assert(e2->th[0].wait == W_TEXT && e2->textId == 1);
    var_at(var_get(&e2->vars, ":SkipFlg", true), 0)->i = 1;
    assert(vneagls_frame(v2, 20));
    assert(vneagls_frame(v2, 20));
    assert(e2->th[0].wait == W_TEXT && e2->textId == 2);
    assert(var_at(var_find(&e2->vars, ":SkipFlg"), 0)->i == 0);

    e2->skipUnread = 1;
    var_at(var_get(&e2->vars, ":SkipFlg", true), 0)->i = 1;
    assert(vneagls_frame(v2, 20));
    assert(e2->th[0].wait == W_TEXT && e2->textId == 3);
    vneagls_close(v2);
    rm_tree(game);
    rm_tree(save);
}

struct AudioLoop {
    VNEAGLS *v;
    volatile int stop;
};

static void *audio_worker(void *arg) {
    struct AudioLoop *al = arg;
    float buf[512];
    while (!al->stop) vneagls_audio(al->v, buf, 256);
    return NULL;
}

static void test_movie_loop_reopen_safe(void) {
    char game[256], save[256], mdir[300], dst[320];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"hello\"\n", "WindowTitle=Test\n");
    snprintf(mdir, sizeof mdir, "%s/MOVIE", game);
    mkdir(mdir, 0755);
    size_t mn = 0;
    u8 *mpg = eg_read_file(EG_TEST_DATA "/red-tone.mpg", &mn);
    assert(mpg != NULL && mn > 0);
    snprintf(dst, sizeof dst, "%s/test.mpg", mdir);
    write_bytes(dst, mpg, mn);
    free(mpg);

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;

    struct AudioLoop al = {.v = v, .stop = 0};
    pthread_t th;
    assert(pthread_create(&th, NULL, audio_worker, &al) == 0);
    for (int i = 0; i < 8; i++) {
        assert(movie_open(e, 0, "test.mpg", 0));
        movie_play(e, 0, false);
        usleep(2000);
        movie_play(e, 0, true);
        usleep(2000);
        movie_stop(e, 0);
    }
    al.stop = 1;
    pthread_join(th, NULL);
    vneagls_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_closing_nop_offset_distinct(void) {
    const char *src = "42(Sub,Other.dat)\n";
    Script *s = script_parse("Test.dat", (const u8 *)src, strlen(src));
    assert(s != NULL && s->count == 2);
    assert(s->ins[0].op == I_CALL && s->ins[1].op == I_NOP);
    assert(s->ins[1].off > s->ins[0].off);
    assert(script_at_offset(s, s->ins[1].off) == 1);
    script_free(s);
}

static void write_bmp_1x1(u8 out[58]) {
    memset(out, 0, 58);
    out[0] = 'B';
    out[1] = 'M';
    wr32(out + 2, 58);
    wr32(out + 10, 54);
    wr32(out + 14, 40);
    wr32(out + 18, 1);
    wr32(out + 22, 1);
    wr16(out + 26, 1);
    wr16(out + 28, 24);
    wr32(out + 34, 4);
}

static void test_sound_mode_sheet_freed(void) {
    char game[256], save[256], sub[300];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"hello\"\n", "WindowTitle=Test\n");
    u8 bmp[58];
    write_bmp_1x1(bmp);
    snprintf(sub, sizeof sub, "%s/CG", game);
    write_pak(sub, "CGPACK", "BGMMode.bmp", bmp, sizeof bmp);

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    ui_open_sound((EG *)v);
    vneagls_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_load_tab_switch_captures_thumb(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"hello\"\n", "WindowTitle=Test\n");

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;
    assert(vneagls_frame(v, 20));
    for (int i = 0; i < e->W * e->H; i++) e->screen[i] = 0xff336699u;
    assert(e->thumb == NULL);
    ui_open(e, UI_LOAD);
    assert(e->thumb != NULL && e->thumb->px[0] == 0xff336699u);
    vneagls_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_settings_cancel_preserves_text_speed(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"hello\"\n", "WindowTitle=Test\n");

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;
    e->textSpeedSlider = 99;
    e->textSpeed = 40 - 99 * 40 / 100;
    ui_open(e, UI_CONFIG);
    e->textSpeedSlider = 10;
    e->rclick = true;
    ui_update(e);
    assert(e->uiMode == UI_NONE);
    assert(e->textSpeedSlider == 99);
    assert(e->textSpeed == 40 - 99 * 40 / 100);
    vneagls_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_short_sound_movie_ends(void) {
    char game[256], save[256], dir[300], dst[320];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "$Start\n&1\"hello\"\n", "WindowTitle=Test\n");
    snprintf(dir, sizeof dir, "%s/MOVIE", game);
    mkdir(dir, 0755);
    snprintf(dst, sizeof dst, "%s/short.mpg", dir);
    size_t mn = 0;
    u8 *md = eg_read_file(EG_TEST_DATA "/red-tone-mp3-mono.mpg", &mn);
    assert(md != NULL && mn > 0);
    write_bytes(dst, md, mn);
    free(md);

    VNEAGLSConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNEAGLS *v = vneagls_open(&cfg, err, sizeof err);
    assert(v != NULL);
    EG *e = (EG *)v;
    assert(movie_open(e, 0, "short.mpg", 0));
    movie_play(e, 0, false);

    float pcm[1024 * 2];
    bool ended = false;
    for (int i = 0; i < 300; i++) {
        vneagls_audio(v, pcm, 1024);
        assert(vneagls_frame(v, 20));
        if (movie_state(e, 0) == 2) {
            ended = true;
            break;
        }
        usleep(2000);
    }
    assert(ended);
    vneagls_close(v);
    rm_tree(game);
    rm_tree(save);
}

int main(void) {
    const char *dirs[] = {EG_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", EG_FONTS_DIR);
    vnfont_init(table, dirs, 1);
    test_short_pak_index_rejected();
    test_load_slot_clears_bgm();
    test_long_global_string_and_truncated_utf8();
    test_indexed_global_string_roundtrip();
    test_log_ini_rect_no_overflow();
    test_skip_unread_setting();
    test_movie_loop_reopen_safe();
    test_closing_nop_offset_distinct();
    test_sound_mode_sheet_freed();
    test_load_tab_switch_captures_thumb();
    test_settings_cancel_preserves_text_speed();
    test_short_sound_movie_ends();
    printf("eagls_test ok\n");
    return 0;
}
