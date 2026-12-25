#include "ipac.h"
#include "vnfont.h"

#include <assert.h>
#include <dirent.h>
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
    snprintf(out, cap, "/tmp/ipac-test-XXXXXX");
    assert(mkdtemp(out) != NULL);
}

static void write_bytes(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(data, 1, n, f) == n);
    assert(fclose(f) == 0);
}

static void test_blit_part_offscreen_opaque(void) {
    u32 *dst = ip_alloc(sizeof(u32) * 800 * 600);
    Image *im = image_new(16, 16);
    im->opaque = true;
    for (int i = 0; i < 16 * 16; i++) im->px[i] = 0xff112233u;
    blit_part(dst, 800, 600, im, 0, 0, 16, 16, 801, 10, 255);
    blit_part(dst, 800, 600, im, 0, 0, 16, 16, -20, 10, 255);
    blit_part(dst, 800, 600, im, 0, 0, 16, 16, 10, 601, 255);
    blit_part(dst, 800, 600, im, 0, 0, 16, 16, 10, -20, 255);
    assert(dst[0] == 0);
    image_free(im);
    free(dst);
}

static void make_game(const char *dir, const char *initOrg, const char *titleOrg) {
    char p[512];
    snprintf(p, sizeof p, "%s/DATA", dir);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/DATA/SCR", dir);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/DATA/SCR/seenINIT.org", dir);
    write_bytes(p, initOrg, strlen(initOrg));
    snprintf(p, sizeof p, "%s/DATA/SCR/TITLE.org", dir);
    write_bytes(p, titleOrg, strlen(titleOrg));
}

static void test_skip_read_only_mode(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "line one\r\n\r\nline two\r\n\r\nline three\r\n\r\n");

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;
    t->skipUnread = false;
    save_system(t);
    assert(vnipac_frame(v, 20));
    assert(t->wait == W_TEXT && t->msgRaw && !strcmp(t->msgRaw, "line one"));

    t->skipMode = true;
    vnipac_key(v, 0x11, true);
    assert(vnipac_frame(v, 20));
    assert(t->wait == W_TEXT && !strcmp(t->msgRaw, "line one"));
    assert(!t->skipMode);
    vnipac_key(v, 0x11, false);

    assert(vnipac_frame(v, 200));
    vnipac_key(v, 0x0d, true);
    assert(vnipac_frame(v, 20));
    vnipac_key(v, 0x0d, false);
    assert(t->wait == W_TEXT && t->msgRaw && !strcmp(t->msgRaw, "line two"));
    vnipac_close(v);

    VNIPAC *v2 = vnipac_open(&cfg, err, sizeof err);
    assert(v2 != NULL);
    IP *t2 = (IP *)v2;
    assert(!t2->skipUnread);
    assert(vnipac_frame(v2, 20));
    assert(t2->wait == W_TEXT && !strcmp(t2->msgRaw, "line one"));
    t2->skipMode = true;
    assert(vnipac_frame(v2, 20));
    assert(vnipac_frame(v2, 20));
    assert(t2->wait == W_TEXT && !strcmp(t2->msgRaw, "line two"));
    assert(!t2->skipMode);

    t2->skipUnread = true;
    t2->skipMode = true;
    assert(vnipac_frame(v2, 20));
    assert(t2->wait == W_TEXT && !strcmp(t2->msgRaw, "line three"));
    vnipac_close(v2);
    rm_tree(game);
    rm_tree(save);
}

static void write_ies(const char *path, int w, int h, u32 rgb) {
    size_t px = (size_t)w * (size_t)h;
    size_t n = 0x420 + px * 3;
    u8 *d = ip_alloc(n);
    memcpy(d, "IES2", 4);
    wr32(d + 8, (u32)w);
    wr32(d + 12, (u32)h);
    wr32(d + 16, 24);
    for (size_t i = 0; i < px; i++) {
        d[0x420 + i * 3] = (u8)(rgb & 0xff);
        d[0x420 + i * 3 + 1] = (u8)(rgb >> 8 & 0xff);
        d[0x420 + i * 3 + 2] = (u8)(rgb >> 16 & 0xff);
    }
    write_bytes(path, d, n);
    free(d);
}

