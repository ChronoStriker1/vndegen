#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(VNUTIL_WANT_MKDIRS) || defined(VNUTIL_WANT_WRITE_FILE)
#include <sys/stat.h>
#include <unistd.h>
#endif

#define VNUTIL_CAT2(a, b) a##b
#define VNUTIL_CAT(a, b) VNUTIL_CAT2(a, b)
#define VNUTIL_FN(name) VNUTIL_CAT(VNUTIL_PREFIX, name)

#ifndef VNUTIL_ALLOC
#define VNUTIL_ALLOC VNUTIL_FN(alloc)
#endif
#ifndef VNUTIL_REALLOC
#define VNUTIL_REALLOC VNUTIL_FN(realloc)
#endif
#ifndef VNUTIL_STRDUP
#define VNUTIL_STRDUP VNUTIL_FN(strdup)
#endif
#ifndef VNUTIL_FMT
#define VNUTIL_FMT VNUTIL_FN(fmt)
#endif
#ifndef VNUTIL_IEQ
#define VNUTIL_IEQ VNUTIL_FN(ieq)
#endif
#ifndef VNUTIL_UTF8_DECODE
#define VNUTIL_UTF8_DECODE VNUTIL_FN(utf8_decode)
#endif
#ifdef VNUTIL_CASEPATH
#ifndef VNUTIL_CASEPATH_RESOLVE
#define VNUTIL_CASEPATH_RESOLVE casepath_resolve
#endif
#ifndef VNUTIL_CASEPATH_CHANGED
#define VNUTIL_CASEPATH_CHANGED casepath_changed
#endif
#endif

void *VNUTIL_ALLOC(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) abort();
    return p;
}

#ifdef VNUTIL_WANT_REALLOC
void *VNUTIL_REALLOC(void *p, size_t n) {
    void *q = realloc(p, n ? n : 1);
    if (!q) abort();
    return q;
}
#endif

char *VNUTIL_STRDUP(const char *s) {
    size_t n = strlen(s);
    char *d = VNUTIL_ALLOC(n + 1);
    memcpy(d, s, n);
    return d;
}

#ifdef VNUTIL_WANT_FMT
char *VNUTIL_FMT(const char *fmt, ...) {
    va_list ap, aq;
    va_start(ap, fmt);
    va_copy(aq, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    char *s = VNUTIL_ALLOC((size_t)n + 1);
    vsnprintf(s, (size_t)n + 1, fmt, aq);
    va_end(aq);
    return s;
}
#endif

#ifdef VNUTIL_WANT_PATH_RESOLVE
int VNUTIL_FN(path_resolve)(const char *path, char *out, size_t size) {
    return VNUTIL_CASEPATH_RESOLVE(path, out, size);
}
#endif

#ifdef VNUTIL_WANT_READ_FILE
uint8_t *VNUTIL_FN(read_file)(const char *path, size_t *size) {
#ifdef VNUTIL_CASEPATH
    char real[2048];
    if (VNUTIL_CASEPATH_RESOLVE(path, real, sizeof real) < 0) return NULL;
    FILE *f = fopen(real, "rb");
#else
    FILE *f = fopen(path, "rb");
#endif
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    uint8_t *d = VNUTIL_ALLOC((size_t)n + 1);
    if (fread(d, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(d);
        return NULL;
    }
    fclose(f);
    if (size) *size = (size_t)n;
    return d;
}
#endif

#ifdef VNUTIL_WANT_MKDIRS
bool VNUTIL_FN(mkdirs)(const char *dir) {
    char buf[2048];
    int found = VNUTIL_CASEPATH_RESOLVE(dir, buf, sizeof buf);
    if (found < 0) return false;
    if (found > 0) return true;
    for (char *p = buf + 1; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
        mkdir(buf, 0755);
        *p = '/';
    }
    return mkdir(buf, 0755) == 0 || errno == EEXIST;
}
#endif

#ifdef VNUTIL_WANT_WRITE_FILE
bool VNUTIL_FN(write_file)(const char *path, const void *data, size_t size) {
#ifdef VNUTIL_CASEPATH
    char real[2048];
    if (VNUTIL_CASEPATH_RESOLVE(path, real, sizeof real) < 0) return false;
    const char *target = real;
#else
    const char *target = path;
#endif
    struct stat old;
    bool had = stat(target, &old) == 0;
    size_t n = strlen(target) + 16;
    char *tmp = VNUTIL_ALLOC(n);
    snprintf(tmp, n, "%s.XXXXXX", target);
    int fd = mkstemp(tmp);
    bool ok = fd >= 0;
    if (ok && fchmod(fd, had ? old.st_mode & 0777 : 0644) != 0) {
        close(fd);
        remove(tmp);
        ok = false;
    }
    if (ok) {
        FILE *f = fdopen(fd, "wb");
        if (!f) {
            close(fd);
            ok = false;
        } else {
            ok = fwrite(data, 1, size, f) == size;
            if (fclose(f) != 0) ok = false;
        }
        if (ok) ok = rename(tmp, target) == 0;
        if (!ok) remove(tmp);
    }
    free(tmp);
#ifdef VNUTIL_CASEPATH
    if (ok) VNUTIL_CASEPATH_CHANGED(target);
#endif
    return ok;
}
#endif

#ifdef VNUTIL_WANT_FILE_EXISTS
bool VNUTIL_FN(file_exists)(const char *path) {
    char real[2048];
    return VNUTIL_CASEPATH_RESOLVE(path, real, sizeof real) > 0;
}
#endif

#ifdef VNUTIL_WANT_IEQ
bool VNUTIL_IEQ(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((uint8_t)*a) != tolower((uint8_t)*b)) return false;
    return !*a && !*b;
}
#endif

#ifdef VNUTIL_WANT_HASH
uint32_t VNUTIL_FN(hash)(const char *s) {
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h ^ (uint32_t)tolower((uint8_t)*s)) * 16777619u;
    return h;
}
#endif

