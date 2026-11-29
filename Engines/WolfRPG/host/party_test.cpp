#include "game.h"

#include <cassert>
#include <cstdio>

int main() {
    using Party = std::vector<std::string>;

    Party party{""};
    wolf::editParty(party, 2, 1, "Rouge");
    assert(party == Party{"Rouge"});

    wolf::editParty(party, 2, 2, "Romario");
    assert((party == Party{"Rouge", "Romario"}));

    wolf::editParty(party, 0, 2, "");
    assert(party == Party{"Rouge"});

    wolf::editParty(party, 2, 2, "Sylphina");
    assert((party == Party{"Rouge", "Sylphina"}));

    wolf::editParty(party, 2, 1, "Rouge2");
    assert((party == Party{"Rouge2", "Sylphina"}));

    wolf::editParty(party, 1, 2, "Nagi");
    assert((party == Party{"Rouge2", "Nagi", "Sylphina"}));

    wolf::editParty(party, 0, 1, "");
    assert((party == Party{"Nagi", "Sylphina"}));

    wolf::editParty(party, 3, 0, "Sylphina");
    assert(party == Party{"Nagi"});

    Party erased{""};
    wolf::editParty(erased, 1, 1, "Hero");
    assert(erased == Party{"Hero"});

    std::puts("party: ok");
}