static void test_backlog_reaches_newest_multiline(void) {
    char game[256], save[256], p[512];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "hello\r\n\r\n");
    snprintf(p, sizeof p, "%s/DATA/PARTS", game);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/DATA/PARTS/rireki.IES", game);
    write_ies(p, 30, 600, 0x000000);

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;
    t->logs = ip_alloc(sizeof(LogEntry) * 40);
    t->logCount = 40;
    for (int i = 0; i < 39; i++) t->logs[i].text = ip_strdup(" \n ");
    t->logs[39].text = ip_strdup("A\nB");

    memset(t->screen, 0, sizeof(u32) * (size_t)t->W * (size_t)t->H);
    ui_open(t, UI_LOG);
    assert(t->uiMode == UI_LOG);
    ui_draw(t);
    int lit = 0;
    for (int i = 0; i < t->W * t->H; i++)
        if ((t->screen[i] & 0xffffff) > 0x404040) lit++;
    assert(lit > 0);

    t->wheel = 1;
    ui_update(t);
    assert(t->uiMode == UI_LOG);
    t->wheel = -1;
    ui_update(t);
    assert(t->uiMode == UI_LOG);
    t->wheel = -1;
    ui_update(t);
    assert(t->uiMode == UI_NONE);

    vnipac_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_missing_script_ends_session(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "<nowhere>\r\n");

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    assert(!vnipac_frame(v, 20));
    const char *prob = vnipac_problem(v);
    assert(prob != NULL && strstr(prob, "nowhere") != NULL);
    vnipac_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_small_iel1_save_rejected(void) {
    char game[256], save[256], slotPath[300];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "hello\r\n\r\n");

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;

    u8 bad[16] = {'I', 'E', 'L', '1', 16, 0, 0, 0, 0xff, 'A', 'B', 'C', 'D', 'E', 'F', 'G'};
    snprintf(slotPath, sizeof slotPath, "%s/_DAT0000.DAT", save);
    write_bytes(slotPath, bad, sizeof bad);

    SlotInfo info;
    assert(!load_slot(t, 0));
    assert(!save_info(t, 0, &info));

    vnipac_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_save_info_case_insensitive(void) {
    char game[256], save[256], upper[300], lower[300];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "#SCENE_NAME SceneOne\r\nhello\r\n\r\n");

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;
    assert(vnipac_frame(v, 20));
    assert(save_slot(t, 1));
    snprintf(upper, sizeof upper, "%s/_DAT0001.DAT", save);
    snprintf(lower, sizeof lower, "%s/_dat0001.dat", save);
    assert(rename(upper, lower) == 0);
    assert(save_exists(t, 1));
    SlotInfo info;
    assert(save_info(t, 1, &info));
    assert(!strcmp(info.scene, "SceneOne"));
    vnipac_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_slot_pitch_roundtrip(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "#SCENE_NAME PitchTest\r\n#SET F005 = 7\r\n#SPEED 8\r\n#SIZE 20\r\nhello\r\n\r\n");

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;
    assert(vnipac_frame(v, 20));
    assert(t->pitch == 20);
    assert(save_slot(t, 2));
    vnipac_close(v);

    for (int pass = 0; pass < 2; pass++) {
        VNIPAC *v2 = vnipac_open(&cfg, err, sizeof err);
        assert(v2 != NULL);
        IP *t2 = (IP *)v2;
        assert(t2->pitch == 24);
        assert(load_slot(t2, pass == 0 ? 2 : 3));
        assert(t2->pitch == 20);
        assert(t2->speed == 8);
        assert(t2->vf[5] == 7);
        assert(!strcmp(t2->sceneName, "PitchTest"));
        assert(vnipac_frame(v2, 20));
        if (pass == 0) assert(save_slot(t2, 3));
        vnipac_close(v2);
    }
    rm_tree(game);
    rm_tree(save);
}