#if defined(VNUTIL_WANT_UTF8_PUT) || defined(VNUTIL_WANT_UTF8_PUT_STATIC) || defined(VNUTIL_WANT_SJIS_TO_UTF8) || \
    defined(VNUTIL_WANT_SJIS_TO_UTF8_STATIC)
static inline int vnutil_utf8_put(char *o, uint32_t cp) {
    if (cp < 0x80) {
        o[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        o[0] = (char)(0xc0 | cp >> 6);
        o[1] = (char)(0x80 | (cp & 0x3f));
        return 2;
    }
    if (cp < 0x10000) {
        o[0] = (char)(0xe0 | cp >> 12);
        o[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
        o[2] = (char)(0x80 | (cp & 0x3f));
        return 3;
    }
    o[0] = (char)(0xf0 | cp >> 18);
    o[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
    o[2] = (char)(0x80 | ((cp >> 6) & 0x3f));
    o[3] = (char)(0x80 | (cp & 0x3f));
    return 4;
}
#endif

#ifdef VNUTIL_WANT_UTF8_PUT
int VNUTIL_FN(utf8_put)(char *out, uint32_t cp) { return vnutil_utf8_put(out, cp); }
#endif

#if defined(VNUTIL_WANT_UTF8_DECODE_STRICT) || defined(VNUTIL_WANT_UTF8_DECODE_STRICT_STATIC)
static inline int vnutil_utf8_decode_strict(const uint8_t *p, uint32_t *cp) {
    if (p[0] < 0x80) {
        *cp = p[0];
        return 1;
    }
    if ((p[0] & 0xe0) == 0xc0 && (p[1] & 0xc0) == 0x80) {
        *cp = (uint32_t)(p[0] & 0x1f) << 6 | (p[1] & 0x3f);
        return 2;
    }
    if ((p[0] & 0xf0) == 0xe0 && (p[1] & 0xc0) == 0x80 && (p[2] & 0xc0) == 0x80) {
        *cp = (uint32_t)(p[0] & 0x0f) << 12 | (uint32_t)(p[1] & 0x3f) << 6 | (p[2] & 0x3f);
        return 3;
    }
    if ((p[0] & 0xf8) == 0xf0 && (p[1] & 0xc0) == 0x80 && (p[2] & 0xc0) == 0x80 && (p[3] & 0xc0) == 0x80) {
        *cp = (uint32_t)(p[0] & 0x07) << 18 | (uint32_t)(p[1] & 0x3f) << 12 | (uint32_t)(p[2] & 0x3f) << 6 |
              (p[3] & 0x3f);
        return 4;
    }
    *cp = 0xfffd;
    return 1;
}
#endif

#ifdef VNUTIL_WANT_UTF8_DECODE_STRICT
int VNUTIL_UTF8_DECODE(const char *s, uint32_t *cp) { return vnutil_utf8_decode_strict((const uint8_t *)s, cp); }
#endif

#ifdef VNUTIL_WANT_UTF8_DECODE_LAX
int VNUTIL_UTF8_DECODE(const char *s, uint32_t *cp) {
    const uint8_t *p = (const uint8_t *)s;
    if (p[0] < 0x80) {
        *cp = p[0];
        return 1;
    }
    if ((p[0] & 0xe0) == 0xc0 && p[1]) {
        *cp = (uint32_t)(p[0] & 0x1f) << 6 | (p[1] & 0x3f);
        return 2;
    }
    if ((p[0] & 0xf0) == 0xe0 && p[1] && p[2]) {
        *cp = (uint32_t)(p[0] & 0x0f) << 12 | (uint32_t)(p[1] & 0x3f) << 6 | (p[2] & 0x3f);
        return 3;
    }
    if ((p[0] & 0xf8) == 0xf0 && p[1] && p[2] && p[3]) {
        *cp = (uint32_t)(p[0] & 0x07) << 18 | (uint32_t)(p[1] & 0x3f) << 12 | (uint32_t)(p[2] & 0x3f) << 6 |
              (p[3] & 0x3f);
        return 4;
    }
    *cp = 0xfffd;
    return 1;
}
#endif

#ifdef VNUTIL_WANT_SJIS
#include "vnsjis.h"

static inline bool vnutil_sjis_lead(uint8_t c) { return (c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xfc); }

#ifdef VNUTIL_WANT_SJIS_LEAD
bool VNUTIL_FN(sjis_lead)(uint8_t c) { return vnutil_sjis_lead(c); }
#endif

#ifdef VNUTIL_WANT_SJIS_LEN
int VNUTIL_FN(sjis_len)(const uint8_t *p) { return vnutil_sjis_lead(p[0]) && p[1] ? 2 : 1; }
#endif

static inline int vnutil_sjis_decode_impl(const uint8_t *p, uint32_t *cp) {
    uint8_t c = p[0];
    if (c < 0x80) {
        *cp = c;
        return 1;
    }
    if (c >= 0xa1 && c <= 0xdf) {
        *cp = 0xff61 + (c - 0xa1);
        return 1;
    }
    if (vnutil_sjis_lead(c) && p[1] >= 0x40 && p[1] <= 0xfc) {
        int lead = c <= 0x9f ? c - 0x81 : c - 0xe0 + 31;
        uint16_t v = vn_sjis_table[lead * 189 + (p[1] - 0x40)];
        *cp = v ? v : 0xfffd;
        return 2;
    }
    *cp = 0xfffd;
    return 1;
}

#ifdef VNUTIL_WANT_SJIS_DECODE
int VNUTIL_FN(sjis_decode)(const uint8_t *p, uint32_t *cp) { return vnutil_sjis_decode_impl(p, cp); }
#endif

#if defined(VNUTIL_WANT_SJIS_TO_UTF8) || defined(VNUTIL_WANT_SJIS_TO_UTF8_STATIC)
static inline char *vnutil_sjis_to_utf8_impl(const char *s) {
    size_t n = strlen(s);
    char *out = VNUTIL_ALLOC(n * 3 + 1), *o = out;
    for (const uint8_t *p = (const uint8_t *)s; *p;) {
        uint32_t cp;
        p += vnutil_sjis_decode_impl(p, &cp);
        o += vnutil_utf8_put(o, cp);
    }
    *o = 0;
    return out;
}
#endif

#ifdef VNUTIL_WANT_SJIS_TO_UTF8
char *VNUTIL_FN(sjis_to_utf8)(const char *s) { return vnutil_sjis_to_utf8_impl(s); }
#endif

#if defined(VNUTIL_WANT_SJIS_PUT) || defined(VNUTIL_WANT_UTF8_TO_SJIS)
static uint16_t *vnutil_sjis_reverse;

static int vnutil_sjis_put(char *o, uint32_t cp) {
    if (cp < 0x80) {
        o[0] = (char)cp;
        return 1;
    }
    if (cp >= 0xff61 && cp <= 0xff9f) {
        o[0] = (char)(0xa1 + cp - 0xff61);
        return 1;
    }
    if (!vnutil_sjis_reverse) {
        uint16_t *r = VNUTIL_ALLOC(sizeof(uint16_t) * 0x10000);
        for (int lead = 0; lead < 60; lead++)
            for (int t = 0; t < 189; t++) {
                uint16_t u = vn_sjis_table[lead * 189 + t];
                if (!u || r[u]) continue;
                int b1 = lead < 31 ? 0x81 + lead : 0xe0 + lead - 31;
                r[u] = (uint16_t)(b1 << 8 | (0x40 + t));
            }
        vnutil_sjis_reverse = r;
    }
    if (cp < 0x10000 && vnutil_sjis_reverse[cp]) {
        o[0] = (char)(vnutil_sjis_reverse[cp] >> 8);
        o[1] = (char)(vnutil_sjis_reverse[cp] & 0xff);
        return 2;
    }
    o[0] = '?';
    return 1;
}
#endif

#ifdef VNUTIL_WANT_UTF8_TO_SJIS
char *VNUTIL_FN(utf8_to_sjis)(const char *s) {
    size_t n = strlen(s);
    char *out = VNUTIL_ALLOC(n * 2 + 1), *o = out;
#ifdef VNUTIL_UTF8_TO_SJIS_USE_DECODE
    while (*s) {
        uint32_t cp;
        s += VNUTIL_UTF8_DECODE(s, &cp);
        o += vnutil_sjis_put(o, cp);
    }
#else
    const uint8_t *p = (const uint8_t *)s;
    while (*p) {
        uint32_t cp;
        uint8_t c = *p;
        int k = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : 4;
        cp = k == 1 ? c : k == 2 ? (uint32_t)(c & 0x1f) : k == 3 ? (uint32_t)(c & 0x0f) : (uint32_t)(c & 0x07);
        int i = 1;
        for (; i < k && p[i]; i++) cp = cp << 6 | (p[i] & 0x3f);
        if (i < k) cp = 0xfffd;
        p += i;
        o += vnutil_sjis_put(o, cp);
    }
#endif
    *o = 0;
    return out;
}
#endif
#endif
