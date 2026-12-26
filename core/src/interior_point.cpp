#include "interior_point.h"

#include "linear_equations.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace chemlab::detail {

using Dissolved = EquilibriumProblem::Dissolved;
using Solid = EquilibriumProblem::Solid;
using Term = EquilibriumProblem::Term;

namespace {

constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr double first_tau = 0.3;
constexpr double tau_ratio = 0.1; // from one to the next
constexpr double last_tau = 5e-10;
// e to this power is still more than 0.
constexpr double smallest_exponent = -690.0;
// The most one step may change the logarithm of an activity.
constexpr double longest_step = 15.0;
// In the guess, solids give way: there is this many times as much of one as there could be when
// it is saturated, and less in proportion to its ion product. So it stays unsaturated.
constexpr double at_saturation = 30.0;
// The guess has this much more solvent than there is water, and keeps this much room in it.
constexpr double spare_solvent = 1.5;
constexpr double spare_room = 0.3;
// Added to the diagonal of equations in which nothing is larger than about 1.
constexpr double least_pivot = 1e-14;

} // namespace

InteriorPoint::InteriorPoint(const EquilibriumProblem &problem, std::size_t most_columns,
                             std::size_t most_dissolved, std::size_t most_solids,
                             std::size_t most_terms)
    : problem_(problem) {
    uses_.reserve(most_terms);
    first_use_.resize(most_columns + 2);
    for (std::vector<double> *by_column :
         {&ln_activity_, &ln_activity_before_, &total_, &abundance_, &plus_, &minus_, &in_solvent_,
          &gradient_, &step_}) {
        by_column->resize(most_columns);
    }
    ln_k_.resize(most_dissolved);
    dissolved_.resize(most_dissolved);
    soft_mol_.resize(most_dissolved + most_solids);
    fate_.resize(most_solids);
    for (std::vector<double> *by_solid :
         {&size_, &distance_, &approach_, &solid_mol_, &wanted_mol_, &solid_step_}) {
        by_solid->resize(most_solids);
    }
    const std::size_t most_equations = 2 * most_columns;
    matrix_.resize(most_equations * most_equations);
    right_.resize(most_equations);
    unit_.resize(most_equations);
    order_.resize(most_equations);
    tied_.reserve(most_columns);
}

bool InteriorPoint::solve(double root_strength) {
    const double ln_kg_per_mol = std::log(problem_.water_kg_per_mol);
    for (std::size_t i = 0; i < problem_.dissolved.size(); ++i) {
        const Dissolved &entry = problem_.dissolved[i];
        ln_k_[i] =
            entry.ln_k - entry.ln_activity_coefficient(root_strength) + ln_kg_per_mol;
    }
    list_uses();
    std::fill_n(fate_.begin(), problem_.solids.size(), SolidFate::gone);
    // Solids that can only dissolve get no special treatment until one of them has formed. Then
    // it is left out, and the rest finds its equilibrium without it. One that neither dissolves
    // nor would form changes its mind every time. That is no reason to go on.
    constexpr int most_rounds = 4;
    for (int round = 0; round < most_rounds; ++round) {
        take_totals();
        guess();
        if (!set_sizes() || !climb()) {
            return false;
        }
        find_fates();
        bool changed = false;
        for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
            const Solid &solid = problem_.solids[p];
            if (solid.can_form) {
                continue;
            }
            constexpr double inaccuracy = 1e-6;
            const bool was_untouched = fate_[p] == SolidFate::untouched;
            const bool is_untouched =
                was_untouched ? distance_[p] < 0.0
                              : solid_mol_[p] - solid.start_mol > inaccuracy * size_[p];
            if (is_untouched != was_untouched) {
                fate_[p] = is_untouched ? SolidFate::untouched : SolidFate::saturated;
                changed = true;
            }
        }
        if (!changed) {
            break;
        }
    }
    return true;
}

double InteriorPoint::root_strength() const {
    double charged = 0.0;
    for (std::size_t i = 0; i < problem_.dissolved.size(); ++i) {
        charged += problem_.dissolved[i].half_charge_squared * dissolved_[i];
    }
    return std::sqrt(charged / problem_.water_kg_per_mol);
}