static void test_system_zero_opacity_and_damaged_backup(void) {
    char game[256], save[256], log[300], sys[300], bak[320];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "hello\r\n\r\n");
    snprintf(log, sizeof log, "%s/log.txt", save);
    snprintf(sys, sizeof sys, "%s/_SYSDAT.DAT", save);
    write_bytes(sys, "truncated", 9);

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .logPath = log, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;
    assert(t->winAlpha == 180);
    t->winAlpha = 0;
    t->volBgm = 77;
    t->volSe = 55;
    t->volVoice = 33;
    t->vw[10] = 9;
    save_system(t);
    vnipac_close(v);

    snprintf(bak, sizeof bak, "%s/_SYSDAT.DAT.damaged", save);
    size_t bn = 0;
    u8 *b = ip_read_file(bak, &bn);
    assert(b != NULL && bn == 9 && memcmp(b, "truncated", 9) == 0);
    free(b);

    for (int pass = 0; pass < 2; pass++) {
        VNIPAC *v2 = vnipac_open(&cfg, err, sizeof err);
        assert(v2 != NULL);
        IP *t2 = (IP *)v2;
        assert(t2->winAlpha == 0);
        assert(t2->volBgm == 77 && t2->volSe == 55 && t2->volVoice == 33 && t2->vw[10] == 9);
        if (pass == 0) save_system(t2);
        vnipac_close(v2);
    }
    rm_tree(game);
    rm_tree(save);
}

static void write_pcm_wav(const char *path, int channels, int frames) {
    u32 dataLen = (u32)(channels * frames * 2);
    u32 total = 44 + dataLen;
    u8 *w = ip_alloc(total);
    memcpy(w, "RIFF", 4);
    wr32(w + 4, total - 8);
    memcpy(w + 8, "WAVEfmt ", 8);
    wr32(w + 16, 16);
    wr16(w + 20, 1);
    wr16(w + 22, (u16)channels);
    wr32(w + 24, 44100);
    wr32(w + 28, (u32)(44100 * channels * 2));
    wr16(w + 32, (u16)(channels * 2));
    wr16(w + 34, 16);
    memcpy(w + 36, "data", 4);
    wr32(w + 40, dataLen);
    write_bytes(path, w, total);
    free(w);
}

