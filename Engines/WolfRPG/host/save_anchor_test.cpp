#include "test_game.h"

#include <cassert>
#include <cstdio>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    fs::path root = fs::temp_directory_path() / ("wolf-save-anchor-" + std::to_string(::getpid()));
    std::vector<wolftest::CmdSpec> saveCmds = {
        {150, {0x6000, 1, 0, 1, 1, 1, 255, 100, 100, 100, 0}, {"pic.png"}},
        {220, {0, 1}, {}},
        {173, {}, {}},
    };
    wolftest::writeMinimalGame(root, saveCmds, 30, 25, 10, 10, false);

    {
        wolf::Game game(root);
        std::string error;
        assert(game.load(&error));
        game.update(wolf::Input{});
        assert(game.pictures().count(1) == 1);
        assert(game.pictures().at(1).anchor == 6);
    }

    fs::path saved = root / "Save" / "SaveData01.sav";
    assert(fs::exists(saved));
    std::vector<uint8_t> bytes;
    {
        std::ifstream in(saved, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), {});
    }

    std::vector<wolftest::CmdSpec> loadCmds = {
        {220, {1, 1}, {}},
        {173, {}, {}},
    };
    wolftest::writeMinimalGame(root, loadCmds, 30, 25, 10, 10, false);
    fs::create_directories(root / "Save");
    std::ofstream(saved, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));

    wolf::Game game(root);
    std::string error;
    assert(game.load(&error));
    game.update(wolf::Input{});
    game.update(wolf::Input{});
    assert(game.pictures().count(1) == 1);
    assert(game.pictures().at(1).anchor == 6);

    fs::remove_all(root);
    std::puts("save anchor: ok");
}
