#include "bsx.h"
#include "bx_casepath.h"

#define VNUTIL_PREFIX bx_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_PATH_RESOLVE
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_FILE_EXISTS
#define VNUTIL_WANT_IEQ
#define VNUTIL_WANT_HASH
#define VNUTIL_WANT_UTF8_PUT_STATIC
#define VNUTIL_WANT_UTF8_DECODE_LAX
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_TO_UTF8
#include "../../../../Engines/Shared/vnutil.c"

void bx_log(BX *b, const char *fmt, ...) {
    if (!b || !b->log) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(b->log, "[bsx %u] ", b->now);
    vfprintf(b->log, fmt, ap);
    fputc('\n', b->log);
    fflush(b->log);
    va_end(ap);
}

char *bx_utf16_to_utf8(const u8 *p, size_t units) {
    char *out = bx_alloc(units * 3 + 1), *o = out;
    for (size_t i = 0; i < units; i++) {
        u32 c = rd16(p + 2 * i);
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < units) {
            u32 d = rd16(p + 2 * i + 2);
            if (d >= 0xdc00 && d < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00);
                i++;
            }
        }
        o += vnutil_utf8_put(o, c);
    }
    *o = 0;
    return out;
}
