#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__SANITIZE_ADDRESS__)
size_t __sanitizer_get_current_allocated_bytes(void);
#elif defined(__GLIBC__)
#include <malloc.h>
#endif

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

static u8 *make_wav(int frames, int rate, int16_t sample, size_t *outSize) {
    u32 dataSize = (u32)frames * 4;
    size_t total = 44 + dataSize;
    u8 *b = calloc(1, total);
    assert(b);
    memcpy(b, "RIFF", 4);
    wr32(b + 4, 36 + dataSize);
    memcpy(b + 8, "WAVEfmt ", 8);
    wr32(b + 16, 16);
    b[20] = 1;
    b[22] = 2;
    wr32(b + 24, (u32)rate);
    wr32(b + 28, (u32)rate * 4);
    b[32] = 4;
    b[34] = 16;
    memcpy(b + 36, "data", 4);
    wr32(b + 40, dataSize);
    for (int i = 0; i < frames * 2; i++) {
        b[44 + i * 2] = (u8)((u16)sample & 0xff);
        b[44 + i * 2 + 1] = (u8)(((u16)sample >> 8) & 0xff);
    }
    *outSize = total;
    return b;
}

static void test_pause_release_outside_button_silent(void) {
    char dir[64];
    make_temp_dir(dir, "pjadv-pause-sfx");
    u8 scenario[0x20 + 36];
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
    p[0] = 2;
    p[1] = 0x05;
    p[2] = 0x00;
    p[3] = 0x01;
    wr32(p + 4, 100000);

    u8 text[16];
    make_minimal_text(text);
    size_t wavSize = 0;
    u8 *wav = make_wav(4410, 44100, 8000, &wavSize);
    Entry entries[] = {
        {"scenario.dat", scenario, sizeof scenario},
        {"textdata.bin", text, sizeof text},
        {"SE_207.ogg", wav, wavSize},
    };
    char arc[128], saveDir[128];
    snprintf(arc, sizeof arc, "%s/archive.dat", dir);
    snprintf(saveDir, sizeof saveDir, "%s/save", dir);
    write_pac(arc, entries, 3);

    VNPJADVConfig cfg = {0};
    cfg.gameDir = dir;
    cfg.saveDir = saveDir;
    cfg.audioRate = 44100;
    cfg.language = VNPJADV_LANG_ENGLISH;
    cfg.seed = 1;
    char err[256] = {0};
    VNPJADV *v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    PJ *pj = (PJ *)v;
    for (int i = 0; i < 15; i++) assert(vnpjadv_frame(v, 200));
    assert(pj->game && pj_game_phase(pj->game) == 2);
    vnpjadv_mouse_move(v, 50, 50);
    vnpjadv_mouse_button(v, VNPJADV_MOUSE_LEFT, true);
    assert(pj_playing(pj, CH_SE, 8));
    pj_stop(pj, CH_SE, 8, 0);
    assert(!pj_playing(pj, CH_SE, 8));
    vnpjadv_mouse_button(v, VNPJADV_MOUSE_LEFT, false);
    assert(!pj_playing(pj, CH_SE, 8));
    vnpjadv_mouse_move(v, 100, 100);
    vnpjadv_mouse_button(v, VNPJADV_MOUSE_LEFT, true);
    vnpjadv_mouse_button(v, VNPJADV_MOUSE_LEFT, false);
    assert(!pj_playing(pj, CH_SE, 8));
    vnpjadv_mouse_move(v, 600, 320);
    vnpjadv_mouse_button(v, VNPJADV_MOUSE_LEFT, true);
    vnpjadv_mouse_button(v, VNPJADV_MOUSE_LEFT, false);
    assert(pj_playing(pj, CH_SE, 8));
    vnpjadv_close(v);
    free(wav);
    remove_tree(dir);
}

