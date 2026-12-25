#include "pj.h"
#include "pj_casepath.h"

#include <sys/stat.h>

static const u8 key[400] = {
    0xbe, 0x93, 0x90, 0xef, 0x5e, 0xab, 0xb9, 0x94, 0x62, 0x63, 0x1e, 0xc9, 0xe3, 0x05, 0xd3, 0x32, 0xd2, 0xe9, 0x99, 0x7f,
    0x48, 0xbc, 0x47, 0xec, 0x16, 0x7a, 0x7c, 0x31, 0xf8, 0x33, 0xc6, 0x9c, 0x1c, 0xa0, 0x55, 0x70, 0xfd, 0x40, 0x03, 0x41,
    0x84, 0xa1, 0x85, 0x8b, 0x87, 0xb7, 0xaf, 0x26, 0x4c, 0x50, 0xf0, 0x9f, 0x52, 0x6f, 0x98, 0x38, 0x3f, 0xd4, 0x24, 0x1f,
    0x72, 0xc4, 0x01, 0x18, 0x7e, 0x0e, 0x36, 0xcf, 0x4d, 0xd5, 0x8d, 0x74, 0xe6, 0x6e, 0xea, 0xa5, 0x0b, 0xd0, 0xcc, 0x58,
    0xd1, 0x46, 0x56, 0x3d, 0xc1, 0xff, 0x0c, 0x5b, 0x67, 0xc8, 0xa9, 0x97, 0x07, 0x68, 0x0f, 0x3c, 0xfc, 0x2a, 0x43, 0x10,
    0xa4, 0x02, 0x69, 0xb4, 0x3b, 0x21, 0x2e, 0xc7, 0x45, 0x79, 0x37, 0xc5, 0xbd, 0xb5, 0xdc, 0x92, 0x1d, 0x6a, 0xce, 0xc0,
    0x44, 0x9b, 0xb1, 0x86, 0x91, 0x81, 0x54, 0xf3, 0x83, 0xed, 0x13, 0x51, 0xb2, 0x9e, 0xa7, 0x9a, 0x5a, 0xfe, 0xe5, 0x35,
    0xf2, 0xf7, 0x14, 0xe7, 0x2b, 0x60, 0x2d, 0xf5, 0x61, 0x1b, 0x39, 0x75, 0x19, 0xdd, 0xe8, 0xc3, 0x23, 0xf1, 0xdb, 0x80,
    0xd7, 0x4e, 0x4f, 0xad, 0x78, 0x76, 0xd8, 0xac, 0x8e, 0x6b, 0xa8, 0xd9, 0x8c, 0x8a, 0x22, 0x5c, 0xb6, 0xa2, 0xb3, 0xde,
    0x65, 0x82, 0xda, 0x25, 0x0d, 0x49, 0x6c, 0x96, 0x3e, 0xfb, 0x8f, 0xae, 0x95, 0xd6, 0x11, 0xca, 0xeb, 0xaa, 0xbf, 0x17,
    0xee, 0x2f, 0x0a, 0xc2, 0x06, 0xa6, 0x73, 0x6d, 0x12, 0x34, 0x77, 0xba, 0xfa, 0x57, 0x53, 0x2c, 0x29, 0xe4, 0xb8, 0x27,
    0x59, 0x66, 0x9d, 0x09, 0x64, 0xe2, 0x89, 0x15, 0x1a, 0x42, 0xdf, 0xcb, 0xf4, 0xbb, 0xcd, 0x88, 0xf9, 0x08, 0x7b, 0x30,
    0xe0, 0x04, 0x3a, 0xf6, 0xb0, 0x5f, 0x20, 0x71, 0x5d, 0x28, 0x4a, 0x7d, 0x4b, 0x00, 0xe1, 0xa3, 0xbe, 0x93, 0x90, 0xef,
    0x5e, 0xab, 0xb9, 0x94, 0x62, 0x63, 0x1e, 0xc9, 0xe3, 0x05, 0xd3, 0x32, 0xd2, 0xe9, 0x99, 0x7f, 0x48, 0xbc, 0x47, 0xec,
    0x16, 0x7a, 0x7c, 0x31, 0xf8, 0x33, 0xc6, 0x9c, 0x1c, 0xa0, 0x55, 0x70, 0xfd, 0x40, 0x03, 0x41, 0x84, 0xa1, 0x85, 0x8b,
    0x87, 0xb7, 0xaf, 0x26, 0x4c, 0x50, 0xf0, 0x9f, 0x52, 0x6f, 0x98, 0x38, 0x3f, 0xd4, 0x24, 0x1f, 0x72, 0xc4, 0x01, 0x18,
    0x7e, 0x0e, 0x36, 0xcf, 0x4d, 0xd5, 0x8d, 0x74, 0xe6, 0x6e, 0xea, 0xa5, 0x0b, 0xd0, 0xcc, 0x58, 0xd1, 0x46, 0x56, 0x3d,
    0xc1, 0xff, 0x0c, 0x5b, 0x67, 0xc8, 0xa9, 0x97, 0x07, 0x68, 0x0f, 0x3c, 0xfc, 0x2a, 0x43, 0x10, 0xa4, 0x02, 0x69, 0xb4,
    0x3b, 0x21, 0x2e, 0xc7, 0x45, 0x79, 0x37, 0xc5, 0xbd, 0xb5, 0xdc, 0x92, 0x1d, 0x6a, 0xce, 0xc0, 0x44, 0x9b, 0xb1, 0x86,
    0x91, 0x81, 0x54, 0xf3, 0x83, 0xed, 0x13, 0x51, 0xb2, 0x9e, 0xa7, 0x9a, 0x5a, 0xfe, 0xe5, 0x35, 0xf2, 0xf7, 0x14, 0xe7,
};

