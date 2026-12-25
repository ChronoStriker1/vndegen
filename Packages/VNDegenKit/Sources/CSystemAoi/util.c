#include "sa.h"
#include "sa_casepath.h"

#define VNUTIL_PREFIX sa_
#define VNUTIL_CASEPATH
#define VNUTIL_WANT_REALLOC
#define VNUTIL_WANT_FMT
#define VNUTIL_WANT_PATH_RESOLVE
#define VNUTIL_WANT_READ_FILE
#define VNUTIL_WANT_MKDIRS
#define VNUTIL_WANT_WRITE_FILE
#define VNUTIL_WANT_IEQ
#define VNUTIL_WANT_UTF8_PUT
#define VNUTIL_WANT_UTF8_DECODE_STRICT
#include "../../../../Engines/Shared/vnutil.c"

int sa_utf8_len(const char *s) {
    int n = 0;
    for (u32 cp; *s; n++) s += sa_utf8_decode(s, &cp);
    return n;
}

char *sa_utf16_to_utf8(const u8 *p, int chars) {
    int len = 0;
    while (len < chars && rd16(p + len * 2)) len++;
    chars = len;
    char *s = sa_alloc((size_t)chars * 4 + 1);
    int n = 0;
    for (int i = 0; i < chars; i++) {
        u32 c = rd16(p + i * 2);
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < chars) {
            u32 lo = rd16(p + i * 2 + 2);
            if (lo >= 0xdc00 && lo < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00);
                i++;
            }
        }
        n += sa_utf8_put(s + n, c);
    }
    s[n] = 0;
    return s;
}

Image *sa_image_new(int w, int h) {
    Image *im = sa_alloc(sizeof *im);
    im->w = w;
    im->h = h;
    im->px = sa_alloc((size_t)w * (size_t)h * 4);
    return im;
}

void sa_image_free(Image *im) {
    if (!im) return;
    free(im->px);
    free(im);
}

Image *sa_image_scale(const Image *im, int w, int h) {
    Image *out = sa_image_new(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int x0 = x * im->w / w, x1 = (x + 1) * im->w / w, y0 = y * im->h / h, y1 = (y + 1) * im->h / h;
            if (x1 <= x0) x1 = x0 + 1;
            if (y1 <= y0) y1 = y0 + 1;
            u32 sum[4] = {0, 0, 0, 0}, n = 0;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++) {
                    u32 p = im->px[(size_t)sy * im->w + sx], a = p >> 24;
                    sum[0] += (p & 0xff) * a;
                    sum[1] += (p >> 8 & 0xff) * a;
                    sum[2] += (p >> 16 & 0xff) * a;
                    sum[3] += a;
                    n++;
                }
            u32 a = sum[3];
            out->px[(size_t)y * w + x] = a ? (a / n) << 24 | (sum[2] / a) << 16 | (sum[1] / a) << 8 | sum[0] / a : 0;
        }
    return out;
}

Image *sa_image_scale2(Image *im) {
    if (!im) return NULL;
    Image *out = sa_image_scale(im, im->w * 2, im->h * 2);
    sa_image_free(im);
    return out;
}