static void test_wav_too_many_channels_rejected(void) {
    char game[256], save[256], p[512];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "hello\r\n\r\n");
    snprintf(p, sizeof p, "%s/DATA/SE", game);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/DATA/SE/SE01.wav", game);
    write_pcm_wav(p, 9, 4);

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;
    snd_se(t, 1);
    float buf[32];
    vnipac_audio(v, buf, 16);
    vnipac_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_save_page_caches_slot_info(void) {
    char game[256], save[256], p[512], slot0[300];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "#SCENE_NAME First\r\nhello\r\n\r\n");
    snprintf(p, sizeof p, "%s/DATA/PARTS", game);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/DATA/PARTS/Data.IES", game);
    write_ies(p, 800, 1000, 0x000000);
    snprintf(p, sizeof p, "%s/DATA/PARTS/DataA.IES", game);
    write_ies(p, 800, 600, 0x000000);

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;
    assert(vnipac_frame(v, 20));
    assert(save_slot(t, 0));

    ui_open(t, UI_SAVE);
    assert(t->uiMode == UI_SAVE);
    ui_draw(t);
    u32 before = t->screen[(size_t)101 * t->W + 142];
    assert((before & 0xffffff) != 0);

    snprintf(slot0, sizeof slot0, "%s/_DAT0000.DAT", save);
    assert(unlink(slot0) == 0);

    vnipac_mouse_move(v, 20, 20);
    ui_update(t);
    ui_draw(t);
    u32 afterMove = t->screen[(size_t)101 * t->W + 142];
    assert(afterMove == before);

    t->wheel = -1;
    ui_update(t);
    t->wheel = 1;
    ui_update(t);
    ui_draw(t);
    u32 afterPage = t->screen[(size_t)101 * t->W + 142];
    assert((afterPage & 0xffffff) == 0);

    vnipac_mouse_move(v, 160, 110);
    t->click = true;
    ui_update(t);
    vnipac_mouse_move(v, 418 + 60, 378 + 105);
    t->click = true;
    ui_update(t);
    ui_draw(t);
    u32 afterSave = t->screen[(size_t)101 * t->W + 142];
    assert((afterSave & 0xffffff) != 0);

    vnipac_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void write_ies_rects(const char *path, int w, int h, int x1, int y1, int rw1, int rh1, u32 rgb1, int x2, int y2, int rw2, int rh2, u32 rgb2) {
    size_t px = (size_t)w * (size_t)h;
    size_t n = 0x420 + px * 3;
    u8 *d = ip_alloc(n);
    memcpy(d, "IES2", 4);
    wr32(d + 8, (u32)w);
    wr32(d + 12, (u32)h);
    wr32(d + 16, 24);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            u32 rgb = 0;
            if (x >= x1 && x < x1 + rw1 && y >= y1 && y < y1 + rh1) rgb = rgb1;
            else if (x >= x2 && x < x2 + rw2 && y >= y2 && y < y2 + rh2) rgb = rgb2;
            size_t off = 0x420 + ((size_t)y * (size_t)w + (size_t)x) * 3;
            d[off] = (u8)(rgb & 0xff);
            d[off + 1] = (u8)(rgb >> 8 & 0xff);
            d[off + 2] = (u8)(rgb >> 16 & 0xff);
        }
    }
    write_bytes(path, d, n);
    free(d);
}

static void test_config_slider_release_does_not_click_underneath(void) {
    char game[256], save[256], p[512];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game, "#GAMEINFO Brand Test\r\n", "hello\r\n\r\n");
    snprintf(p, sizeof p, "%s/DATA/PARTS", game);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/DATA/PARTS/config.IES", game);
    write_ies(p, 800, 1400, 0x000000);
    snprintf(p, sizeof p, "%s/DATA/PARTS/configA.IES", game);
    write_ies_rects(p, 800, 1400, 100, 100, 120, 30, 0x009800, 260, 100, 40, 30, 0x009600);

    VNIPACConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNIPAC *v = vnipac_open(&cfg, err, sizeof err);
    assert(v != NULL);
    IP *t = (IP *)v;
    assert(t->bgmOn);

    ui_open(t, UI_CONFIG);
    assert(t->uiMode == UI_CONFIG);
    vnipac_mouse_move(v, 150, 110);
    vnipac_mouse_button(v, VNIPAC_MOUSE_LEFT, true);
    ui_update(t);
    vnipac_mouse_move(v, 270, 110);
    ui_update(t);
    vnipac_mouse_button(v, VNIPAC_MOUSE_LEFT, false);
    ui_update(t);
    assert(t->bgmOn);

    vnipac_close(v);
    rm_tree(game);
    rm_tree(save);
}

int main(void) {
    const char *dirs[] = {IP_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", IP_FONTS_DIR);
    vnfont_init(table, dirs, 1);
    test_blit_part_offscreen_opaque();
    test_skip_read_only_mode();
    test_backlog_reaches_newest_multiline();
    test_missing_script_ends_session();
    test_small_iel1_save_rejected();
    test_save_info_case_insensitive();
    test_slot_pitch_roundtrip();
    test_system_zero_opacity_and_damaged_backup();
    test_wav_too_many_channels_rejected();
    test_save_page_caches_slot_info();
    test_config_slider_release_does_not_click_underneath();
    printf("ipac_test ok\n");
    return 0;
}