double InteriorPoint::hydrogen_mol() const {
    double sum = 0.0;
    for (std::size_t i = 0; i < problem_.dissolved.size(); ++i) {
        for (const Term &term : problem_.terms_of(problem_.dissolved[i])) {
            if (term.column == problem_.hydrogen_column) {
                sum += std::abs(term.count) * dissolved_[i] * solvent_mol_;
            }
        }
    }
    return sum;
}

std::span<const Term> InteriorPoint::terms_of_thing(std::size_t thing) const {
    const std::size_t dissolved = problem_.dissolved.size();
    return thing < dissolved ? problem_.terms_of(problem_.dissolved[thing])
                             : problem_.terms_of(problem_.solids[thing - dissolved]);
}

// Sorts all terms by column.
void InteriorPoint::list_uses() {
    const std::size_t things = problem_.dissolved.size() + problem_.solids.size();
    std::fill(first_use_.begin(), first_use_.end(), std::size_t{0});
    for (std::size_t i = 0; i < things; ++i) {
        for (const Term &term : terms_of_thing(i)) {
            ++first_use_[term.column + 2];
        }
    }
    for (std::size_t c = 2; c < first_use_.size(); ++c) {
        first_use_[c] += first_use_[c - 1];
    }
    // This moves the place where each column begins to where it ends, and the next one begins.
    uses_.resize(first_use_.back());
    for (std::size_t i = 0; i < things; ++i) {
        for (const Term &term : terms_of_thing(i)) {
            uses_[first_use_[term.column + 1]++] = {.thing = i, .count = term.count};
        }
    }
}

// How much there is of every column, and the most that its ions allow of every solid.
void InteriorPoint::take_totals() {
    const std::size_t columns = problem_.columns;
    std::copy_n(problem_.dissolved_total.begin(), columns, total_.begin());
    std::copy_n(problem_.dissolved_abundance.begin(), columns, abundance_.begin());
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        const Solid &solid = problem_.solids[p];
        if (takes_part(p) && solid.start_mol > 0.0) {
            for (const Term &term : problem_.terms_of(solid)) {
                total_[term.column] += term.count * solid.start_mol;
                abundance_[term.column] += std::max(term.count, 0.0) * solid.start_mol;
            }
        }
    }
    most_mol_ = 0.0;
    for (std::size_t c = 0; c < columns; ++c) {
        most_mol_ += c == problem_.hydrogen_column ? std::abs(total_[c]) : abundance_[c];
    }
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        size_[p] = most_mol_;
        for (const Term &term : problem_.terms_of(problem_.solids[p])) {
            if (term.count > 0.0 && term.column != problem_.hydrogen_column &&
                term.column != columns - 1) {
                size_[p] = std::min(size_[p], abundance_[term.column] / term.count);
            }
        }
    }
}

// Activities within all limits, for which the balances are nearly right.
void InteriorPoint::guess() {
    const std::size_t water = problem_.columns - 1;
    // With this much solvent there is room for everything to be dissolved.
    solvent_mol_ = std::max(spare_solvent * abundance_[water],
                            2.0 * (most_mol_ - abundance_[water]));
    ln_activity_[water] = -1.0 + std::log(abundance_[water] / solvent_mol_);

    const double ln_solvent_kg = std::log(solvent_mol_ * problem_.water_kg_per_mol);
    for (std::size_t c = 0; c < water; ++c) {
        ln_activity_[c] = c == problem_.hydrogen_column
                              ? -7.0 * std::numbers::ln10
                              : std::log(abundance_[c]) - ln_solvent_kg;
    }
    constexpr int most_tries = 40;
    for (int i = 0; i < most_tries; ++i) {
        soften();
        double room = WaterActivity(ln_activity_[water]).room;
        for (std::size_t j = 0; j < problem_.dissolved.size(); ++j) {
            room -= soft_mol_[j] / solvent_mol_;
        }
        if (room > spare_room) {
            break;
        }
        solvent_mol_ *= 2.0;
    }
}