#define SYS_GLOBALS_AT 64
#define SYS_GLOBALS 2000
#define REC_SIZE 196
#define REC_TIMES 47

static size_t encoded_size(size_t n) { return ((n + 255) >> 8) * 273 + 1; }

static u8 *decode(const u8 *in, size_t n, size_t *outSize) {
    if (n < 1 || (n - 1) % 273) return NULL;
    size_t blocks = (n - 1) / 273;
    u8 *out = pj_alloc(blocks * 256 + 1);
    u32 s = (u8)(in[0] - 0x93);
    const u8 *p = in + 1;
    u8 *o = out;
    for (size_t b = 0; b < blocks; b++) {
        u8 total = 0;
        for (int r = 0; r < 16; r++) {
            u8 sum = 0;
            for (int c = 0; c < 16; c++) {
                o[c] = (u8)(p[c] - key[s + c] - key[0x80 + s + r]);
                sum = (u8)(sum + o[c]);
            }
            if ((u8)(key[s + r] + sum) != p[16]) {
                free(out);
                return NULL;
            }
            total = (u8)(total + sum);
            s = (u8)(s + sum);
            o += 16;
            p += 17;
        }
        if (*p++ != total) {
            free(out);
            return NULL;
        }
    }
    *outSize = blocks * 256;
    return out;
}

static u8 *encode(const u8 *in, size_t n, u32 seed, size_t *outSize) {
    size_t padded = (n + 255) & ~(size_t)255;
    u8 *plain = pj_alloc(padded ? padded : 1);
    memcpy(plain, in, n);
    u8 *out = pj_alloc(encoded_size(n));
    u32 s = seed & 255;
    out[0] = (u8)(s + 0x93);
    u8 *o = out + 1;
    const u8 *q = plain;
    for (size_t b = 0; b < padded / 256; b++) {
        u8 total = 0;
        for (int r = 0; r < 16; r++) {
            u8 sum = 0;
            for (int c = 0; c < 16; c++) {
                o[c] = (u8)(q[c] + key[s + c] + key[0x80 + s + r]);
                sum = (u8)(sum + q[c]);
            }
            o[16] = (u8)(key[s + r] + sum);
            total = (u8)(total + sum);
            s = (u8)(s + sum);
            o += 17;
            q += 16;
        }
        *o++ = total;
    }
    free(plain);
    *outSize = encoded_size(n);
    return out;
}

static u8 *load_file(PJ *p, const char *name, size_t *size) {
    char *path = pj_fmt("%s/%s", p->saveDir, name);
    size_t n;
    u8 *raw = pj_read_file(path, &n);
    free(path);
    if (!raw) return NULL;
    u8 *plain = decode(raw, n, size);
    free(raw);
    if (!plain) pj_log(p, "%s doesn't decode", name);
    return plain;
}

static bool store_file(PJ *p, const char *name, const u8 *plain, size_t n) {
    size_t size;
    u8 *enc = encode(plain, n, pj_rand(p), &size);
    pj_mkdirs(p->saveDir);
    char *path = pj_fmt("%s/%s", p->saveDir, name);
    bool ok = pj_write_file(path, enc, size);
    if (!ok) pj_log(p, "can't write %s", path);
    free(path);
    free(enc);
    return ok;
}

static u8 *record(PJ *p, int id, bool create) {
    if (!p->recs) return NULL;
    for (size_t at = 16; at + REC_SIZE <= p->recsSize; at += REC_SIZE) {
        u8 *r = p->recs + at;
        if (rd32(r) == 0) {
            if (!create) return NULL;
            wr32(r, 2);
            wr32(r + 4, (u32)id);
            return r;
        }
        if ((int)rd32(r + 4) == id) return r;
    }
    return NULL;
}

