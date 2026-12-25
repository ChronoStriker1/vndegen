#include "ipac.h"
#include "ip_casepath.h"

#define VNUTIL_PREFIX ip_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_IEQ
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_LEN
#define VNUTIL_WANT_SJIS_DECODE
#define VNUTIL_WANT_SJIS_TO_UTF8
#define VNUTIL_WANT_UTF8_TO_SJIS
#include "../../../../Engines/Shared/vnutil.c"

void ip_log(IP *t, const char *fmt, ...) {
    if (!t || !t->log) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(t->log, "[%7u] ", t->now);
    vfprintf(t->log, fmt, ap);
    fputc('\n', t->log);
    fflush(t->log);
    va_end(ap);
}

bool ip_file_exists(const char *path) {
    char real[2048];
    struct stat st;
    return ip_casepath_resolve(path, real, sizeof real) >= 0 && stat(real, &st) == 0 && S_ISREG(st.st_mode);
}

void ip_lower(char *s) {
    for (u8 *p = (u8 *)s; *p;) {
        if (vnutil_sjis_lead(*p) && p[1]) {
            p += 2;
            continue;
        }
        *p = (u8)tolower(*p);
        p++;
    }
}
