#pragma once

// Finds an equilibrium from scratch: which solids there are, and about how much is dissolved.
//
// Seen from the activities, the equilibrium is where
//     sum over the columns of (total * ln activity)
// is largest, as long as no solid is supersaturated and no more is dissolved than the activity of
// water leaves room for. The amounts of the solids and of the solvent are the Lagrange
// multipliers of those limits. While the ionic strength is held all limits are convex, so there
// is one highest point, and going uphill always leads to it.
//
// An interior-point method never touches the limits. For each of them it adds
//     tau * size * ln(distance),
// which makes amount * distance = tau * size at the highest point, and it climbs by Newton's
// method while tau shrinks to nothing. That takes 10 to 20 steps whatever there is, with no guess
// of which solids there will be. See S. Boyd and L. Vandenberghe, Convex Optimization (Cambridge
// University Press, 2004), sections 11.2 to 11.7.

#include "equilibrium_problem.h"

#include <cstddef>
#include <span>
#include <vector>

namespace chemlab::detail {

class InteriorPoint {
public:
    // Reserves the memory for the largest problem. Nothing allocates after this.
    InteriorPoint(const EquilibriumProblem &problem, std::size_t most_columns,
                  std::size_t most_dissolved, std::size_t most_solids, std::size_t most_terms);

    // Uses the activity coefficients for this square root of the ionic strength. Returns false
    // when it gets lost; otherwise the activities are right to about one part in a thousand.
    bool solve(double root_strength);

    const std::vector<double> &ln_activity() const { return ln_activity_; } // by column
    double solvent_mol() const { return solvent_mol_; }
    double root_strength() const; // of what is dissolved, which need not be the one it was given
    double hydrogen_mol() const;  // how much H+ and OH- is dissolved, in every form
    SolidFate fate(std::size_t solid) const { return fate_[solid]; }
    // Of about the most there could be, how much there is.
    double share(std::size_t solid) const { return solid_mol_[solid] / size_[solid]; }

    int steps = 0; // Newton steps since the owner last set this to 0

private:
    // One thing that a column goes into. Things are the dissolved Substances, then the solids.
    struct Use {
        std::size_t thing;
        double count;
    };

    bool takes_part(std::size_t solid) const { return fate_[solid] != SolidFate::untouched; }
    std::span<const EquilibriumProblem::Term> terms_of_thing(std::size_t thing) const;
    void list_uses();
    void take_totals();

    void guess();
    void soften();
    double add_up_soft();
    double balance_one_by_one();
    bool build_soft_matrix();
    double largest_soft_change() const;
    bool set_sizes();

    bool climb();
    bool measure();
    void pull();
    bool build_matrix();
    void find_step();
    double largest_change() const;
    double slope() const;
    void find_fates();

    void add_to_matrix(std::span<const EquilibriumProblem::Term> terms, double weight,
                       std::size_t width);
    bool factorize_matrix(std::size_t width);
    void solve_for_right(std::size_t width);

    const EquilibriumProblem &problem_;

    std::vector<Use> uses_;
    std::vector<std::size_t> first_use_; // by column

    // By column
    std::vector<double> ln_activity_, ln_activity_before_;
    std::vector<double> total_, abundance_;
    std::vector<double> plus_, minus_;
    std::vector<double> in_solvent_; // per mol of solvent
    std::vector<double> gradient_, step_;

    std::vector<double> ln_k_;      // by dissolved Substance, with its activity coefficient
    std::vector<double> dissolved_; // mol per mol of solvent
    std::vector<double> soft_mol_;  // by thing

    // By solid
    std::vector<SolidFate> fate_;
    std::vector<double> size_;     // about the most there could be; mol
    std::vector<double> distance_; // ln(solubility product / ion product)
    std::vector<double> approach_; // how much of that the step takes away
    std::vector<double> solid_mol_, wanted_mol_, solid_step_;

    // Linear equations: one for each column, and in the climb one for each solid in tied_.
    std::vector<double> matrix_, right_;
    std::vector<double> unit_; // of each equation and its unknown
    std::vector<std::size_t> order_;
    std::vector<std::size_t> tied_;

    double tau_ = 0.0;
    double most_mol_ = 0.0;  // of everything
    double spare_mol_ = 0.0; // what the solvent gets besides the film; shrinks with tau
    double solvent_mol_ = 0.0, wanted_solvent_mol_ = 0.0, solvent_step_ = 0.0;
    double gap_ = 0.0;      // room left in the solvent
    double gap_lost_ = 0.0; // how much of that the step takes away
    double water_ = 0.0, water_slope_ = 0.0;
};

} // namespace chemlab::detail
