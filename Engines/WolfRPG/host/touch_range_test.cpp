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

    assert(wolf::inConfirmRange(46, 30, 8, 46, 28, 1, 1));
    assert(wolf::inConfirmRange(47, 30, 8, 46, 28, 1, 1));
    assert(!wolf::inConfirmRange(48, 30, 8, 46, 28, 1, 1));
    assert(!wolf::inConfirmRange(47, 30, 4, 46, 28, 1, 1));
    assert(!wolf::inConfirmRange(48, 30, 6, 46, 28, 1, 1));
    assert(wolf::inConfirmRange(41, 50, 2, 41, 51, 1, 1));
    assert(wolf::inConfirmRange(41, 49, 2, 41, 51, 1, 1));
    assert(!wolf::inConfirmRange(41, 48, 2, 41, 51, 1, 1));
    assert(!wolf::inConfirmRange(40, 50, 4, 41, 51, 1, 1));

    using Hits = std::vector<wolf::TouchHit>;
    assert(wolf::touchedEvent(Hits{{false, false}, {false, true}, {true, false}}) == 2);
    assert(wolf::touchedEvent(Hits{{false, true}, {false, true}}) == 0);
    assert(wolf::touchedEvent(Hits{{false, false}, {true, false}, {true, true}}) == 1);
    assert(wolf::touchedEvent(Hits{{false, false}}) == -1);
    assert(wolf::touchedEvent(Hits{}) == -1);

    std::puts("touch range: ok");
}