bool pj_stage_cleared(PJ *p, int chapter, int stage) {
    const u8 *r = record(p, chapter * 10 + stage, false);
    return r && rd32(r) == 2;
}

int pj_stage_best(PJ *p, int chapter, int stage) {
    const u8 *r = record(p, chapter * 10 + stage, false);
    int best = -1;
    for (int i = 0; r && i < REC_TIMES; i++) {
        int t = (int)rd32(r + 8 + 4 * i);
        if (t > 0 && t - 1 > best) best = t - 1;
    }
    return best;
}

void pj_stage_record(PJ *p, int chapter, int stage, int seconds) {
    u8 *r = record(p, chapter * 10 + stage, true);
    if (!r) return;
    wr32(r, 2);
    for (int i = 0; i < REC_TIMES; i++)
        if (rd32(r + 8 + 4 * i) == 0) {
            wr32(r + 8 + 4 * i, (u32)(seconds + 1));
            return;
        }
}

static void fresh_system(PJ *p) {
    p->sysSize = 19200;
    p->sys = pj_alloc(p->sysSize);
    memcpy(p->sys, "PJSYSDAT_Rev1.00", 16);
    wr32(p->sys + 16, SYS_GLOBALS * 4);
    wr32(p->sys + 20, 72);
    wr32(p->sys + 24, 68);
    wr32(p->sys + 32, 128);
}

static void fresh_records(PJ *p) {
    u32 body = 0x4fe20;
    p->recsSize = 16 + body;
    p->recs = pj_alloc(p->recsSize);
    memcpy(p->recs, "POPLAYDT", 8);
    wr32(p->recs + 8, body);
}

static void backup_unreadable(PJ *p, const char *name) {
    char *path = pj_fmt("%s/%s", p->saveDir, name);
    char real[2048];
    struct stat st;
    if (pj_path_resolve(path, real, sizeof real) >= 0 && stat(real, &st) == 0) {
        for (int k = 0; k < 1000; k++) {
            char *bak = k ? pj_fmt("%s.unreadable.%d", real, k) : pj_fmt("%s.unreadable", real);
            if (stat(bak, &st) != 0) {
                if (rename(real, bak) == 0) {
                    pj_casepath_changed(real);
                    pj_casepath_changed(bak);
                    pj_log(p, "kept unreadable %s as %s", name, bak);
                } else {
                    pj_log(p, "can't keep unreadable %s", name);
                }
                free(bak);
                break;
            }
            free(bak);
        }
    }
    free(path);
}

bool pj_save_load(PJ *p) {
    size_t n;
    u8 *sys = load_file(p, "syssave.dat", &n);
    if (sys && n >= SYS_GLOBALS_AT + SYS_GLOBALS * 4 && !memcmp(sys, "PJSYSDAT_Rev1.00", 16)) {
        p->sys = sys;
        p->sysSize = n;
        for (int i = 0; i < SYS_GLOBALS && i < PJ_GLOBALS; i++) p->g[i] = (i32)rd32(sys + SYS_GLOBALS_AT + 4 * i);
    } else {
        free(sys);
        backup_unreadable(p, "syssave.dat");
        fresh_system(p);
    }
    u8 *recs = load_file(p, "syssvpo.dat", &n);
    if (recs && n >= 16 && !memcmp(recs, "POPLAYDT", 8) && 16 + (size_t)rd32(recs + 8) <= n) {
        p->recs = recs;
        p->recsSize = 16 + rd32(recs + 8);
    } else {
        free(recs);
        backup_unreadable(p, "syssvpo.dat");
        fresh_records(p);
    }
    pj_log(p, "loaded system save");
    return true;
}

bool pj_save_store_if_changed(PJ *p) {
    if (!p->sys || !p->recs) return false;
    for (int i = 0; i < SYS_GLOBALS && i < PJ_GLOBALS; i++)
        if (rd32(p->sys + SYS_GLOBALS_AT + 4 * i) != (u32)p->g[i]) return pj_save_store(p);
    return true;
}

bool pj_save_store(PJ *p) {
    if (!p->sys || !p->recs) return false;
    for (int i = 0; i < SYS_GLOBALS && i < PJ_GLOBALS; i++) wr32(p->sys + SYS_GLOBALS_AT + 4 * i, (u32)p->g[i]);
    bool ok = store_file(p, "syssave.dat", p->sys, p->sysSize);
    return store_file(p, "syssvpo.dat", p->recs, p->recsSize) && ok;
}
