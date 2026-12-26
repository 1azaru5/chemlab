#include "dissolved_equilibrium.h"

#include "linear_equations.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace chemlab::detail {

using Term = EquilibriumProblem::Term;

namespace {

// Counts are small fractions, so what rounding leaves of a zero is far below this.
constexpr double least_count = 1e-9;
// e to these powers can still be squared and added up.
constexpr double largest_exponent = 300.0;
constexpr double smallest_exponent = -690.0;

} // namespace

DissolvedEquilibrium::DissolvedEquilibrium(const EquilibriumProblem &problem,
                                           std::size_t most_columns, std::size_t most_dissolved)
    : problem_(problem) {
    for (std::vector<double> *by_column :
         {&ln_activity, &abundance, &row_, &water_row_, &target_, &in_dissolved_, &reduced_row_,
          &column_fall_}) {
        by_column->resize(most_columns);
    }
    mol.resize(most_dissolved);
    fall_.resize(most_dissolved);
    coefficient_slope_.resize(most_dissolved);
    ties_.resize(most_columns * (2 * most_columns + 1));
    pivots_.reserve(most_columns);
    free_.reserve(most_columns);
    terms_.reserve(most_dissolved * most_columns);
    reduced_.reserve(most_dissolved);
    const std::size_t most_unknowns = most_columns + 2;
    for (std::vector<double> *by_unknown :
         {&unknowns_, &unknowns_before_, &error_, &scale_, &weight_, &step_, &response_}) {
        by_unknown->resize(most_unknowns);
    }
    matrix_.resize(most_unknowns * most_unknowns);
    order_.resize(most_unknowns);
}

void DissolvedEquilibrium::clear_saturated() {
    tie_width_ = 2 * problem_.columns + 1;
    pivots_.clear();
    free_.clear();
    for (std::size_t c = 0; c < problem_.columns; ++c) {
        free_.push_back(c);
    }
}

void DissolvedEquilibrium::write_row(const EquilibriumProblem::Solid &solid) {
    std::fill_n(row_.begin(), problem_.columns, 0.0);
    for (const Term &term : problem_.terms_of(solid)) {
        row_[term.column] = term.count;
    }
}

// Sets what rounding left of a zero back to zero. Otherwise something plentiful would leave its
// rounding error in something scarce that has nothing to do with it.
void DissolvedEquilibrium::clean(double *tie) const {
    for (std::size_t c = 0; c < tie_width_; ++c) {
        if (std::abs(tie[c]) < least_count && c != problem_.columns) {
            tie[c] = 0.0;
        }
    }
}

bool DissolvedEquilibrium::saturate(const EquilibriumProblem::Solid &solid) {
    const std::size_t columns = problem_.columns;
    const std::size_t index = pivots_.size();
    if (index == columns) {
        return false;
    }
    write_row(solid);
    double *tie = &ties_[index * tie_width_];
    std::copy_n(row_.begin(), columns, tie);
    std::fill_n(tie + columns, columns + 1, 0.0);
    tie[columns] = -solid.ln_k;
    tie[columns + 1 + index] = 1.0;
    for (std::size_t r = 0; r < index; ++r) {
        const double *other = &ties_[r * tie_width_];
        if (const double times = tie[pivots_[r]]; times != 0.0) {
            for (std::size_t c = 0; c < tie_width_; ++c) {
                tie[c] -= times * other[c];
            }
            tie[pivots_[r]] = 0.0;
        }
    }
    clean(tie);

    // The pivot is the column with the least to go round. Its balance yields the amount of the
    // solid and is subtracted from the other balances, where something small does no harm. The
    // other way round, a trace of iron hydroxide would drown in the balance of H+.
    std::size_t pivot = columns;
    double least = std::numeric_limits<double>::infinity();
    for (std::size_t c = 0; c < columns; ++c) {
        if (tie[c] != 0.0 && abundance[c] / std::abs(tie[c]) < least) {
            least = abundance[c] / std::abs(tie[c]);
            pivot = c;
        }
    }
    if (pivot == columns) {
        return false;
    }

    const double inverse = 1.0 / tie[pivot];
    for (std::size_t c = 0; c < tie_width_; ++c) {
        tie[c] *= inverse;
    }
    tie[pivot] = 1.0;
    for (std::size_t r = 0; r < index; ++r) {
        double *other = &ties_[r * tie_width_];
        if (const double times = other[pivot]; times != 0.0) {
            for (std::size_t c = 0; c < tie_width_; ++c) {
                other[c] -= times * tie[c];
            }
            other[pivot] = 0.0;
            clean(other);
        }
    }
    pivots_.push_back(pivot);
    std::erase(free_, pivot);
    return true;
}