// The amounts of everything when solids give way. Returns the function that is least when the
// balances hold.
double InteriorPoint::add_up_soft() {
    const std::size_t water = problem_.columns - 1;
    double sum = 0.0;
    for (std::size_t c = 0; c < problem_.columns; ++c) {
        plus_[c] = std::max(-total_[c], 0.0);
        minus_[c] = std::max(total_[c], 0.0);
        sum -= total_[c] * ln_activity_[c];
    }
    const WaterActivity activity(ln_activity_[water]);
    water_slope_ = activity.water_slope;
    plus_[water] += solvent_mol_ * activity.water;
    // The integral of the amount of water over the logarithm of its activity.
    sum += solvent_mol_ * (activity.water + std::max(ln_activity_[water] + 1.0, 0.0));
    const auto add = [&](std::size_t thing, double ln_mol) {
        constexpr double largest_exponent = 300.0;
        const double mol = std::exp(std::clamp(ln_mol, smallest_exponent, largest_exponent));
        soft_mol_[thing] = mol;
        sum += mol;
        for (const Term &term : terms_of_thing(thing)) {
            const double amount = term.count * mol;
            plus_[term.column] += std::max(amount, 0.0);
            minus_[term.column] -= std::min(amount, 0.0);
        }
    };
    const double ln_solvent = std::log(solvent_mol_);
    for (std::size_t i = 0; i < problem_.dissolved.size(); ++i) {
        double ln_mol = ln_k_[i] + ln_solvent;
        for (const Term &term : problem_.terms_of(problem_.dissolved[i])) {
            ln_mol += term.count * ln_activity_[term.column];
        }
        add(i, ln_mol);
    }
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        const std::size_t thing = problem_.dissolved.size() + p;
        soft_mol_[thing] = 0.0;
        if (takes_part(p)) {
            add(thing, std::log(at_saturation * size_[p]) +
                           problem_.ln_product(problem_.solids[p], ln_activity_));
        }
    }
    return sum;
}

// Balances one column after the other, as if the others stayed as they are. That lowers the
// function every time, however far off it is, but the last bit would take forever. Returns the
// logarithm of the worst ratio between the two sides of a balance.
double InteriorPoint::balance_one_by_one() {
    double worst = 0.0;
    for (std::size_t c = 0; c < problem_.columns; ++c) {
        const std::span<const Use> uses(&uses_[first_use_[c]], first_use_[c + 1] - first_use_[c]);
        constexpr int most_steps = 6;
        for (int i = 0; i < most_steps; ++i) {
            double plus = std::max(-total_[c], 0.0), minus = std::max(total_[c], 0.0);
            double plus_slope = 0.0, minus_slope = 0.0;
            if (c + 1 == problem_.columns) {
                const WaterActivity activity(ln_activity_[c]);
                plus += solvent_mol_ * activity.water;
                plus_slope += solvent_mol_ * activity.water_slope;
            }
            for (const Use &use : uses) {
                const double amount = use.count * soft_mol_[use.thing];
                if (amount > 0.0) {
                    plus += amount;
                    plus_slope += use.count * amount;
                } else {
                    minus -= amount;
                    minus_slope += use.count * amount;
                }
            }
            // The logarithm of the ratio is much nearer to linear than the difference.
            const double ln_ratio = std::log(plus / minus);
            const double slope = plus_slope / plus + minus_slope / minus;
            if (!std::isfinite(ln_ratio) || !(slope > 0.0)) {
                break;
            }
            if (i == 0) {
                worst = std::max(worst, std::abs(ln_ratio));
            }
            constexpr double near = 0.3;
            if (std::abs(ln_ratio) < near) {
                break;
            }
            const double step = std::clamp(-ln_ratio / slope, -longest_step, longest_step);
            ln_activity_[c] += step;
            for (const Use &use : uses) {
                constexpr double least = 1e-290, most = 1e200;
                soft_mol_[use.thing] = std::clamp(
                    soft_mol_[use.thing] * std::exp(use.count * step), least, most);
            }
        }
    }
    return worst;
}

