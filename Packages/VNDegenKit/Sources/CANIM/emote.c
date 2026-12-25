#include "anim.h"
#include "vnemote.h"

#include <dlfcn.h>
#include <math.h>

enum { EMOTE_KEY = 0x473ab96d, MAX_MODELS = 8, IDLE_VARS = 8 };
enum { IDLE_STEP_MIN = 800, IDLE_STEP_MAX = 1900, IDLE_LONG_AFTER = 40000 };
static const float CHAR_DROP = 100.0f;
static const char IDLE_DEFAULT[] = "sPauseWait01", IDLE_LONG[] = "sPoseWaitPause", IDLE_LONG_FIXED[] = "body_slant";

typedef struct IdleTrack {
    const IdleMotion *motion;
    float from[IDLE_VARS], to[IDLE_VARS], now[IDLE_VARS];
    u32 start, length;
    bool running, held, high;
} IdleTrack;

typedef struct Tex {
    const u8 *px;
    int w, h;
} Tex;

enum { ST_NONE, ST_TEST, ST_INC, ST_DEC };
enum { AT_U, AT_V, AT_R, AT_G, AT_B, AT_A, AT_MX, AT_MY, AT_COUNT };

typedef struct TriSetup {
    int minx, maxx, miny, maxy;
    float w0r, w1r, e0x, e0y, e1x, e1y, rx[3];
    float base[AT_COUNT], dx[AT_COUNT], dy[AT_COUNT];
    float kr, kg, kb, ka;
    i64 du, dv;
    u32 fr, fg, fb, fa;
    bool flat, fast, white;
} TriSetup;

typedef struct DrawSetup {
    int x0, y0, x1, y1;
    int tri, tris, mask;
    bool on;
} DrawSetup;

typedef struct MaskSetup {
    int tri, tris;
} MaskSetup;

typedef struct EmoteSlot {
    int layer;
    char name[64];
    vnemote *model;
    u32 varSerial;
    u32 lastNow;
    u32 used;
    bool failed;
    bool built, plain;
    float ticks, scale;
    u64 hash;
    int sameBuilds;
    u32 buildSerial;
    u32 *cache;
    size_t cacheCap;
    int cacheX, cacheY, cacheW, cacheH;
    u32 cacheSerial;
    float cacheOx, cacheOy, cacheScale;
    float viewOx, viewOy, viewScale;
    bool cacheValid;
    const vnemote_draw *draws;
    const vnemote_vertex *verts;
    const vnemote_stencil *stencils;
    int drawCount, stencilCount;
    Tex *tex, *stencilTex;
    int texCap, stencilTexCap;
    IdleTrack idle[2];
    u32 seed;
    TriSetup *tris;
    DrawSetup *drawSetup;
    MaskSetup *masks;
    int triCap, drawSetupCap, maskCap;
} EmoteSlot;

struct EmoteCache {
    EmoteSlot slot[MAX_MODELS];
    u32 tick;
};

static const vnemote_api_v1 *api(AN *a) {
    static const vnemote_api_v1 *table;
    static bool tried;
    if (!tried) {
        tried = true;
        void *sym = dlsym(RTLD_DEFAULT, "vnemote_get_api_v1");
        if (sym) table = ((const vnemote_api_v1 *(*)(void))sym)();
        if (!table || table->version < 1) table = NULL;
        if (!table) an_log(a, "the E-mote library isn't present; characters aren't drawn");
    }
    return table;
}

static void slot_free(const vnemote_api_v1 *e, EmoteSlot *s) {
    if (s->model && e) e->close(s->model);
    free(s->tex);
    free(s->stencilTex);
    free(s->tris);
    free(s->drawSetup);
    free(s->masks);
    free(s->cache);
    memset(s, 0, sizeof *s);
}

void an_emote_free(AN *a) {
    struct EmoteCache *c = a->emotes;
    if (!c) return;
    const vnemote_api_v1 *e = api(a);
    an_pool_free(a);
    for (int i = 0; i < MAX_MODELS; i++) slot_free(e, &c->slot[i]);
    free(c);
    a->emotes = NULL;
}

void an_layer_set_var(Layer *l, const char *name, float value) {
    for (int i = 0; i < l->varCount; i++)
        if (!strcmp(l->vars[i].name, name)) {
            l->vars[i].value = value;
            return;
        }
    if (l->varCount >= (int)(sizeof l->vars / sizeof l->vars[0])) return;
    snprintf(l->vars[l->varCount].name, sizeof l->vars[0].name, "%s", name);
    l->vars[l->varCount++].value = value;
}

void an_layer_apply_preset(AN *a, Layer *l, const char *preset, u32 ms) {
    const EmotePreset *p = an_define_preset(&a->def, preset);
    if (!p) {
        an_log(a, "no E-mote preset %s", preset);
        return;
    }
    for (int i = 0; i < p->count; i++) an_layer_set_var(l, p->vars[i].name, p->vars[i].value);
    snprintf(l->motion, sizeof l->motion, "%s", preset);
    l->motionTime = ms;
    l->varSerial++;
}

static void push_vars(const vnemote_api_v1 *e, vnemote *m, const Layer *l, u32 ms) {
    float ticks = (float)ms * 60.0f / 1000.0f;
    for (int i = 0; i < l->varCount; i++) e->set_variable(m, l->vars[i].name, l->vars[i].value, ticks, 0);
}