static void test_save_roundtrip_and_unreadable_backup(void) {
    char dir[64];
    make_temp_dir(dir, "pjadv-save");
    u8 scenario[0x20 + 4];
    memset(scenario, 0, sizeof scenario);
    memcpy(scenario, "PJADV_SF0001", 12);
    scenario[0x20] = 1;
    scenario[0x23] = 0x01;
    u8 text[16];
    make_minimal_text(text);
    Entry entries[] = {
        {"scenario.dat", scenario, sizeof scenario},
        {"textdata.bin", text, sizeof text},
    };
    char arc[128], saveDir[128], logPath[128];
    snprintf(arc, sizeof arc, "%s/archive.dat", dir);
    snprintf(saveDir, sizeof saveDir, "%s/save", dir);
    snprintf(logPath, sizeof logPath, "%s/log.txt", dir);
    write_pac(arc, entries, 2);

    VNPJADVConfig cfg = {0};
    cfg.gameDir = dir;
    cfg.saveDir = saveDir;
    cfg.logPath = logPath;
    cfg.audioRate = 0;
    cfg.language = VNPJADV_LANG_ENGLISH;
    cfg.seed = 42;
    char err[256] = {0};

    VNPJADV *v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    PJ *pj = (PJ *)v;
    pj->g[0x3fc] = 7500;
    pj->g[0x3e7] = 1;
    pj_stage_record(pj, 1, 1, 22);
    assert(pj_save_store(pj));
    vnpjadv_close(v);

    char sysPath[160], recsPath[160], bakSys[192], bakSys1[192], bakRecs[192];
    snprintf(sysPath, sizeof sysPath, "%s/syssave.dat", saveDir);
    snprintf(recsPath, sizeof recsPath, "%s/syssvpo.dat", saveDir);
    snprintf(bakSys, sizeof bakSys, "%s/syssave.dat.unreadable", saveDir);
    snprintf(bakSys1, sizeof bakSys1, "%s/syssave.dat.unreadable.1", saveDir);
    snprintf(bakRecs, sizeof bakRecs, "%s/SYSSVPO.DAT.unreadable", saveDir);
    struct stat st;
    assert(stat(bakSys, &st) != 0);
    assert(stat(sysPath, &st) == 0 && st.st_size == (off_t)(((19200 + 255) >> 8) * 273 + 1));
    assert(stat(recsPath, &st) == 0 && st.st_size == (off_t)(((16 + 0x4fe20 + 255) >> 8) * 273 + 1));

    v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    pj = (PJ *)v;
    assert(pj->g[0x3fc] == 7500 && pj->g[0x3e7] == 1);
    assert(pj_stage_cleared(pj, 1, 1) && pj_stage_best(pj, 1, 1) == 22);
    vnpjadv_close(v);

    assert(remove(recsPath) == 0);
    char upperRecs[160];
    snprintf(upperRecs, sizeof upperRecs, "%s/SYSSVPO.DAT", saveDir);
    const char *badSys = "CORRUPT_SYS_DATA";
    const char *badRecs = "TRUNCATED_RECS";
    assert(pj_write_file(sysPath, badSys, strlen(badSys)));
    assert(pj_write_file(upperRecs, badRecs, strlen(badRecs)));

    v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    pj = (PJ *)v;
    pj->g[0x3fc] = 3333;
    pj_stage_record(pj, 1, 2, 15);
    assert(pj_save_store(pj));
    vnpjadv_close(v);

    size_t sz = 0;
    u8 *gotBakSys = pj_read_file(bakSys, &sz);
    assert(gotBakSys && sz == strlen(badSys) && memcmp(gotBakSys, badSys, sz) == 0);
    free(gotBakSys);
    u8 *gotBakRecs = pj_read_file(bakRecs, &sz);
    assert(gotBakRecs && sz == strlen(badRecs) && memcmp(gotBakRecs, badRecs, sz) == 0);
    free(gotBakRecs);
    u8 *log = pj_read_file(logPath, &sz);
    assert(log && strstr((const char *)log, "unreadable") != NULL);
    free(log);

    v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    pj = (PJ *)v;
    assert(pj->g[0x3fc] == 3333);
    assert(pj_stage_cleared(pj, 1, 2) && pj_stage_best(pj, 1, 2) == 15);
    vnpjadv_close(v);

    const char *badSys2 = "SECOND_CORRUPT";
    assert(pj_write_file(sysPath, badSys2, strlen(badSys2)));
    v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    vnpjadv_close(v);
    gotBakSys = pj_read_file(bakSys, &sz);
    assert(gotBakSys && sz == strlen(badSys) && memcmp(gotBakSys, badSys, sz) == 0);
    free(gotBakSys);
    u8 *gotBakSys1 = pj_read_file(bakSys1, &sz);
    assert(gotBakSys1 && sz == strlen(badSys2) && memcmp(gotBakSys1, badSys2, sz) == 0);
    free(gotBakSys1);

    remove_tree(dir);
}

