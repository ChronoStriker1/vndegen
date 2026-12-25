#include <cstdio>
#include <string>
#include <vector>

#include "opcodes.h"
#include "vm.h"

using namespace s4;

namespace {

int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string &what) {
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAIL %s\n", what.c_str());
}

struct Code {
    std::vector<uint8_t> b;
    void op(uint16_t o, std::vector<int32_t> args = {}) {
        b.push_back(uint8_t(o));
        b.push_back(uint8_t(o >> 8));
        for (int32_t a : args)
            for (int k = 0; k < 4; k++) b.push_back(uint8_t(uint32_t(a) >> (8 * k)));
    }
    uint32_t func(int32_t n) {
        op(OP_FUNC, {n});
        return uint32_t(b.size());
    }
};

void arrayByValue() {
    const VarType intArray{T_ARRAY_INT, -1, 1};
    Ain ain;
    ain.globals.push_back({"list", intArray});
    ain.functions.resize(3);
    Code c;
    ain.functions[1].name = "main";
    ain.functions[1].address = c.func(1);
    c.op(OP_PUSHGLOBALPAGE);
    c.op(OP_PUSH, {0});
    c.op(OP_PUSH, {3});
    c.op(OP_PUSH, {1});
    c.op(OP_A_ALLOC);
    c.op(OP_SH_GLOBALREF, {0});
    c.op(OP_A_REF);
    c.op(OP_CALLFUNC, {2});
    c.op(OP_RETURN);
    c.op(OP_ENDFUNC, {1});
    ain.functions[2].name = "callee";
    ain.functions[2].argc = 1;
    ain.functions[2].vars.push_back({"list", intArray});
    ain.functions[2].address = c.func(2);
    c.op(OP_PUSHLOCALPAGE);
    c.op(OP_PUSH, {0});
    c.op(OP_PUSH, {1});
    c.op(OP_PUSH, {1});
    c.op(OP_A_ALLOC);
    c.op(OP_RETURN);
    c.op(OP_ENDFUNC, {2});
    ain.code = c.b;
    ain.mainFunction = 1;

    VM vm(std::move(ain));
    vm.start();
    vm.call(1, {});
    int32_t list = vm.page(vm.globalPage)->v[0];
    check(vm.valid(list) && vm.page(list), "an array passed by value is still the caller's after the call returns");
    if (!vm.valid(list) || !vm.page(list)) return;
    check(vm.heap[size_t(list)].refs == 1, "the caller's array keeps one reference, got " + std::to_string(vm.heap[size_t(list)].refs));
    check(vm.page(list)->v.size() == 3, "the callee's changes stay in its copy: the caller's array has " +
                                            std::to_string(vm.page(list)->v.size()) + " elements, want 3");
    size_t live = 0;
    for (const Slot &s : vm.heap) live += s.inUse;
    check(live == 2, "the callee's copy is freed: " + std::to_string(live) + " live slots, want 2");
}

