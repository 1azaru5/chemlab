#pragma once

// The equilibrium of one aqueous Phase as a problem in numbers, for the two classes that solve
// it: InteriorPoint from scratch, DissolvedEquilibrium from a good guess.
//
// Everything is made of columns: one for each master species that is present, and a last one for
// water. In something basic the column of H+ stands for OH- instead, or in a dry hydroxide the
// little water that is left would be the difference of two large numbers.
//
// The logarithms of the activities of the columns are the unknowns. At equilibrium every
// dissolved Substance has
//     ln activity = ln k + sum over the columns of (count * ln activity of the column),
// for a solid that is there the same sum is 0, and what the dissolved Substances and the solids
// hold of each column is all there is of it.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace chemlab::detail {

// What becomes of a solid.
enum class SolidFate : std::uint8_t {
    gone,      // none is left, or none was there
    saturated, // at equilibrium with what is dissolved
    untouched, // could only form, and does not do so by itself
};

struct EquilibriumProblem {
    // How many of one column go into something.
    struct Term {
        std::size_t column;
        double count; // only that of H+ or OH- and that of water can be negative
    };

    struct Dissolved {
        std::size_t first_term;
        std::size_t term_count;
        double ln_k;
        double charge_term, size_term, linear_term;
        double half_charge_squared;

        // `s` is the square root of the ionic strength. The coefficients stay as they are from
        // 1 mol/kg on, where the equations for them stop being valid. What interactions add above
        // that is part of ln_k.
        double ln_activity_coefficient(double s) const {
            s = std::min(s, 1.0);
            return (linear_term * s - charge_term / (1.0 + size_term * s)) * s;
        }
        double coefficient_slope(double s) const { // of the above with s
            const double shielding = 1.0 / (1.0 + size_term * s);
            return s < 1.0 ? 2.0 * linear_term * s - charge_term * shielding * shielding : 0.0;
        }
    };

    struct Solid {
        std::size_t first_term;
        std::size_t term_count;
        double ln_k; // of forming: minus the logarithm of the solubility product
        double start_mol;
        bool can_form; // otherwise it only dissolves
    };

    std::size_t columns = 0;
    std::size_t hydrogen_column = 0; // of H+ or OH-; equal to `columns` when there is neither
    std::vector<Term> terms;
    std::vector<Dissolved> dissolved;
    std::vector<Solid> solids;
    std::vector<double> dissolved_total;     // by column, without what is in the solids; mol
    std::vector<double> dissolved_abundance; // the same as a size: more than 0
    double water_kg_per_mol = 0.0;
    // A trace of something that never leaves the water. A dry salt keeps some water because of
    // it, where otherwise there would be no aqueous Phase left to describe.
    double film_mol = 0.0;

    template <typename Thing> std::span<const Term> terms_of(const Thing &thing) const {
        return {terms.data() + thing.first_term, thing.term_count};
    }
    template <typename Thing>
    double ln_product(const Thing &thing, const std::vector<double> &ln_activity) const {
        double sum = thing.ln_k;
        for (const Term &term : terms_of(thing)) {
            sum += term.count * ln_activity[term.column];
        }
        return sum;
    }
};

// What an activity of water means. What is dissolved lowers its logarithm by the amount per
// amount of water: for an ideal dilute solution on the molal scale nothing else agrees with the
// Gibbs-Duhem equation.
//
// That goes on until there is one dissolved particle for each molecule of water. Beyond, a
// molality means little, and all particles count alike, as in an ideal mixture. Then the
// `solvent`, by which amounts are divided to get concentrations, is half of all particles, water
// included. The two join smoothly, and the Gibbs energy has one minimum however little water
// there is.
struct WaterActivity {
    double room;        // mol that can be dissolved per mol of solvent; its slope is -water
    double water;       // mol of water per mol of solvent
    double water_slope; // with the logarithm of the activity

    explicit WaterActivity(double ln_activity) {
        constexpr double crowded = -1.0;
        if (ln_activity >= crowded) {
            room = -ln_activity;
            water = 1.0;
            water_slope = 0.0;
        } else {
            water = std::exp(ln_activity - crowded);
            room = 2.0 - water;
            water_slope = water;
        }
    }
};

} // namespace chemlab::detail
