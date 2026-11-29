#include "game.h"
#include "savefile.h"

#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

namespace fs = std::filesystem;

namespace {

std::vector<uint8_t> readFile(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    assert(f);
    return {std::istreambuf_iterator<char>(f), {}};
}

void writeFile(const fs::path &p, const std::vector<uint8_t> &bytes) {
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
}

std::array<int32_t, 5> fog(const wolf::Game &g) {
    return {g.systemNumber(61), g.systemNumber(62), g.systemNumber(63), g.systemNumber(64), g.systemNumber(65)};
}

void run(wolf::Game &g, int frames) {
    for (int i = 0; i < frames; i++) g.update(wolf::Input{});
}

}

int main() {
    const char *gameDir = std::getenv("WOLF_FM2_DIR");
    const char *saveDir = std::getenv("WOLF_SAVE145_DIR");
    if (!gameDir || !saveDir) {
        std::puts("fog save: set WOLF_FM2_DIR to False Myth 2's game folder and WOLF_SAVE145_DIR to its saves");
        return 77;
    }
    fs::path root = fs::absolute(gameDir).parent_path() / "wolf-fog-save-test";
    fs::remove_all(root);
    fs::create_directories(root / "Save");
    fs::copy(fs::path(gameDir) / "Data", root / "Data", fs::copy_options::recursive | fs::copy_options::create_hard_links);
    writeFile(root / "Save" / "SaveData02.sav", readFile(fs::path(saveDir) / "play1-SaveData02.sav"));

    wolf::Game g(root);
    g.log = [](const std::string &) {};
    std::string error;
    assert(g.load(&error));
    assert((fog(g) == std::array<int32_t, 5>{-1, 0, 0, 0, 255}));
    assert(!g.fog());

    run(g, 5);
    assert(g.loadSlot(2, &error));
    run(g, 2);
    std::array<int32_t, 5> loaded = fog(g);
    assert(loaded[0] >= 5 && loaded[0] <= 7);
    assert(loaded[1] == 0 && loaded[2] == 0 && loaded[3] == 2 && loaded[4] == 255);
    std::optional<wolf::Fog> leaves = g.fog();
    assert(leaves && leaves->file.starts_with("Fog/木漏れ日"));
    assert(leaves->linked && leaves->blend == 2 && leaves->opacity == 255 && leaves->scrollX == 0 && leaves->scrollY == 0);

    g.debugSetVariable(9000061, 1);
    assert(g.systemNumber(62) == 1 && g.systemNumber(63) == 1);
    g.debugSetVariable(9000061, 0);
    assert(g.systemNumber(62) == 0 && g.systemNumber(63) == 0);

    g.debugSetVariable(9000061, 2);
    assert(!g.fog());
    g.debugSetVariable(9000061, 50);
    assert(!g.fog());
    g.debugSetVariable(9000061, -1);
    assert(!g.fog());

    g.debugSetVariable(9000061, 1);
    g.debugSetVariable(9000064, 2);
    g.debugSetVariable(9000065, 35);
    assert(g.saveSlot(3, &error));
    wolf::SaveFile written = wolf::parseSave(readFile(root / "Save" / "SaveData03.sav"));
    assert((written.system.f == std::array<int32_t, 9>{28, -1, 0, 0, 1, 1, 1, 2, 35}));

    wolf::Game c(root);
    c.log = [](const std::string &) {};
    assert(c.load(&error));
    run(c, 5);
    assert(c.loadSlot(2, &error));
    run(c, 3);
    assert(c.debugTeleport(10, 32, 23));
    run(c, 30);
    std::optional<wolf::Fog> clouds = c.fog();
    assert(clouds && clouds->file == "Fog/pipo-fog013.png" && clouds->linked && clouds->blend == 2 && clouds->opacity == 35);
    assert(c.saveSlot(4, &error));
    wolf::SaveFile corridor = wolf::parseSave(readFile(root / "Save" / "SaveData04.sav"));
    corridor.system.f[5] = 4;
    corridor.system.f[6] = -3;
    writeFile(root / "Save" / "SaveData05.sav", wolf::serializeSave(corridor));
    run(c, 40);
    assert(c.fog()->scrollX > 0);
    assert(c.loadSlot(5, &error));
    run(c, 2);
    assert(c.systemNumber(62) == 1 && c.systemNumber(63) == 1);
    assert(c.fog()->scrollX == 0 && c.fog()->scrollY == 0);
    run(c, 78);
    assert(c.fog()->scrollX == 10 && c.fog()->scrollY == 10);

    fs::remove_all(root);
    std::puts("fog save: ok");
}
