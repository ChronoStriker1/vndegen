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
        {130, {-1, 1, 1, 1, 0}, {}},
        {180, {1}, {}},
        {130, {-1, 10, 8, 1, 0}, {}},
        {180, {1}, {}},
        {281, {3, 0, 0}, {}},
        {173, {}, {}},
    };
    wolftest::writeMinimalGame(root, cmds, 30, 25, 10, 10);

    std::vector<wolftest::DbTypeSpec> sdb(16);
    sdb[0].fieldKinds = {2000, 1000, 1001};
    sdb[0].rows.push_back({{-1, -1}, {"MapData/Map000.mps"}});
    sdb[0].rows.push_back({{-1, -1}, {"MapData/Map001.mps"}});
    sdb[7].fieldKinds = {1000, 1001, 1002};
    sdb[7].rows.push_back({{0, 10, 10}, {}});
    wolftest::writeDb(root / "Data" / "BasicData" / "SysDataBase", sdb);

    wolftest::Writer mp1;
    mp1.raw({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 'W', 'O', 'L', 'F', 'M', 0, 'U', 0, 0, 0});
    mp1.u32(0x64);
    mp1.u8(0);
    mp1.str("Map001");
    mp1.s32(0);
    mp1.s32(12);
    mp1.s32(10);
    mp1.u32(0);
    mp1.s32(-1);
    mp1.u8(0x66);
    mp1.save(root / "Data" / "MapData" / "Map001.mps");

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
    assert(game.mapId() == 1);
    assert(game.heroTile()[0] == 1 && game.heroTile()[1] == 1);
    assert(game.cameraX() == 0 && game.cameraY() == 0);

    game.update(wolf::Input{});
    game.update(wolf::Input{});
    assert(game.heroTile()[0] == 10 && game.heroTile()[1] == 8);
    assert(game.cameraX() == 0 && game.cameraY() == 0);

    game.update(wolf::Input{});
    assert(game.cameraX() == 64 && game.cameraY() == 80);

    fs::remove_all(root);
    std::puts("scroll: ok");
}
