#include "test_game.h"

#include <cassert>
#include <cstdio>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    fs::path root = fs::temp_directory_path() / ("wolf-scroll-" + std::to_string(::getpid()));
    std::vector<wolftest::CmdSpec> cmds = {
        {180, {1}, {}},
        {281, {0, 3, 2}, {}},
        {180, {1}, {}},
        {281, {1, 0, 0}, {}},
        {180, {1}, {}},
        {281, {2, 0, 0}, {}},
        {130, {-1, 15, 15, 0, 0}, {}},
        {180, {1}, {}},
        {281, {3, 0, 0}, {}},
        {173, {}, {}},
    };
    wolftest::writeMinimalGame(root, cmds, 30, 25, 10, 10);

    wolf::Game game(root);
    std::string error;
    assert(game.load(&error));

    game.update(wolf::Input{});
    assert(game.cameraX() == 176 && game.cameraY() == 216);

    game.update(wolf::Input{});
    assert(game.cameraX() == 272 && game.cameraY() == 280);

    game.update(wolf::Input{});
    assert(game.cameraX() == 176 && game.cameraY() == 216);

    game.update(wolf::Input{});
    assert(game.heroTile()[0] == 15 && game.heroTile()[1] == 15);
    assert(game.cameraX() == 176 && game.cameraY() == 216);

    game.update(wolf::Input{});
    assert(game.cameraX() == 336 && game.cameraY() == 376);

    fs::remove_all(root);
    std::puts("scroll: ok");
}
