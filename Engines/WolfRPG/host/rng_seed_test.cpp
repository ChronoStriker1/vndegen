#include "test_game.h"

#include <cassert>
#include <cstdio>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

static std::vector<int32_t> sample(wolf::Game &g) {
    std::vector<int32_t> out;
    for (int i = 0; i < 10; i++) out.push_back(g.debugVariable(8100000));
    return out;
}

int main() {
    fs::path root = fs::temp_directory_path() / ("wolf-rng-seed-" + std::to_string(::getpid()));
    wolftest::writeMinimalGame(root);

    wolf::Game g1(root), g2(root);
    std::string error;
    assert(g1.load(&error) && g2.load(&error));
    assert(sample(g1) != sample(g2));

    g1.debugSeed(12345);
    g2.debugSeed(12345);
    assert(sample(g1) == sample(g2));

    fs::remove_all(root);
    std::puts("rng seed: ok");
}