void implementedOpcodes() {
    Ain ain;
    ain.globals.push_back({"x", {T_INT, -1, 0}});
    ain.globals.push_back({"s", {T_STRING, -1, 0}});
    ain.globals.push_back({"lenBytes", {T_INT, -1, 0}});
    ain.globals.push_back({"refEq", {T_INT, -1, 0}});
    ain.globals.push_back({"refNe", {T_INT, -1, 0}});
    ain.globals.push_back({"srefPage", {T_INT, -1, 0}});
    ain.globals.push_back({"li", {55, -1, 0}});
    ain.strings.push_back("ab");
    ain.strings.push_back("cd");
    ain.strings.push_back("\x82\xa0");
    ain.functions.resize(2);
    Code c;
    ain.functions[1].name = "main";
    ain.functions[1].address = c.func(1);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_PUSH, {3}); c.op(OP_ASSIGN); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_PUSH, {4}); c.op(OP_LSHIFTA); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_PUSH, {2}); c.op(OP_RSHIFTA); c.op(OP_POP);

    c.op(OP_SH_GLOBALREF, {1}); c.op(OP_S_PUSH, {0}); c.op(OP_S_ASSIGN); c.op(OP_S_POP);
    c.op(OP_SH_GLOBALREF, {1}); c.op(OP_S_PUSH, {1}); c.op(OP_S_PLUSA); c.op(OP_S_POP);

    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {2});
    c.op(OP_S_PUSH, {2}); c.op(OP_S_LENGTHBYTE2);
    c.op(OP_ASSIGN); c.op(OP_POP);

    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {3});
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0});
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0});
    c.op(OP_R_EQUALE); c.op(OP_ASSIGN); c.op(OP_POP);

    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {4});
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0});
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {1});
    c.op(OP_R_EQUALE); c.op(OP_ASSIGN); c.op(OP_POP);

    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {5});
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {1});
    c.op(OP_S_REFREF); c.op(OP_POP);
    c.op(OP_ASSIGN); c.op(OP_POP);

    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {5}); c.op(OP_LI_ASSIGN); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {6}); c.op(OP_LI_MULA); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {3}); c.op(OP_LI_DIVA); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {7}); c.op(OP_LI_MODA); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {4}); c.op(OP_LI_ORA); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {6}); c.op(OP_LI_ANDA); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {1}); c.op(OP_LI_XORA); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {3}); c.op(OP_LI_LSHIFTA); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {6}); c.op(OP_PUSH, {1}); c.op(OP_LI_RSHIFTA); c.op(OP_POP);

    c.op(OP_RETURN);
    c.op(OP_ENDFUNC, {1});
    ain.code = c.b;
    ain.mainFunction = 1;

    VM vm(std::move(ain));
    vm.start();
    try {
        vm.call(1, {});
    } catch (const VMExit &e) {
        check(false, "implemented opcodes threw: " + e.reason);
        return;
    }
    Page *g = vm.page(vm.globalPage);
    check(g->v[0] == 12, "LSHIFTA and RSHIFTA yield 12, got " + std::to_string(g->v[0]));
    check(vm.str(g->v[1]) == "abcd", "S_PLUSA yields abcd, got " + vm.str(g->v[1]));
    check(g->v[2] == 2, "S_LENGTHBYTE2 counts 2 CP932 bytes, got " + std::to_string(g->v[2]));
    check(g->v[3] == 1 && g->v[4] == 0, "R_EQUALE compares page and index");
    check(g->v[5] == g->v[1], "S_REFREF pushes string slot");
    check(g->v[6] == 28, "LI_* assignment ops yield 28, got " + std::to_string(g->v[6]));
}

void delegateArrayRealloc() {
    Ain ain;
    ain.globals.push_back({"dgs", {67, -1, 1}});
    ain.globals.push_back({"marker", {T_INT, -1, 0}});
    ain.globals.push_back({"count", {T_INT, -1, 0}});
    ain.functions.resize(2);
    Code c;
    ain.functions[1].name = "main";
    ain.functions[1].address = c.func(1);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {77}); c.op(OP_ASSIGN); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {1}); c.op(OP_A_ALLOC);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_PUSH, {2}); c.op(OP_PUSH, {1}); c.op(OP_A_REALLOC);
    c.op(OP_SH_GLOBALREF, {0}); c.op(OP_PUSH, {1}); c.op(OP_REF);
    c.op(OP_PUSH, {-1}); c.op(OP_PUSH, {1}); c.op(OP_DG_ADD);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {2});
    c.op(OP_SH_GLOBALREF, {0}); c.op(OP_PUSH, {1}); c.op(OP_REF); c.op(OP_DG_NUMOF);
    c.op(OP_ASSIGN); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_A_FREE);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {1}); c.op(OP_SH_GLOBALREF, {1}); c.op(OP_ASSIGN); c.op(OP_POP);
    c.op(OP_RETURN);
    c.op(OP_ENDFUNC, {1});
    ain.code = c.b;
    ain.mainFunction = 1;

    VM vm(std::move(ain));
    vm.start();
    vm.call(1, {});
    check(vm.valid(vm.globalPage) && vm.page(vm.globalPage) != nullptr, "globals page stays alive after A_REALLOC and A_FREE on delegate array");
    if (!vm.valid(vm.globalPage) || !vm.page(vm.globalPage)) return;
    check(vm.page(vm.globalPage)->v[2] == 1, "grown delegate array element is a live delegate, got count " + std::to_string(vm.page(vm.globalPage)->v[2]));
    check(vm.page(vm.globalPage)->v[1] == 77, "globals remain intact after delegate array free");
}

