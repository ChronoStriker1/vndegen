#pragma once
#include <bit>
#include <cstdio>
#include <string>
#include <vector>

#include "game.h"

inline int g_checks = 0, g_failed = 0;
inline int32_t g_refs = -1;

inline void check(bool ok, const std::string &what) {
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAIL %s\n", what.c_str());
}

struct Arg {
    enum Kind { Int, Str, RefInt, RefStr, Float } kind;
    int32_t i = 0;
    std::string s;
    float f = 0;
};

inline int32_t call(const std::string &name, const std::vector<Arg> &args) {
    auto it = s4::HllRegistry::table().find(name);
    if (it == s4::HllRegistry::table().end()) {
        check(false, name + " isn't registered");
        return 0;
    }
    s4::VM &vm = *s4::game().vm;
    s4::HllFunction decl;
    decl.name = name;
    s4::HllCall c{vm, decl, {}, {}, 0};
    for (const Arg &a : args) {
        c.argWord.push_back(int(c.words.size()));
        switch (a.kind) {
            case Arg::Int: c.words.push_back(a.i); break;
            case Arg::Float: c.words.push_back(std::bit_cast<int32_t>(a.f)); break;
            case Arg::Str: c.words.push_back(vm.newString(a.s)); break;
            case Arg::RefInt: c.words.push_back(g_refs); c.words.push_back(a.i); break;
            case Arg::RefStr: c.words.push_back(a.i); break;
        }
    }
    it->second(c);
    return c.ret;
}
