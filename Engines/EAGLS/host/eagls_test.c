#include "eagls.h"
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

int main(void) {
    const char *dirs[] = {EG_FONTS_DIR};
    char table[1024];
    snprintf(table, sizeof table, "%s/fonts.tsv", EG_FONTS_DIR);
    vnfont_init(table, dirs, 1);
    test_short_pak_index_rejected();
    printf("eagls_test ok\n");
    return 0;
}
