#include "doctest.h"

#include "formula.h"

#include <map>
#include <string>

using chemlab::detail::atoms_in;

namespace {
using Atoms = std::map<std::string, double>;
}

TEST_CASE("atoms are counted in formulas") {
    CHECK(atoms_in("BaSO4") == Atoms{{"Ba", 1}, {"S", 1}, {"O", 4}});
    CHECK(atoms_in("SO4-2") == Atoms{{"S", 1}, {"O", 4}});
    CHECK(atoms_in("Fe+3") == Atoms{{"Fe", 1}});
    CHECK(atoms_in("CH3COOH") == Atoms{{"C", 2}, {"H", 4}, {"O", 2}});
    CHECK(atoms_in("Al2(SO4)3") == Atoms{{"Al", 2}, {"S", 3}, {"O", 12}});
    CHECK(atoms_in("Cu(NH3)4+2") == Atoms{{"Cu", 1}, {"N", 4}, {"H", 12}});
    CHECK(atoms_in("KAl(SO4)2:12H2O") ==
          Atoms{{"K", 1}, {"Al", 1}, {"S", 2}, {"O", 20}, {"H", 24}});
    // Plaster of Paris: one water for every two CaSO4.
    CHECK(atoms_in("CaSO4:0.5H2O") == Atoms{{"Ca", 1}, {"S", 1}, {"O", 4.5}, {"H", 1}});
}

TEST_CASE("what is not a formula gives nothing") {
    for (const char *text :
         {"", "glucose", "Ca(OH", "CaOH)2", "2", "Na Cl", "CuSO4:", "()", "+2", "H2O(l)"}) {
        CAPTURE(text);
        CHECK_FALSE(atoms_in(text).has_value());
    }
    // Reading this many brackets one inside the other would use up the stack.
    CHECK_FALSE(atoms_in(std::string(1000000, '(')).has_value());
}
