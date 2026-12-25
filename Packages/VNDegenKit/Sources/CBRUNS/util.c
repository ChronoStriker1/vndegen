#include "br.h"
#include "br_casepath.h"

#include <zlib.h>

#define VNUTIL_PREFIX br_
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

void br_log(BR *e, const char *fmt, ...) {
    if (!e || !e->log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(e->log, fmt, ap);
    va_end(ap);
    fputc('\n', e->log);
    fflush(e->log);
}


char *br_game_path(BR *e, const char *rel) {
    char *p = br_fmt("%s/%s", e->gameDir, rel);
    for (char *c = p + strlen(e->gameDir); *c; c++)
        if (*c == '\\') *c = '/';
    return p;
}

u8 *br_eenc_decode(const u8 *d, size_t n, size_t *outLen) {
    if (n < 8 || memcmp(d, "EEN", 3) || (d[3] != 'C' && d[3] != 'Z')) return NULL;
    u32 key = ((u32)d[4] | (u32)d[5] << 8 | (u32)d[6] << 16 | (u32)d[7] << 24) ^ 0xDEADBEEFu;
    size_t len = n - 8;
    u8 *body = br_alloc(len + 1);
    for (size_t i = 0; i < len; i++) body[i] = d[8 + i] ^ (u8)(key >> ((i & 3) * 8));
    if (d[3] == 'C') {
        *outLen = len;
        return body;
    }
    z_stream z = {0};
    if (inflateInit(&z) != Z_OK) {
        free(body);
        return NULL;
    }
    size_t cap = len * 4 + 1024, got = 0;
    u8 *out = br_alloc(cap + 1);
    z.next_in = body;
    z.avail_in = (uInt)len;
    int r;
    do {
        if (got == cap) {
            cap *= 2;
            out = br_realloc(out, cap + 1);
        }
        z.next_out = out + got;
        z.avail_out = (uInt)(cap - got);
        r = inflate(&z, Z_NO_FLUSH);
        got = cap - z.avail_out;
    } while (r == Z_OK);
    inflateEnd(&z);
    free(body);
    if (r != Z_STREAM_END) {
        free(out);
        return NULL;
    }
    out[got] = 0;
    *outLen = got;
    return out;
}

u8 *br_eenc_encode(const u8 *d, size_t n, bool compress, size_t *outLen) {
    u8 *body;
    size_t len;
    if (compress) {
        uLongf cap = compressBound((uLong)n);
        body = br_alloc(cap);
        compress2(body, &cap, d, (uLong)n, 9);
        len = cap;
    } else {
        body = br_alloc(n + 1);
        memcpy(body, d, n);
        len = n;
    }
    u32 key = (u32)n ^ 0xDEADBEEFu;
    u8 *out = br_alloc(len + 8);
    memcpy(out, compress ? "EENZ" : "EENC", 4);
    for (int i = 0; i < 4; i++) out[4 + i] = (u8)(n >> (i * 8));
    for (size_t i = 0; i < len; i++) out[8 + i] = body[i] ^ (u8)(key >> ((i & 3) * 8));
    free(body);
    *outLen = len + 8;
    return out;
}

u8 *br_read_game(BR *e, const char *rel, size_t *size) {
    char *p = br_game_path(e, rel);
    size_t n;
    u8 *d = br_read_file(p, &n);
    free(p);
    if (!d) return NULL;
    if (n >= 8 && !memcmp(d, "EEN", 3)) {
        size_t m;
        u8 *o = br_eenc_decode(d, n, &m);
        free(d);
        if (!o) return NULL;
        d = o;
        n = m;
    }
    if (size) *size = n;
    return d;
}
