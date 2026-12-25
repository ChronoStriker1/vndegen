#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pj.h"

typedef struct {
    const char *name;
    const u8 *data;
    size_t size;
} Entry;

static void write_pac(const char *path, const Entry *entries, int count) {
    FILE *f = fopen(path, "wb");
    assert(f);
    fwrite("GAMEDAT PAC2", 1, 12, f);
    u8 b4[4];
    wr32(b4, (u32)count);
    fwrite(b4, 1, 4, f);
    for (int i = 0; i < count; i++) {
        char name[32] = {0};
        snprintf(name, sizeof name, "%s", entries[i].name);
        fwrite(name, 1, 32, f);
    }
    u32 off = 0;
    for (int i = 0; i < count; i++) {
        wr32(b4, off);
        fwrite(b4, 1, 4, f);
        wr32(b4, (u32)entries[i].size);
        fwrite(b4, 1, 4, f);
        off += (u32)entries[i].size;
    }
    for (int i = 0; i < count; i++) fwrite(entries[i].data, 1, entries[i].size, f);
    fclose(f);
}

static void make_temp_dir(char out[64], const char *prefix) {
    snprintf(out, 64, "/tmp/%s-XXXXXX", prefix);
    assert(mkdtemp(out));
}

static void remove_tree(const char *dir) {
    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    int r = system(cmd);
    assert(r == 0);
}

static void make_minimal_text(u8 out[16]) {
    memset(out, 0, 16);
    memcpy(out, "PJADV_TF0001", 12);
}

static void test_missing_se_no_oob(void) {
    char dir[64];
    make_temp_dir(dir, "pjadv-se");
    u8 scenario[0x20 + 16];
    memset(scenario, 0, sizeof scenario);
    memcpy(scenario, "PJADV_SF0001", 12);
    u8 *p = scenario + 0x20;
    p[0] = 3;
    p[1] = 0x00;
    p[2] = 0x01;
    p[3] = 0x05;
    wr32(p + 4, 0);
    wr32(p + 8, 0);
    p += 12;
    p[0] = 1;
    p[1] = 0x00;
    p[2] = 0x00;
    p[3] = 0x01;

    u8 text[16];
    make_minimal_text(text);
    Entry entries[] = {
        {"scenario.dat", scenario, sizeof scenario},
        {"textdata.bin", text, sizeof text},
    };
    char arc[128], logPath[128], saveDir[128];
    snprintf(arc, sizeof arc, "%s/archive.dat", dir);
    snprintf(logPath, sizeof logPath, "%s/log.txt", dir);
    snprintf(saveDir, sizeof saveDir, "%s/save", dir);
    write_pac(arc, entries, 2);

    VNPJADVConfig cfg = {0};
    cfg.gameDir = dir;
    cfg.saveDir = saveDir;
    cfg.logPath = logPath;
    cfg.audioRate = 44100;
    cfg.language = VNPJADV_LANG_ENGLISH;
    cfg.seed = 1;
    char err[256] = {0};
    VNPJADV *v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    assert(!vnpjadv_frame(v, 16));
    vnpjadv_close(v);

    size_t logSize = 0;
    u8 *log = pj_read_file(logPath, &logSize);
    assert(log && strstr((const char *)log, "missing sound") != NULL);
    free(log);
    remove_tree(dir);
}

int main(void) {
    test_missing_se_no_oob();
    return 0;
}