// How the function curves, in matrix_ and factorized.
bool InteriorPoint::build_soft_matrix() {
    const std::size_t n = problem_.columns;
    std::fill_n(matrix_.begin(), n * n, 0.0);
    for (std::size_t i = 0; i < problem_.dissolved.size() + problem_.solids.size(); ++i) {
        add_to_matrix(terms_of_thing(i), soft_mol_[i], n);
    }
    matrix_[n * n - 1] += water_slope_ * solvent_mol_;
    for (std::size_t c = 0; c < n; ++c) {
        unit_[c] = 1.0 / std::sqrt(matrix_[c * n + c]);
    }
    return factorize_matrix(n);
}

// By how much the step changes the logarithm of any amount.
double InteriorPoint::largest_soft_change() const {
    double largest = std::abs(step_[problem_.columns - 1]);
    for (std::size_t i = 0; i < problem_.dissolved.size() + problem_.solids.size(); ++i) {
        if (soft_mol_[i] > 0.0) {
            double change = 0.0;
            for (const Term &term : terms_of_thing(i)) {
                change += term.count * step_[term.column];
            }
            largest = std::max(largest, std::abs(change));
        }
    }
    return largest;
}

// Balances all columns, with the solvent held and with solids that give way. The result of
// add_up_soft() is convex, and Newton's method finds where it is least when a step that does not
// lower it is cut short.
void InteriorPoint::soften() {
    const std::size_t n = problem_.columns;
    double here = add_up_soft();
    constexpr int most_steps = 200;
    for (int i = 0; i < most_steps; ++i) {
        const int most_sweeps = i == 0 ? 6 : 1;
        for (int sweep = 0; sweep < most_sweeps; ++sweep) {
            constexpr double near = 0.7;
            if (balance_one_by_one() < near) {
                break;
            }
        }
        here = add_up_soft();
        ++steps;
        if (!build_soft_matrix()) {
            return;
        }
        for (std::size_t c = 0; c < n; ++c) {
            right_[c] = minus_[c] - plus_[c];
        }
        solve_for_right(n);
        std::copy_n(right_.begin(), n, step_.begin());
        const double change = largest_soft_change();
        double longest = 0.0;
        for (std::size_t c = 0; c < n; ++c) {
            longest = std::max(longest, std::abs(step_[c]));
        }
        const double scale = std::min(1.0, longest_step / longest);
        double down = 0.0, turnover = 0.0;
        for (std::size_t c = 0; c < n; ++c) {
            step_[c] *= scale;
            down += (plus_[c] - minus_[c]) * step_[c];
            turnover += (plus_[c] + minus_[c]) * std::abs(ln_activity_[c]);
            ln_activity_before_[c] = ln_activity_[c];
        }
        if (!(down < 0.0)) {
            return;
        }
        const double rounding = 1e-14 * turnover;
        for (double share = 1.0;; share *= 0.3) {
            for (std::size_t c = 0; c < n; ++c) {
                ln_activity_[c] = ln_activity_before_[c] + share * step_[c];
            }
            if (add_up_soft() <= here + 1e-4 * share * down + rounding) {
                break;
            }
            if (share < 1e-12) {
                return;
            }
        }
        // The balances alone do not tell: something scarce, such as the water in a dry salt, may
        // be the difference between two of them. The step does.
        constexpr double near = 0.5;
        if (change < near) {
            return;
        }
    }
}

// The size of a solid is how much of it would change its own ion product by a factor of e. So
// it is limited by whatever is scarce, be it an ion or the water in something nearly dry.
bool InteriorPoint::set_sizes() {
    const std::size_t n = problem_.columns;
    if (!build_soft_matrix()) {
        return false;
    }
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        if (takes_part(p)) {
            const std::span<const Term> terms = problem_.terms_of(problem_.solids[p]);
            std::fill_n(right_.begin(), n, 0.0);
            for (const Term &term : terms) {
                right_[term.column] = term.count;
            }
            solve_for_right(n);
            double response = 0.0;
            for (const Term &term : terms) {
                response += term.count * right_[term.column];
            }
            if (!(response > 0.0)) {
                return false;
            }
            size_[p] = 1.0 / response;
        }
    }
    return true;
}

