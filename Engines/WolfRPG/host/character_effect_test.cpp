#include "test_game.h"

#include <cassert>
#include <cstdio>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    fs::path root = fs::temp_directory_path() / ("wolf-char-effect-" + std::to_string(::getpid()));
    std::vector<wolftest::CmdSpec> cmds = {
        {290, {0x11, 20, -2, 0, 4, 2, 0}, {}},
        {290, {0x01, 10, -2, 0, 200, 0, 0}, {}},
        {173, {}, {}},
    };
    wolftest::writeMinimalGame(root, cmds);

    wolf::Game game(root);
    std::string error;
    assert(game.load(&error));
    game.update(wolf::Input{});
    assert(game.shake().frames == 0);
    assert(game.shake().offset == 0);
    assert(game.debugHero().chara.shake.frames == 19);
    assert(game.debugHero().chara.shake.offset != 0);
    assert(game.unsupported().count(290) == 1);

    for (int i = 0; i < 20; i++) game.update(wolf::Input{});
    assert(game.debugHero().chara.shake.frames == 0);
    assert(game.debugHero().chara.shake.offset == 0);

    fs::remove_all(root);
    std::puts("character effect: ok");
}
