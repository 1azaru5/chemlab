#pragma once

// Finds the equilibrium for a given choice of saturated solids, from a guess that is not far
// off. Newton's method on the logarithms of the activities, with the ionic strength and the
// amount of water, whose activity follows from how much is dissolved in it, as two more
// unknowns. Which solids are saturated is decided in equilibrium.cpp.
//
// A saturated solid ties the activities of its columns together. That removes one column, its
// pivot, and the amount of the solid drops out of the balances that are left. Those are called
// reduced here.

#include "equilibrium_problem.h"

#include <cstddef>
#include <vector>

namespace chemlab::detail {

class DissolvedEquilibrium {
public:
    // Reserves the memory for the largest problem. Nothing allocates after this.
    DissolvedEquilibrium(const EquilibriumProblem &problem, std::size_t most_columns,
                         std::size_t most_dissolved);

    // The guess, and after solve() the answer.
    std::vector<double> ln_activity; // by column
    double ln_solvent_mol = 0.0;
    double root_strength = 0.0; // the square root of the ionic strength

    // The answer. The balances hold to rounding error for these amounts.
    std::vector<double> mol; // by dissolved Substance
    double water_mol = 0.0;

    // How much of each column there is, in every form and all counted as positive. The balance of
    // a column is off by the rounding error of this.
    std::vector<double> abundance;

    // Which solids are saturated. saturate() returns false, and changes nothing, when the ones
    // before it already tie all columns of the solid.
    void clear_saturated();
    bool saturate(const EquilibriumProblem::Solid &solid);

    // `totals` leaves out what is in the saturated solids. Returns false when the guess was too
    // far off, or when there is no equilibrium with these solids.
    bool solve(const std::vector<double> &totals);
    // After solve(): how much of each column is dissolved, or is water.
    const std::vector<double> &dissolved_total() const { return in_dissolved_; }
    // After solve(): how much has gone into each saturated solid since `totals`. Negative when it
    // dissolved.
    void gained_by_saturated(const std::vector<double> &totals, std::vector<double> &gained) const;
    // After solve(): what one mol of another solid would do if it formed, to first order. Returns
    // by how much the logarithm of its ion product falls, and how much each saturated solid loses.
    double respond(const EquilibriumProblem::Solid &solid, std::vector<double> &lost);

    int steps = 0; // Newton steps since the owner last set this to 0

private:
    void write_row(const EquilibriumProblem::Solid &solid);
    void clean(double *tie) const;
    void reduce(const std::vector<double> &totals);
    void evaluate();
    double merit() const;
    bool find_step();
    void move(double share);
    void finish();
    void add_up_dissolved(const std::vector<double> &amounts, double water,
                          std::vector<double> &sums) const;

    const EquilibriumProblem &problem_;

    // One row per saturated solid, solved for its pivot: counts by column, ln k, and how the
    // solids were combined to get there.
    std::vector<double> ties_;
    std::size_t tie_width_ = 0;
    std::vector<std::size_t> pivots_;
    std::vector<std::size_t> free_; // the columns that are left, in order
    std::vector<double> row_;       // by column

    // The reduced problem. Its terms refer to places in free_.
    struct Reduced {
        std::size_t first_term;
        std::size_t term_count;
        double ln_k;
    };
    std::vector<EquilibriumProblem::Term> terms_;
    std::vector<Reduced> reduced_;  // by dissolved Substance
    std::vector<double> water_row_; // ln activity of water in terms of the free columns
    double water_constant_ = 0.0;
    std::vector<double> target_;

    // The unknowns: ln activity by free column, ln_solvent_mol, root_strength. Each comes with an
    // equation: its balance, the activity of water, the ionic strength.
    std::vector<double> unknowns_, unknowns_before_;
    std::vector<double> error_, scale_, weight_;
    std::vector<double> matrix_, step_;
    std::vector<std::size_t> order_;
    std::vector<double> coefficient_slope_; // of ln activity coefficient with root_strength
    std::vector<double> in_dissolved_;      // by column
    std::vector<double> response_, reduced_row_, fall_, column_fall_;
    double solvent_mol_ = 0.0;
    double water_ = 0.0, water_slope_ = 0.0;
    double charged_mol_ = 0.0; // amount times half the charge squared
};

} // namespace chemlab::detail
