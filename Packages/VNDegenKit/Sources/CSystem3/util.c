// Files, case-insensitive lookup, Shift-JIS, and logging.
#include "s3.h"
#include "s3_casepath.h"
#include <sys/mman.h>
#include <fcntl.h>
#include <limits.h>

#define VNUTIL_PREFIX s3_
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_SJIS
#define VNUTIL_WANT_SJIS_LEAD
#define VNUTIL_WANT_SJIS_DECODE
#define VNUTIL_WANT_SJIS_TO_UTF8
#include "../../../../Engines/Shared/vnutil.c"

u8 *s3_read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    u8 *d = malloc((size_t)n + 1);
    if (!d) { fclose(f); return NULL; }
    size_t got = fread(d, 1, (size_t)n, f);
    fclose(f);
    d[got] = 0;
    if (size) *size = got;
    return d;
}

static size_t mapped_length(size_t size) {
    size_t page = (size_t)getpagesize();
    return (size + page - 1) / page * page + page;
}

u8 *s3_map_file(const char *path, size_t *size) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 0) { close(fd); return NULL; }
    size_t n = (size_t)st.st_size, length = mapped_length(n);
    void *base = mmap(NULL, length, PROT_READ, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (base == MAP_FAILED) { close(fd); return NULL; }
    if (n && mmap(base, n, PROT_READ, MAP_PRIVATE | MAP_FIXED, fd, 0) == MAP_FAILED) {
        munmap(base, length);
        close(fd);
        return NULL;
    }
    close(fd);
    *size = n;
    return base;
}

void s3_unmap_file(u8 *data, size_t size) {
    if (data) munmap(data, mapped_length(size));
}

char *s3_path(const char *dir, const char *name) {
    size_t a = strlen(dir), b = strlen(name);
    char *p = s3_alloc(a + b + 2);
    memcpy(p, dir, a);
    size_t o = a;
    if (a && dir[a - 1] != '/') p[o++] = '/';
    memcpy(p + o, name, b + 1);
    return p;
}

// Games ask for names in any case, and may use backslashes. The shared lookup matches each path component without
// regard to ASCII case, as Windows does.
char *s3_find_file(const char *dir, const char *name) {
    char *joined = s3_path(dir, name);
    for (char *c = joined; *c; c++) if (*c == '\\') *c = '/';
    char out[4096];
    int found = s3_casepath_resolve(joined, out, sizeof out);
    free(joined);
    return found == 1 ? s3_strdup(out) : NULL;
}

bool s3_path_inside(const char *path, const char *root) {
    char rootReal[PATH_MAX], real[PATH_MAX];
    if (!realpath(root, rootReal)) return false;
    if (!realpath(path, real)) {
        // A file not made yet: its folder must exist inside the root.
        char *dir = s3_strdup(path), *slash = strrchr(dir, '/');
        if (slash) *slash = 0;
        bool ok = slash && realpath(dir, real);
        free(dir);
        if (!ok) return false;
    }
    size_t r = strlen(rootReal);
    return !strncmp(real, rootReal, r) && (real[r] == '/' || real[r] == 0);
}

u16 s3_le16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
u32 s3_le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

void s3_log(S3 *s, const char *fmt, ...) {
    if (!s->log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(s->log, fmt, ap);
    va_end(ap);
    fputc('\n', s->log);
    fflush(s->log);
}

void s3_fail(S3 *s, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s->problem, sizeof s->problem, fmt, ap);
    va_end(ap);
    s3_log(s, "problem: %s", s->problem);
    s->quit = true;
}
