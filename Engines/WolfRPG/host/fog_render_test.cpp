#include "maprender.h"

#include <array>
#include <cassert>
#include <cstdio>

namespace {

using Rgb = std::array<int, 3>;

wolf::Bitmap filled(int w, int h, Rgb c) {
    wolf::Bitmap b(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t *p = b.row(y) + x * 4;
            p[0] = uint8_t(c[0]);
            p[1] = uint8_t(c[1]);
            p[2] = uint8_t(c[2]);
            p[3] = 255;
        }
    return b;
}

Rgb at(const wolf::Bitmap &b, int x, int y) {
    const uint8_t *p = b.row(y) + x * 4;
    return {p[0], p[1], p[2]};
}

wolf::Bitmap pattern() {
    wolf::Bitmap b(4, 2);
    for (int y = 0; y < 2; y++)
        for (int x = 0; x < 4; x++) {
            uint8_t *p = b.row(y) + x * 4;
            p[0] = uint8_t(10 + x * 10);
            p[1] = uint8_t(100 + y * 100);
            p[2] = 7;
            p[3] = 255;
        }
    return b;
}

Rgb cell(int x, int y) { return {10 + x * 10, 100 + y * 100, 7}; }

wolf::Bitmap drawn(const wolf::Bitmap &image, const wolf::Fog &fog, int camX, int camY, Rgb under = {0, 0, 0}) {
    wolf::Bitmap frame = filled(6, 3, under);
    wolf::Canvas canvas(frame);
    wolf::drawFog(canvas, image, fog, camX, camY);
    return frame;
}

}

int main() {
    wolf::Bitmap tiles = pattern();
    wolf::Fog fog;
    fog.file = "Fog/test.png";
    fog.linked = true;

    wolf::Bitmap f = drawn(tiles, fog, 1, 1);
    assert(at(f, 0, 0) == cell(1, 1));
    assert(at(f, 3, 0) == cell(0, 1));
    assert(at(f, 5, 2) == cell(2, 1));
    assert(at(f, 2, 1) == cell(3, 0));

    fog.scrollX = 3;
    f = drawn(tiles, fog, 1, 1);
    assert(at(f, 0, 0) == cell(2, 1));
    assert(at(f, 2, 0) == cell(0, 1));

    fog.scrollX = 0;
    fog.scrollY = 1;
    f = drawn(tiles, fog, 1, 1);
    assert(at(f, 0, 0) == cell(1, 0));

    fog.linked = false;
    fog.scrollY = 0;
    f = drawn(tiles, fog, 1, 1);
    assert(at(f, 0, 0) == cell(0, 0));
    assert(at(f, 4, 1) == cell(0, 1));
    fog.scrollX = -1;
    f = drawn(tiles, fog, 1, 1);
    assert(at(f, 0, 0) == cell(1, 0));

    wolf::Bitmap solid = filled(1, 1, {40, 80, 120});
    wolf::Fog plain;
    plain.file = "Fog/solid.png";
    Rgb gray{100, 100, 100};
    assert(at(drawn(solid, plain, 0, 0, gray), 3, 1) == (Rgb{40, 80, 120}));
    plain.blend = 1;
    assert(at(drawn(solid, plain, 0, 0, gray), 3, 1) == (Rgb{140, 180, 220}));
    plain.blend = 2;
    assert(at(drawn(solid, plain, 0, 0, gray), 3, 1) == (Rgb{60, 20, 0}));
    plain.opacity = 51;
    assert(at(drawn(solid, plain, 0, 0, gray), 5, 2) == (Rgb{92, 84, 76}));
    plain.blend = 0;
    assert(at(drawn(solid, plain, 0, 0, gray), 0, 0) == (Rgb{88, 96, 104}));
    plain.opacity = 0;
    assert(at(drawn(solid, plain, 0, 0, gray), 0, 0) == gray);
    plain.opacity = 255;
    assert(at(drawn(wolf::Bitmap(), plain, 0, 0, gray), 0, 0) == gray);

    std::puts("fog render: ok");
}
