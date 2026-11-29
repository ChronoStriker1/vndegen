#include "render.h"

#include <cassert>
#include <cmath>
#include <cstdio>

namespace {

float colourAt(int value, int frames, int elapsed) {
    wolf::Picture p;
    assert(wolf::pictureEffect2(p, 0x10, frames, value, value, value));
    for (int i = 0; i < elapsed; i++) wolf::stepPicture(p, uint64_t(i));
    return 1 + float(value) * wolf::pictureBlink(p) / 100;
}

}

int main() {
    assert(colourAt(60, 60, 0) == 1);
    assert(std::abs(colourAt(60, 60, 10) - 1.095f) < 0.02f);
    assert(std::abs(colourAt(60, 60, 30) - 1.295f) < 0.02f);
    assert(std::abs(colourAt(60, 60, 50) - 1.095f) < 0.02f);
    assert(colourAt(60, 60, 60) == 1);
    assert(colourAt(60, 60, 90) == 1);
    assert(std::abs(colourAt(60, 30, 15) - 1.295f) < 0.02f);
    assert(std::abs(colourAt(-60, 40, 20) - 0.706f) < 0.02f);
    assert(std::abs(colourAt(100, 60, 30) - 1.477f) < 0.03f);

    wolf::Picture stopped;
    assert(wolf::pictureEffect2(stopped, 0x10, 50, 200, 200, 200));
    for (int i = 0; i < 10; i++) wolf::stepPicture(stopped, uint64_t(i));
    assert(wolf::pictureBlink(stopped) > 0);
    assert(wolf::pictureEffect2(stopped, 0x10, 0, 0, 0, 0));
    assert(wolf::pictureBlink(stopped) == 0);

    wolf::Picture once;
    assert(wolf::pictureEffect2(once, 0x10, 5, 100, 100, 100));
    bool changing = true;
    for (int i = 0; i < 6; i++) changing = wolf::stepPicture(once, uint64_t(i));
    assert(!changing);

    wolf::Picture gray;
    assert(!gray.gray);
    assert(wolf::pictureEffect2(gray, 0x60, 0, 0, -255, 0));
    assert(gray.gray);
    wolf::Picture gray2;
    assert(wolf::pictureEffect2(gray2, 0x50, 0, 0, -255, 0));
    assert(gray2.gray);
    wolf::Picture other;
    assert(!wolf::pictureEffect2(other, 0x60, 0, 65, 0, 0));
    assert(!wolf::pictureEffect2(other, 0x90, 0, 0, 0, 0));
    assert(!wolf::pictureEffect2(other, 0xB0, 0, 0, 0, 0));
    assert(!other.gray);

    wolf::Bitmap b(3, 1);
    const uint8_t in[12] = {248, 230, 128, 255, 122, 219, 216, 255, 104, 105, 50, 200};
    for (int i = 0; i < 12; i++) b.px[size_t(i)] = in[i];
    wolf::grayscale(b);
    const uint8_t out[12] = {188, 188, 188, 255, 171, 171, 171, 255, 78, 78, 78, 200};
    for (int i = 0; i < 12; i++) assert(b.px[size_t(i)] == out[i]);

    std::puts("picture effect: ok");
}
