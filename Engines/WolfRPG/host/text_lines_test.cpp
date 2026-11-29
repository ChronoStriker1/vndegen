#include "game.h"
#include "text.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace wolf;

static std::vector<std::pair<int, int>> inkRows(TextRenderer &r, const std::string &text) {
    TextStyle style;
    style.size = 29;
    style.lineSpacing = 6;
    TextBlock block = r.render(text, style);
    std::vector<std::pair<int, int>> runs;
    int start = -1;
    for (int y = 0; y <= block.bitmap.h; y++) {
        bool ink = false;
        if (y < block.bitmap.h)
            for (int x = 0; x < block.bitmap.w && !ink; x++) ink = block.bitmap.row(y)[x * 4 + 3] > 128;
        if (ink && start < 0) start = y;
        if (!ink && start >= 0) {
            runs.push_back({start, y - 1});
            start = -1;
        }
    }
    return runs;
}

int main() {
    Game game("/nonexistent-wolf-game");
    TextRenderer r(game, nullptr);

    auto one = inkRows(r, "\\f[19]-");
    assert(one.size() == 1);

    auto spear = inkRows(r, "\\f[19]-\\f[25]\\space[-10]\n\\f[19]-\\f[25]\\space[00]");
    assert(spear.size() == 2);
    assert(spear[0].first == one[0].first);
    assert(spear[1].second - spear[0].second == 21);

    auto same = inkRows(r, "\\f[19]-\\f[19]\\space[-10]\n\\f[19]-\\f[25]\\space[00]");
    assert(same.size() == 2);
    assert(same[0].first == one[0].first);
    assert(same[1].second - same[0].second == 9);

    auto tall = inkRows(r, "\\f[40]\\f[19]-\\f[25]\\space[-10]\n\\f[19]-\\f[25]\\space[00]");
    assert(tall.size() == 2);
    assert(tall[0].first - one[0].first == 21);
    assert(tall[1].second - tall[0].second == 15);

    auto plain = inkRows(r, "\\f[19]-\n-\n-");
    assert(plain.size() == 3);
    assert(plain[1].first - plain[0].first == 25 && plain[2].first - plain[1].first == 25);

    std::puts("text lines: ok");
}