static EmoteSlot *slot_for(AN *a, int layer, Layer *l) {
    const vnemote_api_v1 *e = api(a);
    if (!e) return NULL;
    if (!a->emotes) a->emotes = an_alloc(sizeof(struct EmoteCache));
    struct EmoteCache *c = a->emotes;
    c->tick++;
    EmoteSlot *free_slot = NULL, *oldest = NULL;
    for (int i = 0; i < MAX_MODELS; i++) {
        EmoteSlot *s = &c->slot[i];
        if (s->name[0] && s->layer == layer) {
            if (!strcmp(s->name, l->name)) {
                s->used = c->tick;
                return s->failed ? NULL : s;
            }
            slot_free(e, s);
        }
        if (!s->name[0] && !free_slot) free_slot = s;
        if (!oldest || s->used < oldest->used) oldest = s;
    }
    EmoteSlot *s = free_slot ? free_slot : oldest;
    slot_free(e, s);
    s->layer = layer;
    snprintf(s->name, sizeof s->name, "%s", l->name);
    s->used = c->tick;
    s->lastNow = a->now;
    const PackEntry *pe = an_pack_find(&a->psb, l->name);
    if (!pe && !strncmp(l->name, "emote_", 6)) {
        char *alias = an_fmt("e_%s", l->name + 6);
        pe = an_pack_find(&a->psb, alias);
        free(alias);
    }
    u8 *data = pe ? an_pack_read(&a->psb, pe) : NULL;
    char err[256] = "";
    s->model = data ? e->open(data, pe->size, EMOTE_KEY, err, sizeof err) : NULL;
    free(data);
    if (!s->model) {
        an_log(a, "can't open E-mote %s: %s", l->name, data ? err : "not in psbpack.dat");
        s->failed = true;
        return NULL;
    }
    s->varSerial = l->varSerial;
    push_vars(e, s->model, l, 0);
    e->reset(s->model);
    l->fresh = false;
    return s;
}

static inline u32 blend_px(u32 d, float r, float g, float b, float al, u32 mode) {
    float dr = (float)(d & 0xff) / 255.0f, dg = (float)(d >> 8 & 0xff) / 255.0f, db = (float)(d >> 16 & 0xff) / 255.0f;
    switch (mode) {
    case 1:
        dr += r * al;
        dg += g * al;
        db += b * al;
        break;
    case 2:
    case 5:
        dr -= r * al;
        dg -= g * al;
        db -= b * al;
        break;
    case 3:
        dr = r * dr + dr * (1 - al);
        dg = g * dg + dg * (1 - al);
        db = b * db + db * (1 - al);
        break;
    case 4:
        dr = r * (1 - dr) + dr;
        dg = g * (1 - dg) + dg;
        db = b * (1 - db) + db;
        break;
    default:
        dr = r * al + dr * (1 - al);
        dg = g * al + dg * (1 - al);
        db = b * al + db * (1 - al);
        break;
    }
    u32 R = (u32)(fminf(fmaxf(dr, 0), 1) * 255.0f + 0.5f), G = (u32)(fminf(fmaxf(dg, 0), 1) * 255.0f + 0.5f),
        B = (u32)(fminf(fmaxf(db, 0), 1) * 255.0f + 0.5f);
    return R | G << 8 | B << 16 | 0xff000000u;
}

static inline float unit(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }

static inline bool sample(const Tex *t, float u, float v, float out[4]) {
    float fx = u * (float)t->w - 0.5f, fy = v * (float)t->h - 0.5f;
    if (!(fx >= -1.0f)) fx = -1.0f;
    if (fx > (float)t->w) fx = (float)t->w;
    if (!(fy >= -1.0f)) fy = -1.0f;
    if (fy > (float)t->h) fy = (float)t->h;
    float bx = floorf(fx), by = floorf(fy);
    int x0 = (int)bx, y0 = (int)by;
    float ax = fx - bx, ay = fy - by;
    int x1 = x0 + 1, y1 = y0 + 1;
    x0 = clampi(x0, 0, t->w - 1);
    x1 = clampi(x1, 0, t->w - 1);
    y0 = clampi(y0, 0, t->h - 1);
    y1 = clampi(y1, 0, t->h - 1);
    const u8 *p00 = t->px + ((size_t)y0 * (size_t)t->w + (size_t)x0) * 4, *p10 = t->px + ((size_t)y0 * (size_t)t->w + (size_t)x1) * 4;
    const u8 *p01 = t->px + ((size_t)y1 * (size_t)t->w + (size_t)x0) * 4, *p11 = t->px + ((size_t)y1 * (size_t)t->w + (size_t)x1) * 4;
    if (!(p00[3] | p10[3] | p01[3] | p11[3])) return false;
    float w00 = (1 - ax) * (1 - ay) * (1.0f / 255.0f), w10 = ax * (1 - ay) * (1.0f / 255.0f);
    float w01 = (1 - ax) * ay * (1.0f / 255.0f), w11 = ax * ay * (1.0f / 255.0f);
    for (int c = 0; c < 4; c++) out[c] = p00[c] * w00 + p10[c] * w10 + p01[c] * w01 + p11[c] * w11;
    return true;
}

typedef struct View {
    float ox, oy, scale, alpha;
    u32 *px;
    int stride, px0, py0;
    bool premul;
} View;

static inline u32 premul_px(u32 d, float r, float g, float b, float al, u32 mode) {
    u32 dr = d & 0xff, dg = d >> 8 & 0xff, db = d >> 16 & 0xff, da = d >> 24;
    if (mode == 1) {
        dr += (u32)(unit(r * al) * 255.0f + 0.5f);
        dg += (u32)(unit(g * al) * 255.0f + 0.5f);
        db += (u32)(unit(b * al) * 255.0f + 0.5f);
        return (dr > 255 ? 255 : dr) | (dg > 255 ? 255 : dg) << 8 | (db > 255 ? 255 : db) << 16 | da << 24;
    }
    u32 A = (u32)(unit(al) * 256.0f + 0.5f), IA = 256 - A;
    u32 R = ((u32)(unit(r) * 255.0f + 0.5f) * A + dr * IA) >> 8;
    u32 G = ((u32)(unit(g) * 255.0f + 0.5f) * A + dg * IA) >> 8;
    u32 B = ((u32)(unit(b) * 255.0f + 0.5f) * A + db * IA) >> 8;
    u32 OA = (255 * A + da * IA) >> 8;
    return R | G << 8 | B << 16 | OA << 24;
}