// Rewrites everything in terms of the free columns.
void DissolvedEquilibrium::reduce(const std::vector<double> &totals) {
    const std::size_t left = free_.size();
    const std::size_t water = problem_.columns - 1;
    terms_.clear();
    reduced_.clear();
    std::fill_n(row_.begin(), problem_.columns, 0.0);
    for (const EquilibriumProblem::Dissolved &entry : problem_.dissolved) {
        Reduced reduced{.first_term = terms_.size(), .term_count = 0, .ln_k = entry.ln_k};
        for (const Term &term : problem_.terms_of(entry)) {
            row_[term.column] = term.count;
        }
        for (std::size_t r = 0; r < pivots_.size(); ++r) {
            if (const double times = row_[pivots_[r]]; times != 0.0) {
                const double *tie = &ties_[r * tie_width_];
                for (const std::size_t c : free_) {
                    row_[c] -= times * tie[c];
                }
                row_[pivots_[r]] = 0.0;
                reduced.ln_k += times * tie[problem_.columns];
            }
        }
        for (std::size_t k = 0; k < left; ++k) {
            if (std::abs(row_[free_[k]]) > least_count) {
                terms_.push_back({.column = k, .count = row_[free_[k]]});
            }
            row_[free_[k]] = 0.0;
        }
        reduced.term_count = terms_.size() - reduced.first_term;
        reduced_.push_back(reduced);
    }
    for (std::size_t k = 0; k < left; ++k) {
        target_[k] = totals[free_[k]];
        for (std::size_t r = 0; r < pivots_.size(); ++r) {
            target_[k] -= totals[pivots_[r]] * ties_[r * tie_width_ + free_[k]];
        }
        unknowns_[k] = ln_activity[free_[k]];
        water_row_[k] = free_[k] == water ? 1.0 : 0.0;
    }
    water_constant_ = 0.0;
    for (std::size_t r = 0; r < pivots_.size(); ++r) {
        if (pivots_[r] == water) {
            const double *tie = &ties_[r * tie_width_];
            for (std::size_t k = 0; k < left; ++k) {
                water_row_[k] = -tie[free_[k]];
            }
            water_constant_ = tie[problem_.columns];
        }
    }
    unknowns_[left] = ln_solvent_mol;
    unknowns_[left + 1] = root_strength;
}

