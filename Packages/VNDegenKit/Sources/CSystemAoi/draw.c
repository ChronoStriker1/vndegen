#include "sa.h"

static inline u32 div255(u32 x) { return (x + 1 + (x >> 8)) >> 8; }

static inline u32 mix(u32 p, u32 q, u32 a) {
    u32 ia = 255 - a;
    u32 r = div255((p & 0xff) * a + (q & 0xff) * ia);
    u32 g = div255((p >> 8 & 0xff) * a + (q >> 8 & 0xff) * ia);
    u32 b = div255((p >> 16 & 0xff) * a + (q >> 16 & 0xff) * ia);
    return 0xff000000u | b << 16 | g << 8 | r;
}

static bool clip_span(int pos, int len, int limit, int *from, int *to) {
    i64 lo = pos < 0 ? -(i64)pos : 0, hi = (i64)limit - pos;
    if (hi > len) hi = len;
    if (lo >= hi) return false;
    *from = (int)lo;
    *to = (int)hi;
    return true;
}

void sa_blit(u32 *dst, const Image *im, int x, int y) {
    int i0, i1, j0, j1;
    if (!im || !clip_span(x, im->w, SA_W, &i0, &i1) || !clip_span(y, im->h, SA_H, &j0, &j1)) return;
    for (int j = j0; j < j1; j++) {
        const u32 *src = im->px + (size_t)j * im->w;
        u32 *d = dst + (size_t)(y + j) * SA_W;
        for (int i = i0; i < i1; i++) {
            u32 p = src[i], a = p >> 24;
            if (!a) continue;
            d[x + i] = a == 255 ? p : mix(p, d[x + i], a);
        }
    }
}

void sa_blit_alpha(u32 *dst, const Image *im, int x, int y, u32 alpha) {
    int i0, i1, j0, j1;
    if (!im || !clip_span(x, im->w, SA_W, &i0, &i1) || !clip_span(y, im->h, SA_H, &j0, &j1)) return;
    if (alpha > 255) alpha = 255;
    for (int j = j0; j < j1; j++) {
        const u32 *src = im->px + (size_t)j * im->w;
        u32 *d = dst + (size_t)(y + j) * SA_W;
        for (int i = i0; i < i1; i++) {
            u32 p = src[i], a = div255((p >> 24) * alpha);
            if (!a) continue;
            d[x + i] = mix(p, d[x + i], a);
        }
    }
}

void sa_blit_rect(u32 *dst, const Image *im, int sx, int sy, int w, int h, int x, int y) {
    int i0, i1, j0, j1, si0, si1, sj0, sj1;
    if (!im || !clip_span(x, w, SA_W, &i0, &i1) || !clip_span(y, h, SA_H, &j0, &j1)) return;
    if (!clip_span(sx, w, im->w, &si0, &si1) || !clip_span(sy, h, im->h, &sj0, &sj1)) return;
    if (si0 > i0) i0 = si0;
    if (si1 < i1) i1 = si1;
    if (sj0 > j0) j0 = sj0;
    if (sj1 < j1) j1 = sj1;
    for (int j = j0; j < j1; j++) {
        const u32 *src = im->px + (size_t)(sy + j) * im->w;
        u32 *d = dst + (size_t)(y + j) * SA_W;
        for (int i = i0; i < i1; i++) {
            u32 p = src[sx + i], a = p >> 24;
            if (!a) continue;
            d[x + i] = a == 255 ? p : mix(p, d[x + i], a);
        }
    }
}

void sa_fill(u32 *dst, int x, int y, int w, int h, u32 rgba) {
    int i0, i1, j0, j1;
    if (!clip_span(x, w, SA_W, &i0, &i1) || !clip_span(y, h, SA_H, &j0, &j1)) return;
    u32 a = rgba >> 24, solid = 0xff000000u | rgba;
    for (int j = j0; j < j1; j++) {
        u32 *d = dst + (size_t)(y + j) * SA_W;
        if (a == 255)
            for (int i = i0; i < i1; i++) d[x + i] = solid;
        else
            for (int i = i0; i < i1; i++) d[x + i] = mix(rgba, d[x + i], a);
    }
}
