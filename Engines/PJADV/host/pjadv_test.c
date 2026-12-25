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

static void make_epa_1x1(u8 out[20], u8 r, u8 g, u8 b) {
    memset(out, 0, 20);
    out[0] = 'E';
    out[1] = 'P';
    out[3] = 1;
    out[4] = 1;
    wr32(out + 8, 1);
    wr32(out + 12, 1);
    out[16] = 3;
    out[17] = b;
    out[18] = g;
    out[19] = r;
}

static void test_image_cache_evicts_full_slots(void) {
    char dir[64];
    make_temp_dir(dir, "pjadv-cache");
    u8 scenario[0x20 + 4];
    memset(scenario, 0, sizeof scenario);
    memcpy(scenario, "PJADV_SF0001", 12);
    scenario[0x20] = 1;
    scenario[0x23] = 0x01;
    u8 text[16];
    make_minimal_text(text);
    u8 epa[20];
    make_epa_1x1(epa, 255, 0, 0);

    enum { N = 135 };
    char names[N][24];
    Entry entries[N + 2];
    entries[0] = (Entry){"scenario.dat", scenario, sizeof scenario};
    entries[1] = (Entry){"textdata.bin", text, sizeof text};
    for (int i = 0; i < N; i++) {
        snprintf(names[i], sizeof names[i], "img%03d.EPA", i);
        entries[i + 2] = (Entry){names[i], epa, sizeof epa};
    }
    char arc[128], saveDir[128];
    snprintf(arc, sizeof arc, "%s/archive.dat", dir);
    snprintf(saveDir, sizeof saveDir, "%s/save", dir);
    write_pac(arc, entries, N + 2);

    VNPJADVConfig cfg = {0};
    cfg.gameDir = dir;
    cfg.saveDir = saveDir;
    cfg.audioRate = 0;
    cfg.language = VNPJADV_LANG_ENGLISH;
    cfg.seed = 1;
    char err[256] = {0};
    VNPJADV *v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    PJ *p = (PJ *)v;
    Image *last = NULL;
    for (int i = 0; i < N; i++) {
        last = pj_image(p, names[i]);
        assert(last != NULL);
    }
    assert(pj_image(p, names[N - 1]) == last);
    vnpjadv_close(v);
    remove_tree(dir);
}

static void test_restart_minigame_no_uaf(void) {
    char dir[64];
    make_temp_dir(dir, "pjadv-mg-uaf");
    u8 scenario[0x20 + 60];
    memset(scenario, 0, sizeof scenario);
    memcpy(scenario, "PJADV_SF0001", 12);
    u8 *p = scenario + 0x20;
    p[0] = 7;
    p[1] = 0x02;
    p[2] = 0x00;
    p[3] = 0xf1;
    wr32(p + 4, 2);
    wr32(p + 8, 1);
    wr32(p + 12, 1);
    wr32(p + 24, 0x3e7);
    p += 28;
    p[0] = 7;
    p[1] = 0x02;
    p[2] = 0x00;
    p[3] = 0xf1;
    wr32(p + 4, 2);
    wr32(p + 8, 1);
    wr32(p + 12, 2);
    wr32(p + 24, 0x3e7);
    p += 28;
    p[0] = 1;
    p[1] = 0x00;
    p[2] = 0x00;
    p[3] = 0x01;

    u8 text[16];
    make_minimal_text(text);
    u8 epa[20];
    make_epa_1x1(epa, 0, 255, 0);

    enum { N = 128 };
    char names[N][24];
    Entry entries[N + 4];
    entries[0] = (Entry){"scenario.dat", scenario, sizeof scenario};
    entries[1] = (Entry){"textdata.bin", text, sizeof text};
    entries[2] = (Entry){"gg_back11.EPA", epa, sizeof epa};
    entries[3] = (Entry){"gg_back12.EPA", epa, sizeof epa};
    for (int i = 0; i < N; i++) {
        snprintf(names[i], sizeof names[i], "pad%03d.EPA", i);
        entries[i + 4] = (Entry){names[i], epa, sizeof epa};
    }
    char arc[128], saveDir[128];
    snprintf(arc, sizeof arc, "%s/archive.dat", dir);
    snprintf(saveDir, sizeof saveDir, "%s/save", dir);
    write_pac(arc, entries, N + 4);

    VNPJADVConfig cfg = {0};
    cfg.gameDir = dir;
    cfg.saveDir = saveDir;
    cfg.audioRate = 0;
    cfg.language = VNPJADV_LANG_ENGLISH;
    cfg.seed = 1;
    char err[256] = {0};
    VNPJADV *v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    PJ *pj = (PJ *)v;
    for (int i = 0; i < N; i++) assert(pj_image(pj, names[i]) != NULL);
    assert(!vnpjadv_frame(v, 16));
    vnpjadv_close(v);
    remove_tree(dir);
}

int main(void) {
    test_missing_se_no_oob();
    test_image_cache_evicts_full_slots();
    test_restart_minigame_no_uaf();
    return 0;
}