static inline i64 round64(float v) { return (i64)(v + (v < 0.0f ? -0.5f : 0.5f)); }

static bool tri_setup(TriSetup *ts, const Tex *t, const vnemote_vertex *v, const vnemote_draw *d, const View *vw, float alpha, int x0, int y0,
                      int x1, int y1) {
    float sx[3], sy[3];
    for (int i = 0; i < 3; i++) {
        sx[i] = vw->ox + v[i].x * vw->scale;
        sy[i] = vw->oy + v[i].y * vw->scale;
    }
    float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (!(fabsf(area) >= 1e-6f) || !isfinite(area)) return false;
    float lx = floorf(fminf(sx[0], fminf(sx[1], sx[2]))), hx = ceilf(fmaxf(sx[0], fmaxf(sx[1], sx[2])));
    float ly = floorf(fminf(sy[0], fminf(sy[1], sy[2]))), hy = ceilf(fmaxf(sy[0], fmaxf(sy[1], sy[2])));
    if (hx < (float)x0 || lx > (float)x1 || hy < (float)y0 || ly > (float)y1) return false;
    int minx = lx < (float)x0 ? x0 : (int)lx, maxx = hx > (float)x1 ? x1 : (int)hx;
    int miny = ly < (float)y0 ? y0 : (int)ly, maxy = hy > (float)y1 ? y1 : (int)hy;
    ts->minx = minx;
    ts->maxx = maxx;
    ts->miny = miny;
    ts->maxy = maxy;
    float inv = 1.0f / area;
    ts->e0x = -(sy[2] - sy[1]) * inv;
    ts->e0y = (sx[2] - sx[1]) * inv;
    ts->e1x = -(sy[0] - sy[2]) * inv;
    ts->e1y = (sx[0] - sx[2]) * inv;
    const float ex[3] = {ts->e0x, ts->e1x, -(ts->e0x + ts->e1x)};
    for (int q = 0; q < 3; q++) ts->rx[q] = ex[q] != 0.0f ? 1.0f / ex[q] : 0.0f;
    float px0 = (float)minx + 0.5f, py0 = (float)miny + 0.5f;
    ts->w0r = ((sx[2] - sx[1]) * (py0 - sy[1]) - (sy[2] - sy[1]) * (px0 - sx[1])) * inv;
    ts->w1r = ((sx[0] - sx[2]) * (py0 - sy[2]) - (sy[0] - sy[2]) * (px0 - sx[2])) * inv;
    float at[3][AT_COUNT];
    for (int i = 0; i < 3; i++) {
        at[i][AT_U] = v[i].u;
        at[i][AT_V] = v[i].v;
        at[i][AT_R] = v[i].r;
        at[i][AT_G] = v[i].g;
        at[i][AT_B] = v[i].b;
        at[i][AT_A] = v[i].a * alpha;
        at[i][AT_MX] = v[i].x;
        at[i][AT_MY] = v[i].y;
    }
    for (int k = 0; k < AT_COUNT; k++) {
        float d0 = at[0][k] - at[2][k], d1 = at[1][k] - at[2][k];
        ts->base[k] = at[2][k] + d0 * ts->w0r + d1 * ts->w1r;
        ts->dx[k] = d0 * ts->e0x + d1 * ts->e1x;
        ts->dy[k] = d0 * ts->e0y + d1 * ts->e1y;
    }
    ts->flat = true;
    for (int k = AT_R; k <= AT_A; k++)
        if (at[0][k] != at[1][k] || at[0][k] != at[2][k]) ts->flat = false;
    float m = d && (d->blend & 0xf0) == 0x10 ? 2.0f : 1.0f;
    ts->kr = at[0][AT_R] * m;
    ts->kg = at[0][AT_G] * m;
    ts->kb = at[0][AT_B] * m;
    ts->ka = at[0][AT_A];
    bool clip = d && (d->clip[0] > -1e29f || d->clip[1] > -1e29f || d->clip[2] < 1e29f || d->clip[3] < 1e29f);
    float du = ts->dx[AT_U] * (float)t->w * 65536.0f, dv = ts->dx[AT_V] * (float)t->h * 65536.0f;
    ts->fast = d && ts->flat && !clip && (d->blend & 0x0f) == 0 && fabsf(du) < 1e12f && fabsf(dv) < 1e12f;
    if (ts->fast) {
        ts->du = round64(du);
        ts->dv = round64(dv);
        ts->fr = (u32)(fminf(fmaxf(ts->kr, 0.0f), 16.0f) * 65536.0f + 0.5f);
        ts->fg = (u32)(fminf(fmaxf(ts->kg, 0.0f), 16.0f) * 65536.0f + 0.5f);
        ts->fb = (u32)(fminf(fmaxf(ts->kb, 0.0f), 16.0f) * 65536.0f + 0.5f);
        ts->fa = (u32)(unit(ts->ka) * (16777216.0f / 255.0f) + 0.5f);
        ts->white = ts->fr == 65536 && ts->fg == 65536 && ts->fb == 65536;
    }
    return true;
}

static inline i64 fix16(float v) {
    v *= 65536.0f;
    if (!(v > -1e12f)) return -1000000000000ll;
    if (v > 1e12f) return 1000000000000ll;
    return round64(v);
}

static inline u32 scale40(u32 v, u32 k) { return (u32)(((u64)v * k + (1ull << 39)) >> 40); }

static inline u32 texel(const u8 *p) {
    u32 c;
    memcpy(&c, p, sizeof c);
    return c;
}