// The amounts that belong to the present unknowns, and by how much every equation is off.
void DissolvedEquilibrium::evaluate() {
    ++steps;
    const std::size_t left = free_.size();
    solvent_mol_ = std::exp(std::clamp(unknowns_[left], smallest_exponent, largest_exponent));
    double ln_water_activity = water_constant_;
    for (std::size_t k = 0; k < left; ++k) {
        ln_water_activity += water_row_[k] * unknowns_[k];
    }
    const WaterActivity activity(ln_water_activity);
    water_ = activity.water;
    water_slope_ = activity.water_slope;
    water_mol = solvent_mol_ * water_;
    for (std::size_t k = 0; k < left; ++k) {
        const double amount = water_row_[k] * water_mol;
        error_[k] = amount - target_[k];
        scale_[k] = std::abs(amount) + std::abs(target_[k]);
    }

    const double solvent_kg = solvent_mol_ * problem_.water_kg_per_mol;
    const double ln_solvent_kg = std::log(solvent_kg);
    const double root = unknowns_[left + 1];
    double dissolved_mol = problem_.film_mol;
    charged_mol_ = 0.0;
    for (std::size_t i = 0; i < reduced_.size(); ++i) {
        const EquilibriumProblem::Dissolved &entry = problem_.dissolved[i];
        const std::span<const Term> terms(&terms_[reduced_[i].first_term],
                                          reduced_[i].term_count);
        double exponent = reduced_[i].ln_k - entry.ln_activity_coefficient(root) + ln_solvent_kg;
        for (const Term &term : terms) {
            exponent += term.count * unknowns_[term.column];
        }
        mol[i] = std::exp(std::clamp(exponent, smallest_exponent, largest_exponent));
        coefficient_slope_[i] = entry.coefficient_slope(root);
        for (const Term &term : terms) {
            const double amount = term.count * mol[i];
            error_[term.column] += amount;
            scale_[term.column] += std::abs(amount);
        }
        dissolved_mol += mol[i];
        charged_mol_ += entry.half_charge_squared * mol[i];
    }
    error_[left] = dissolved_mol / solvent_mol_ - activity.room;
    scale_[left] = 1.0;
    error_[left + 1] = std::sqrt(charged_mol_ / solvent_kg) - root;
    scale_[left + 1] = 1.0;
}

// By how much everything is off, as one number. The weights are those of the last step, so that
// it can be compared with what it was before.
double DissolvedEquilibrium::merit() const {
    double sum = 0.0;
    for (std::size_t j = 0; j < free_.size() + 2; ++j) {
        const double share = error_[j] * weight_[j];
        sum += share * share;
    }
    return sum;
}

// Newton's method for all unknowns at once.
bool DissolvedEquilibrium::find_step() {
    const std::size_t left = free_.size();
    const std::size_t width = left + 2;
    const std::size_t solvent = left; // the unknown, and the equation for the activity of water
    const std::size_t strength = left + 1;
    std::fill_n(matrix_.begin(), width * width, 0.0);
    double *for_water = &matrix_[solvent * width];
    double *for_strength = &matrix_[strength * width];
    double dissolved_slope = 0.0, charged_slope = 0.0;
    for (std::size_t i = 0; i < reduced_.size(); ++i) {
        const std::span<const Term> terms(&terms_[reduced_[i].first_term],
                                          reduced_[i].term_count);
        const double charged = problem_.dissolved[i].half_charge_squared * mol[i];
        for (const Term &term : terms) {
            const double amount = term.count * mol[i];
            double *balance = &matrix_[term.column * width];
            for (const Term &other : terms) {
                balance[other.column] += amount * other.count;
            }
            balance[solvent] += amount;
            balance[strength] -= amount * coefficient_slope_[i];
            for_water[term.column] += amount;
            for_strength[term.column] += term.count * charged;
        }
        dissolved_slope += mol[i] * coefficient_slope_[i];
        charged_slope += charged * coefficient_slope_[i];
    }
    for (std::size_t k = 0; k < left; ++k) {
        if (water_row_[k] != 0.0) {
            double *balance = &matrix_[k * width];
            balance[solvent] += water_row_[k] * water_mol;
            for (std::size_t l = 0; l < left; ++l) {
                balance[l] += water_row_[k] * water_slope_ * solvent_mol_ * water_row_[l];
            }
        }
        for_water[k] = for_water[k] / solvent_mol_ + water_row_[k] * water_;
    }
    for_water[solvent] = -problem_.film_mol / solvent_mol_;
    for_water[strength] = -dissolved_slope / solvent_mol_;

    const double solvent_kg = solvent_mol_ * problem_.water_kg_per_mol;
    const double slope = charged_mol_ > 0.0 ? 0.5 / std::sqrt(charged_mol_ * solvent_kg) : 0.0;
    for (std::size_t k = 0; k < left; ++k) {
        for_strength[k] *= slope;
    }
    for_strength[strength] = -1.0 - slope * charged_slope;

    for (std::size_t j = 0; j < width; ++j) {
        for (std::size_t l = 0; l < width; ++l) {
            matrix_[j * width + l] *= weight_[j];
        }
        step_[j] = -error_[j] * weight_[j];
    }
    if (!factorize(matrix_.data(), order_.data(), width)) {
        return false;
    }
    substitute(matrix_.data(), order_.data(), step_.data(), width);
    return std::all_of(step_.begin(), step_.begin() + static_cast<std::ptrdiff_t>(width),
                       [](double step) { return std::isfinite(step); });
}

