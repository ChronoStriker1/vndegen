#include "maprender.h"

#include <cassert>
#include <cstdio>

int main() {
    wolf::GameDat on;
    on.settings = {40, 8, 8, 1, 60, 1, 1, 5, 0, 0};
    assert(on.characterShadows());
    wolf::GameDat off = on;
    off.settings[5] = 0;
    assert(!off.characterShadows());
    assert(!wolf::GameDat().characterShadows());

    wolf::ShadowRects ring = wolf::shadowRects(400, 240, true, 5, 9, 3, 40, 760, 680);
    assert(ring.source.x == 320 && ring.source.y == 180 && ring.source.w == 40 && ring.source.h == 60);
    assert(ring.x == 760 && ring.y == 660);

    wolf::ShadowRects person = wolf::shadowRects(720, 384, true, 5, 8, 0, 40, 600, 640);
    assert(person.source.x == 0 && person.source.y == 288 && person.source.w == 72 && person.source.h == 96);
    assert(person.x == 584 && person.y == 584);

    wolf::ShadowRects four = wolf::shadowRects(96, 128, false, 3, 6, 1, 32, 64, 96);
    assert(four.source.x == 32 && four.source.y == 64 && four.source.w == 32 && four.source.h == 32);
    assert(four.x == 64 && four.y == 96);

    std::puts("shadow: ok");
}
