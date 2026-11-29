#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace wolf {

namespace {

inline uint8_t clamp8(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

inline int div255(int v) { return (v + 1 + (v >> 8)) >> 8; }

// Blends one source colour (already multiplied by the colour options) with coverage `a` (0 to 255) into dst.
template <Blend B, bool Wide>
struct Mode {
    static constexpr bool wide = Wide;

    static int over255(int v) {
        if constexpr (Wide) return int(uint32_t(v) / 255u);
        else return div255(v);
    }

    static uint8_t mixed(int v) {
        if constexpr (Wide) return clamp8(v);
        else return uint8_t(v);
    }

    static void put(uint8_t *d, int r, int g, int b, int a) {
        if (a <= 0) return;
        if constexpr (B == Blend::Normal) {
            if (a >= 255) {
                d[0] = clamp8(r);
                d[1] = clamp8(g);
                d[2] = clamp8(b);
                d[3] = 255;
            } else if (d[3] == 255) {
                int inv = 255 - a;
                d[0] = mixed(over255(r * a + d[0] * inv));
                d[1] = mixed(over255(g * a + d[1] * inv));
                d[2] = mixed(over255(b * a + d[2] * inv));
            } else {
                int inv = 255 - a;
                int da = d[3];
                int outA = a + div255(da * inv);
                if (outA <= 0) return;
                // Straight alpha: weight the destination by its own alpha.
                d[0] = clamp8((r * a + d[0] * da * inv / 255) / outA);
                d[1] = clamp8((g * a + d[1] * da * inv / 255) / outA);
                d[2] = clamp8((b * a + d[2] * da * inv / 255) / outA);
                d[3] = clamp8(outA);
            }
        } else if constexpr (B == Blend::Add) {
            d[0] = clamp8(d[0] + over255(r * a));
            d[1] = clamp8(d[1] + over255(g * a));
            d[2] = clamp8(d[2] + over255(b * a));
        } else if constexpr (B == Blend::Subtract) {
            d[0] = clamp8(d[0] - over255(r * a));
            d[1] = clamp8(d[1] - over255(g * a));
            d[2] = clamp8(d[2] - over255(b * a));
        } else if (a >= 255) {
            d[0] = uint8_t(div255(d[0] * std::min(r, 255)));
            d[1] = uint8_t(div255(d[1] * std::min(g, 255)));
            d[2] = uint8_t(div255(d[2] * std::min(b, 255)));
        } else {
            d[0] = uint8_t(uint32_t(d[0] * (255 * 255 - a * (255 - std::min(r, 255)))) / (255u * 255u));
            d[1] = uint8_t(uint32_t(d[1] * (255 * 255 - a * (255 - std::min(g, 255)))) / (255u * 255u));
            d[2] = uint8_t(uint32_t(d[2] * (255 * 255 - a * (255 - std::min(b, 255)))) / (255u * 255u));
        }
    }
};

template <class Loop>
inline void withMode(Blend blend, bool wide, Loop loop) {
    switch (blend) {
        case Blend::Normal: wide ? loop(Mode<Blend::Normal, true>{}) : loop(Mode<Blend::Normal, false>{}); break;
        case Blend::Add: wide ? loop(Mode<Blend::Add, true>{}) : loop(Mode<Blend::Add, false>{}); break;
        case Blend::Subtract: wide ? loop(Mode<Blend::Subtract, true>{}) : loop(Mode<Blend::Subtract, false>{}); break;
        case Blend::Multiply: wide ? loop(Mode<Blend::Multiply, true>{}) : loop(Mode<Blend::Multiply, false>{}); break;
    }
}

struct Mix {
    int opacity, r, g, b;
};

template <class M>
inline void putTinted(M, uint8_t *d, const uint8_t *p, const Mix &t) {
    int r = p[0], g = p[1], b = p[2];
    if constexpr (M::wide) {
        r = r * t.r >> 8;
        g = g * t.g >> 8;
        b = b * t.b >> 8;
    }
    M::put(d, r, g, b, div255(p[3] * t.opacity));
}

struct Straight {
    const uint8_t *operator()(const uint8_t *row, int i) const { return row + i * 4; }
};

struct Mapped {
    const int *columns;
    const uint8_t *operator()(const uint8_t *row, int i) const { return row + columns[i]; }
};

template <class M, class At>
inline void blendRow(M mode, uint8_t *d, const uint8_t *row, int n, At at, const Mix &t) {
    for (int i = 0; i < n; i++, d += 4) {
        const uint8_t *p = at(row, i);
        if (p[3]) putTinted(mode, d, p, t);
    }
}

inline void copyRow(uint8_t *d, const uint8_t *row, int n, Mapped at) {
    for (int i = 0; i < n; i++, d += 4) {
        const uint8_t *p = at(row, i);
        int a = p[3];
        if (a == 255) std::memcpy(d, p, 4);
        else if (a) Mode<Blend::Normal, false>::put(d, p[0], p[1], p[2], a);
    }
}

inline void copySpans(uint8_t *d, const uint8_t *s, int n) {
    for (int i = 0; i < n;) {
        int a = s[i * 4 + 3];
        if (a == 255) {
            int end = i + 1;
            while (end < n && s[end * 4 + 3] == 255) end++;
            std::memcpy(d + i * 4, s + i * 4, size_t(end - i) * 4);
            i = end;
            continue;
        }
        if (a) Mode<Blend::Normal, false>::put(d + i * 4, s[i * 4], s[i * 4 + 1], s[i * 4 + 2], a);
        i++;
    }
}

}  // namespace

void Canvas::clear(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (t_.empty()) return;
    uint8_t *first = t_.row(0);
    const uint8_t pixel[4] = {r, g, b, a};
    for (int x = 0; x < t_.w; x++) std::memcpy(first + x * 4, pixel, 4);
    for (int y = 1; y < t_.h; y++) std::memcpy(t_.row(y), first, size_t(t_.w) * 4);
}

void Canvas::draw(const Bitmap &src, RectI from, RectF to, const DrawOptions &o) {
    if (src.empty() || to.w <= 0 || to.h <= 0 || o.opacity <= 0) return;
    from.x = std::clamp(from.x, 0, src.w);
    from.y = std::clamp(from.y, 0, src.h);
    from.w = std::clamp(from.w, 0, src.w - from.x);
    from.h = std::clamp(from.h, 0, src.h - from.y);
    if (from.w <= 0 || from.h <= 0) return;

    const int opacity = int(std::lround(std::clamp(o.opacity, 0.0f, 1.0f) * 255));
    const int mr = int(std::lround(std::clamp(o.r, 0.0f, 2.0f) * 256));
    const int mg = int(std::lround(std::clamp(o.g, 0.0f, 2.0f) * 256));
    const int mb = int(std::lround(std::clamp(o.b, 0.0f, 2.0f) * 256));
    const bool plainColour = mr == 256 && mg == 256 && mb == 256;
    const double sx = from.w / double(to.w), sy = from.h / double(to.h);

    const bool wide = !plainColour;
    const Mix mix{opacity, mr, mg, mb};

    // Most drawing is unrotated and nearest-neighbour: tiles, characters, pictures. That path maps each destination
    // column and row to a source one once, and copies opaque pixels without blending.
    if (std::fmod(std::abs(o.angle), 360.0) <= 1e-6 && !o.smooth) {
        int x0 = std::max(0, int(std::ceil(to.x - 0.5f))), x1 = std::min(t_.w, int(std::ceil(to.x + to.w - 0.5f)));
        int y0 = std::max(0, int(std::ceil(to.y - 0.5f))), y1 = std::min(t_.h, int(std::ceil(to.y + to.h - 0.5f)));
        if (x0 >= x1 || y0 >= y1) return;
        const int n = x1 - x0;
        const bool plain = opacity == 255 && plainColour && o.blend == Blend::Normal;
        auto column = [&](int x) { return int((x + 0.5 - to.x) * sx); };
        auto line = [&](int y) { return int((y + 0.5 - to.y) * sy); };

        if (!o.flipX && !o.flipY && sx == 1.0 && sy == 1.0) {
            int u0 = column(x0), u1 = column(x1 - 1), v0 = line(y0), v1 = line(y1 - 1);
            if (u0 >= 0 && u1 < from.w && u1 - u0 == n - 1 && v0 >= 0 && v1 < from.h && v1 - v0 == y1 - y0 - 1) {
                auto rows = [&](auto &&row) {
                    for (int y = y0; y < y1; y++)
                        row(t_.row(y) + x0 * 4, src.row(from.y + v0 + y - y0) + (from.x + u0) * 4);
                };
                if (plain) {
                    rows([&](uint8_t *d, const uint8_t *s) { copySpans(d, s, n); });
                } else {
                    withMode(o.blend, wide, [&](auto mode) {
                        rows([&](uint8_t *d, const uint8_t *s) { blendRow(mode, d, s, n, Straight{}, mix); });
                    });
                }
                return;
            }
        }

        thread_local std::vector<int> columns;
        columns.resize(size_t(n));
        for (int x = x0; x < x1; x++) {
            int u = std::min(from.w - 1, std::max(0, column(x)));
            columns[x - x0] = (from.x + (o.flipX ? from.w - 1 - u : u)) * 4;
        }
        const Mapped at{columns.data()};
        auto rows = [&](auto &&row) {
            for (int y = y0; y < y1; y++) {
                int v = std::min(from.h - 1, std::max(0, line(y)));
                if (o.flipY) v = from.h - 1 - v;
                row(t_.row(y) + x0 * 4, src.row(from.y + v));
            }
        };
        if (plain) {
            rows([&](uint8_t *d, const uint8_t *s) { copyRow(d, s, n, at); });
        } else {
            withMode(o.blend, wide, [&](auto mode) {
                rows([&](uint8_t *d, const uint8_t *s) { blendRow(mode, d, s, n, at, mix); });
            });
        }
        return;
    }

    // The destination pixels to visit: the rectangle, or the bounding box of the rotated rectangle.
    double cx = to.x + to.w / 2.0, cy = to.y + to.h / 2.0;
    double rad = o.angle * M_PI / 180.0, cs = std::cos(rad), sn = std::sin(rad);
    bool rotated = std::fmod(std::abs(o.angle), 360.0) > 1e-6;
    double minX = to.x, minY = to.y, maxX = to.x + to.w, maxY = to.y + to.h;
    if (rotated) {
        double hw = to.w / 2.0, hh = to.h / 2.0;
        double ex = std::abs(hw * cs) + std::abs(hh * sn), ey = std::abs(hw * sn) + std::abs(hh * cs);
        minX = cx - ex;
        maxX = cx + ex;
        minY = cy - ey;
        maxY = cy + ey;
    }
    int x0 = std::max(0, int(std::floor(minX))), x1 = std::min(t_.w, int(std::ceil(maxX)));
    int y0 = std::max(0, int(std::floor(minY))), y1 = std::min(t_.h, int(std::ceil(maxY)));
    if (x0 >= x1 || y0 >= y1) return;

    thread_local std::vector<double> acrossX, acrossY;
    acrossX.resize(size_t(x1 - x0));
    acrossY.resize(size_t(x1 - x0));
    for (int x = x0; x < x1; x++) {
        double px = x + 0.5;
        if (rotated) {
            double dx = px - cx;
            acrossX[x - x0] = cx + dx * cs;
            acrossY[x - x0] = cy - dx * sn;
        } else {
            acrossX[x - x0] = px;
            acrossY[x - x0] = 0;
        }
    }

    withMode(o.blend, wide, [&](auto mode) {
        for (int y = y0; y < y1; y++) {
            uint8_t *d = t_.row(y) + x0 * 4;
            double py = y + 0.5, downX = 0, downY = py;
            if (rotated) {
                double dy = py - cy;
                downX = dy * sn;
                downY = dy * cs;
            }
            for (int x = x0; x < x1; x++, d += 4) {
                double u = (acrossX[x - x0] + downX - to.x) * sx, v = (acrossY[x - x0] + downY - to.y) * sy;
                if (u < 0 || v < 0 || u >= from.w || v >= from.h) continue;
                if (o.flipX) u = from.w - u;
                if (o.flipY) v = from.h - v;
                u = std::min(u, from.w - 0.001);
                v = std::min(v, from.h - 0.001);
                if (!o.smooth) {
                    putTinted(mode, d, src.row(from.y + int(v)) + (from.x + int(u)) * 4, mix);
                    continue;
                }
                double fu = std::max(0.0, u - 0.5), fv = std::max(0.0, v - 0.5);
                int iu = std::min(int(fu), from.w - 1), iv = std::min(int(fv), from.h - 1);
                int iu1 = std::min(iu + 1, from.w - 1), iv1 = std::min(iv + 1, from.h - 1);
                double wu = fu - iu, wv = fv - iv;
                const uint8_t *p00 = src.row(from.y + iv) + (from.x + iu) * 4;
                const uint8_t *p10 = src.row(from.y + iv) + (from.x + iu1) * 4;
                const uint8_t *p01 = src.row(from.y + iv1) + (from.x + iu) * 4;
                const uint8_t *p11 = src.row(from.y + iv1) + (from.x + iu1) * 4;
                double w00 = (1 - wu) * (1 - wv) * p00[3], w10 = wu * (1 - wv) * p10[3];
                double w01 = (1 - wu) * wv * p01[3], w11 = wu * wv * p11[3];
                double wa = w00 + w10 + w01 + w11;
                if (wa <= 0) continue;
                const uint8_t mixed[4] = {uint8_t(int((p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11) / wa)),
                                          uint8_t(int((p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11) / wa)),
                                          uint8_t(int((p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11) / wa)),
                                          uint8_t(int(wa + 0.5))};
                putTinted(mode, d, mixed, mix);
            }
        }
    });
}

void Canvas::drawQuad(const Bitmap &src, RectI from, const std::array<float, 8> &c, const DrawOptions &o) {
    if (src.empty() || o.opacity <= 0) return;
    from.x = std::clamp(from.x, 0, src.w);
    from.y = std::clamp(from.y, 0, src.h);
    from.w = std::clamp(from.w, 0, src.w - from.x);
    from.h = std::clamp(from.h, 0, src.h - from.y);
    if (from.w <= 0 || from.h <= 0) return;
    const int opacity = int(std::lround(std::clamp(o.opacity, 0.0f, 1.0f) * 255));
    const int mr = int(std::lround(std::clamp(o.r, 0.0f, 2.0f) * 256));
    const int mg = int(std::lround(std::clamp(o.g, 0.0f, 2.0f) * 256));
    const int mb = int(std::lround(std::clamp(o.b, 0.0f, 2.0f) * 256));
    const Mix mix{opacity, mr, mg, mb};
    struct Point { double x, y, u, v; };
    const Point tl{c[0], c[1], 0, 0}, tr{c[2], c[3], 1, 0}, bl{c[4], c[5], 0, 1}, br{c[6], c[7], 1, 1};
    auto triangle = [&](auto mode, const Point &a, const Point &b, const Point &d) {
        double area = (b.x - a.x) * (d.y - a.y) - (d.x - a.x) * (b.y - a.y);
        if (std::abs(area) < 1e-9) return;
        int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, d.x})))), x1 = std::min(t_.w, int(std::ceil(std::max({a.x, b.x, d.x}))));
        int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, d.y})))), y1 = std::min(t_.h, int(std::ceil(std::max({a.y, b.y, d.y}))));
        const double downB = d.y - a.y, downD = b.y - a.y;
        for (int y = y0; y < y1; y++) {
            uint8_t *dst = t_.row(y) + x0 * 4;
            const double ey = y + 0.5 - a.y;
            const double rowB = (d.x - a.x) * ey, rowD = (b.x - a.x) * ey;
            for (int x = x0; x < x1; x++, dst += 4) {
                double ex = x + 0.5 - a.x;
                double wb = (ex * downB - rowB) / area;
                double wd = (rowD - ex * downD) / area;
                double wa = 1 - wb - wd;
                if (wa < -1e-9 || wb < -1e-9 || wd < -1e-9) continue;
                double u = wa * a.u + wb * b.u + wd * d.u, v = wa * a.v + wb * b.v + wd * d.v;
                int iu = std::clamp(int(u * from.w), 0, from.w - 1), iv = std::clamp(int(v * from.h), 0, from.h - 1);
                const uint8_t *sp = src.row(from.y + iv) + (from.x + iu) * 4;
                if (sp[3]) putTinted(mode, dst, sp, mix);
            }
        }
    };
    withMode(o.blend, mr != 256 || mg != 256 || mb != 256, [&](auto mode) {
        triangle(mode, tl, tr, bl);
        triangle(mode, tr, br, bl);
    });
}

