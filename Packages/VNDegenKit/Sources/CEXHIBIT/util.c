#include "ex.h"
#include "ex_casepath.h"

#define VNUTIL_PREFIX ex_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_PATH_RESOLVE
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_FILE_EXISTS
#define VNUTIL_WANT_IEQ
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_DECODE
#define VNUTIL_WANT_SJIS_TO_UTF8
#include "../../../../Engines/Shared/vnutil.c"

void ex_log(EX *e, const char *fmt, ...) {
    if (!e || !e->log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(e->log, fmt, ap);
    va_end(ap);
    fputc('\n', e->log);
    fflush(e->log);
}


char *ex_game_path(EX *e, const char *rel) {
    char *p = ex_fmt("%s/%s", e->gameDir, rel);
    for (char *c = p + strlen(e->gameDir); *c; c++)
        if (*c == '\\') *c = '/';
    return p;
}

void mt_seed(MT *m, u32 seed) {
    for (int i = 0; i < 624; i++) {
        u32 up = seed & 0xffff0000u;
        seed = seed * 69069u + 1;
        m->mt[i] = up | (seed & 0xffff0000u) >> 16;
        seed = seed * 69069u + 1;
    }
    m->i = 624;
}

u32 mt_next(MT *m) {
    if (m->i >= 624) {
        for (int k = 0; k < 624; k++) {
            u32 y = (m->mt[k] & 0x80000000u) | (m->mt[(k + 1) % 624] & 0x7fffffffu);
            m->mt[k] = m->mt[(k + 397) % 624] ^ (y >> 1) ^ ((y & 1) ? 0x9908b0dfu : 0);
        }
        m->i = 0;
    }
    u32 y = m->mt[m->i++];
    y ^= y >> 11;
    y ^= (y << 7) & 0x9d2c5680u;
    y ^= (y << 15) & 0xefc60000u;
    y ^= y >> 18;
    return y;
}

int split_csv(char *s, char **out, int max) {
    int n = 0;
    if (!s) return 0;
    for (char *p = s;;) {
        if (n < max) out[n++] = p;
        char *c = strchr(p, ',');
        if (!c) break;
        *c = 0;
        p = c + 1;
    }
    return n;
}

int field_int(const char *s) {
    if (!s) return 0;
    while (*s == ' ') s++;
    return (int)strtol(s, NULL, 0);
}

u32 colorref(u32 c) { return c & 0xffffff; }