// Goes a share of the last step, from where that one began.
void DissolvedEquilibrium::move(double share) {
    const std::size_t strength = free_.size() + 1;
    for (std::size_t j = 0; j <= strength; ++j) {
        unknowns_[j] = unknowns_before_[j] + share * step_[j];
    }
    unknowns_[strength] = std::max(unknowns_[strength], 0.1 * unknowns_before_[strength]);
}

// The last step is so short that the amounts change in proportion to it. To first order in it
// the balances hold exactly, so taking the amounts from there leaves only rounding errors.
void DissolvedEquilibrium::finish() {
    const std::size_t left = free_.size();
    for (std::size_t i = 0; i < reduced_.size(); ++i) {
        double change = step_[left] - coefficient_slope_[i] * step_[left + 1];
        for (std::size_t t = 0; t < reduced_[i].term_count; ++t) {
            const Term &term = terms_[reduced_[i].first_term + t];
            change += term.count * step_[term.column];
        }
        mol[i] += mol[i] * change;
    }
    double activity_change = 0.0;
    for (std::size_t k = 0; k < left; ++k) {
        activity_change += water_row_[k] * step_[k];
    }
    water_mol += water_mol * step_[left] + solvent_mol_ * water_slope_ * activity_change;

    for (std::size_t k = 0; k < left; ++k) {
        ln_activity[free_[k]] = unknowns_[k] + step_[k];
    }
    for (std::size_t r = 0; r < pivots_.size(); ++r) {
        const double *tie = &ties_[r * tie_width_];
        double sum = tie[problem_.columns];
        for (const std::size_t c : free_) {
            sum -= tie[c] * ln_activity[c];
        }
        ln_activity[pivots_[r]] = sum;
    }
    ln_solvent_mol = unknowns_[left] + step_[left];
    root_strength = unknowns_[left + 1] + step_[left + 1];
    add_up_dissolved(mol, water_mol, in_dissolved_);
}

bool DissolvedEquilibrium::solve(const std::vector<double> &totals) {
    reduce(totals);
    const std::size_t left = free_.size();
    const std::size_t width = left + 2;
    constexpr int most_steps = 25;
    constexpr double short_step = 1e-6;
    constexpr double rounding = 1e-13;
    constexpr double least_share = 1e-3;
    // From here on Newton's method finds its way without supervision.
    constexpr double almost_there = 1e-4;
    double share = 0.0; // of the last step that was taken; 0 before the first one
    double merit_before = 0.0;
    for (int i = 0; i < most_steps; ++i) {
        evaluate();
        // A step that made things worse was too long.
        if (share > least_share) {
            const double now = merit();
            if (!(now < merit_before) && !(now < almost_there)) {
                share *= 0.4;
                move(share);
                continue;
            }
        }
        double worst = 0.0;
        for (std::size_t j = 0; j < width; ++j) {
            weight_[j] = scale_[j] > 0.0 ? 1.0 / scale_[j] : 1.0;
            worst = std::max(worst, std::abs(error_[j]) * weight_[j]);
        }
        merit_before = merit();
        if (!find_step()) {
            return false;
        }
        double longest = 0.0;
        for (std::size_t j = 0; j < width; ++j) {
            longest = std::max(longest, std::abs(step_[j]));
        }
        if (longest < short_step || worst < rounding) {
            finish();
            return true;
        }
        // What counts is how much the amounts change. Drying up changes the activities just as
        // much the other way.
        double change = 0.25 * std::abs(step_[left]);
        for (std::size_t k = 0; k < left; ++k) {
            change = std::max(change, std::abs(step_[k] + step_[left]));
        }
        constexpr double most_change = 4.0;
        if (change > most_change) {
            for (std::size_t j = 0; j < width; ++j) {
                step_[j] *= most_change / change;
            }
        }
        std::copy_n(unknowns_.begin(), width, unknowns_before_.begin());
        share = 1.0;
        move(share);
    }
    return false;
}

