#pragma once

// Contents made up by weight, as the reference values for equilibria are: so much of each
// Substance in 1 kg of water.

#include "real_data.h"

#include "chemlab/constants.h"
#include "chemlab/contents.h"
#include "chemlab/equilibrium.h"

#include <initializer_list>
#include <string_view>
#include <utility>

namespace molal {

struct Amount {
    std::string_view substance;
    double mol;
};

inline chemlab::Contents contents(std::initializer_list<Amount> amounts, double celsius = 25.0) {
    const chemlab::Database &database = real::database();
    chemlab::Contents contents(database, chemlab::zero_celsius_K + celsius);
    contents.amounts()[chemlab::water_index] =
        1000.0 / database.substance(chemlab::water_index).molar_mass_g;
    for (const Amount &amount : amounts) {
        contents.amounts()[real::index_of(amount.substance)] += amount.mol;
    }
    return contents;
}

// Shared by all tests in a program, as it is by all Containers in a Lab.
inline chemlab::EquilibriumSolver &solver(chemlab::ActivityModel model) {
    static chemlab::EquilibriumSolver ideal(real::database(), chemlab::ActivityModel::ideal);
    static chemlab::EquilibriumSolver debye_huckel(real::database(),
                                                   chemlab::ActivityModel::debye_huckel);
    return model == chemlab::ActivityModel::ideal ? ideal : debye_huckel;
}

// The same amounts after they have come to equilibrium.
struct Settled {
    chemlab::Contents contents;
    chemlab::Speciation speciation;

    double mol(std::string_view substance) const {
        return contents.amount(real::index_of(substance));
    }
    // Per kg of the water that is left. Hydrates take some.
    double molality(std::string_view substance) const {
        return mol(substance) / (contents.amount(chemlab::water_index) *
                                 real::database().substance(chemlab::water_index).molar_mass_g /
                                 1000.0);
    }
    double pH() const { return speciation.pH(); }
};

inline Settled settle(chemlab::ActivityModel model, std::initializer_list<Amount> amounts,
                      double celsius = 25.0) {
    Settled settled{contents(amounts, celsius), chemlab::Speciation(solver(model))};
    REQUIRE(solver(model).equilibrate_isothermal(settled.contents, settled.speciation) ==
            chemlab::SolveResult::solved);
    return settled;
}

} // namespace molal