static void span_fast(const TriSetup *ts, const Tex *t, u32 *out, int n, i64 fu, i64 fv, bool premul) {
    int tw = t->w, th = t->h;
    size_t pitch = (size_t)tw * 4;
    i64 du = ts->du, dv = ts->dv;
    u32 fa = ts->fa, fr = ts->fr, fg = ts->fg, fb = ts->fb;
    bool white = ts->white, solid = white && fa >= 65793;
    i64 xa = fu >> 16, xb = (fu + du * (n - 1)) >> 16, ya = fv >> 16, yb = (fv + dv * (n - 1)) >> 16;
    bool inside = xa >= 0 && xb >= 0 && xa < tw - 1 && xb < tw - 1 && ya >= 0 && yb >= 0 && ya < th - 1 && yb < th - 1;
    for (int i = 0; i < n; i++, fu += du, fv += dv) {
        i64 xi = fu >> 16, yi = fv >> 16;
        const u8 *p00, *p10, *p01, *p11;
        if (inside) {
            p00 = t->px + (size_t)yi * pitch + (size_t)xi * 4;
            p10 = p00 + 4;
            p01 = p00 + pitch;
            p11 = p01 + 4;
        } else {
            int x0 = xi < 0 ? 0 : xi >= tw ? tw - 1 : (int)xi, x1 = xi < -1 ? 0 : xi + 1 >= tw ? tw - 1 : (int)xi + 1;
            int y0 = yi < 0 ? 0 : yi >= th ? th - 1 : (int)yi, y1 = yi < -1 ? 0 : yi + 1 >= th ? th - 1 : (int)yi + 1;
            const u8 *r0 = t->px + (size_t)y0 * pitch, *r1 = t->px + (size_t)y1 * pitch;
            p00 = r0 + (size_t)x0 * 4;
            p10 = r0 + (size_t)x1 * 4;
            p01 = r1 + (size_t)x0 * 4;
            p11 = r1 + (size_t)x1 * 4;
        }
        u32 c00 = texel(p00), c10 = texel(p10), c01 = texel(p01), c11 = texel(p11);
        if (!((c00 | c10 | c01 | c11) >> 24)) continue;
        u32 v[4];
        if (c00 == c10 && c00 == c01 && c00 == c11) {
            if (solid && c00 >= 0xff000000u) {
                out[i] = c00;
                continue;
            }
            for (int k = 0; k < 4; k++) v[k] = (u32)p00[k] << 24;
        } else {
            u32 ax = (u32)(fu >> 4) & 4095, ay = (u32)(fv >> 4) & 4095;
            u32 w11 = ax * ay, w10 = (ax << 12) - w11, w01 = (ay << 12) - w11, w00 = (1u << 24) - (ax << 12) - w01;
            for (int k = 0; k < 4; k++) v[k] = p00[k] * w00 + p10[k] * w10 + p01[k] * w01 + p11[k] * w11;
        }
        u64 al = (u64)v[3] * fa;
        if (al <= 844424930131ull) continue;
        u32 A = (u32)((al + (1ull << 39)) >> 40), r, g, b;
        if (white) {
            r = (v[0] + (1u << 23)) >> 24;
            g = (v[1] + (1u << 23)) >> 24;
            b = (v[2] + (1u << 23)) >> 24;
        } else {
            r = scale40(v[0], fr);
            g = scale40(v[1], fg);
            b = scale40(v[2], fb);
            r = r > 255 ? 255 : r;
            g = g > 255 ? 255 : g;
            b = b > 255 ? 255 : b;
        }
        u32 c = r | g << 8 | b << 16;
        if (A >= 256) {
            out[i] = c | 0xff000000u;
            continue;
        }
        u32 d = out[i], IA = 256 - A;
        u32 rb = ((c & 0xff00ffu) * A + (d & 0xff00ffu) * IA) >> 8 & 0xff00ffu;
        u32 gg = ((c & 0xff00u) * A + (d & 0xff00u) * IA) >> 8 & 0xff00u;
        u32 oa = premul ? (255 * A + (d >> 24) * IA) >> 8 : 255;
        out[i] = rb | gg | oa << 24;
    }
}

