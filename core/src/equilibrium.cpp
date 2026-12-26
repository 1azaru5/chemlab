#include "chemlab/equilibrium.h"

#include "debye_huckel.h"
#include "dissolved_equilibrium.h"
#include "equilibrium_problem.h"
#include "interior_point.h"
#include "reaction_table.h"

#include "chemlab/constants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <limits>
#include <numbers>
#include <span>
#include <utility>

namespace chemlab {

using detail::DissolvedSubstance;
using detail::EquilibriumProblem;
using detail::Makeup;
using detail::Part;
using detail::PurePhase;
using detail::ReactionTable;
using detail::SolidFate;
using detail::Warmth;

namespace {

constexpr double infinity = std::numeric_limits<double>::infinity();
// Less than this is treated as nothing. Smaller numbers begin to lose digits.
constexpr double least_mol = 1e-290;
// A solid is at equilibrium when the logarithm of its ion product is this close to its constant.
constexpr double saturation_tolerance = 1e-9;
// The film of water that a dry salt keeps, as a share of all the water in it.
constexpr double film_share = 1e-6;

// Interactions start at the first ionic strength and stop growing at the second, that of 36 %
// hydrochloric acid, the strongest solution they were fitted to. In mol/kg.
constexpr double least_strength = 1.0;
constexpr double most_strength = 16.0;
// The solution is done when the interactions it was solved with are this close to its own, in ln
// of an activity coefficient.
constexpr double interaction_tolerance = 1e-9;
constexpr double most_change = 4.0; // of ln of an activity coefficient, in one round

std::size_t count_terms(const ReactionTable &table) {
    std::size_t terms = 0;
    for (const DissolvedSubstance &entry : table.dissolved()) {
        terms += entry.makeup.part_count + 1; // the one is for water
    }
    for (const PurePhase &phase : table.phases()) {
        terms += phase.makeup.part_count + 1;
    }
    return terms;
}

} // namespace

struct EquilibriumSolver::Implementation {
    Implementation(const Database &database, ActivityModel model);

    // `only`, if given, names the solids that take part.
    SolveResult solve(Contents &contents, Speciation &speciation, Solids solids,
                      const std::vector<SubstanceIndex> *only = nullptr);

    void take_stock(const Contents &contents, Solids which,
                    const std::vector<SubstanceIndex> *only);
    void set_constants(double temperature_K);
    void start_from(const Contents &contents, const Speciation &speciation);
    bool start_afresh();
    bool refine();
    void find_interactions(double temperature_K);
    double interacting_water() const;
    void start_interactions(const Contents &contents);
    bool interactions_agree();
    void work_out_interactions(double solvent_kg, double strength);
    void work_out_heat_of_dilution();
    static constexpr std::size_t earlier_rounds = 5;
    bool next_interactions();
    void find_way_back(std::size_t known, std::array<double, earlier_rounds> &back) const;
    void apply_interactions();
    void saturate_again();
    void find_amounts();
    bool drop_worst();
    std::size_t most_supersaturated() const;
    bool bring_in(std::size_t solid);
    void store(Contents &contents, Speciation &speciation) const;

    ReactionTable table;
    EquilibriumProblem problem;
    detail::DissolvedEquilibrium dissolved;
    detail::InteriorPoint interior;

    std::vector<double> total_by_master;
    std::vector<double> abundance_by_master;
    bool is_basic = false;                 // so OH- has a column in the place of H+
    double ln_k_hydroxide = 0.0;           // of making OH- from water
    std::vector<std::uint16_t> column_of;  // by master
    std::vector<std::uint16_t> master_in;  // by column
    std::vector<std::uint16_t> entry_in;   // by column: which one of problem.dissolved it is
    std::vector<std::uint16_t> substances; // by dissolved Substance of the problem: in the table
    std::vector<std::uint16_t> phases;     // by solid of the problem: in the table
    std::vector<double> liquid_that_reacts; // by reactive liquid
    std::vector<SolidFate> fate;            // by solid
    std::vector<double> solid_mol;
    std::vector<double> totals;         // by column, with the solids that are gone
    std::vector<std::size_t> saturated; // solids, in the order that `dissolved` knows them in
    std::vector<double> gained;
    std::vector<double> lost;

    // Something dissolved that interacts. What the others add to ln of its activity coefficient is
    // subtracted from its ln_k in the problem, where it comes to the same.
    struct Interacting {
        std::uint16_t entry;          // in problem.dissolved
        std::uint16_t column;         // whose own Substance it is, or problem.columns
        double molality;
        double charge = 0.0;          // without its sign
        double shift = 0.0;           // of ln in a strong solution as such
        double applied = 0.0;         // what the problem has
        double wanted = 0.0;          // what follows from the amounts
        double applied_before = 0.0;  // both one round earlier
        double wanted_before = 0.0;
    };
    struct InteractingPair {
        std::uint16_t first, second; // in interacting
        double strength;             // in ln
    };
    std::vector<std::uint16_t> place_of; // by entry of the table: in problem.dissolved, or none
    std::vector<std::uint16_t> place_in_interacting; // by entry of problem.dissolved, or none
    std::vector<std::uint16_t> column_with;          // by the same: Interacting::column
    std::vector<Interacting> interacting;
    std::vector<InteractingPair> pairs;

    // How wanted, and wanted - applied, changed from one round to the next, the latest first.
    struct EarlierRound {
        std::vector<double> wanted, error; // by interacting
    };
    std::array<EarlierRound, earlier_rounds> earlier;

