#include "anim.h"
#include "an_casepath.h"

#define VNUTIL_PREFIX an_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_PATH_RESOLVE
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_FILE_EXISTS
#define VNUTIL_WANT_HASH
#define VNUTIL_WANT_UTF8_DECODE_LAX
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_TO_UTF8
#define VNUTIL_WANT_UTF8_TO_SJIS
#define VNUTIL_UTF8_TO_SJIS_USE_DECODE
#include "../../../../Engines/Shared/vnutil.c"

void an_log(AN *a, const char *fmt, ...) {
    if (!a || !a->log) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(a->log, "[anim %u] ", a->now);
    vfprintf(a->log, fmt, ap);
    fputc('\n', a->log);
    fflush(a->log);
    va_end(ap);
}

size_t an_sjis_cut(const char *s, size_t max) {
    size_t n = 0;
    for (const u8 *p = (const u8 *)s; *p;) {
        size_t len = vnutil_sjis_lead(*p) && p[1] ? 2 : 1;
        if (n + len > max) break;
        n += len;
        p += len;
    }
    return n;
}