static void raster(AN *a, const View *vw, const Tex *t, const TriSetup *ts, const vnemote_draw *d, int st, u8 ref, int top, int bottom) {
    int miny = ts->miny > top ? ts->miny : top, maxy = ts->maxy < bottom ? ts->maxy : bottom;
    if (miny > maxy) return;
    int minx = ts->minx, span = ts->maxx - minx;
    const float *base = ts->base, *dx = ts->dx, *dy = ts->dy;
    bool clip = d && (d->clip[0] > -1e29f || d->clip[1] > -1e29f || d->clip[2] < 1e29f || d->clip[3] < 1e29f);
    bool mask = st == ST_INC || st == ST_DEC;
    u32 blend = d ? d->blend : 0;
    bool mod2x = (blend & 0xf0) == 0x10;
    u32 mode = blend & 0x0f;
    if (mode > 5) mode = 0;
    const float eps = -1e-4f;
    bool flat = ts->flat, fast = ts->fast && st == ST_NONE;
    float kr = ts->kr, kg = ts->kg, kb = ts->kb, ka = ts->ka;
    const float fx[3] = {ts->e0x, ts->e1x, -(ts->e0x + ts->e1x)}, *rx = ts->rx;
    for (int y = miny; y <= maxy; y++) {
        float yrow = (float)(y - ts->miny);
        float w0r = ts->w0r + ts->e0y * yrow, w1r = ts->w1r + ts->e1y * yrow, w2r = 1.0f - w0r - w1r;
        float lo = 0, hi = (float)span;
        const float f0[3] = {w0r, w1r, w2r};
        for (int q = 0; q < 3; q++) {
            if (fx[q] > 0) {
                float k = (eps - f0[q]) * rx[q];
                if (k > lo) lo = k;
            } else if (fx[q] < 0) {
                float k = (eps - f0[q]) * rx[q];
                if (k < hi) hi = k;
            } else if (f0[q] < eps) {
                lo = 1;
                hi = 0;
            }
        }
        if (!(lo <= hi)) continue;
        int k0 = (int)lo, k1 = (int)hi;
        if ((float)k0 < lo) k0++;
        while (k0 <= k1 && (f0[0] + fx[0] * (float)k0 < eps || f0[1] + fx[1] * (float)k0 < eps || f0[2] + fx[2] * (float)k0 < eps)) k0++;
        while (k1 >= k0 && (f0[0] + fx[0] * (float)k1 < eps || f0[1] + fx[1] * (float)k1 < eps || f0[2] + fx[2] * (float)k1 < eps)) k1--;
        if (k0 > k1) continue;
        u32 *row = vw->px + (size_t)(y - vw->py0) * (size_t)vw->stride;
        if (fast) {
            float u = base[AT_U] + dy[AT_U] * yrow + dx[AT_U] * (float)k0, v = base[AT_V] + dy[AT_V] * yrow + dx[AT_V] * (float)k0;
            span_fast(ts, t, row + (minx + k0 - vw->px0), k1 - k0 + 1, fix16(u * (float)t->w - 0.5f) + 8, fix16(v * (float)t->h - 0.5f) + 8, vw->premul);
            continue;
        }
        u8 *srow = a->stencil + (size_t)y * (size_t)a->W;
        float p[AT_COUNT];
        for (int k = 0; k < AT_COUNT; k++) p[k] = base[k] + dy[k] * yrow + dx[k] * (float)k0;
        for (int x = minx + k0; x <= minx + k1; x++) {
            if (x > minx + k0) {
                p[AT_U] += dx[AT_U];
                p[AT_V] += dx[AT_V];
                if (!flat)
                    for (int k = AT_R; k <= AT_A; k++) p[k] += dx[k];
                if (clip) {
                    p[AT_MX] += dx[AT_MX];
                    p[AT_MY] += dx[AT_MY];
                }
            }
            if (st != ST_NONE && srow[x] != ref) continue;
            if (clip && (p[AT_MX] < d->clip[0] || p[AT_MY] < d->clip[1] || p[AT_MX] > d->clip[2] || p[AT_MY] > d->clip[3])) continue;
            float c[4];
            if (!sample(t, p[AT_U], p[AT_V], c)) continue;
            float al = c[3] * (flat ? ka : p[AT_A]);
            if (al <= 0.003f) continue;
            if (mask) {
                srow[x] = (u8)(st == ST_INC ? ref + 1 : ref - 1);
                continue;
            }
            float r, g, b;
            if (flat) {
                r = c[0] * kr;
                g = c[1] * kg;
                b = c[2] * kb;
            } else {
                float m = mod2x ? 2.0f : 1.0f;
                r = c[0] * p[AT_R] * m;
                g = c[1] * p[AT_G] * m;
                b = c[2] * p[AT_B] * m;
            }
            if (mod2x) {
                r = r > 1 ? 1 : r;
                g = g > 1 ? 1 : g;
                b = b > 1 ? 1 : b;
            }
            u32 *out = &row[x - vw->px0];
            if (vw->premul) {
                *out = premul_px(*out, r, g, b, al, mode);
                continue;
            }
            if (mode == 0) {
                u32 dd = *out;
                u32 A = (u32)(unit(al) * 256.0f + 0.5f), IA = 256 - A;
                u32 R = ((u32)(unit(r) * 255.0f + 0.5f) * A + (dd & 0xff) * IA) >> 8;
                u32 G = ((u32)(unit(g) * 255.0f + 0.5f) * A + (dd >> 8 & 0xff) * IA) >> 8;
                u32 B = ((u32)(unit(b) * 255.0f + 0.5f) * A + (dd >> 16 & 0xff) * IA) >> 8;
                *out = R | G << 8 | B << 16 | 0xff000000u;
                continue;
            }
            if (mode == 3 || mode == 4) {
                r *= al;
                g *= al;
                b *= al;
            } else if (mode == 5) {
                r = 1 - r;
                g = 1 - g;
                b = 1 - b;
            }
            *out = blend_px(*out, r, g, b, al, mode);
        }
    }
}

static void build_job(void *ctx, int i) {
    EmoteSlot *s = ((EmoteSlot **)ctx)[i];
    const vnemote_api_v1 *e = api(NULL);
    e->set_detail(s->model, s->scale);
    e->progress(s->model, s->ticks);
    e->build(s->model);
    int nv = 0;
    s->draws = e->draws(s->model, &s->drawCount);
    s->verts = e->vertices(s->model, &nv);
    s->stencils = e->stencils(s->model, &s->stencilCount);
    if (s->drawCount > s->texCap) {
        s->texCap = s->drawCount;
        s->tex = realloc(s->tex, sizeof(Tex) * (size_t)s->texCap);
    }
    if (s->stencilCount > s->stencilTexCap) {
        s->stencilTexCap = s->stencilCount;
        s->stencilTex = realloc(s->stencilTex, sizeof(Tex) * (size_t)s->stencilTexCap);
    }
    for (int k = 0; k < s->drawCount; k++) {
        Tex *t = &s->tex[k];
        t->px = e->texture(s->model, s->draws[k].texture, &t->w, &t->h);
        if (t->w <= 0 || t->h <= 0) t->px = NULL;
    }
    for (int k = 0; k < s->stencilCount; k++) {
        Tex *t = &s->stencilTex[k];
        t->px = s->stencils[k].phase == VNEMOTE_STENCIL_NEXT ? NULL : e->texture(s->model, s->stencils[k].texture, &t->w, &t->h);
        if (t->w <= 0 || t->h <= 0) t->px = NULL;
    }
    s->plain = true;
    for (int k = 0; k < s->drawCount; k++)
        if ((s->draws[k].blend & 0x0f) > 1) s->plain = false;
    u64 h = 1469598103934665603ull;
    const u32 *w = (const u32 *)s->verts;
    for (size_t q = 0; q < (size_t)nv * sizeof(vnemote_vertex) / 4; q++) h = (h ^ w[q]) * 1099511628211ull;
    for (int k = 0; k < s->drawCount; k++) h = (h ^ s->draws[k].texture ^ (u64)s->draws[k].first << 20 ^ (u64)s->draws[k].count << 40) * 1099511628211ull;
    s->sameBuilds = h == s->hash ? s->sameBuilds + 1 : 0;
    if (h != s->hash) s->buildSerial++;
    s->hash = h;
    s->built = true;
}