// How much is dissolved, and how far away the limits are. False when past one of them.
bool InteriorPoint::measure() {
    const std::size_t columns = problem_.columns;
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        distance_[p] = -problem_.ln_product(problem_.solids[p], ln_activity_);
        if (takes_part(p) && !(distance_[p] > 0.0)) {
            return false;
        }
    }
    const WaterActivity activity(ln_activity_[columns - 1]);
    gap_ = activity.room;
    water_ = activity.water;
    water_slope_ = activity.water_slope;
    std::fill_n(in_solvent_.begin(), columns, 0.0);
    in_solvent_[columns - 1] = water_;
    for (std::size_t i = 0; i < problem_.dissolved.size(); ++i) {
        const std::span<const Term> terms = problem_.terms_of(problem_.dissolved[i]);
        double exponent = ln_k_[i];
        for (const Term &term : terms) {
            exponent += term.count * ln_activity_[term.column];
        }
        if (exponent > 1.0) {
            return false; // no activity of water leaves that much room
        }
        const double mol = std::exp(std::max(exponent, smallest_exponent));
        dissolved_[i] = mol;
        gap_ -= mol;
        for (const Term &term : terms) {
            in_solvent_[term.column] += term.count * mol;
        }
    }
    return gap_ > 0.0;
}

// The amounts that go with the present distances and tau, and how much of each column is left
// over then. That is the gradient of the function to climb.
void InteriorPoint::pull() {
    wanted_solvent_mol_ = (problem_.film_mol + spare_mol_) / gap_;
    for (std::size_t c = 0; c < problem_.columns; ++c) {
        gradient_[c] = total_[c] - wanted_solvent_mol_ * in_solvent_[c];
    }
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        if (takes_part(p)) {
            wanted_mol_[p] = tau_ * size_[p] / distance_[p];
            for (const Term &term : problem_.terms_of(problem_.solids[p])) {
                gradient_[term.column] -= term.count * wanted_mol_[p];
            }
        }
    }
}

void InteriorPoint::add_to_matrix(std::span<const Term> terms, double weight,
                                  std::size_t width) {
    for (const Term &term : terms) {
        const double part = weight * term.count;
        for (const Term &other : terms) {
            matrix_[term.column * width + other.column] += part * other.count;
        }
    }
}

// Amounts differ by many powers of ten, so every equation and its unknown get their unit first.
bool InteriorPoint::factorize_matrix(std::size_t width) {
    for (std::size_t i = 0; i < width; ++i) {
        for (std::size_t j = 0; j < width; ++j) {
            matrix_[i * width + j] *= unit_[i] * unit_[j];
        }
    }
    for (std::size_t c = 0; c < problem_.columns; ++c) {
        matrix_[c * width + c] += least_pivot;
    }
    return factorize(matrix_.data(), order_.data(), width);
}

void InteriorPoint::solve_for_right(std::size_t width) {
    for (std::size_t i = 0; i < width; ++i) {
        right_[i] *= unit_[i];
    }
    substitute(matrix_.data(), order_.data(), right_.data(), width);
    for (std::size_t i = 0; i < width; ++i) {
        right_[i] *= unit_[i];
    }
}

// What Newton's method has to know about the present point. It solves for the activities and all
// amounts together, but most of the amounts are eliminated. That would give a solid that is
// nearly saturated a weight of amount / distance, in which everything scarce drowns. So those
// keep an equation of their own. The matrix does not depend on tau.
bool InteriorPoint::build_matrix() {
    const std::size_t n = problem_.columns;
    tied_.clear();
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        constexpr double close = 1e-3;
        if (takes_part(p) && distance_[p] < close && tied_.size() < n) {
            tied_.push_back(p);
        }
    }
    const std::size_t width = n + tied_.size();
    std::fill_n(matrix_.begin(), width * width, 0.0);
    for (std::size_t i = 0; i < problem_.dissolved.size(); ++i) {
        add_to_matrix(problem_.terms_of(problem_.dissolved[i]), dissolved_[i] * solvent_mol_,
                      width);
    }
    matrix_[(n - 1) * width + n - 1] += water_slope_ * solvent_mol_;
    std::size_t next_tied = 0;
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        if (next_tied < tied_.size() && tied_[next_tied] == p) {
            ++next_tied;
        } else if (takes_part(p)) {
            add_to_matrix(problem_.terms_of(problem_.solids[p]), solid_mol_[p] / distance_[p],
                          width);
        }
    }
    const double stiffness = solvent_mol_ / gap_;
    for (std::size_t c = 0; c < n; ++c) {
        for (std::size_t d = 0; d < n; ++d) {
            matrix_[c * width + d] += stiffness * in_solvent_[c] * in_solvent_[d];
        }
        unit_[c] = matrix_[c * width + c];
    }
    for (std::size_t q = 0; q < tied_.size(); ++q) {
        const std::size_t p = tied_[q];
        const std::size_t row = n + q;
        for (const Term &term : problem_.terms_of(problem_.solids[p])) {
            matrix_[row * width + term.column] = matrix_[term.column * width + row] = term.count;
            unit_[term.column] += term.count * term.count * solid_mol_[p];
        }
        matrix_[row * width + row] = -distance_[p] / solid_mol_[p];
        unit_[row] = std::sqrt(solid_mol_[p]);
    }
    for (std::size_t c = 0; c < n; ++c) {
        unit_[c] = 1.0 / std::sqrt(unit_[c]);
    }
    return factorize_matrix(width);
}

