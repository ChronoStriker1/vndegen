#include "eagls.h"
#include "eg_casepath.h"

#define VNUTIL_PREFIX eg_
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
#define VNUTIL_WANT_SJIS_LEN
#define VNUTIL_WANT_SJIS_DECODE
#define VNUTIL_WANT_SJIS_TO_UTF8
#define VNUTIL_WANT_UTF8_TO_SJIS
#include "../../../../Engines/Shared/vnutil.c"

void eg_log(EG *e, const char *fmt, ...) {
    if (!e || !e->log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(e->log, fmt, ap);
    va_end(ap);
    fputc('\n', e->log);
    fflush(e->log);
}

bool ini_parse(Ini *ini, const u8 *data, size_t size) {
    memset(ini, 0, sizeof *ini);
    if (!data) return false;
    size_t i = 0;
    while (i < size) {
        size_t s = i;
        while (i < size && data[i] != '\n') i++;
        size_t end = i;
        i++;
        while (end > s && (data[end - 1] == '\r' || data[end - 1] == ' ')) end--;
        if (end == s || data[s] == '[' || data[s] == ';') continue;
        size_t eq = s;
        while (eq < end && data[eq] != '=') eq++;
        if (eq == end) continue;
        size_t kl = eq - s;
        char *k = eg_alloc(kl + 1);
        memcpy(k, data + s, kl);
        char *v = eg_alloc(end - eq);
        memcpy(v, data + eq + 1, end - eq - 1);
        ini->keys = eg_realloc(ini->keys, sizeof(char *) * (size_t)(ini->count + 1));
        ini->values = eg_realloc(ini->values, sizeof(char *) * (size_t)(ini->count + 1));
        ini->keys[ini->count] = k;
        ini->values[ini->count] = v;
        ini->count++;
    }
    return true;
}

void ini_free(Ini *ini) {
    for (int i = 0; i < ini->count; i++) {
        free(ini->keys[i]);
        free(ini->values[i]);
    }
    free(ini->keys);
    free(ini->values);
    memset(ini, 0, sizeof *ini);
}

const char *ini_get(const Ini *ini, const char *key) {
    for (int i = 0; i < ini->count; i++)
        if (eg_ieq(ini->keys[i], key)) return ini->values[i];
    return NULL;
}

int ini_ints(const Ini *ini, const char *key, int *out, int max) {
    const char *v = ini_get(ini, key);
    if (!v) return 0;
    int n = 0;
    while (*v && n < max) {
        char *end;
        long x = strtol(v, &end, 10);
        if (end == v) {
            v++;
            continue;
        }
        out[n++] = (int)x;
        v = end;
    }
    return n;
}

void eg_rand_seed(u32 *s, i32 seed) { *s = (u32)seed; }

int eg_rand(u32 *s) {
    *s = *s * 214013u + 2531011u;
    return (int)((*s >> 16) & 0x7fff);
}