static float layer_var(const Layer *l, const char *name) {
    for (int i = 0; i < l->varCount; i++)
        if (!strcmp(l->vars[i].name, name)) return l->vars[i].value;
    return 0;
}

static float idle_random(EmoteSlot *s) {
    s->seed = s->seed * 1664525u + 1013904223u;
    return (float)(s->seed >> 8) / 16777216.0f;
}

static bool idle_owned(const IdleTrack *t, const char *name) {
    if (!t || !t->motion) return false;
    for (int i = 0; i < t->motion->count && i < IDLE_VARS; i++)
        if (!strcmp(t->motion->vars[i].name, name)) return true;
    return false;
}

static void idle_track(AN *a, const vnemote_api_v1 *e, EmoteSlot *s, Layer *l, IdleTrack *t, const IdleMotion *m,
                       const IdleTrack *over, bool run) {
    if (t->motion != m) {
        memset(t, 0, sizeof *t);
        t->motion = m;
    }
    if (!m) return;
    if (!run) {
        if (t->running) {
            t->running = false;
            t->held = true;
        }
    } else if (!t->running || a->now - t->start >= t->length) {
        t->high = !t->high;
        for (int i = 0; i < m->count && i < IDLE_VARS; i++) {
            float lo = m->vars[i].lo, hi = m->vars[i].hi, mid = (lo + hi) * 0.5f;
            t->from[i] = t->running || t->held ? t->now[i] : layer_var(l, m->vars[i].name);
            t->to[i] = t->high ? mid + (hi - mid) * idle_random(s) : lo + (mid - lo) * idle_random(s);
        }
        t->start = a->now;
        t->length = IDLE_STEP_MIN + (u32)((float)(IDLE_STEP_MAX - IDLE_STEP_MIN) * idle_random(s));
        t->running = true;
        t->held = false;
    }
    if (!t->running && !t->held) return;
    float k = t->running ? fminf((float)(a->now - t->start) / (float)t->length, 1.0f) : 1.0f;
    for (int i = 0; i < m->count && i < IDLE_VARS; i++) {
        if (t->running) t->now[i] = t->from[i] + (t->to[i] - t->from[i]) * k;
        if (over && over->running && idle_owned(over, m->vars[i].name)) continue;
        if (!strcmp(m->name, IDLE_LONG) && !strcmp(m->vars[i].name, IDLE_LONG_FIXED)) continue;
        e->set_variable(s->model, m->vars[i].name, t->now[i], 0, 0);
    }
}

static void idle_step(AN *a, const vnemote_api_v1 *e, EmoteSlot *s, Layer *l, int layer) {
    if (!s->seed) s->seed = 0x9e3779b9u ^ (u32)layer * 2654435761u;
    const IdleMotion *base = an_define_idle(&a->def, l->idle[0] ? l->idle : IDLE_DEFAULT);
    const IdleMotion *wide = an_define_idle(&a->def, IDLE_LONG);
    idle_track(a, e, s, l, &s->idle[1], wide == base ? NULL : wide, NULL, a->now - a->lastInput >= IDLE_LONG_AFTER);
    idle_track(a, e, s, l, &s->idle[0], base, &s->idle[1], true);
}

void an_emote_prepare(AN *a) {
    const vnemote_api_v1 *e = api(a);
    if (!e) return;
    EmoteSlot *jobs[MAX_MODELS];
    int n = 0;
    for (int i = 0; i < AN_LAYERS && n < MAX_MODELS; i++) {
        Layer *l = &a->scene.layer[i];
        if (l->kind != LK_EMOTE) continue;
        EmoteSlot *s = slot_for(a, i, l);
        if (!s) continue;
        if (l->fresh || s->varSerial != l->varSerial) {
            s->varSerial = l->varSerial;
            push_vars(e, s->model, l, l->fresh ? 0 : l->motionTime);
            if (l->fresh) {
                e->reset(s->model);
                memset(s->idle, 0, sizeof s->idle);
            }
            l->fresh = false;
        }
        idle_step(a, e, s, l, i);
        float ticks = (float)(a->now - s->lastNow) * 60.0f / 1000.0f;
        s->lastNow = a->now;
        s->ticks = ticks > 6 ? 6 : ticks;
        int ls = an_layer_scale(a, l);
        s->scale = (ls > 0 ? (float)ls / 1000.0f : 1.0f) * a->emoteScale;
        jobs[n++] = s;
    }
    an_parallel(a, n, build_job, jobs);
}

typedef struct RasterJob {
    AN *a;
    EmoteSlot *s;
    u32 *fb;
    View view;
    int left, right, top, bottom;
    int bands;
} RasterJob;

static int floor_clamp(float v, int lo, int hi) {
    if (!(v > (float)lo)) return lo;
    return v >= (float)hi ? hi : (int)floorf(v);
}

static int ceil_clamp(float v, int lo, int hi) {
    if (!(v > (float)lo)) return lo;
    return v >= (float)hi ? hi : (int)ceilf(v);
}

