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

int main(void) {
    const char *dirs[] = {IP_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", IP_FONTS_DIR);
    vnfont_init(table, dirs, 1);
    test_blit_part_offscreen_opaque();
    printf("ipac_test ok\n");
    return 0;
}
