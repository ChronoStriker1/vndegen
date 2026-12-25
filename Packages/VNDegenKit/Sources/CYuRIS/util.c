// Allocation, files, hashes and text encodings.
#include "yr.h"
#include "vm.h"
#include "yr_casepath.h"

#define VNUTIL_PREFIX yr_
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_UTF8_DECODE_STRICT_STATIC
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_DECODE
#define VNUTIL_WANT_SJIS_TO_UTF8_STATIC
#define VNUTIL_WANT_SJIS_PUT
#include "../../../../Engines/Shared/vnutil.c"

char *yr_strndup(const char *s, size_t n) {
    char *d = yr_alloc(n + 1);
    memcpy(d, s, n);
    return d;
}

char *yr_path(const char *dir, const char *name) {
    size_t n = strlen(dir) + strlen(name) + 2;
    char *p = yr_alloc(n);
    snprintf(p, n, "%s/%s", dir, name);
    return p;
}

u16 yr_le16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
u32 yr_le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
u64 yr_le64(const u8 *p) { return (u64)yr_le32(p) | (u64)yr_le32(p + 4) << 32; }

// MurmurHash2 with seed 0, the hash of archive entry names.
u32 yr_murmur2(const u8 *data, size_t len) {
    const u32 m = 0x5bd1e995;
    u32 h = (u32)len;
    while (len >= 4) {
        u32 k = yr_le32(data);
        k *= m;
        k ^= k >> 24;
        k *= m;
        h *= m;
        h ^= k;
        data += 4;
        len -= 4;
    }
    switch (len) {
    case 3: h ^= (u32)data[2] << 16; /* fallthrough */
    case 2: h ^= (u32)data[1] << 8; /* fallthrough */
    case 1: h ^= data[0]; h *= m;
    }
    h ^= h >> 13;
    h *= m;
    h ^= h >> 15;
    return h;
}

u32 yr_crc32(const u8 *data, size_t len) {
    static u32 table[256];
    if (!table[1]) {
        for (u32 i = 0; i < 256; i++) {
            u32 c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    }
    u32 c = 0xffffffffu;
    for (size_t i = 0; i < len; i++) c = table[(c ^ data[i]) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

int yr_name_ncmp(int enc, const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        u8 x = (u8)a[i], z = (u8)b[i];
        if (enc == YR_SJIS && x == z && ((x >= 0x81 && x <= 0x9f) || (x >= 0xe0 && x <= 0xfc)) && x && i + 1 < n) {
            i++;
            if (a[i] != b[i]) return (u8)a[i] - (u8)b[i];
            if (!a[i]) return 0;
            continue;
        }
        if (x >= 'A' && x <= 'Z') x = (u8)(x - 'A' + 'a');
        if (z >= 'A' && z <= 'Z') z = (u8)(z - 'A' + 'a');
        if (x != z) return x - z;
        if (!x) return 0;
    }
    return 0;
}

void yr_key(int enc, char *out, size_t size, const char *s) {
    size_t i = 0;
    for (; s[i] && i + 1 < size; i++) {
        char c = s[i];
        u8 b = (u8)c;
        if (enc == YR_SJIS && ((b >= 0x81 && b <= 0x9f) || (b >= 0xe0 && b <= 0xfc)) && s[i + 1] && i + 2 < size) {
            out[i] = c;
            i++;
            out[i] = s[i];
            continue;
        }
        if (c == '\\') c = '/';
        else if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        out[i] = c;
    }
    out[i] = 0;
}

char *yr_find_file(const char *dir, const char *name) {
    char *joined = yr_path(dir, name);
    for (char *c = joined; *c; c++) if (*c == '\\') *c = '/';
    char out[4096];
    int found = yr_casepath_resolve(joined, out, sizeof out);
    free(joined);
    return found == 1 ? yr_strdup(out) : NULL;
}

void yr_log(YR *y, const char *fmt, ...) {
    if (!y->log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(y->log, fmt, ap);
    va_end(ap);
    fflush(y->log);
}

int yr_char_decode(int enc, const u8 *p, u32 *cp) {
    if (!*p) { *cp = 0; return 1; }
    return enc == YR_UTF8 ? vnutil_utf8_decode_strict(p, cp) : yr_sjis_decode(p, cp);
}

int yr_char_len(int enc, const u8 *p) {
    u32 cp;
    return yr_char_decode(enc, p, &cp);
}

char *yr_from_utf8(int enc, const char *s) {
    if (enc == YR_UTF8) return yr_strdup(s);
    size_t n = strlen(s);
    char *out = yr_alloc(n * 2 + 1), *o = out;
    const u8 *p = (const u8 *)s;
    while (*p) {
        u32 cp;
        p += vnutil_utf8_decode_strict(p, &cp);
        o += vnutil_sjis_put(o, cp);
    }
    *o = 0;
    return out;
}

char *yr_to_utf8(int enc, const char *s) {
    if (enc == YR_UTF8) return yr_strdup(s);
    return vnutil_sjis_to_utf8_impl(s);
}