void InteriorPoint::find_step() {
    const std::size_t n = problem_.columns;
    std::copy_n(gradient_.begin(), n, right_.begin());
    for (std::size_t q = 0; q < tied_.size(); ++q) {
        const std::size_t p = tied_[q];
        for (const Term &term : problem_.terms_of(problem_.solids[p])) {
            right_[term.column] += term.count * (wanted_mol_[p] - solid_mol_[p]);
        }
        right_[n + q] = distance_[p] * (1.0 - wanted_mol_[p] / solid_mol_[p]);
    }
    solve_for_right(n + tied_.size());
    std::copy_n(right_.begin(), n, step_.begin());

    gap_lost_ = 0.0;
    for (std::size_t c = 0; c < n; ++c) {
        gap_lost_ += in_solvent_[c] * step_[c];
    }
    solvent_step_ = wanted_solvent_mol_ - solvent_mol_ + solvent_mol_ / gap_ * gap_lost_;
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        if (takes_part(p)) {
            approach_[p] = 0.0;
            for (const Term &term : problem_.terms_of(problem_.solids[p])) {
                approach_[p] += term.count * step_[term.column];
            }
            solid_step_[p] =
                wanted_mol_[p] - solid_mol_[p] + solid_mol_[p] / distance_[p] * approach_[p];
        }
    }
    for (std::size_t q = 0; q < tied_.size(); ++q) {
        const std::size_t p = tied_[q];
        solid_step_[p] = right_[n + q];
        approach_[p] =
            distance_[p] * (1.0 + (solid_step_[p] - wanted_mol_[p]) / solid_mol_[p]);
    }
}

// By how much the step changes the logarithm of any activity, or any distance relative to what
// it is.
double InteriorPoint::largest_change() const {
    double largest = std::abs(gap_lost_) / gap_;
    for (std::size_t c = 0; c < problem_.columns; ++c) {
        largest = std::max(largest, std::abs(step_[c]));
    }
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        if (takes_part(p)) {
            largest = std::max(largest, std::abs(approach_[p]) / distance_[p]);
        }
    }
    return largest;
}

// How steep the function is along the step.
double InteriorPoint::slope() const {
    double sum = 0.0;
    for (std::size_t c = 0; c < problem_.columns; ++c) {
        sum += gradient_[c] * step_[c];
    }
    return sum;
}

