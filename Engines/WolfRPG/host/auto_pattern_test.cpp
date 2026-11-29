#include "game.h"

#include <cassert>
#include <cstdio>

namespace {

wolf::Picture animated(int mode, int from, int to, int interval) {
    wolf::Picture p;
    p.pattern = 1;
    p.autoPatternMode = mode;
    p.autoFrom = from;
    p.autoTo = to;
    p.autoInterval = interval;
    p.autoDir = to >= from ? 1 : -1;
    p.autoPattern = from;
    return p;
}

}

int main() {
    wolf::Picture once = animated(1, 1, 10, 2);
    for (int i = 0; i < 9; i++) wolf::stepAutoPattern(once);
    assert(once.shownPattern() == 5);
    for (int i = 0; i < 9; i++) wolf::stepAutoPattern(once);
    assert(once.shownPattern() == 10);
    for (int i = 0; i < 40; i++) wolf::stepAutoPattern(once);
    assert(once.autoPatternMode == 0);
    assert(once.shownPattern() == 10);

    wolf::Picture loop = animated(2, 1, 3, 1);
    for (int i = 0; i < 3; i++) wolf::stepAutoPattern(loop);
    assert(loop.autoPatternMode == 2);
    assert(loop.shownPattern() == 1);

    wolf::Picture swing = animated(3, 1, 3, 1);
    for (int i = 0; i < 3; i++) wolf::stepAutoPattern(swing);
    assert(swing.shownPattern() == 2);

    std::puts("auto pattern: ok");
}