static void setup_draws(EmoteSlot *s, const RasterJob *j) {
    int triNeed = 0, maskNeed = 0;
    for (int i = 0; i < s->drawCount; i++) {
        const vnemote_draw *d = &s->draws[i];
        triNeed += (int)(d->count / 3);
        for (u32 k = d->stencil_first; k < d->stencil_first + d->stencil_count && (int)k < s->stencilCount; k++, maskNeed++)
            triNeed += (int)(s->stencils[k].count / 3);
    }
    if (triNeed > s->triCap) {
        s->triCap = triNeed;
        s->tris = an_realloc(s->tris, sizeof(TriSetup) * (size_t)s->triCap);
    }
    if (maskNeed > s->maskCap) {
        s->maskCap = maskNeed;
        s->masks = an_realloc(s->masks, sizeof(MaskSetup) * (size_t)s->maskCap);
    }
    if (s->drawCount > s->drawSetupCap) {
        s->drawSetupCap = s->drawCount;
        s->drawSetup = an_realloc(s->drawSetup, sizeof(DrawSetup) * (size_t)s->drawSetupCap);
    }
    const View *vw = &j->view;
    int nt = 0, nm = 0;
    for (int i = 0; i < s->drawCount; i++) {
        const vnemote_draw *d = &s->draws[i];
        const Tex *t = &s->tex[i];
        DrawSetup *ds = &s->drawSetup[i];
        *ds = (DrawSetup){.tri = nt, .mask = nm};
        if ((d->pass != VNEMOTE_PASS_NORMAL && d->pass != VNEMOTE_PASS_FILTERED) || !t->px) continue;
        int x0 = j->left, y0 = j->top, x1 = j->right, y1 = j->bottom;
        if (d->stencil_count) {
            float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
            for (u32 k = 0; k < d->count; k++) {
                const vnemote_vertex *p = s->verts + d->first + k;
                float px = vw->ox + p->x * vw->scale, py = vw->oy + p->y * vw->scale;
                bx0 = fminf(bx0, px);
                by0 = fminf(by0, py);
                bx1 = fmaxf(bx1, px);
                by1 = fmaxf(by1, py);
            }
            if (!(ceilf(by1) >= (float)y0 && floorf(by0) <= (float)y1 && ceilf(bx1) >= (float)x0 && floorf(bx0) <= (float)x1)) continue;
            int cx0 = floor_clamp(bx0, x0, x1), cy0 = floor_clamp(by0, y0, y1);
            x1 = ceil_clamp(bx1, x0, x1);
            y1 = ceil_clamp(by1, y0, y1);
            x0 = cx0;
            y0 = cy0;
        }
        for (u32 k = 0; k + 2 < d->count; k += 3) nt += tri_setup(&s->tris[nt], t, s->verts + d->first + k, d, vw, vw->alpha, x0, y0, x1, y1);
        ds->tris = nt - ds->tri;
        if (!ds->tris) continue;
        ds->on = true;
        ds->x0 = x0;
        ds->x1 = x1;
        ds->y0 = y0;
        ds->y1 = y1;
        if (!d->stencil_count) {
            ds->y0 = y1;
            ds->y1 = y0;
            for (int k = ds->tri; k < nt; k++) {
                if (s->tris[k].miny < ds->y0) ds->y0 = s->tris[k].miny;
                if (s->tris[k].maxy > ds->y1) ds->y1 = s->tris[k].maxy;
            }
            continue;
        }
        for (u32 k = d->stencil_first; k < d->stencil_first + d->stencil_count && (int)k < s->stencilCount; k++) {
            MaskSetup *ms = &s->masks[nm++];
            *ms = (MaskSetup){.tri = nt};
            const vnemote_stencil *m = &s->stencils[k];
            const Tex *mt = &s->stencilTex[k];
            if (m->phase == VNEMOTE_STENCIL_NEXT || !mt->px) continue;
            for (u32 q = 0; q + 2 < m->count; q += 3) nt += tri_setup(&s->tris[nt], mt, s->verts + m->first + q, NULL, vw, 1.0f, x0, y0, x1, y1);
            ms->tris = nt - ms->tri;
        }
    }
}

static void raster_band(void *ctx, int band) {
    const RasterJob *j = ctx;
    AN *a = j->a;
    const EmoteSlot *s = j->s;
    int rows = j->bottom - j->top + 1;
    int top = j->top + rows * band / j->bands, bottom = j->top + rows * (band + 1) / j->bands - 1;
    if (bottom < top) return;
    const View *vw = &j->view;
    for (int i = 0; i < s->drawCount; i++) {
        const DrawSetup *ds = &s->drawSetup[i];
        if (!ds->on || ds->y1 < top || ds->y0 > bottom) continue;
        const vnemote_draw *d = &s->draws[i];
        const Tex *t = &s->tex[i];
        const TriSetup *tris = s->tris + ds->tri;
        if (!d->stencil_count) {
            for (int k = 0; k < ds->tris; k++) raster(a, vw, t, &tris[k], d, ST_NONE, 0, top, bottom);
            continue;
        }
        int y0 = ds->y0 > top ? ds->y0 : top, y1 = ds->y1 < bottom ? ds->y1 : bottom;
        for (int y = y0; y <= y1; y++) memset(a->stencil + (size_t)y * (size_t)a->W + (size_t)ds->x0, (int)d->stencil_initial, (size_t)(ds->x1 - ds->x0 + 1));
        u8 ref = (u8)d->stencil_initial;
        const MaskSetup *ms = s->masks + ds->mask;
        for (u32 k = d->stencil_first; k < d->stencil_first + d->stencil_count && (int)k < s->stencilCount; k++, ms++) {
            const vnemote_stencil *m = &s->stencils[k];
            if (m->phase == VNEMOTE_STENCIL_NEXT) {
                ref++;
                continue;
            }
            int op = m->phase == VNEMOTE_STENCIL_INNER ? ST_INC : ST_DEC;
            u8 r = m->phase == VNEMOTE_STENCIL_INNER ? ref : (u8)d->stencil_final;
            for (int q = 0; q < ms->tris; q++) raster(a, vw, &s->stencilTex[k], &s->tris[ms->tri + q], NULL, op, r, top, bottom);
        }
        for (int k = 0; k < ds->tris; k++) raster(a, vw, t, &tris[k], d, ST_TEST, (u8)d->stencil_final, top, bottom);
    }
}

