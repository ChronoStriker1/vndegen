#include "ikura.h"
#include "ik_casepath.h"

#define VNUTIL_PREFIX ik_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_IEQ
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_DECODE
#define VNUTIL_WANT_SJIS_TO_UTF8
#include "../../../../Engines/Shared/vnutil.c"

void ik_log(IK *t, const char *fmt, ...) {
    if (!t || !t->log) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(t->log, "[%7u] ", t->now);
    vfprintf(t->log, fmt, ap);
    fputc('\n', t->log);
    fflush(t->log);
    va_end(ap);
}

bool ik_file_exists(const char *path) {
    char real[2048];
    struct stat st;
    return ik_casepath_resolve(path, real, sizeof real) >= 0 && stat(real, &st) == 0 && S_ISREG(st.st_mode);
}

void ik_lower(char *s) {
    for (u8 *p = (u8 *)s; *p;) {
        if (vnutil_sjis_lead(*p) && p[1]) {
            p += 2;
            continue;
        }
        *p = (u8)tolower(*p);
        p++;
    }
}
