#include "pj.h"
#include "pj_casepath.h"

#define VNUTIL_PREFIX pj_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_PATH_RESOLVE
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_IEQ
#define VNUTIL_WANT_UTF8_DECODE_STRICT
#include "../../../../Engines/Shared/vnutil.c"

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

void pj_ini_parse(Ini *c, const u8 *data, size_t size) {
    char *buf = pj_alloc(size + 1);
    memcpy(buf, data, size);
    char sec[64] = "";
    for (char *line = buf, *next; line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *cm = strstr(line, "//");
        if (cm) *cm = 0;
        char *l = trim(line);
        if (!*l) continue;
        if (*l == '[') {
            char *e = strchr(l, ']');
            if (e) *e = 0;
            snprintf(sec, sizeof sec, "%s", l + 1);
            continue;
        }
        char *eq = strchr(l, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(l), *v = trim(eq + 1);
        size_t vn = strlen(v);
        if (vn >= 2 && v[0] == '"' && v[vn - 1] == '"') {
            v[vn - 1] = 0;
            v++;
        }
        if (c->count == c->cap) {
            c->cap = c->cap ? c->cap * 2 : 32;
            c->sec = pj_realloc(c->sec, sizeof(char *) * (size_t)c->cap);
            c->key = pj_realloc(c->key, sizeof(char *) * (size_t)c->cap);
            c->val = pj_realloc(c->val, sizeof(char *) * (size_t)c->cap);
        }
        c->sec[c->count] = pj_strdup(sec);
        c->key[c->count] = pj_strdup(k);
        c->val[c->count] = pj_strdup(v);
        c->count++;
    }
    free(buf);
}

void pj_ini_free(Ini *c) {
    for (int i = 0; i < c->count; i++) {
        free(c->sec[i]);
        free(c->key[i]);
        free(c->val[i]);
    }
    free(c->sec);
    free(c->key);
    free(c->val);
    memset(c, 0, sizeof *c);
}

const char *pj_ini_get(const Ini *c, const char *sec, const char *key) {
    for (int i = 0; i < c->count; i++)
        if (pj_ieq(c->sec[i], sec) && pj_ieq(c->key[i], key)) return c->val[i];
    return NULL;
}

int pj_ini_ints(const char *v, int *out, int max) {
    int n = 0;
    while (v && *v && n < max) {
        char *end;
        long x = strtol(v, &end, 10);
        if (end == v) {
            v++;
            continue;
        }
        out[n++] = (int)x;
        v = end;
    }
    return n;
}

Image *pj_image_new(int w, int h) {
    Image *im = pj_alloc(sizeof *im);
    im->w = w;
    im->h = h;
    im->px = pj_alloc((size_t)w * (size_t)h * 4);
    return im;
}

void pj_image_free(Image *im) {
    if (!im) return;
    free(im->px);
    free(im);
}