// How much of each column goes into these amounts of what is dissolved and of water.
void DissolvedEquilibrium::add_up_dissolved(const std::vector<double> &amounts, double water,
                                            std::vector<double> &sums) const {
    std::fill_n(sums.begin(), problem_.columns, 0.0);
    for (std::size_t i = 0; i < problem_.dissolved.size(); ++i) {
        for (const Term &term : problem_.terms_of(problem_.dissolved[i])) {
            sums[term.column] += term.count * amounts[i];
        }
    }
    sums[problem_.columns - 1] += water;
}

void DissolvedEquilibrium::gained_by_saturated(const std::vector<double> &totals,
                                               std::vector<double> &gained) const {
    std::fill_n(gained.begin(), pivots_.size(), 0.0);
    for (std::size_t r = 0; r < pivots_.size(); ++r) {
        const double left = totals[pivots_[r]] - in_dissolved_[pivots_[r]];
        for (std::size_t q = 0; q < pivots_.size(); ++q) {
            gained[q] += left * ties_[r * tie_width_ + problem_.columns + 1 + q];
        }
    }
}

double DissolvedEquilibrium::respond(const EquilibriumProblem::Solid &solid,
                                     std::vector<double> &lost) {
    // The balances that are left lose what the solid takes from them. The last step of solve()
    // has left the equations that say what follows from that.
    const std::size_t left = free_.size();
    write_row(solid);
    for (std::size_t k = 0; k < left; ++k) {
        double count = row_[free_[k]];
        for (std::size_t r = 0; r < pivots_.size(); ++r) {
            count -= row_[pivots_[r]] * ties_[r * tie_width_ + free_[k]];
        }
        reduced_row_[k] = std::abs(count) < least_count ? 0.0 : count;
        response_[k] = reduced_row_[k] * weight_[k];
    }
    response_[left] = response_[left + 1] = 0.0;
    substitute(matrix_.data(), order_.data(), response_.data(), left + 2);

    double product_fall = 0.0, water_activity_fall = 0.0;
    for (std::size_t k = 0; k < left; ++k) {
        product_fall += reduced_row_[k] * response_[k];
        water_activity_fall += water_row_[k] * response_[k];
    }
    for (std::size_t i = 0; i < reduced_.size(); ++i) {
        double fall = response_[left] - coefficient_slope_[i] * response_[left + 1];
        for (std::size_t t = 0; t < reduced_[i].term_count; ++t) {
            const Term &term = terms_[reduced_[i].first_term + t];
            fall += term.count * response_[term.column];
        }
        fall_[i] = mol[i] * fall;
    }
    const double water_fall =
        water_mol * response_[left] + solvent_mol_ * water_slope_ * water_activity_fall;
    add_up_dissolved(fall_, water_fall, column_fall_);
    std::fill_n(lost.begin(), pivots_.size(), 0.0);
    for (std::size_t r = 0; r < pivots_.size(); ++r) {
        const double taken = row_[pivots_[r]] - column_fall_[pivots_[r]];
        for (std::size_t q = 0; q < pivots_.size(); ++q) {
            lost[q] += taken * ties_[r * tie_width_ + problem_.columns + 1 + q];
        }
    }
    return product_fall;
}

} // namespace chemlab::detail