static void composite_band(void *ctx, int band) {
    const RasterJob *j = ctx;
    AN *a = j->a;
    const EmoteSlot *s = j->s;
    int top = s->cacheH * band / j->bands, bottom = s->cacheH * (band + 1) / j->bands;
    for (int y = top; y < bottom; y++) {
        const u32 *src = s->cache + (size_t)y * (size_t)s->cacheW;
        u32 *dst = j->fb + (size_t)(s->cacheY + y) * (size_t)a->W + (size_t)s->cacheX;
        for (int x = 0; x < s->cacheW; x++) {
            u32 c = src[x], sa = c >> 24;
            if (!sa && !(c & 0xffffffu)) continue;
            if (sa == 255) {
                dst[x] = c;
                continue;
            }
            u32 d = dst[x], ia = 255 - sa;
            u32 r = (c & 0xff) + ((d & 0xff) * ia + 127) / 255, g = (c >> 8 & 0xff) + ((d >> 8 & 0xff) * ia + 127) / 255;
            u32 b = (c >> 16 & 0xff) + ((d >> 16 & 0xff) * ia + 127) / 255;
            dst[x] = (r > 255 ? 255 : r) | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b) << 16 | 0xff000000u;
        }
    }
}

static bool cache_bounds(AN *a, const EmoteSlot *s, const View *vw, int *x0, int *y0, int *x1, int *y1) {
    float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
    for (int i = 0; i < s->drawCount; i++) {
        const vnemote_draw *d = &s->draws[i];
        if (d->pass != VNEMOTE_PASS_NORMAL && d->pass != VNEMOTE_PASS_FILTERED) continue;
        for (u32 k = 0; k < d->count; k++) {
            const vnemote_vertex *p = s->verts + d->first + k;
            bx0 = fminf(bx0, p->x);
            by0 = fminf(by0, p->y);
            bx1 = fmaxf(bx1, p->x);
            by1 = fmaxf(by1, p->y);
        }
    }
    *x0 = clampi((int)floorf(vw->ox + bx0 * vw->scale) - 1, 0, a->W - 1);
    *y0 = clampi((int)floorf(vw->oy + by0 * vw->scale) - 1, 0, a->H - 1);
    *x1 = clampi((int)ceilf(vw->ox + bx1 * vw->scale) + 1, 0, a->W - 1);
    *y1 = clampi((int)ceilf(vw->oy + by1 * vw->scale) + 1, 0, a->H - 1);
    return bx0 <= bx1 && *x0 <= *x1 && *y0 <= *y1;
}

void an_emote_draw(AN *a, u32 *fb, int layer, Layer *l, int x, int y, int alpha) {
    struct EmoteCache *c = a->emotes;
    if (!c) return;
    EmoteSlot *s = NULL;
    for (int i = 0; i < MAX_MODELS && !s; i++)
        if (c->slot[i].built && c->slot[i].layer == layer && !strcmp(c->slot[i].name, l->name)) s = &c->slot[i];
    if (!s) return;
    float charScale = an_define_char_scale(&a->def, l->name);
    int baseX = a->slotX[layer] ? a->slotX[layer] : a->W / 2;
    RasterJob j = {.a = a, .s = s, .fb = fb, .right = a->W - 1, .bottom = a->H - 1};
    j.view = (View){(float)(baseX + x), (float)(a->H / 2 + a->slotY[layer] + y) + CHAR_DROP * charScale, s->scale, (float)alpha / 255.0f, fb, a->W, 0, 0, false};
    if (!a->stencil) a->stencil = an_alloc((size_t)a->W * (size_t)a->H);
    j.bands = an_pool_size(a) * 2;
    View *v = &j.view;
    bool moving = s->viewOx != v->ox || s->viewOy != v->oy || s->viewScale != v->scale;
    s->viewOx = v->ox;
    s->viewOy = v->oy;
    s->viewScale = v->scale;
    if (!s->sameBuilds || !s->plain || alpha < 255 || moving) {
        s->cacheValid = false;
        setup_draws(s, &j);
        an_parallel(a, j.bands, raster_band, &j);
        return;
    }
    if (!s->cacheValid || s->cacheSerial != s->buildSerial || s->cacheOx != v->ox || s->cacheOy != v->oy || s->cacheScale != v->scale) {
        int x0, y0, x1, y1;
        if (!cache_bounds(a, s, v, &x0, &y0, &x1, &y1)) return;
        s->cacheX = x0;
        s->cacheY = y0;
        s->cacheW = x1 - x0 + 1;
        s->cacheH = y1 - y0 + 1;
        size_t need = (size_t)s->cacheW * (size_t)s->cacheH;
        if (need > s->cacheCap) {
            free(s->cache);
            s->cache = an_alloc(need * sizeof(u32));
            s->cacheCap = need;
        }
        memset(s->cache, 0, need * sizeof(u32));
        v->px = s->cache;
        v->stride = s->cacheW;
        v->px0 = x0;
        v->py0 = y0;
        v->premul = true;
        j.left = x0;
        j.right = x1;
        j.top = y0;
        j.bottom = y1;
        setup_draws(s, &j);
        an_parallel(a, j.bands, raster_band, &j);
        s->cacheValid = true;
        s->cacheSerial = s->buildSerial;
        s->cacheOx = v->ox;
        s->cacheOy = v->oy;
        s->cacheScale = v->scale;
    }
    an_parallel(a, j.bands, composite_band, &j);
}