static size_t live_alloc_bytes(void) {
#if defined(__SANITIZE_ADDRESS__)
    return __sanitizer_get_current_allocated_bytes();
#elif defined(__GLIBC__)
    return mallinfo2().uordblks;
#else
    return 0;
#endif
}

static void test_intro_retires_off_audio_thread(void) {
    char dir[64];
    make_temp_dir(dir, "pjadv-intro");
    u8 scenario[0x20 + 4];
    memset(scenario, 0, sizeof scenario);
    memcpy(scenario, "PJADV_SF0001", 12);
    scenario[0x20] = 1;
    scenario[0x23] = 0x01;
    u8 text[16];
    make_minimal_text(text);
    size_t introSize = 0, bodySize = 0;
    u8 *intro = make_wav(64, 44100, 4000, &introSize);
    u8 *body = make_wav(4096, 44100, 20000, &bodySize);
    Entry entries[] = {
        {"scenario.dat", scenario, sizeof scenario},
        {"textdata.bin", text, sizeof text},
        {"intro.wav", intro, introSize},
        {"body.wav", body, bodySize},
    };
    char arc[128], saveDir[128];
    snprintf(arc, sizeof arc, "%s/archive.dat", dir);
    snprintf(saveDir, sizeof saveDir, "%s/save", dir);
    write_pac(arc, entries, 4);

    VNPJADVConfig cfg = {0};
    cfg.gameDir = dir;
    cfg.saveDir = saveDir;
    cfg.audioRate = 44100;
    cfg.language = VNPJADV_LANG_ENGLISH;
    cfg.seed = 1;
    char err[256] = {0};
    VNPJADV *v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    PJ *pj = (PJ *)v;
    pj_play_intro(pj, CH_BGM, 0, "intro.wav", "body.wav");
    float out[256 * 2];
    size_t before = live_alloc_bytes();
    vnpjadv_audio(v, out, 256);
    size_t after = live_alloc_bytes();
    assert(fabsf(out[0]) > 0.08f && fabsf(out[0]) < 0.2f);
    assert(fabsf(out[200 * 2]) > 0.5f && fabsf(out[200 * 2]) < 0.7f);
    assert(after == before);
    assert(pj_playing(pj, CH_BGM, 0));
    assert(live_alloc_bytes() < before);
    vnpjadv_close(v);
    free(intro);
    free(body);
    remove_tree(dir);
}

static void test_wav_zero_rate_rejected(void) {
    char dir[64];
    make_temp_dir(dir, "pjadv-wav-zero");
    u8 scenario[0x20 + 4];
    memset(scenario, 0, sizeof scenario);
    memcpy(scenario, "PJADV_SF0001", 12);
    scenario[0x20] = 1;
    scenario[0x23] = 0x01;
    u8 text[16];
    make_minimal_text(text);
    size_t wavSize = 0;
    u8 *wav = make_wav(64, 0, 10000, &wavSize);
    Entry entries[] = {
        {"scenario.dat", scenario, sizeof scenario},
        {"textdata.bin", text, sizeof text},
        {"zero.wav", wav, wavSize},
    };
    char arc[128], saveDir[128];
    snprintf(arc, sizeof arc, "%s/archive.dat", dir);
    snprintf(saveDir, sizeof saveDir, "%s/save", dir);
    write_pac(arc, entries, 3);

    VNPJADVConfig cfg = {0};
    cfg.gameDir = dir;
    cfg.saveDir = saveDir;
    cfg.audioRate = 44100;
    cfg.language = VNPJADV_LANG_ENGLISH;
    cfg.seed = 1;
    char err[256] = {0};
    VNPJADV *v = vnpjadv_open(&cfg, err, sizeof err);
    assert(v);
    PJ *pj = (PJ *)v;
    pj_play(pj, CH_SE, 0, "zero.wav", false);
    assert(!pj_playing(pj, CH_SE, 0));
    vnpjadv_close(v);
    free(wav);
    remove_tree(dir);
}

int main(void) {
    test_missing_se_no_oob();
    test_image_cache_evicts_full_slots();
    test_restart_minigame_no_uaf();
    test_pause_release_outside_button_silent();
    test_save_roundtrip_and_unreadable_backup();
    test_intro_retires_off_audio_thread();
    test_wav_zero_rate_rejected();
    return 0;
}
