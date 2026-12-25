#include "br.h"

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
    snprintf(out, cap, "/tmp/bruns-test-XXXXXX");
    assert(mkdtemp(out) != NULL);
}

static void write_bytes(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(data, 1, n, f) == n);
    assert(fclose(f) == 0);
}

static void write_enc(const char *path, const char *text) {
    size_t n = 0;
    u8 *enc = br_eenc_encode((const u8 *)text, strlen(text), false, &n);
    write_bytes(path, enc, n);
    free(enc);
}

static void make_game(const char *dir) {
    char p[512];
    snprintf(p, sizeof p, "%s/binary", dir);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/scene", dir);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/binary/bruns.exe", dir);
    write_bytes(p, "MZ", 2);
    snprintf(p, sizeof p, "%s/ams.cfg", dir);
    write_enc(p, "((:resource (:script-basedir . \"scene\") (:script-basename . \"brs\") (:script-extension . \"bso\") (:script-num-digits . 6)) (:flag-constants (1 . 9000)) (:window (:window-title . \"Test\")))");
    snprintf(p, sizeof p, "%s/scene/brs009000.bso", dir);
    write_enc(p, "((a3:define-set 0 (a3:call-user-func 4000 1 -1 0)))");
}

static void test_unreadable_save_preserved(void) {
    char game[256], save[256], log[300], sys[300], bak[320];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game);
    snprintf(log, sizeof log, "%s/log.txt", save);
    snprintf(sys, sizeof sys, "%s/bruns-system.dat", save);
    const char *damaged = "EENZ\x10\x00\x00\x00truncated";
    write_bytes(sys, damaged, 17);

    VNBrunsConfig cfg = {.gameDir = game, .saveDir = save, .logPath = log, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNBruns *v = vnbruns_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BR *e = (BR *)v;
    view_flag_set(e, 1, 7, true);
    assert(sys_save(e));
    vnbruns_close(v);

    snprintf(bak, sizeof bak, "%s/bruns-system.dat.damaged", save);
    size_t bn = 0;
    u8 *b = br_read_file(bak, &bn);
    assert(b != NULL);
    assert(bn == 17 && memcmp(b, damaged, 17) == 0);
    free(b);

    size_t ln = 0;
    u8 *l = br_read_file(log, &ln);
    assert(l != NULL && strstr((const char *)l, "unreadable save") != NULL);
    free(l);

    VNBruns *v2 = vnbruns_open(&cfg, err, sizeof err);
    assert(v2 != NULL);
    BR *e2 = (BR *)v2;
    assert(view_flag(e2, 1, 7));
    e2->flag[10] = 42;
    seen_text(e2, 9000, 3);
    assert(save_slot(e2, 1, "slot1"));
    vnbruns_close(v2);

    VNBruns *v3 = vnbruns_open(&cfg, err, sizeof err);
    assert(v3 != NULL);
    BR *e3 = (BR *)v3;
    assert(view_flag(e3, 1, 7));
    assert(e3->flag[10] == 42);
    assert(seen_text_has(e3, 9000, 3));
    assert(slot_info(e3, 1) != NULL);
    vnbruns_close(v3);
    rm_tree(game);
    rm_tree(save);
}

static void test_menu_null_event(void) {
    char game[256], save[256];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game);
    char p[512];
    snprintf(p, sizeof p, "%s/ams.cfg", game);
    write_enc(p, "(:resource (:script-basedir . \"scene\") (:script-basename . \"brs\") (:script-extension . \"bso\") (:script-num-digits . 6)) (:flag-constants (1 . 9000)) (:window (:window-title . \"Test\")) (:menu (entryMap (0 (menu-width . 160) (cp-0-parts . 1) (cp-0-offset-x . 0) (cp-0-offset-y . 0))))");

    VNBrunsConfig cfg = {.gameDir = game, .saveDir = save, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNBruns *v = vnbruns_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BR *e = (BR *)v;
    e->systemMode = false;
    e->wait = W_TEXT;
    e->menu.show = true;
    e->menu.autohide = false;
    menu_draw(e, e->screen);
    vnbruns_close(v);
    rm_tree(game);
    rm_tree(save);
}

static void test_save_failure_keeps_dirty(void) {
    char game[256], save[256], log[300];
    make_dir(game, sizeof game);
    make_dir(save, sizeof save);
    make_game(game);
    snprintf(log, sizeof log, "%s/log.txt", game);

    VNBrunsConfig cfg = {.gameDir = game, .saveDir = save, .logPath = log, .audioRate = 44100, .startTime = 1};
    char err[256];
    VNBruns *v = vnbruns_open(&cfg, err, sizeof err);
    assert(v != NULL);
    BR *e = (BR *)v;
    e->flag[12] = 77;
    e->sysDirty = true;
    chmod(save, 0555);
    assert(!sys_save(e));
    assert(e->sysDirty);
    chmod(save, 0755);
    vnbruns_close(v);

    size_t ln = 0;
    u8 *l = br_read_file(log, &ln);
    assert(l != NULL && strstr((const char *)l, "failed to write") != NULL);
    free(l);

    VNBruns *v2 = vnbruns_open(&cfg, err, sizeof err);
    assert(v2 != NULL);
    assert(((BR *)v2)->flag[12] == 77);
    vnbruns_close(v2);
    rm_tree(game);
    rm_tree(save);
}

int main(void) {
    test_unreadable_save_preserved();
    test_menu_null_event();
    test_save_failure_keeps_dirty();
    printf("bruns_test ok\n");
    return 0;
}
