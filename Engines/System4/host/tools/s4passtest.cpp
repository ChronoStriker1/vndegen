#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "s4check.h"

using namespace s4;

namespace {

std::string contents(const std::filesystem::path &p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

}  // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: s4passtest <empty scratch folder>\n");
        return 2;
    }
    std::filesystem::path dir = argv[1], file = dir / "pass.asd";
    Game g(GameConfig{argv[1], argv[1]});
    g.vm = std::make_unique<VM>(Ain{});
    g.vm->rootDir = g.vm->saveDir = argv[1];

    call("PassRegister.SetFileName", {{Arg::Int, 1}, {Arg::Str, 0, "pass.asd"}});
    call("PassRegister.RegistText", {{Arg::Int, 1}, {Arg::Str, 0, "CG01"}});
    call("PassRegister.RegistNumber", {{Arg::Int, 1}, {Arg::Int, 7}});
    check(contents(file) == "N7\nTCG01\n", "the registered values are written, got \"" + contents(file) + "\"");

    std::filesystem::remove(file);
    call("PassRegister.RegistText", {{Arg::Int, 1}, {Arg::Str, 0, "CG01"}});
    call("PassRegister.RegistNumber", {{Arg::Int, 1}, {Arg::Int, 7}});
    call("PassRegister.UnregistText", {{Arg::Int, 1}, {Arg::Str, 0, "CG02"}});
    call("PassRegister.UnregistNumber", {{Arg::Int, 1}, {Arg::Int, 8}});
    check(!std::filesystem::exists(file), "registering what is already there, or removing what isn't, writes nothing");
    check(call("PassRegister.ExistText", {{Arg::Int, 1}, {Arg::Str, 0, "CG01"}}) == 1, "a registered text is still there");

    call("PassRegister.RegistText", {{Arg::Int, 1}, {Arg::Str, 0, "CG02"}});
    check(contents(file) == "N7\nTCG01\nTCG02\n", "a new text writes the whole set, got \"" + contents(file) + "\"");
    call("PassRegister.UnregistNumber", {{Arg::Int, 1}, {Arg::Int, 7}});
    check(contents(file) == "TCG01\nTCG02\n", "removing a number writes the set, got \"" + contents(file) + "\"");
    call("PassRegister.UnregistAll", {{Arg::Int, 1}});
    check(contents(file).empty(), "removing everything writes an empty set");
    std::filesystem::remove(file);
    call("PassRegister.UnregistAll", {{Arg::Int, 1}});
    check(!std::filesystem::exists(file), "removing everything from an empty set writes nothing");

    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
