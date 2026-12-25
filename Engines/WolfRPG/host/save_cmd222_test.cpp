#include "test_game.h"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

static std::string readBytes(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

int main() {
    fs::path root = fs::temp_directory_path() / ("wolf-save-222-" + std::to_string(::getpid()));
    std::vector<wolftest::CmdSpec> cmds = {
        {222, {42, 1, 2000000, 0}, {}},
        {222, {99, 2, 2000000, 0}, {}},
        {222, {77, 2, 2000002, 0}, {}},
        {221, {2000001, 2, 2000000, 0}, {}},
        {221, {2000003, 2, 2000002, 0}, {}},
        {122, {3000000, 0}, {"hello"}},
        {222, {3000000, 2, 15000005, 0}, {}},
        {221, {3000001, 2, 15000005, 0}, {}},
        {222, {123, 2, 9000003, 0}, {}},
        {222, {456, 2, 9000028, 0}, {}},
        {222, {789, 2, 9000029, 0}, {}},
        {221, {2000004, 2, 9000003, 0}, {}},
        {221, {2000005, 2, 9000028, 0}, {}},
        {221, {2000006, 2, 9000029, 0}, {}},
        {173, {}, {}},
    };
    wolftest::writeMinimalGame(root, cmds);

    fs::path bad = root / "Save" / "SaveData01.sav";
    fs::create_directories(bad.parent_path());
    const std::string original = "UNSUPPORTED_OR_DAMAGED_SAVE_DATA";
    std::ofstream(bad, std::ios::binary).write(original.data(), std::streamsize(original.size()));

    wolf::Game game(root);
    std::vector<std::string> logs;
    game.log = [&](const std::string &m) { logs.push_back(m); };
    std::string error;
    assert(game.load(&error));
    game.update(wolf::Input{});

    assert(readBytes(bad) == original);
    assert(!logs.empty());
    assert(game.debugVariable(2000001) == 99);
    assert(game.debugVariable(2000003) == 77);
    assert(game.expandText("\\s[1]", nullptr) == "hello");
    assert(game.debugVariable(2000004) == 123);
    assert(game.debugVariable(2000005) == 456);
    assert(game.debugVariable(2000006) == 789);

    fs::remove_all(root);
    std::puts("save cmd222: ok");
}
