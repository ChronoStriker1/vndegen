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

int main(void) {
    const char *dirs[] = {IP_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", IP_FONTS_DIR);
    vnfont_init(table, dirs, 1);
    test_blit_part_offscreen_opaque();
    test_skip_read_only_mode();
    printf("ipac_test ok\n");
    return 0;
}
