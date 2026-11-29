#include "game.h"

#include <cassert>
#include <cstdio>

int main() {
    assert(wolf::inTouchRange(62, 50, 66, 46, 4, 4));
    assert(!wolf::inTouchRange(62, 51, 66, 46, 4, 4));
    assert(!wolf::inTouchRange(61, 48, 66, 46, 4, 4));
    assert(!wolf::inTouchRange(63, 54, 66, 46, 4, 4));

    assert(wolf::inTouchRange(38, 71, 36, 74, 3, 3));
    assert(!wolf::inTouchRange(38, 70, 36, 74, 3, 3));
    assert(!wolf::inTouchRange(39, 70, 36, 74, 3, 3));
    assert(!wolf::inTouchRange(41, 69, 36, 74, 3, 3));

    assert(wolf::inTouchRange(42, 27, 42, 27, 2, 0));
    assert(!wolf::inTouchRange(42, 28, 42, 27, 2, 0));

    std::puts("touch range: ok");
}