void Canvas::fill(RectF to, uint8_t r, uint8_t g, uint8_t b, uint8_t a, Blend blend) {
    int x0 = std::max(0, int(std::floor(to.x))), x1 = std::min(t_.w, int(std::ceil(to.x + to.w)));
    int y0 = std::max(0, int(std::floor(to.y))), y1 = std::min(t_.h, int(std::ceil(to.y + to.h)));
    withMode(blend, false, [&](auto mode) {
        for (int y = y0; y < y1; y++) {
            uint8_t *d = t_.row(y) + x0 * 4;
            for (int x = x0; x < x1; x++, d += 4) decltype(mode)::put(d, r, g, b, a);
        }
    });
}

void Canvas::tint(float r, float g, float b) {
    int mr = int(std::lround(std::clamp(r, 0.0f, 2.0f) * 256));
    int mg = int(std::lround(std::clamp(g, 0.0f, 2.0f) * 256));
    int mb = int(std::lround(std::clamp(b, 0.0f, 2.0f) * 256));
    if (mr == 256 && mg == 256 && mb == 256) return;
    for (int y = 0; y < t_.h; y++) {
        uint8_t *d = t_.row(y);
        for (int x = 0; x < t_.w; x++, d += 4) {
            d[0] = clamp8(d[0] * mr >> 8);
            d[1] = clamp8(d[1] * mg >> 8);
            d[2] = clamp8(d[2] * mb >> 8);
        }
    }
}

}  // namespace wolf