    // A strong acid whose heat of dilution makes the activity of its ions change with temperature.
    struct HeatedAcid {
        std::uint16_t hydrogen, anion; // in interacting
        const HeatOfDilution *heat;
        double per_J;                  // ln of the activity coefficient
    };
    std::vector<HeatedAcid> heated;
};

EquilibriumSolver::Implementation::Implementation(const Database &database, ActivityModel model)
    : table(database, model),
      dissolved(problem, table.masters().size() + 1, table.dissolved().size()),
      interior(problem, table.masters().size() + 1, table.dissolved().size(),
               table.phases().size(), count_terms(table)) {
    const std::size_t masters = table.masters().size();
    const std::size_t columns = masters + 1;
    const std::size_t most_dissolved = table.dissolved().size();
    const std::size_t most_solids = table.phases().size();
    problem.water_kg_per_mol = database.by_slot().molar_mass_g[water_index] / 1000.0;
    problem.dissolved.reserve(most_dissolved);
    problem.solids.reserve(most_solids);
    problem.dissolved_total.resize(columns);
    problem.dissolved_abundance.resize(columns);
    problem.terms.reserve(count_terms(table));
    total_by_master.resize(masters);
    abundance_by_master.resize(masters);
    column_of.resize(masters);
    master_in.reserve(columns);
    entry_in.resize(columns);
    substances.reserve(most_dissolved);
    phases.reserve(most_solids);
    liquid_that_reacts.resize(table.liquids().size());
    fate.resize(most_solids);
    solid_mol.resize(most_solids);
    totals.resize(columns);
    saturated.reserve(columns);
    gained.resize(columns);
    lost.resize(columns);
    place_of.resize(most_dissolved);
    place_in_interacting.resize(most_dissolved);
    column_with.resize(most_dissolved);
    interacting.reserve(most_dissolved);
    for (EarlierRound &one : earlier) {
        one.wanted.resize(most_dissolved);
        one.error.resize(most_dissolved);
    }
    pairs.reserve(database.interactions().size());
    heated.reserve(database.heats_of_dilution().size());
}

// Adds up what there is of every master species, and picks what can occur with those.
void EquilibriumSolver::Implementation::take_stock(const Contents &contents, Solids which,
                                                   const std::vector<SubstanceIndex> *only) {
    const std::span<const double> amounts = contents.amounts();
    const Database &database = table.database();
    std::ranges::fill(total_by_master, 0.0);
    double hydrogen_turnover = 0.0; // H+ that is taken up counts like H+ that is given off
    // The water there is when nothing is made of OH-, and when nothing is made of H+.
    double water = amounts[water_index], water_beside_hydroxide = water;
    const auto add = [&](const Makeup &makeup, double amount) {
        double beside_hydroxide = makeup.water;
        for (const Part &part : table.parts(makeup)) {
            total_by_master[part.master] += part.count * amount;
            if (part.master == table.hydrogen_ion()) {
                beside_hydroxide += part.count;
                hydrogen_turnover += std::abs(part.count) * amount;
            }
        }
        water += makeup.water * amount;
        water_beside_hydroxide += beside_hydroxide * amount;
    };
    for (const DissolvedSubstance &entry : table.dissolved()) {
        if (const double amount = amounts[entry.substance]; amount != 0.0) {
            add(entry.makeup, amount);
        }
    }
    for (std::size_t i = 0; i < table.liquids().size(); ++i) {
        liquid_that_reacts[i] = 0.0;
        const auto &liquid = table.liquids()[i];
        const double there = amounts[liquid.substance];
        if (there > 0.0) {
            // One molecule of water takes up one molecule of the liquid. More of it than that has
            // no water left to react with, and stays what it is.
            double taken_up = infinity;
            for (const Part &part : table.parts(liquid.makeup)) {
                if (part.count > 0.0) {
                    taken_up = std::min(taken_up, total_by_master[part.master] / part.count);
                }
            }
            const double room = amounts[water_index] - std::max(taken_up, 0.0);
            liquid_that_reacts[i] = std::clamp(room, 0.0, there);
            add(liquid.makeup, liquid_that_reacts[i]);
        }
    }

    phases.clear();
    std::ranges::copy(total_by_master, abundance_by_master.begin());
    double all_water = std::max(water, amounts[water_index]);
    double hydrogen = 0.0; // H+, with what is in the solids
    if (table.hydrogen_ion() != ReactionTable::none) {
        hydrogen = total_by_master[table.hydrogen_ion()];
    }
    const auto amount_of = [&](const PurePhase &phase) {
        const double there =
            amounts[phase.substance] + amounts[database.suspended_slot(phase.substance)];
        return there > least_mol ? there : 0.0;
    };
    if (which != Solids::none) {
        for (std::size_t p = 0; p < table.phases().size(); ++p) {
            const PurePhase &phase = table.phases()[p];
            if (phase.is_gas || (phase.is_slow && which == Solids::fast) ||
                (only != nullptr && std::ranges::find(*only, phase.substance) == only->end())) {
                continue;
            }
            const double there = amount_of(phase);
            if (there > 0.0) {
                for (const Part &part : table.parts(phase.makeup)) {
                    abundance_by_master[part.master] += part.count * there;
                    if (part.master == table.hydrogen_ion()) {
                        hydrogen += part.count * there;
                        hydrogen_turnover += std::abs(part.count) * there;
                    }
                }
                all_water += std::max(phase.makeup.water, 0.0) * there;
            }
            if (there > 0.0 || phase.can_form) {
                phases.push_back(static_cast<std::uint16_t>(p));
            }
        }
    }
    problem.film_mol = film_share * all_water;
    is_basic = hydrogen < 0.0 && table.hydroxide_ion() != ReactionTable::none;

    master_in.clear();
    problem.hydrogen_column = total_by_master.size() + 1;
    for (std::size_t j = 0; j < total_by_master.size(); ++j) {
        const bool is_hydrogen_ion = j == table.hydrogen_ion();
        column_of[j] = ReactionTable::none;
        // Water always makes some H+.
        if (abundance_by_master[j] > least_mol ||
            (is_hydrogen_ion && table.hydroxide_ion() != ReactionTable::none)) {
            const std::size_t column = master_in.size();
            const double total =
                is_hydrogen_ion && is_basic ? -total_by_master[j] : total_by_master[j];
            column_of[j] = static_cast<std::uint16_t>(column);
            master_in.push_back(static_cast<std::uint16_t>(j));
            problem.dissolved_total[column] = total;
            problem.dissolved_abundance[column] = std::max(total, 0.0);
            dissolved.abundance[column] = abundance_by_master[j];
            if (is_hydrogen_ion) {
                problem.hydrogen_column = column;
                dissolved.abundance[column] = hydrogen_turnover;
            }
        }
    }
    if (is_basic) {
        water = water_beside_hydroxide;
    }
    const std::size_t water_column = master_in.size();
    problem.columns = water_column + 1;
    problem.dissolved_total[water_column] = water;
    problem.dissolved_abundance[water_column] = std::max(water, amounts[water_index]);
    dissolved.abundance[water_column] = all_water;

    problem.terms.clear();
    const auto can_occur = [&](const Makeup &makeup) {
        return std::ranges::all_of(table.parts(makeup), [&](const Part &part) {
            return column_of[part.master] != ReactionTable::none;
        });
    };
    const auto write_terms = [&](const Makeup &makeup) {
        double water_count = makeup.water;
        for (const Part &part : table.parts(makeup)) {
            double count = part.count;
            if (is_basic && part.master == table.hydrogen_ion()) {
                water_count += count; // H+ is water without its OH-
                count = -count;
            }
            problem.terms.push_back({.column = column_of[part.master], .count = count});
        }
        if (water_count != 0.0) {
            problem.terms.push_back({.column = water_column, .count = water_count});
        }
    };
    substances.clear();
    problem.dissolved.clear();
    for (std::size_t i = 0; i < table.dissolved().size(); ++i) {
        const DissolvedSubstance &entry = table.dissolved()[i];
        if (can_occur(entry.makeup)) {
            const std::size_t first = problem.terms.size();
            write_terms(entry.makeup);
            if (problem.terms.size() == first + 1 && problem.terms[first].count == 1.0) {
                entry_in[problem.terms[first].column] =
                    static_cast<std::uint16_t>(problem.dissolved.size());
            }
            problem.dissolved.push_back(
                {.first_term = first,
                 .term_count = problem.terms.size() - first,
                 .ln_k = 0.0,
                 .charge_term = 0.0,
                 .size_term = 0.0,
                 .linear_term = 0.0,
                 .half_charge_squared = 0.5 * entry.charge_squared});
            substances.push_back(static_cast<std::uint16_t>(i));
        }
    }
    std::erase_if(phases,
                  [&](std::uint16_t p) { return !can_occur(table.phases()[p].makeup); });
    problem.solids.clear();
    for (const std::uint16_t p : phases) {
        const PurePhase &phase = table.phases()[p];
        const std::size_t first = problem.terms.size();
        write_terms(phase.makeup);
        problem.solids.push_back({.first_term = first,
                                  .term_count = problem.terms.size() - first,
                                  .ln_k = 0.0,
                                  .start_mol = amount_of(phase),
                                  .can_form = phase.can_form});
    }
}

// Which interactions there can be in the problem.
void EquilibriumSolver::Implementation::find_interactions(double temperature_K) {
    interacting.clear();
    pairs.clear();
    heated.clear();
    if (table.model() == ActivityModel::ideal) {
        return;
    }
    std::ranges::fill(place_of, ReactionTable::none);
    for (std::size_t i = 0; i < substances.size(); ++i) {
        place_of[substances[i]] = static_cast<std::uint16_t>(i);
    }
    std::ranges::fill(place_in_interacting, ReactionTable::none);
    std::ranges::fill(column_with, static_cast<std::uint16_t>(problem.columns));
    for (std::size_t column = 0; column + 1 < problem.columns; ++column) {
        column_with[entry_in[column]] = static_cast<std::uint16_t>(column);
    }
    const auto place = [&](std::uint16_t entry) {
        std::uint16_t &known = place_in_interacting[entry];
        if (known == ReactionTable::none) {
            known = static_cast<std::uint16_t>(interacting.size());
            interacting.push_back(
                {.entry = entry,
                 .column = column_with[entry],
                 .molality = 0.0,
                 .charge = std::sqrt(2.0 * problem.dissolved[entry].half_charge_squared)});
        }
        return known;
    };
    const double from_25_C = -Warmth(temperature_K).from_25_C;
    for (const Interaction &interaction : table.database().interactions()) {
        const std::uint16_t first = place_of[table.dissolved_index(interaction.first)];
        const std::uint16_t second = place_of[table.dissolved_index(interaction.second)];
        if (first != ReactionTable::none && second != ReactionTable::none) {
            const std::uint16_t a = place(first), b = place(second);
            pairs.push_back(
                {a, b,
                 (interaction.kg_per_mol + interaction.per_inverse_K * from_25_C) *
                     std::numbers::ln10});
        }
    }
    for (const StrongSolutionShift &shift : table.database().strong_solution_shifts()) {
        const std::uint16_t entry = place_of[table.dissolved_index(shift.substance)];
        if (entry != ReactionTable::none) {
            interacting[place(entry)].shift = shift.log10_coefficient * std::numbers::ln10;
        }
    }
    for (const HeatOfDilution &heat : table.database().heats_of_dilution()) {
        const std::uint16_t hydrogen = place_of[table.dissolved_index(heat.hydrogen)];
        const std::uint16_t anion = place_of[table.dissolved_index(heat.anion)];
        if (hydrogen != ReactionTable::none && anion != ReactionTable::none) {
            const std::uint16_t a = place(hydrogen), b = place(anion);
            heated.push_back({a, b, &heat, from_25_C / gas_constant_J_per_mol_K});
        }
    }
    if (!heated.empty()) { // all ions count for the heat of the acid
        for (std::size_t i = 0; i < problem.dissolved.size(); ++i) {
            if (problem.dissolved[i].half_charge_squared > 0.0) {
                place(static_cast<std::uint16_t>(i));
            }
        }
    }
}

void EquilibriumSolver::Implementation::work_out_heat_of_dilution() {
    if (heated.empty()) {
        return;
    }
    double ions = 0.0;
    for (const Interacting &one : interacting) {
        ions += one.charge * one.molality;
    }
    for (const HeatedAcid &acid : heated) {
        Interacting &hydrogen = interacting[acid.hydrogen], &anion = interacting[acid.anion];
        const HeatOfDilution::Growth growth = acid.heat->growth(
            hydrogen.molality, anion.molality, ions, 1.0 / problem.water_kg_per_mol);
        for (Interacting &one : interacting) {
            one.wanted += acid.per_J * growth.charge_J * one.charge;
        }
        hydrogen.wanted += acid.per_J * growth.hydrogen_J;
        anion.wanted += acid.per_J * growth.anion_J;
    }
}

// Sets `wanted` from the molalities.
void EquilibriumSolver::Implementation::work_out_interactions(double solvent_kg, double strength) {
    for (Interacting &one : interacting) {
        one.molality /= solvent_kg;
        one.wanted = 0.0;
    }
    work_out_heat_of_dilution();
    if (!(strength > least_strength)) {
        return;
    }
    // From nothing at the ionic strength where the Debye-Huckel equation stops, to
    // strength * molality far above it.
    const double share = (std::min(strength, most_strength) - least_strength) / strength;
    for (const InteractingPair &pair : pairs) {
        Interacting &first = interacting[pair.first], &second = interacting[pair.second];
        first.wanted += share * pair.strength * second.molality;
        second.wanted += share * pair.strength * first.molality;
    }
    const double most = std::min(strength, most_strength);
    for (Interacting &one : interacting) {
        one.wanted += (most - least_strength) / most * one.shift;
    }
}

// What the interactions add to ln of the activity of water, from the molalities of the last round.
// For one salt its ions have ln of the activity coefficient = strength * (m - 1), which by the
// Gibbs-Duhem equation leaves -strength * (m^2 - 1) for each kg of water over the molar mass. In a
// mixture each pair counts in proportion to both its molalities. A strong_solution_shift belongs
// to traces and is left out.
double EquilibriumSolver::Implementation::interacting_water() const {
    const double strength = dissolved.root_strength * dissolved.root_strength;
    if (!(strength > least_strength)) {
        return 0.0;
    }
    const double most = std::min(strength, most_strength);
    double sum = 0.0;
    for (const InteractingPair &pair : pairs) {
        sum += pair.strength * interacting[pair.first].molality / strength *
               interacting[pair.second].molality / strength;
    }
    return -problem.water_kg_per_mol * sum *
           (most * most - least_strength * least_strength);
}

void EquilibriumSolver::Implementation::apply_interactions() {
    for (Interacting &one : interacting) {
        problem.dissolved[one.entry].ln_k -= one.applied;
    }
}

// Before the first round the Contents are the best guess there is.
void EquilibriumSolver::Implementation::start_interactions(const Contents &contents) {
    if (interacting.empty()) {
        return;
    }
    const std::span<const double> amounts = contents.amounts();
    double charged = 0.0;
    for (std::size_t i = 0; i < substances.size(); ++i) {
        charged += problem.dissolved[i].half_charge_squared *
                   std::max(amounts[table.dissolved()[substances[i]].substance], 0.0);
    }
    for (Interacting &one : interacting) {
        one.molality =
            std::max(amounts[table.dissolved()[substances[one.entry]].substance], 0.0);
    }
    const double solvent_kg = amounts[water_index] * problem.water_kg_per_mol;
    work_out_interactions(solvent_kg, charged / solvent_kg);
    for (Interacting &one : interacting) {
        one.applied = one.wanted;
    }
    apply_interactions();
}

// After a solve: whether the interactions it was made with are those of its result.
bool EquilibriumSolver::Implementation::interactions_agree() {
    for (Interacting &one : interacting) {
        one.molality = dissolved.mol[one.entry];
        one.wanted_before = std::exchange(one.wanted, 0.0);
    }
    const double solvent_kg = std::exp(dissolved.ln_solvent_mol) * problem.water_kg_per_mol;
    work_out_interactions(solvent_kg, dissolved.root_strength * dissolved.root_strength);
    return std::ranges::all_of(interacting, [](const Interacting &one) {
        return std::abs(one.wanted - one.applied) <= interaction_tolerance;
    });
}

// Repeats the solve until the interactions agree. Each round starts from the last one, so it
// takes few steps. What is applied next is where the last few rounds, taken as linear, would come
// closest to agreeing (Anderson's method). In strong acid several ions change together, which one
// earlier round alone cannot tell apart.
bool EquilibriumSolver::Implementation::next_interactions() {
    constexpr int most_rounds = 120;
    constexpr int patience = 20, march = 10, rest = 10; // rounds
    std::size_t known = 0;                       // earlier rounds
    double least = std::numeric_limits<double>::infinity(); // error so far
    double damping = 1.0;
    for (int round = 0; round < most_rounds; ++round) {
        if (interactions_agree()) {
            return true;
        }
        double error = 0.0;
        for (const Interacting &one : interacting) {
            error = std::max(error, std::abs(one.wanted - one.applied));
        }
        if (round > 0) {
            std::ranges::rotate(earlier, earlier.end() - 1);
            for (std::size_t i = 0; i < interacting.size(); ++i) {
                const Interacting &one = interacting[i];
                const double wanted = one.wanted - one.wanted_before;
                earlier[0].wanted[i] = wanted;
                earlier[0].error[i] = wanted - (one.applied - one.applied_before);
            }
            known = std::min(known + 1, earlier.size());
        }
        // When it gets worse, the rounds before were no guide. Then a plain, short step.
        const bool plain = round > 0 && error > 10.0 * least;
        if (plain) {
            known = 0;
            damping = std::max(0.5 * damping, 0.1);
        }
        // A little warmer or colder, a solution of a strong acid and its salt may have had an
        // answer here that is just gone. The error is then small but never nothing, and the
        // answer lies further on where the error points. So after some time go there in strides.
        // A plain step after each brings back what does not belong to that way, and more of them
        // at the end lead on from there.
        const int turn = round % (patience + march + rest) - patience;
        const bool marching = turn >= 0;
        double stride = 1.0;
        if (marching) {
            known = 0;
            least = std::numeric_limits<double>::infinity();
            if (turn < march && turn % 2 == 0) {
                stride = std::max(0.1 * (1 + round / (patience + march + rest)) / error, 1.0);
            }
        } else {
            least = std::min(least, error);
        }
        std::array<double, earlier_rounds> back{};
        find_way_back(known, back);
        for (std::size_t i = 0; i < interacting.size(); ++i) {
            Interacting &one = interacting[i];
            double next = one.wanted;
            for (std::size_t k = 0; k < known; ++k) {
                next -= back[k] * earlier[k].wanted[i];
            }
            if (marching) {
                next = one.applied + stride * (one.wanted - one.applied);
            } else if (plain) {
                next = one.applied + damping * (one.wanted - one.applied);
            }
            // The amounts stay, so the activity changes with the coefficient.
            const double change = std::clamp(next - one.applied, -most_change, most_change);
            problem.dissolved[one.entry].ln_k -= change;
            if (one.column < problem.columns) {
                dissolved.ln_activity[one.column] += change;
            }
            one.applied_before = std::exchange(one.applied, one.applied + change);
        }
        saturate_again();
        if (!refine() && !start_afresh()) {
            return false;
        }
    }
    return false;
}

// How much of each earlier change to take back so that, by least squares, the least error is left.
// Normal equations; a change that says nothing new is left out.
void EquilibriumSolver::Implementation::find_way_back(
    std::size_t known, std::array<double, earlier_rounds> &back) const {
    std::array<std::array<double, earlier_rounds + 1>, earlier_rounds> a{};
    for (std::size_t row = 0; row < known; ++row) {
        for (std::size_t i = 0; i < interacting.size(); ++i) {
            const double own = earlier[row].error[i];
            for (std::size_t column = 0; column < known; ++column) {
                a[row][column] += own * earlier[column].error[i];
            }
            a[row][known] += own * (interacting[i].wanted - interacting[i].applied);
        }
    }
    std::array<double, earlier_rounds> size{};
    for (std::size_t k = 0; k < known; ++k) {
        size[k] = a[k][k];
    }
    std::array<bool, earlier_rounds> is_used{};
    for (std::size_t k = 0; k < known; ++k) {
        // The latest round comes first and is the best guide.
        if (!(a[k][k] > 1e-10 * size[k])) {
            continue;
        }
        is_used[k] = true;
        for (std::size_t row = 0; row < known; ++row) {
            if (row == k) {
                continue;
            }
            const double factor = a[row][k] / a[k][k];
            for (std::size_t column = k; column <= known; ++column) {
                a[row][column] -= factor * a[k][column];
            }
        }
    }
    for (std::size_t k = 0; k < known; ++k) {
        back[k] = is_used[k] ? a[k][known] / a[k][k] : 0.0;
    }
}

void EquilibriumSolver::Implementation::set_constants(double temperature_K) {
    const Warmth warm(temperature_K);
    ln_k_hydroxide = 0.0;
    if (is_basic) {
        ln_k_hydroxide = table.ln_k(table.dissolved()[table.hydroxide_ion()].makeup, warm);
    }
    // What comes from writing the activity of H+ as that of water over that of OH-.
    const auto for_hydroxide = [&](const auto &thing) {
        double sum = 0.0;
        for (const EquilibriumProblem::Term &term : problem.terms_of(thing)) {
            if (term.column == problem.hydrogen_column) {
                sum -= term.count * ln_k_hydroxide;
            }
        }
        return sum;
    };
    detail::DebyeHuckel water = detail::debye_huckel(temperature_K);
    if (table.model() == ActivityModel::ideal) {
        water.a = 0.0;
    }
    for (std::size_t i = 0; i < problem.dissolved.size(); ++i) {
        const DissolvedSubstance &entry = table.dissolved()[substances[i]];
        EquilibriumProblem::Dissolved &numbers = problem.dissolved[i];
        numbers.ln_k = table.ln_k(entry.makeup, warm) + for_hydroxide(numbers);
        numbers.charge_term = water.a * std::numbers::ln10 * entry.charge_squared;
        numbers.size_term = entry.is_davies ? 1.0 : water.b * entry.diameter;
        // The Davies equation: -a z^2 (sqrt(I) / (1 + sqrt(I)) - 0.3 I).
        numbers.linear_term = entry.is_davies ? 0.3 * numbers.charge_term : entry.linear;
    }
    for (std::size_t p = 0; p < problem.solids.size(); ++p) {
        EquilibriumProblem::Solid &solid = problem.solids[p];
        solid.ln_k = for_hydroxide(solid) - table.ln_k(table.phases()[phases[p]].makeup, warm);
    }
}

// Guesses that not much has changed since the last time.
void EquilibriumSolver::Implementation::start_from(const Contents &contents,
                                                   const Speciation &speciation) {
    const std::span<const double> amounts = contents.amounts();
    const std::size_t water_column = problem.columns - 1;
    const double root = std::sqrt(speciation.ionic_strength_);
    dissolved.root_strength = root;
    dissolved.ln_activity[water_column] = speciation.ln_water_activity_;
    dissolved.ln_solvent_mol =
        std::log(amounts[water_index] /
                 detail::WaterActivity(speciation.ln_water_activity_).water);
    const double ln_solvent_kg = dissolved.ln_solvent_mol + std::log(problem.water_kg_per_mol);
    for (std::size_t c = 0; c < water_column; ++c) {
        const double there = amounts[table.dissolved()[substances[entry_in[c]]].substance];
        double before = speciation.ln_activity_[master_in[c]];
        if (is_basic && c == problem.hydrogen_column) {
            before = ln_k_hydroxide + speciation.ln_water_activity_ - before;
        }
        const double most = there > least_mol ? there : dissolved.abundance[c];
        const EquilibriumProblem::Dissolved &numbers = problem.dissolved[entry_in[c]];
        dissolved.ln_activity[c] = std::log(std::max(most, least_mol)) - ln_solvent_kg +
                                   numbers.ln_activity_coefficient(root) - numbers.ln_k;
        if (!(there > least_mol) && before > -infinity) {
            dissolved.ln_activity[c] = before;
        }
    }
    saturated.clear();
    dissolved.clear_saturated();
    for (std::size_t p = 0; p < problem.solids.size(); ++p) {
        const EquilibriumProblem::Solid &solid = problem.solids[p];
        fate[p] = SolidFate::gone;
        if (solid.start_mol > 0.0) {
            const auto before = static_cast<SolidFate>(speciation.fate_[phases[p]]);
            if (before == SolidFate::untouched ||
                (before == SolidFate::saturated && dissolved.saturate(solid))) {
                fate[p] = before;
            }
        }
        if (fate[p] == SolidFate::saturated) {
            saturated.push_back(p);
        }
    }
}

// Finds the equilibrium without a guess. The ionic strength is held meanwhile, and then set to
// what the dissolved ions add up to. If that is too far off for refine(), the true one lies
// between the two, as the one follows from the other without a jump.
bool EquilibriumSolver::Implementation::start_afresh() {
    double charged = 0.0;
    for (std::size_t c = 0; c + 1 < problem.columns; ++c) {
        charged += problem.dissolved[entry_in[c]].half_charge_squared *
                   std::abs(problem.dissolved_total[c]);
    }
    double root = std::min(
        1.0, std::sqrt(charged / (problem.dissolved_abundance[problem.columns - 1] *
                                  problem.water_kg_per_mol)));
    double least = 0.0, most = infinity;
    constexpr int most_tries = 40;
    for (int i = 0; i < most_tries; ++i) {
        if (!interior.solve(root)) {
            return false;
        }
        const double next = interior.root_strength();
        std::ranges::copy_n(interior.ln_activity().begin(),
                            static_cast<std::ptrdiff_t>(problem.columns),
                            dissolved.ln_activity.begin());
        dissolved.ln_solvent_mol = std::log(interior.solvent_mol());
        dissolved.root_strength = next;
        if (problem.hydrogen_column < problem.columns) {
            dissolved.abundance[problem.hydrogen_column] =
                std::max(dissolved.abundance[problem.hydrogen_column], interior.hydrogen_mol());
        }

        // The surest ones first: when solids share all their columns, not all can be saturated.
        saturated.clear();
        for (std::size_t p = 0; p < problem.solids.size(); ++p) {
            fate[p] = interior.fate(p);
            if (fate[p] == SolidFate::saturated) {
                saturated.push_back(p);
            }
        }
        std::ranges::sort(saturated, std::greater{},
                          [&](std::size_t p) { return interior.share(p); });
        dissolved.clear_saturated();
        std::erase_if(saturated, [&](std::size_t p) {
            const bool is_free = dissolved.saturate(problem.solids[p]);
            fate[p] = is_free ? SolidFate::saturated : SolidFate::gone;
            return !is_free;
        });
        if (refine()) {
            return true;
        }
        (next > root ? least : most) = root;
        root = next > least && next < most ? next : 0.5 * (least + most);
    }
    return false;
}

void EquilibriumSolver::Implementation::saturate_again() {
    dissolved.clear_saturated();
    for (const std::size_t p : saturated) {
        dissolved.saturate(problem.solids[p]);
    }
}

void EquilibriumSolver::Implementation::find_amounts() {
    for (std::size_t p = 0; p < problem.solids.size(); ++p) {
        solid_mol[p] = fate[p] == SolidFate::gone ? 0.0 : problem.solids[p].start_mol;
    }
    dissolved.gained_by_saturated(totals, gained);
    for (std::size_t q = 0; q < saturated.size(); ++q) {
        solid_mol[saturated[q]] += gained[q];
    }
}

// Gives up a saturated solid that cannot be there: one of which more than all has dissolved, or
// else one that has formed though it cannot. The first kind goes first, because the ions it lacks
// may seem to have formed the second.
bool EquilibriumSolver::Implementation::drop_worst() {
    std::size_t wrong = problem.solids.size();
    double worst = 0.0;
    for (const std::size_t p : saturated) {
        if (-solid_mol[p] > worst) {
            worst = -solid_mol[p];
            wrong = p;
        }
    }
    const bool is_overdrawn = wrong < problem.solids.size();
    for (const std::size_t p : saturated) {
        const EquilibriumProblem::Solid &solid = problem.solids[p];
        constexpr double rounding = 1e-12;
        const double formed = solid_mol[p] - solid.start_mol * (1.0 + rounding);
        if (!is_overdrawn && !solid.can_form && formed > worst) {
            worst = formed;
            wrong = p;
        }
    }
    if (wrong == problem.solids.size()) {
        return false;
    }
    fate[wrong] = is_overdrawn ? SolidFate::gone : SolidFate::untouched;
    std::erase(saturated, wrong);
    return true;
}

// The solid that would most like to form, or to dissolve if it is one that cannot form.
std::size_t EquilibriumSolver::Implementation::most_supersaturated() const {
    std::size_t wrong = problem.solids.size();
    double worst = 0.0;
    for (std::size_t p = 0; p < problem.solids.size(); ++p) {
        if (fate[p] == SolidFate::saturated) {
            continue;
        }
        const EquilibriumProblem::Solid &solid = problem.solids[p];
        const double ln_saturation = problem.ln_product(solid, dissolved.ln_activity);
        const double excess = fate[p] == SolidFate::gone ? ln_saturation : -ln_saturation;
        if (excess > saturation_tolerance) {
            // Per ion, or a formula with many of them would always come first.
            double ions = 0.0;
            for (const EquilibriumProblem::Term &term : problem.terms_of(solid)) {
                ions += term.column + 1 < problem.columns ? std::abs(term.count) : 0.0;
            }
            const double excess_per_ion = excess / std::max(ions, 1.0);
            if (excess_per_ion > worst) {
                worst = excess_per_ion;
                wrong = p;
            }
        }
    }
    return wrong;
}

// Makes a solid saturated. It forms, or dissolves, until it is at equilibrium. If one of the
// others runs out before that, that one is gone. This always happens when the solid can be made
// of the others alone, and nearly always when the others and water will do.
bool EquilibriumSolver::Implementation::bring_in(std::size_t solid) {
    const double ln_saturation =
        problem.ln_product(problem.solids[solid], dissolved.ln_activity);
    const double response = dissolved.respond(problem.solids[solid], lost);
    // The ion that is used up falls to a share of exp(-ln_saturation).
    double changes = -std::expm1(-std::abs(ln_saturation)) / response;
    if (!(response > 0.0)) {
        changes = infinity;
    }
    const double direction = ln_saturation > 0.0 ? 1.0 : -1.0;
    std::size_t first_to_go = saturated.size();
    for (std::size_t q = 0; q < saturated.size(); ++q) {
        const double loss = direction * lost[q];
        if (const double there = std::max(solid_mol[saturated[q]], 0.0); loss * changes > there) {
            changes = there / loss;
            first_to_go = q;
        }
    }
    if (changes == infinity) {
        return false;
    }
    if (first_to_go < saturated.size()) {
        fate[saturated[first_to_go]] = SolidFate::gone;
        saturated.erase(saturated.begin() + static_cast<std::ptrdiff_t>(first_to_go));
    }
    fate[solid] = SolidFate::saturated;
    saturated.push_back(solid);
    return true;
}

// Solves with the present choice of saturated solids, and corrects it, one solid at a time,
// until none has a negative amount and none that is missing would form.
bool EquilibriumSolver::Implementation::refine() {
    constexpr int most_rounds = 12;
    for (int round = 0; round < most_rounds; ++round) {
        std::copy_n(problem.dissolved_total.begin(), problem.columns, totals.begin());
        for (std::size_t p = 0; p < problem.solids.size(); ++p) {
            const EquilibriumProblem::Solid &solid = problem.solids[p];
            if (fate[p] == SolidFate::gone && solid.start_mol > 0.0) {
                for (const EquilibriumProblem::Term &term : problem.terms_of(solid)) {
                    totals[term.column] += term.count * solid.start_mol;
                }
            }
        }
        if (!dissolved.solve(totals)) {
            return false;
        }
        find_amounts();
        if (!drop_worst()) {
            const std::size_t missing = most_supersaturated();
            if (missing == problem.solids.size()) {
                return true;
            }
            if (!bring_in(missing)) {
                return false;
            }
        }
        saturate_again();
    }
    return false;
}

void EquilibriumSolver::Implementation::store(Contents &contents, Speciation &speciation) const {
    const std::span<double> amounts = contents.amounts();
    for (std::size_t i = 0; i < substances.size(); ++i) {
        amounts[table.dissolved()[substances[i]].substance] = dissolved.mol[i];
    }
    for (std::size_t i = 0; i < table.liquids().size(); ++i) {
        amounts[table.liquids()[i].substance] -= liquid_that_reacts[i];
    }
    amounts[water_index] = dissolved.water_mol;
    std::ranges::fill(speciation.fate_, static_cast<std::uint8_t>(SolidFate::gone));
    for (std::size_t p = 0; p < phases.size(); ++p) {
        const PurePhase &phase = table.phases()[phases[p]];
        const double start_mol = problem.solids[p].start_mol;
        double &settled = amounts[phase.substance];
        double &suspended = amounts[table.database().suspended_slot(phase.substance)];
        if (solid_mol[p] > start_mol) {
            suspended += solid_mol[p] - start_mol;
        } else if (solid_mol[p] < start_mol) {
            const double left = solid_mol[p] / start_mol;
            settled *= left;
            suspended *= left;
        }
        speciation.fate_[phases[p]] = static_cast<std::uint8_t>(fate[p]);
    }
    speciation.ln_water_activity_ = dissolved.ln_activity[problem.columns - 1];
    speciation.ln_interacting_water_ = interacting_water();
    speciation.log10_acid_water_ = table.log10_water_shift(amounts, contents.temperature_K());
    std::ranges::fill(speciation.ln_activity_, -infinity);
    for (std::size_t c = 0; c + 1 < problem.columns; ++c) {
        const bool is_hydroxide = is_basic && c == problem.hydrogen_column;
        speciation.ln_activity_[master_in[c]] =
            is_hydroxide ? ln_k_hydroxide + speciation.ln_water_activity_ - dissolved.ln_activity[c]
                         : dissolved.ln_activity[c];
    }
    speciation.ionic_strength_ = dissolved.root_strength * dissolved.root_strength;
    speciation.temperature_K_ = contents.temperature_K();
    const std::span<const SaltingOutOfGas> gases = table.database().salting_out_of_gases();
    const double water_kg = amounts[water_index] * problem.water_kg_per_mol;
    for (std::size_t i = 0; i < gases.size(); ++i) {
        speciation.log10_gas_shift_[i] =
            gases[i].log10_pressure.at(std::max(amounts[gases[i].solute], 0.0) / water_kg);
    }
    speciation.known_ = true;
}

SolveResult EquilibriumSolver::Implementation::solve(Contents &contents, Speciation &speciation,
                                                     Solids which,
                                                     const std::vector<SubstanceIndex> *only) {
    dissolved.steps = 0;
    interior.steps = 0;
    if (!(contents.amount(water_index) > least_mol)) {
        speciation.known_ = false;
        return SolveResult::no_water;
    }
    take_stock(contents, which, only);
    set_constants(contents.temperature_K());
    find_interactions(contents.temperature_K());
    start_interactions(contents);
    bool found = false;
    if (speciation.known_) {
        start_from(contents, speciation);
        found = refine();
    }
    if (!found && !start_afresh()) {
        return SolveResult::failed;
    }
    if (!interacting.empty() && !next_interactions()) {
        // From another start the way may be free: without the last answer, and then without any
        // interactions.
        bool agree = false;
        for (const bool from_contents : {true, false}) {
            set_constants(contents.temperature_K());
            find_interactions(contents.temperature_K());
            if (from_contents) {
                start_interactions(contents);
            }
            agree = start_afresh() && next_interactions();
            if (agree) {
                break;
            }
        }
        if (!agree) {
            return SolveResult::failed;
        }
    }
    store(contents, speciation);
    return SolveResult::solved;
}

EquilibriumSolver::EquilibriumSolver(const Database &database, ActivityModel model)
    : implementation_(std::make_unique<Implementation>(database, model)) {
    fit_measured_solubilities();
    if (model != ActivityModel::ideal) {
        fit_water_over_acids();
    }
}

namespace {

// 5 for CuSO4:5H2O.
double water_of_crystallization(const std::string &formula) {
    const std::size_t colon = formula.find(':');
    if (colon == std::string::npos || !formula.ends_with("H2O")) {
        return 0.0;
    }
    const char *count = formula.c_str() + colon + 1;
    return *count == 'H' ? 1.0 : std::strtod(count, nullptr);
}

} // namespace

// Tables give what dissolves without its water of crystallization, per kg of all the water in the
// solution. Where the solver finds no answer for that solution, the constant stays as it is.
// Between two temperatures the shift goes along a straight line.
void EquilibriumSolver::fit_measured_solubilities() {
    ReactionTable &table = implementation_->table;
    const Database &database = table.database();
    Contents saturated(database, reference_temperature_K);
    Speciation speciation(*this);
    for (std::size_t p = 0; p < table.phases().size(); ++p) {
        const PurePhase &phase = table.phases()[p];
        const Substance &substance = database.substance(phase.substance);
        if (phase.is_gas || !substance.solubility_mol_per_kg) {
            continue;
        }
        std::vector<MeasuredSolubility> measured = substance.solubility_elsewhere;
        measured.push_back({reference_temperature_K, *substance.solubility_mol_per_kg});
        std::ranges::sort(measured, {}, &MeasuredSolubility::temperature_K);
        std::vector<detail::Correction::Point> points;
        for (const auto &[temperature_K, mol] : measured) {
            const std::span<double> amounts = saturated.amounts();
            std::ranges::fill(amounts, 0.0);
            amounts[water_index] =
                1.0 / implementation_->problem.water_kg_per_mol +
                mol * (phase.makeup.water - water_of_crystallization(substance.formula));
            for (const Part &part : table.parts(phase.makeup)) {
                amounts[table.masters()[part.master]] = mol * part.count;
            }
            saturated.set_temperature_K(temperature_K);
            speciation.known_ = false;
            if (equilibrate_isothermal(saturated, speciation, Solids::none) ==
                SolveResult::solved) {
                points.push_back({temperature_K, speciation.ln_ion_product(phase.substance)});
            }
        }
        if (!points.empty()) {
            table.shift_constant(static_cast<std::uint16_t>(p), std::move(points));
        }
    }
}

// Works out what the solver lacks over strong acid. Where it finds no answer the point is left
// out.
void EquilibriumSolver::fit_water_over_acids() {
    ReactionTable &table = implementation_->table;
    const Database &database = table.database();
    for (const WaterOverAcid &measured : database.water_over_acids()) {
        detail::WaterOverAcidShift shift{measured.hydrogen, measured.anion, {}, {}, {}, {}};
        for (const WaterOverAcid::Point &point : measured.points) {
            double log10_share[2] = {};
            double x = 0.0;
            bool solved = true;
            for (const bool is_warm : {true, false}) {
                Contents acid(database, is_warm ? Warmth::most_K : reference_temperature_K);
                acid.amounts()[measured.acid] = 1.0;
                acid.amounts()[water_index] = point.water_per_mol;
                Speciation speciation(*this);
                solved = solved && equilibrate_isothermal(acid, speciation, Solids::none) ==
                                       SolveResult::solved;
                if (!solved) {
                    break;
                }
                log10_share[is_warm] = std::log10(speciation.relative_vapour_pressure());
                const double ions = std::min(acid.amounts()[measured.hydrogen],
                                             acid.amounts()[measured.anion]);
                x = ions / (ions + acid.amounts()[water_index]);
            }
            if (solved && (shift.a.points.empty() || x > shift.a.points.back().x)) {
                shift.a.points.push_back({x, point.a});
                shift.b.points.push_back({x, point.b});
                shift.cold.points.push_back({x, log10_share[0]});
                shift.warm.points.push_back({x, log10_share[1]});
            }
        }
        if (!shift.a.points.empty()) {
            table.add_water_over_acid(std::move(shift));
        }
    }
}

EquilibriumSolver::~EquilibriumSolver() = default;
EquilibriumSolver::EquilibriumSolver(EquilibriumSolver &&) noexcept = default;
EquilibriumSolver &EquilibriumSolver::operator=(EquilibriumSolver &&) noexcept = default;

SolveResult EquilibriumSolver::equilibrate_isothermal(Contents &contents, Speciation &speciation,
                                                      Solids solids) {
    return implementation_->solve(contents, speciation, solids);
}

SolveResult
EquilibriumSolver::equilibrate_isothermal(Contents &contents, Speciation &speciation,
                                          const std::vector<SubstanceIndex> &only) {
    return implementation_->solve(contents, speciation, Solids::all, &only);
}

int EquilibriumSolver::steps() const {
    return implementation_->dissolved.steps + implementation_->interior.steps;
}

Speciation::Speciation(const EquilibriumSolver &solver)
    : table_(&solver.implementation_->table), ln_activity_(table_->masters().size(), -infinity),
      log10_gas_shift_(table_->database().salting_out_of_gases().size(), 0.0),
      fate_(table_->phases().size(), 0) {}

double Speciation::pH() const {
    if (table_->hydrogen_ion() == ReactionTable::none) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return -ln_activity_[table_->hydrogen_ion()] / std::numbers::ln10;
}

double Speciation::water_activity() const { return std::exp(ln_water_activity_); }

double Speciation::relative_vapour_pressure() const {
    return std::exp(ln_water_activity_ + ln_interacting_water_ +
                    std::numbers::ln10 * log10_acid_water_);
}

double Speciation::relative_vapour_pressure(const Contents &now) const {
    return std::exp(ln_water_activity_ + ln_interacting_water_ +
                    std::numbers::ln10 *
                        table_->log10_water_shift(now.amounts(), now.temperature_K()));
}

double Speciation::activity(SubstanceIndex substance) const {
    const Makeup &makeup = table_->dissolved()[table_->dissolved_index(substance)].makeup;
    double sum = table_->ln_k(makeup, Warmth(temperature_K_)) + makeup.water * ln_water_activity_;
    for (const Part &part : table_->parts(makeup)) {
        if (ln_activity_[part.master] == -infinity) {
            return 0.0;
        }
        sum += part.count * ln_activity_[part.master];
    }
    return std::exp(sum);
}

double Speciation::ln_ion_product(SubstanceIndex substance) const {
    const Makeup &makeup = table_->phases()[table_->phase_index(substance)].makeup;
    double sum = -table_->ln_k(makeup, Warmth(temperature_K_)) + makeup.water * ln_water_activity_;
    for (const Part &part : table_->parts(makeup)) {
        if (ln_activity_[part.master] == -infinity) {
            return -infinity;
        }
        sum += part.count * ln_activity_[part.master];
    }
    return sum;
}

double Speciation::log10_saturation(SubstanceIndex solid) const {
    return ln_ion_product(solid) / std::numbers::ln10;
}

double Speciation::gas_pressure_kPa(SubstanceIndex gas) const {
    double log10_shift = 0.0;
    const std::span<const SaltingOutOfGas> gases = table_->database().salting_out_of_gases();
    for (std::size_t i = 0; i < gases.size(); ++i) {
        if (gases[i].gas == gas) {
            log10_shift += log10_gas_shift_[i];
        }
    }
    return std::exp(ln_ion_product(gas) + std::numbers::ln10 * log10_shift) *
           standard_atmosphere_kPa;
}

} // namespace chemlab
