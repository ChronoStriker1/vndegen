#include "age.h"
#include "ag_casepath.h"

#define VNUTIL_PREFIX ag_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_FILE_EXISTS
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_DECODE
#define VNUTIL_WANT_SJIS_TO_UTF8
#include "../../../../Engines/Shared/vnutil.c"

void ag_log(AG *e, const char *fmt, ...) {
    if (!e || !e->log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(e->log, fmt, ap);
    va_end(ap);
    fputc('\n', e->log);
    fflush(e->log);
}