void arrayCopyDelegatesAndSubArrays() {
    Ain ain;
    ain.globals.push_back({"dgSrc", {67, -1, 1}});
    ain.globals.push_back({"dgDst", {67, -1, 1}});
    ain.globals.push_back({"mSrc", {T_ARRAY_INT, -1, 2}});
    ain.globals.push_back({"mDst", {T_ARRAY_INT, -1, 2}});
    ain.globals.push_back({"afterDgCount", {T_INT, -1, 0}});
    ain.globals.push_back({"afterMatVal", {T_INT, -1, 0}});
    ain.functions.resize(2);
    Code c;
    ain.functions[1].name = "main";
    ain.functions[1].address = c.func(1);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {1}); c.op(OP_A_ALLOC);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {1}); c.op(OP_A_ALLOC);
    c.op(OP_SH_GLOBALREF, {0}); c.op(OP_PUSH, {0}); c.op(OP_REF);
    c.op(OP_PUSH, {-1}); c.op(OP_PUSH, {1}); c.op(OP_DG_ADD);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {0});
    c.op(OP_SH_GLOBALREF, {0}); c.op(OP_PUSH, {0}); c.op(OP_PUSH, {1});
    c.op(OP_A_COPY); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_A_FREE);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {4});
    c.op(OP_SH_GLOBALREF, {1}); c.op(OP_PUSH, {0}); c.op(OP_REF); c.op(OP_DG_NUMOF);
    c.op(OP_ASSIGN); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {1}); c.op(OP_A_FREE);

    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {2}); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {2}); c.op(OP_PUSH, {2}); c.op(OP_A_ALLOC);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {3}); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {2}); c.op(OP_PUSH, {2}); c.op(OP_A_ALLOC);
    c.op(OP_SH_GLOBALREF, {2}); c.op(OP_PUSH, {0}); c.op(OP_REF); c.op(OP_PUSH, {1}); c.op(OP_PUSH, {42}); c.op(OP_ASSIGN); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {3}); c.op(OP_PUSH, {0});
    c.op(OP_SH_GLOBALREF, {2}); c.op(OP_PUSH, {0}); c.op(OP_PUSH, {1});
    c.op(OP_A_COPY); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {2}); c.op(OP_A_FREE);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {5});
    c.op(OP_SH_GLOBALREF, {3}); c.op(OP_PUSH, {0}); c.op(OP_REF); c.op(OP_PUSH, {1}); c.op(OP_REF);
    c.op(OP_ASSIGN); c.op(OP_POP);
    c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {3}); c.op(OP_A_FREE);
    c.op(OP_RETURN);
    c.op(OP_ENDFUNC, {1});
    ain.code = c.b;
    ain.mainFunction = 1;

    VM vm(std::move(ain));
    vm.start();
    try {
        vm.call(1, {});
    } catch (const VMExit &e) {
        check(false, "A_COPY delegate/sub-array threw: " + e.reason);
        return;
    }
    Page *g = vm.page(vm.globalPage);
    check(g->v[4] == 1, "copied delegate survives freeing source array, got " + std::to_string(g->v[4]));
    check(g->v[5] == 42, "copied sub-array survives freeing source array, got " + std::to_string(g->v[5]));
    size_t live = 0;
    for (const Slot &s : vm.heap) live += s.inUse;
    check(live == 5, "no leaked slots after A_COPY and A_FREE: " + std::to_string(live) + " live, want 5");
}

void lockPeekReset() {
    auto runOnce = [] {
        Ain ain;
        ain.globals.push_back({"locked", {T_INT, -1, 0}});
        ain.functions.resize(2);
        Code c;
        ain.functions[1].name = "main";
        ain.functions[1].address = c.func(1);
        c.op(OP_PUSHGLOBALPAGE); c.op(OP_PUSH, {0}); c.op(OP_CALLSYS, {3}); c.op(OP_ASSIGN); c.op(OP_POP);
        c.op(OP_RETURN);
        c.op(OP_ENDFUNC, {1});
        ain.code = c.b;
        ain.mainFunction = 1;
        VM vm(std::move(ain));
        vm.start();
        vm.call(1, {});
        return vm.page(vm.globalPage)->v[0];
    };
    HllState::resetAll();
    int32_t first = runOnce();
    HllState::resetAll();
    int32_t second = runOnce();
    check(first == 1 && second == 1, "LockPeek resets across games via S4_HLL_RESET, got " +
                                         std::to_string(first) + " then " + std::to_string(second));
}

}  // namespace

int main() {
    arrayByValue();
    implementedOpcodes();
    delegateArrayRealloc();
    arrayCopyDelegatesAndSubArrays();
    lockPeekReset();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