bool InteriorPoint::climb() {
    if (!measure()) {
        return false;
    }
    tau_ = first_tau;
    spare_mol_ = tau_ * most_mol_;
    pull();
    solvent_mol_ = wanted_solvent_mol_;
    std::copy_n(wanted_mol_.begin(), problem_.solids.size(), solid_mol_.begin());

    double change_before = infinity; // by the last step, if it had the same tau
    constexpr int most_steps = 300;
    for (int i = 0; i < most_steps; ++i) {
        if (!build_matrix()) {
            return false;
        }
        ++steps;
        find_step();
        double change = largest_change();
        constexpr double small = 0.5;
        if (change < small) {
            if (tau_ < last_tau) {
                // When the steps get hardly any shorter, the rest is rounding.
                if (change < 1e-3 || change > 0.5 * change_before) {
                    return true;
                }
            } else {
                tau_ *= tau_ratio;
                // Where the solvent is not nearly full in the end, as in a dry salt, only the film
                // keeps it there, and that may be much less than this.
                constexpr double nearly_full = 1e-3;
                spare_mol_ = tau_ < last_tau && gap_ > nearly_full ? 0.0 : tau_ * most_mol_;
                pull();
                find_step();
                change = infinity;
            }
        }

        // Most of the way to the nearest limit at most.
        constexpr double most_of_it = 0.98;
        double share = 1.0;
        for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
            if (takes_part(p) && share * approach_[p] > most_of_it * distance_[p]) {
                share = most_of_it * distance_[p] / approach_[p];
            }
        }
        for (std::size_t c = 0; c < problem_.columns; ++c) {
            ln_activity_before_[c] = ln_activity_[c];
            if (share * std::abs(step_[c]) > longest_step) {
                share = longest_step / std::abs(step_[c]);
            }
        }
        // The function curves downwards, so it has not dropped yet where it still rises, and
        // hardly where it falls less steeply than it rose. Its slope is known much more exactly
        // than its height.
        const double gain = slope();
        constexpr double least_share = 1e-15;
        for (;; share *= 0.5) {
            for (std::size_t c = 0; c < problem_.columns; ++c) {
                ln_activity_[c] = ln_activity_before_[c] + share * step_[c];
            }
            if (measure()) {
                pull();
                if (slope() >= -0.8 * std::abs(gain)) {
                    break;
                }
            }
            if (share < least_share) {
                return false;
            }
        }
        change_before = change;

        // The amounts take a share of their own, but stay within reach of those wanted.
        double amount_share = 1.0;
        if (solvent_step_ < 0.0) {
            amount_share = std::min(amount_share, -most_of_it * solvent_mol_ / solvent_step_);
        }
        for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
            if (takes_part(p) && solid_step_[p] < 0.0) {
                amount_share =
                    std::min(amount_share, -most_of_it * solid_mol_[p] / solid_step_[p]);
            }
        }
        constexpr double reach = 1e10;
        const auto next = [&](double mol, double step, double wanted) {
            return std::clamp(mol + amount_share * step, wanted / reach, wanted * reach);
        };
        solvent_mol_ = next(solvent_mol_, solvent_step_, wanted_solvent_mol_);
        for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
            if (takes_part(p)) {
                solid_mol_[p] = next(solid_mol_[p], solid_step_[p], wanted_mol_[p]);
            }
        }
    }
    return false;
}

// Which solids there are. The amount of each times its distance is proportional to tau. So if
// tau went on shrinking, one of the two would stay as it is and the other would shrink with it.
void InteriorPoint::find_fates() {
    const std::size_t n = problem_.columns;
    for (std::size_t c = 0; c < n; ++c) {
        right_[c] = -spare_mol_ / gap_ * in_solvent_[c];
    }
    std::size_t next_tied = 0;
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        if (next_tied < tied_.size() && tied_[next_tied] == p) {
            right_[n + next_tied++] = -distance_[p] * wanted_mol_[p] / solid_mol_[p];
        } else if (takes_part(p)) {
            for (const Term &term : problem_.terms_of(problem_.solids[p])) {
                right_[term.column] -= term.count * wanted_mol_[p];
            }
        }
    }
    solve_for_right(n + tied_.size()); // how everything changes with ln tau
    next_tied = 0;
    for (std::size_t p = 0; p < problem_.solids.size(); ++p) {
        double distance_change = 0.0; // relative
        if (next_tied < tied_.size() && tied_[next_tied] == p) {
            distance_change = (wanted_mol_[p] - right_[n + next_tied++]) / solid_mol_[p];
        } else if (takes_part(p)) {
            for (const Term &term : problem_.terms_of(problem_.solids[p])) {
                distance_change -= term.count * right_[term.column] / distance_[p];
            }
        }
        if (takes_part(p)) {
            fate_[p] = distance_change > 0.5 ? SolidFate::saturated : SolidFate::gone;
        }
    }
}

} // namespace chemlab::detail
