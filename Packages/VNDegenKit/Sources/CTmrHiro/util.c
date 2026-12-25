#include "th.h"
#include "th_casepath.h"

#define VNUTIL_PREFIX th_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_PATH_RESOLVE
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_IEQ
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_DECODE
#define VNUTIL_WANT_SJIS_TO_UTF8
#define VNUTIL_WANT_UTF8_TO_SJIS
#include "../../../../Engines/Shared/vnutil.c"
