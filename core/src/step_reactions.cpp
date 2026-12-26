#include "stepper.h"

#include "chemlab/transfer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace chemlab::detail {

namespace {

constexpr double infinity = std::numeric_limits<double>::infinity();
// Amounts below this are invisible to any instrument, so an approach ends here.
constexpr double least_mol = 1e-9;

// Diffusion coefficient of H+ in water at 25 C, from USGS phreeqc.dat.
constexpr double hydrogen_diffusion_m2_per_s = 9.31e-9;

// Mass of the magnesium ribbon that naca_tn3332 describes, see mg_ribbon in
// curated_reactions.json.
constexpr double ribbon_g_per_m = 0.74;

// A stirrer at full speed lifts grains that sink slower than this. ESTIMATE: a tenth of the
// speed of the liquid at the tip of the bar.
constexpr double lift_m_per_s = 0.1;
// A fresh precipitate coarsens while it stands warm: "some 30 minutes" in the note on
// digested_grain_size, taken to hold at 60 C.
constexpr double digestion_s = 1800.0;
constexpr double digestion_K = 333.15;

// Ashless paper of grade 42 lets 100 mL of water through 10 cm2 under 10 cm of water in 1870 s
// (Herzberg speed in the data sheet of the maker). From Darcy's law, pressure / (viscosity *
// speed): 980.7 Pa / (1.0e-3 Pa s * 5.35e-5 m/s).
constexpr double paper_resistance_per_m = 1.83e10;
// A folded filter is one layer thick on one side and three on the other.
constexpr double folded_share = (1.0 + 1.0 / 3.0) / 2.0;
// How much of the 15 cm long stem holds an unbroken column. ESTIMATE.
constexpr double stem_head_m = 0.05;
constexpr double porosity = 0.46; // of a settled solid, as in container.cpp

double arrhenius(double activation_J, double temperature_K) {
    return std::exp(-activation_J / gas_constant_J_per_mol_K *
                    (1.0 / temperature_K - 1.0 / reference_temperature_K));
}

} // namespace

// Keeps the surface of a solid in step with its amount after a Reaction: what dissolves makes
// the pieces smaller, what forms adds fine grains.
void Stepper::changed_solid(Contents &contents, SubstanceIndex solid, double before) const {
    const double after = contents.amount(solid);
    double &surface = contents.surfaces_m2()[solid - database.slots(Phase::settled).first];
    if (after <= 0.0) {
        surface = 0.0;
        return;
    }
    if (before > 0.0 && surface <= 0.0) {
        surface = before * database.stocked_surface_m2(solid);
    }
    if (after < before) {
        surface *= std::pow(after / before, database.pieces(solid).shrink_exponent);
    } else {
        surface += (after - before) * database.fresh_surface_m2(solid);
    }
}

// Acid-base reactions and complexes: always at equilibrium. Heat stays inside.
bool Stepper::solve(ActiveContainer &active) {
    Contents &contents = active.container_.contents;
    const double enthalpy = contents.enthalpy_J();
    const double temperature = contents.temperature_K();
    const SolveResult result =
        solver.equilibrate_isothermal(contents, active.speciation_, Solids::none);
    active.drift_mol_ = 0.0;
    active.used_up_ = 0.0;
    active.solved_at_K_ = temperature;
    active.is_dirty_ = false;
    active.solids_open_ = result == SolveResult::solved;
    if (result != SolveResult::solved) {
        active.state_.unsolved += result == SolveResult::failed ? 1 : 0;
        return false;
    }
    contents.set_enthalpy_J(enthalpy);
    const std::span<const double> amounts = contents.amounts();
    const double water_kg =
        amounts[water_index] * database.by_slot().molar_mass_g[water_index] / 1000.0;
    for (std::size_t i = 0; i < tables.gases.size(); ++i) {
        const auto &molecule = tables.gases[i].molecule;
        if (molecule && amounts[*molecule] > 1e-15) {
            active.activity_coefficient_[i] =
                active.speciation_.activity(*molecule) * water_kg / amounts[*molecule];
        }
    }
    return true;
}

// The Reaction Rule for redox. A metal gives its electrons to H+ or to the ion of another metal
// when the Nernst equation says so. The potentials decide whether it happens; how fast follows
// from the surface, the concentration and the temperature.
void Stepper::dissolve_metals(ActiveContainer &active, double seconds) {
    active.state_.metal_reacting_mol_per_s = 0.0;
    Contents &contents = active.container_.contents;
    const double volume_m3 = 1e-6 * contents.volume_mL(Phase::aqueous);
    if (!active.speciation_.known() || volume_m3 <= 0.0 || !database.rates().given) {
        return;
    }
    const std::span<double> amounts = contents.amounts();
    const double water_kg =
        amounts[water_index] * database.by_slot().molar_mass_g[water_index] / 1000.0;
    const ProcessRates &rates = database.rates();
    const double temperature = contents.temperature_K();
    const double film =
        rates.film_still_m + agitation(active) * (rates.film_stirred_m - rates.film_still_m);

    // ln Q of a reduction for one electron, from the activities in the solution.
    const auto ln_quotient = [&](const HalfReaction &half) {
        double sum = 0.0;
        for (const ReactionTerm &term : half.reaction) {
            const Substance &substance = database.substance(term.substance);
            double activity = 1.0;
            if (substance.form == SubstanceForm::aqueous) {
                activity = active.speciation_.activity(term.substance);
            } else if (substance.form == SubstanceForm::gas) {
                activity = balance_kPa(active, term.substance - room.first_gas_) /
                           standard_atmosphere_kPa;
            }
            sum += term.coefficient * (activity > 0.0 ? std::log(activity) : -infinity);
        }
        return sum / half.electrons;
    };
    // `times` is how often the reaction happens, in mol.
    const auto apply = [&](const std::vector<ReactionTerm> &reaction, double times) {
        for (const ReactionTerm &term : reaction) {
            SubstanceIndex target = term.substance;
            const SubstanceForm form = database.substance(target).form;
            const double change = term.coefficient * times;
            if (form == SubstanceForm::solid) {
                const double before = contents.amount(target);
                double left = change;
                if (change < 0.0) { // from the settled and the suspended part alike
                    double &floating = amounts[database.suspended_slot(target)];
                    const double part = before > 0.0 ? change * floating / before : 0.0;
                    floating = std::max(floating + part, 0.0);
                    left -= part;
                }
                amounts[target] = std::max(amounts[target] + left, 0.0);
                if (contents.amount(target) < 1e-14 * before) { // rounding, not metal
                    amounts[target] = 0.0;
                    amounts[database.suspended_slot(target)] = 0.0;
                }
                changed_solid(contents, target, before);
                continue;
            }
            if (form == SubstanceForm::gas) { // it starts out dissolved, then forms bubbles
                target = tables.gases[target - room.first_gas_].molecule.value_or(target);
            }
            amounts[target] += change;
        }
    };

    bool reacted = false;
    double enthalpy = 0.0;
    double used_up = 0.0;
    const auto start_reacting = [&] {
        if (!reacted) {
            before_ = contents;
            enthalpy = contents.enthalpy_J();
            reacted = true;
        }
    };
    // Speed of a surface reaction in mol/s of the metal, with `pool` mol of the only ion that has
    // an order.
    const auto surface_speed = [&](const Rate &rate, double surface, SubstanceIndex ion,
                                   double pool) {
        double speed = rate.rate_constant * surface *
                       arrhenius(rate.activation_energy_J.value_or(0.0), temperature);
        for (const ReactionTerm &order : rate.orders) {
            if (order.substance == ion) {
                speed *= std::pow(pool / volume_m3, order.coefficient);
            }
        }
        return speed;
    };
    for (const Metal &metal : tables.metals) {
        const double there = contents.amount(metal.solid);
        if (there <= 0.0) {
            continue;
        }
        if (metal.skin_s > 0.0 || metal.skin_base_s > 0.0) {
            // More metal brings more skin.
            if (there > active.skinned_mol_) {
                active.skin_ = (active.skin_ * active.skinned_mol_ + there - active.skinned_mol_) /
                               there;
            }
            active.skinned_mol_ = there;
            if (active.skin_ > 0.0) {
                double attack_per_s = 0.0;
                if (metal.skin_s > 0.0) {
                    attack_per_s += hydrogen_molar(contents, volume_m3) / metal.skin_s;
                }
                if (metal.skin_base_s > 0.0) {
                    const double base_mol = std::max(amounts[*tables.hydroxide_ion], 0.0);
                    attack_per_s += 1e-3 * base_mol / volume_m3 / metal.skin_base_s;
                }
                active.skin_ = std::max(active.skin_ - attack_per_s * seconds, 0.0);
                continue;
            }
        }
        double surface = contents.surfaces_m2()[metal.solid - database.slots(Phase::settled).first];
        if (surface <= 0.0) {
            surface = there * database.stocked_surface_m2(metal.solid);
        }
        const double ln_metal =
            metal.per_electron.at(temperature) - ln_quotient(*metal.couple);
        double left = there * metal.electrons;
        for (const Oxidant &oxidant : tables.oxidants) {
            if (oxidant.couple == metal.couple || left <= 0.0) {
                continue;
            }
            const double ion_activity = active.speciation_.activity(oxidant.ion);
            if (ion_activity <= 0.0) {
                continue;
            }
            const double affinity =
                metal.electrons *
                (oxidant.per_electron.at(temperature) - ln_quotient(*oxidant.couple) - ln_metal);
            if (!(affinity > 0.0)) {
                continue;
            }
            const double drive = affinity > 40.0 ? 1.0 : -std::expm1(-affinity);
            double electrons = 0.0;
            double available = 0.0; // the same in electrons
            const double hydroxide =
                oxidant.is_hydrogen && metal.with_base != nullptr
                    ? std::max(amounts[*tables.hydroxide_ion], 0.0)
                    : 0.0;
            if (hydroxide > 0.0) {
                // Here water is the oxidant. The solver then makes the hydroxide complex of the
                // metal, which takes one OH- more than the reaction gives, so that runs short.
                const std::vector<ReactionTerm> &reaction = metal.with_base->reaction;
                const double wanted = seconds * drive *
                                      surface_speed(metal.with_base->rate, surface,
                                                    *tables.hydroxide_ion, hydroxide);
                const double dissolved = std::min(-std::expm1(-wanted / hydroxide) * hydroxide,
                                                  left / metal.electrons);
                if (dissolved > 1e-15) {
                    start_reacting();
                    apply(reaction, dissolved / -coefficient(reaction, metal.solid));
                    left -= dissolved * metal.electrons;
                    used_up += dissolved / hydroxide;
                    active.state_.metal_reacting_mol_per_s += dissolved / seconds;
                }
            }
            if (oxidant.is_hydrogen) {
                if (metal.with_acid == nullptr) {
                    continue;
                }
                const double pool = std::max(amounts[oxidant.ion], 0.0);
                const double speed =
                    drive * surface_speed(metal.with_acid->rate, surface, oxidant.ion, pool);
                const double wanted = speed * metal.electrons * seconds; // of H+
                electrons = pool > 0.0 ? -std::expm1(-wanted / pool) * pool : 0.0;
                available = pool;
            } else {
                // As fast as the ion gets to the surface. It counts in all its dissolved forms.
                double pool = 0.0;
                for (const Holder &holder : tables.holders[oxidant.ion]) {
                    pool += holder.count * amounts[holder.substance];
                }
                pool = std::max(pool, 0.0);
                const double speed = rates.diffusion_m2_per_s * diffusion_factor(temperature) /
                                     film * surface * drive / volume_m3;
                available = pool * oxidant.couple->electrons / oxidant.ion_count;
                electrons = -std::expm1(-speed * seconds) * available;
            }
            electrons = std::min(electrons, left);
            // The step must not pass the point where the potentials are equal. That matters where
            // next to none of the metal's own ion is there yet: copper in a lead salt.
            const auto own_ion = std::ranges::find_if(
                metal.couple->reaction,
                [](const ReactionTerm &term) { return term.coefficient < 0.0; });
            const double own_activity = active.speciation_.activity(own_ion->substance);
            const auto affinity_after = [&](double moved) {
                const double activity = own_activity + moved / metal.electrons / water_kg;
                const double ln_ion = own_ion->coefficient * std::log(activity) / metal.electrons;
                return oxidant.per_electron.at(temperature) - ln_quotient(*oxidant.couple) -
                       (metal.per_electron.at(temperature) - ln_ion);
            };
            while (electrons > 1e-15 && affinity_after(electrons) <= 0.0) {
                electrons *= 0.5;
            }
            if (electrons <= 1e-15) {
                continue;
            }
            start_reacting();
            if (!oxidant.is_hydrogen) {
                // The complexes give up their share of the ion, so that it does not run short.
                double pool = 0.0;
                for (const Holder &holder : tables.holders[oxidant.ion]) {
                    pool += holder.count * amounts[holder.substance];
                }
                const double share = std::min(
                    electrons * oxidant.ion_count / oxidant.couple->electrons / pool, 1.0);
                for (const Holder &holder : tables.holders[oxidant.ion]) {
                    if (holder.definition != nullptr) {
                        take_apart(contents, *holder.definition, share * amounts[holder.substance]);
                    }
                }
            }
            left -= electrons;
            used_up += electrons / available;
            apply(oxidant.couple->reaction, electrons / oxidant.couple->electrons);
            apply(metal.couple->reaction, -electrons / metal.couple->electrons);
            active.state_.metal_reacting_mol_per_s += electrons / metal.electrons / seconds;
        }
        if (reacted && (metal.skin_s > 0.0 || metal.skin_base_s > 0.0)) {
            active.skinned_mol_ = contents.amount(metal.solid);
        }
    }
    if (reacted) {
        contents.set_enthalpy_J(enthalpy);
        active.used_up_ += used_up;
        // The rest of the solution follows once this makes a difference of half a percent.
        const bool acid_overdrawn = tables.hydrogen_ion && amounts[*tables.hydrogen_ion] < 0.0;
        if (active.used_up_ > 0.005 || acid_overdrawn) {
            active.has_goal_ = false;
            if (!solve(active)) {
                contents = before_;
                active.state_.metal_reacting_mol_per_s = 0.0;
            }
        }
    }
}

void Stepper::take_apart(Contents &contents, const Equilibrium &definition, double mol) const {
    const std::span<double> amounts = contents.amounts();
    double own = 1.0;
    for (const ReactionTerm &term : definition.reaction) {
        if (term.substance == definition.defines) {
            own = -term.coefficient;
        }
    }
    for (const ReactionTerm &term : definition.reaction) {
        amounts[term.substance] += term.coefficient / own * mol;
    }
}

double Stepper::hydrogen_molar(const Contents &contents, double volume_m3) const {
    return tables.hydrogen_ion
               ? std::max(contents.amounts()[*tables.hydrogen_ion], 0.0) / volume_m3 / 1000.0
               : 0.0;
}

void Stepper::form(Contents &contents, const SlowSolid &solid, double mol) const {
    const std::span<double> amounts = contents.amounts();
    const double before = contents.amount(solid.solid);
    double own = 1.0;
    for (const ReactionTerm &term : solid.equilibrium->reaction) {
        if (term.substance == solid.solid) {
            own = -term.coefficient;
        }
    }
    for (const ReactionTerm &term : solid.equilibrium->reaction) {
        if (term.substance != solid.solid) {
            amounts[term.substance] -= term.coefficient / own * mol;
        }
    }
    double &settled = amounts[solid.solid];
    double &floating = amounts[database.suspended_slot(solid.solid)];
    if (mol >= 0.0) {
        floating += mol;
    } else if (-mol >= before) {
        settled = 0.0;
        floating = 0.0;
    } else {
        const double kept = 1.0 + mol / before;
        settled *= kept;
        floating *= kept;
    }
    changed_solid(contents, solid.solid, before);
}

// Concentrated sulfuric acid on salts. As long as there is H2SO4(l), too little water is left for
// the solver to describe, so this goes by the surface: mol/s = k * area * concentration of the acid.
void Stepper::attack_salts(ActiveContainer &active, double seconds) {
    Contents &contents = active.container_.contents;
    const std::span<double> amounts = contents.amounts();
    bool reacted = false;
    double enthalpy = 0.0;
    // `times` in mol; what is used up goes by its own rules.
    const auto apply = [&](const std::vector<ReactionTerm> &reaction, SubstanceIndex used,
                           double times) {
        for (const ReactionTerm &term : reaction) {
            if (term.substance == used) {
                continue;
            }
            const double change = term.coefficient * times;
            const SubstanceForm form = database.substance(term.substance).form;
            const double before = contents.amount(term.substance);
            double &amount = amounts[term.substance];
            amount += change;
            if (change < 0.0) {
                amount = std::max(amount, 0.0);
            } else if (form == SubstanceForm::gas) {
                active.state_.bubbling_mol_per_s += change / seconds;
            } else if (form == SubstanceForm::solid) {
                changed_solid(contents, term.substance, before);
                active.state_.solid_forming_mol_per_s += change / seconds;
            }
        }
    };
    const auto start = [&] {
        if (!reacted) {
            enthalpy = contents.enthalpy_J();
            reacted = true;
        }
    };
    const double mix = agitation(active);
    for (const SaltInAcid &salt : tables.salts_in_acid) {
        const double there = contents.amount(salt.solid);
        const double acid = amounts[salt.acid];
        const double volume_m3 = 1e-6 * contents.volume_mL(Phase::aqueous);
        if (there <= 0.0 || acid <= least_mol || volume_m3 <= 0.0) {
            continue;
        }
        double surface = contents.surfaces_m2()[salt.solid - database.slots(Phase::settled).first];
        if (surface <= 0.0) {
            surface = there * database.stocked_surface_m2(salt.solid);
        }
        const double per_salt = -coefficient(salt.reaction, salt.acid);
        const double thinner =
            1.0 + mix * (database.rates().film_still_m / database.rates().film_stirred_m - 1.0);
        const double wanted = seconds * salt.m_per_s * thinner *
                              diffusion_factor(contents.temperature_K()) * surface * acid /
                              volume_m3;
        double mol = std::min(-std::expm1(-wanted * per_salt / acid) * acid / per_salt, there);
        if (there - mol < least_mol) {
            mol = std::min(there, acid / per_salt);
        }
        start();
        const double kept = std::max(1.0 - mol / there, 0.0);
        amounts[salt.solid] *= kept;
        amounts[database.suspended_slot(salt.solid)] *= kept;
        changed_solid(contents, salt.solid, there);
        apply(salt.reaction, salt.solid, mol);
        active.state_.solid_dissolving_mol_per_s += mol / seconds;
    }
    for (const IonInAcid &one : tables.ions_in_acid) {
        const double there = amounts[one.ion];
        const double acid = amounts[one.acid];
        if (there <= least_mol || acid <= least_mol) {
            continue;
        }
        // As fast as a solid precipitates, which is what the product does.
        const double share = -std::expm1(-seconds * (1.0 + mix) *
                                         diffusion_factor(contents.temperature_K()) /
                                         database.rates().precipitation_time_s);
        const double mol =
            std::min(share * there, acid / -coefficient(one.reaction, one.acid));
        start();
        amounts[one.ion] -= mol;
        apply(one.reaction, one.ion, mol);
    }
    if (reacted) {
        contents.set_enthalpy_J(enthalpy);
        active.is_dirty_ = true;
        active.has_goal_ = false;
        equalize(active);
    }
}

// Where the solids of `from` end up when no heat gets in or out: at equilibrium at the temperature
// to which the heat of getting there leads. Worked out at any other temperature, that heat could
// turn the answer round. `only` leaves every other solid as it is; without it all take part. The
// answer goes to target_ and its temperature to `goal_K`, where the search also starts.
//
// By Le Chatelier's principle the solids give off less heat the warmer the solution is taken to
// be, so there is one temperature that agrees with its own heat. One solid may turn into another
// at a fixed temperature, as Na2SO4.10H2O does at 32 C. Then the heat lies between those of the
// answers just below and just above it, and so does the share of each solid.
SolveResult Stepper::settle_solids(const Contents &from, Speciation &speciation, double &goal_K,
                                   const std::vector<SubstanceIndex> *only) {
    constexpr double tolerance_K = 0.01;
    constexpr double coldest_K = 200.0, hottest_K = 2000.0;
    constexpr double turn_K = 0.1; // the first stride after a goal between two solids
    constexpr int most_tries = 60;
    constexpr int most_nudges = 8;
    constexpr double nudge_K = 0.2 * tolerance_K;
    const double enthalpy = from.enthalpy_J();
    double guess = std::clamp(goal_K, coldest_K, hottest_K);
    double cold_K = -infinity, warm_K = infinity; // the answer lies between them
    double short_K = 0.0, over_K = 0.0; // how far their own heat leads beyond each
    double stride_K = 0.0, last_off_K = 0.0;
    int same_side = 0;
    for (int i = 0; i < most_tries; ++i) {
        SolveResult result = SolveResult::failed;
        // A strong acid with its salt may have two answers that lie close together, and between them
        // the solver finds none at one temperature and one at the next.
        for (int nudge = 0; nudge <= most_nudges && result == SolveResult::failed; ++nudge) {
            guess += (nudge % 2 == 0 ? nudge : -nudge) * nudge_K;
            target_ = from;
            target_.set_temperature_K(guess);
            result = only != nullptr
                         ? solver.equilibrate_isothermal(target_, speciation, *only)
                         : solver.equilibrate_isothermal(target_, speciation, Solids::all);
        }
        if (result != SolveResult::solved) {
            return result;
        }
        const double off_K =
            (enthalpy - target_.enthalpy_J()) / std::max(target_.heat_capacity_J_per_K(), 1e-9);
        if (std::abs(off_K) <= tolerance_K || guess + off_K <= coldest_K ||
            guess + off_K >= hottest_K) {
            goal_K = guess;
            is_goal_between_ = false;
            return SolveResult::solved;
        }
        if (off_K > 0.0) {
            same_side = std::max(same_side, 0) + 1;
            cold_K = guess;
            short_K = off_K;
            colder_ = target_;
        } else {
            same_side = std::min(same_side, 0) - 1;
            warm_K = guess;
            over_K = off_K;
            warmer_ = target_;
        }
        const double width_K = warm_K - cold_K;
        if (width_K <= tolerance_K) {
            break;
        }
        if (width_K == infinity) {
            // Its own heat leads there when the solids do not mind the temperature. When that
            // brings it hardly closer, in ever longer strides.
            const bool is_slow = i > 0 && std::abs(off_K) > 0.5 * std::abs(last_off_K);
            stride_K = is_goal_between_ && i == 0 ? std::clamp(off_K, -turn_K, turn_K)
                       : is_slow                  ? 2.0 * stride_K
                                                  : off_K;
            last_off_K = off_K;
            guess += stride_K;
            guess = std::clamp(guess, coldest_K, hottest_K);
            continue;
        }
        const double straight = cold_K + width_K * short_K / (short_K - over_K);
        const double margin = 0.25 * tolerance_K;
        // A straight line between them, unless one end stays where it is: then the middle.
        guess = std::abs(same_side) > 1 && i > 2 ? 0.5 * (cold_K + warm_K)
                                                 : std::clamp(straight, cold_K + margin,
                                                              warm_K - margin);
    }
    if (!(warm_K - cold_K <= tolerance_K)) {
        return SolveResult::failed;
    }
    goal_K = 0.5 * (cold_K + warm_K);
    colder_.set_temperature_K(goal_K);
    warmer_.set_temperature_K(goal_K);
    const double least_J = colder_.enthalpy_J(), most_J = warmer_.enthalpy_J();
    const double share =
        most_J > least_J ? std::clamp((enthalpy - least_J) / (most_J - least_J), 0.0, 1.0) : 0.5;
    target_ = colder_;
    for (std::size_t i = 0; i < target_.amounts().size(); ++i) {
        target_.amounts()[i] = std::lerp(colder_.amounts()[i], warmer_.amounts()[i], share);
    }
    is_goal_between_ = true;
    return SolveResult::solved;
}

// Solids form and dissolve at a finite rate, towards the solver's answer for all of them at
// once and for the heat they take or give. Each one only ever moves towards that answer, so
// without anything from outside they come to rest. The last trace of the way is taken in one
// step, so the end is exactly that answer.
void Stepper::relax_solids(ActiveContainer &active, double seconds) {
    active.state_.solid_forming_mol_per_s = 0.0;
    active.state_.solid_dissolving_mol_per_s = 0.0;
    if (!active.solids_open_ || !active.speciation_.known() || !database.rates().given) {
        active.has_goal_ = false;
        return;
    }
    Contents &contents = active.container_.contents;
    constexpr double tolerance = 1e-7; // of log10 of the saturation
    bool open = active.has_goal_;
    for (const SlowSolid &solid : tables.solids) {
        if (open) {
            break;
        }
        const double saturation = active.speciation_.log10_saturation(solid.solid);
        const bool there = contents.amount(solid.solid) > 0.0;
        open = there ? std::abs(saturation) > tolerance
                     : saturation > tolerance && solid.equilibrium->precipitates;
    }
    if (!open) {
        active.solids_open_ = false;
        return;
    }
    // Where all this leads depends on the Elements and the heat only, so the goal stays the same
    // while nothing but the solids moves.
    const double temperature = contents.temperature_K();
    constexpr double most_drift_K = 0.05; // as in run()
    if (std::abs(temperature - active.left_at_K_) > most_drift_K) {
        active.has_goal_ = false;
    }
    if (!active.has_goal_) {
        // The search starts as far from the temperature as the last goal was: what moved the one
        // has mostly moved the other as much.
        active.goal_K_ += temperature - active.left_at_K_;
        active.left_at_K_ = temperature;
    }
    const auto find_target = [&] {
        is_goal_between_ = active.is_goal_between_;
        const SolveResult result =
            settle_solids(before_, active.target_, active.goal_K_, nullptr);
        active.is_goal_between_ = is_goal_between_;
        if (result != SolveResult::solved) {
            active.solids_open_ = false;
            active.has_goal_ = false;
            active.state_.unsolved += result == SolveResult::failed ? 1 : 0;
            return false;
        }
        for (std::size_t i = 0; i < tables.solids.size(); ++i) {
            active.goal_mol_[i] = target_.amount(tables.solids[i].solid);
        }
        active.has_goal_ = true;
        return true;
    };
    before_ = contents;
    bool is_goal_in_target = false;
    if (!active.has_goal_) {
        if (!find_target()) {
            return;
        }
        is_goal_in_target = true;
    }

    const ProcessRates &rates = database.rates();
    const std::span<double> amounts = contents.amounts();
    const double volume_m3 = 1e-6 * std::max(contents.volume_mL(Phase::aqueous), 1e-6);
    const double water_kg =
        amounts[water_index] * database.by_slot().molar_mass_g[water_index] / 1000.0;
    // The rates of minerals were measured in water. A trace of it in concentrated sulfuric acid
    // wets the grains no more than its share of the liquid by mass, and only there do they
    // dissolve, however strong a solution the trace is.
    double liquids_kg = 0.0;
    const std::span<const double> dissolving_liquids = contents.amounts(Phase::aqueous);
    for (std::size_t i = 0; i < database.solutes().first; ++i) {
        liquids_kg += dissolving_liquids[i] * database.by_slot().molar_mass_g[i] / 1000.0;
    }
    const double water_share = water_kg / std::max(liquids_kg, 1e-30);
    const double mix = agitation(active);
    const double faster = diffusion_factor(temperature);
    const double hydrogen = 1000.0 * hydrogen_molar(contents, volume_m3); // mol/m3
    const double enthalpy = contents.enthalpy_J();

    double most_left = 0.0;
    bool dissolving = false;
    // First what dissolves, from the state at the start of the step.
    for (std::size_t i = 0; i < tables.solids.size(); ++i) {
        const SlowSolid &solid = tables.solids[i];
        const double there = before_.amount(solid.solid);
        const double wanted = there - active.goal_mol_[i];
        if (there <= 0.0 || wanted <= 0.0) {
            continue;
        }
        const double molar_volume_m3 = 1e-6 * database.by_slot().molar_volume_mL[solid.solid];
        double surface =
            before_.surfaces_m2()[solid.solid - database.slots(Phase::settled).first];
        if (surface <= 0.0) {
            surface = there * database.stocked_surface_m2(solid.solid);
        }
        // Around a grain the still film is no thicker than its radius.
        const double radius_m = 3.0 * there * molar_volume_m3 / std::max(surface, 1e-30);
        const double film =
            std::min(rates.film_still_m + mix * (rates.film_stirred_m - rates.film_still_m),
                     std::max(radius_m, 1e-9));
        const double ln_saturation =
            std::numbers::ln10 * active.speciation_.log10_saturation(solid.solid);
        const double short_of =
            ln_saturation < 0.0 ? -std::expm1(ln_saturation / solid.ions) : 0.0;
        // How far the liquid is from full, in mol/m3 of the solid: as in pure water, or as the
        // solver finds for this liquid. An acid that eats the solid has to get there first.
        double drive = std::max(solid.solubility_mol_per_kg * water_kg / volume_m3 * short_of,
                                wanted / volume_m3);
        if (solid.hydrogen > 0.0) {
            drive = std::max(drive, hydrogen_diffusion_m2_per_s / rates.diffusion_m2_per_s *
                                        hydrogen / solid.hydrogen * short_of);
        }
        double speed = rates.diffusion_m2_per_s * faster / film * drive; // mol/(m2 s)
        if (solid.mineral != nullptr) {
            const MineralRate &mineral = *solid.mineral;
            double own = mineral.neutral_mol_per_m2_s *
                         arrhenius(mineral.neutral_activation_J, temperature);
            if (mineral.acid_mol_per_m2_s > 0.0 && tables.hydrogen_ion) {
                own += mineral.acid_mol_per_m2_s *
                       arrhenius(mineral.acid_activation_J, temperature) *
                       std::pow(active.speciation_.activity(*tables.hydrogen_ion),
                                mineral.acid_order);
            }
            const double not_full = ln_saturation < 0.0 ? -std::expm1(ln_saturation) : 0.0;
            speed = water_share * std::min(speed, own * not_full);
        }
        // The surface shrinks as (amount)^p, which has an exact solution.
        const double p = 1.0 - database.pieces(solid.solid).shrink_exponent;
        const double root = 1.0 - p * speed * surface * seconds / there;
        const double gone = root > 0.0 ? there * (1.0 - std::pow(root, 1.0 / p)) : there;
        const double mol = std::min(gone, wanted);
        most_left = std::max(most_left, wanted - mol);
        dissolving = dissolving || mol < wanted;
        active.state_.solid_dissolving_mol_per_s += mol / seconds;
        form(contents, solid, -mol);
    }
    // Then what forms. While something still dissolves, the goal counts on ions that are not there
    // yet. What forms goes to where it would end if nothing more dissolved.
    forming_.clear();
    for (std::size_t i = 0; i < tables.solids.size(); ++i) {
        if (active.goal_mol_[i] > before_.amount(tables.solids[i].solid)) {
            forming_.push_back(tables.solids[i].solid);
        }
    }
    const bool is_held_up = dissolving && !forming_.empty();
    if (is_held_up) {
        contents.set_enthalpy_J(enthalpy);
        double end_K = contents.temperature_K();
        is_goal_between_ = false;
        is_goal_in_target = false;
        const SolveResult result = settle_solids(contents, active.partial_, end_K, &forming_);
        if (result != SolveResult::solved) {
            active.state_.unsolved += result == SolveResult::failed ? 1 : 0;
            forming_.clear();
        }
    }
    for (std::size_t i = 0; i < tables.solids.size(); ++i) {
        const SlowSolid &solid = tables.solids[i];
        const double there = before_.amount(solid.solid);
        const double left = active.goal_mol_[i] - there;
        if (left <= 0.0) {
            continue;
        }
        double wanted = left;
        if (is_held_up) {
            wanted = forming_.empty() ? 0.0 : std::min(target_.amount(solid.solid) - there, left);
        }
        if (wanted <= 0.0) {
            most_left = std::max(most_left, left);
            continue;
        }
        const double time_s =
            solid.equilibrium->relaxation_time_s.value_or(rates.precipitation_time_s) /
            (faster * (1.0 + mix));
        double mol = -std::expm1(-seconds / time_s) * wanted;
        for (const ReactionTerm &term : solid.equilibrium->reaction) {
            if (term.coefficient <= 0.0 || term.substance == water_index ||
                term.substance == tables.hydrogen_ion) {
                continue;
            }
            double pool = 0.0;
            for (const Holder &holder : tables.holders[term.substance]) {
                pool += holder.count * amounts[holder.substance];
            }
            // Less what other solids took in this step.
            mol = std::min(mol, std::max(pool, 0.0) / term.coefficient);
        }
        most_left = std::max(most_left, left - mol);
        active.state_.solid_forming_mol_per_s += mol / seconds;
        form(contents, solid, mol);
    }

    const auto take_target = [&] {
        if (!is_goal_in_target && !find_target()) {
            contents = before_;
            return;
        }
        for (const SlowSolid &solid : tables.solids) {
            const double before = before_.amount(solid.solid);
            const double after = target_.amount(solid.solid);
            const std::size_t place = solid.solid - database.slots(Phase::settled).first;
            target_.surfaces_m2()[place] = before_.surfaces_m2()[place];
            if (after != before) {
                changed_solid(target_, solid.solid, before);
            }
        }
        contents = target_;
        active.speciation_ = active.target_;
        contents.set_enthalpy_J(enthalpy);
        active.solids_open_ = false;
        active.has_goal_ = false;
        active.solved_at_K_ = contents.temperature_K();
        active.goal_K_ = active.left_at_K_ = contents.temperature_K();
    };
    if (most_left <= least_mol) {
        take_target();
        return;
    }
    contents.set_enthalpy_J(enthalpy);
    const double drift_K = temperature - active.left_at_K_; // since the goal was worked out
    if (solve(active)) {
        active.left_at_K_ = contents.temperature_K() - drift_K;
    } else {
        take_target();
    }
}

// Fires that go on: a ribbon of metal, or a pool of liquid. The flame takes its oxygen from the
// room. What drifts or streams away takes its heat along.
void Stepper::burn(ActiveContainer &active, double seconds) {
    active.state_.burning_W = 0.0;
    Container &container = active.container_;
    if (container.wall_temperature_K > 700.0) {
        for (const Fuel &fuel : tables.fuels) {
            if (fuel.law == BurnLaw::premixed && fuel.reaction->autoignition_K &&
                std::max(container.wall_temperature_K, container.contents.temperature_K()) >
                    *fuel.reaction->autoignition_K) {
                flash(active, fuel);
            }
        }
    }
    if (active.state_.burning == nullptr) {
        return;
    }
    const auto fuel = std::ranges::find(tables.fuels, active.state_.burning, &Fuel::reaction);
    if (fuel == tables.fuels.end() || !can_burn(active, *fuel)) {
        active.state_.burning = nullptr;
        return;
    }
    Contents &contents = container.contents;
    const std::span<double> amounts = contents.amounts();
    const double temperature = contents.temperature_K();
    const double there = contents.amount(fuel->fuel);
    double mol = 0.0;
    double kept = 0.0; // share of the reaction whose heat and product stay
    if (fuel->law == BurnLaw::ribbon) {
        mol = fuel->speed * seconds * ribbon_g_per_m / database.by_slot().molar_mass_g[fuel->fuel];
        kept = 1.0 - fuel->reaction->lost_as_smoke;
    } else {
        const Phase phase = database.substance(fuel->fuel).miscible_with_water ? Phase::aqueous
                                                                               : Phase::organic;
        const double level_mL = fuel->speed * seconds * surface_of(active).liquid_m2 * 1e6;
        mol = there * std::min(level_mL / std::max(contents.volume_mL(phase), 1e-12), 1.0);
    }
    mol = std::min(mol, there);
    const double extent = mol / fuel->fuel_count;
    const double before = there;
    double enthalpy = contents.enthalpy_J();
    double heat_J = 0.0;
    // What the room receives: enthalpy conserves itself over both.
    double to_room_J = 0.0;
    for (const ReactionTerm &term : fuel->reaction->reaction) {
        const SubstanceForm form = database.substance(term.substance).form;
        const double change = term.coefficient * extent;
        heat_J -= change * database.by_slot().enthalpy_J[term.substance];
        if (term.substance == fuel->fuel) {
            const double floating = amounts[fuel->fuel] >= mol ? 0.0 : mol - amounts[fuel->fuel];
            amounts[fuel->fuel] -= mol - floating;
            if (floating > 0.0) {
                double &rest = amounts[database.suspended_slot(fuel->fuel)];
                rest = std::max(rest - floating, 0.0);
            }
            to_room_J += (1.0 - kept) * mol * molar_enthalpy_J(fuel->fuel, temperature);
        } else if (term.coefficient < 0.0) {
            // Oxygen from the room; the kept share of the reaction draws its part of the heat.
            room.received_mol_[term.substance] += change;
            to_room_J += kept * change *
                         molar_enthalpy_J(term.substance, room.conditions_.temperature_K);
        } else if (form == SubstanceForm::gas) {
            // Its heat of formation is in to_room_J already, as part of the burning share.
            release(active, term.substance, change, reference_temperature_K);
            room.received_J_ -= change * molar_enthalpy_J(term.substance, reference_temperature_K);
        } else {
            amounts[term.substance] += kept * change;
            changed_solid(contents, term.substance,
                          contents.amount(term.substance) - kept * change);
            room.received_mol_[term.substance] += (1.0 - kept) * change;
        }
    }
    if (database.substance(fuel->fuel).form == SubstanceForm::solid) {
        changed_solid(contents, fuel->fuel, before);
    }
    enthalpy -= to_room_J;
    room.received_J_ += to_room_J;
    contents.set_enthalpy_J(enthalpy);
    active.state_.burning_W = heat_J / seconds;
    active.is_dirty_ = true;
}

bool Stepper::can_burn(const ActiveContainer &active, const Fuel &fuel) const {
    const Contents &contents = active.container_.contents;
    if (active.container_.stoppered || active.trough_ != nullptr ||
        contents.amount(fuel.fuel) <= 0.0) {
        return false;
    }
    if (fuel.law == BurnLaw::ribbon) {
        return contents.liquid_volume_mL() <= 0.0;
    }
    if (fuel.law == BurnLaw::pool) {
        const auto range = database.substance(fuel.fuel).flammable_range;
        for (std::size_t i = 0; i < tables.gases.size(); ++i) {
            if (tables.gases[i].liquid == fuel.fuel) {
                return range && 100.0 * balance_kPa(active, i) / room.conditions_.pressure_kPa >=
                                    range->lower_percent;
            }
        }
    }
    return false;
}

// Burns the gas in the headspace at once, as far as fuel and oxygen last.
bool Stepper::flash(ActiveContainer &active, const Fuel &fuel) {
    Contents &contents = active.container_.contents;
    const std::span<double> amounts = contents.amounts();
    double total = 0.0;
    for (const double mol : contents.amounts(Phase::gas)) {
        total += mol;
    }
    const auto range = database.substance(fuel.fuel).flammable_range;
    const double percent = total > 0.0 ? 100.0 * amounts[fuel.fuel] / total : 0.0;
    if (!range || percent < range->lower_percent || percent > range->upper_percent) {
        return false;
    }
    double extent = infinity;
    for (const ReactionTerm &term : fuel.reaction->reaction) {
        if (term.coefficient < 0.0) {
            extent = std::min(extent, -amounts[term.substance] / term.coefficient);
        }
    }
    if (!(extent > 0.0)) {
        return false;
    }
    const double enthalpy = contents.enthalpy_J();
    for (const ReactionTerm &term : fuel.reaction->reaction) {
        amounts[term.substance] =
            std::max(amounts[term.substance] + term.coefficient * extent, 0.0);
    }
    contents.set_enthalpy_J(enthalpy);
    active.is_dirty_ = true;
    return true;
}

Ignition Stepper::ignite(ActiveContainer &active) {
    wake(active);
    if (active.container_.stoppered || active.trough_ != nullptr) {
        return Ignition::nothing;
    }
    Ignition result = Ignition::nothing;
    for (const Fuel &fuel : tables.fuels) {
        if (fuel.law == BurnLaw::premixed) {
            if (flash(active, fuel)) {
                result = Ignition::flash;
            }
        } else if (can_burn(active, fuel)) {
            active.state_.burning = fuel.reaction;
            return Ignition::burning;
        }
    }
    return result;
}

// Grains sink by Stokes's law and a stirrer lifts them.
void Stepper::move_grains(ActiveContainer &active, double seconds) {
    Container &container = active.container_;
    Contents &contents = container.contents;
    const std::span<double> amounts = contents.amounts();
    const SlotRange solids = database.slots(Phase::settled);
    const double liquid_mL = contents.liquid_volume_mL();
    if (liquid_mL <= 0.0) {
        contents.settle(1.0);
        return;
    }
    const double temperature = contents.temperature_K();
    const double viscosity = water_viscosity_Pa_s(temperature);
    const Phase carrier = contents.carrier();
    const double liquid_kg_per_m3 =
        1000.0 * contents.mass_g(carrier) / std::max(contents.volume_mL(carrier), 1e-9);
    const double depth = std::max(surface_of(active).depth_m, 1e-3);
    const double lift = lift_m_per_s * agitation(active);
    const double digested = -std::expm1(-seconds / digestion_s * diffusion_factor(temperature) /
                                        diffusion_factor(digestion_K));
    for (std::size_t i = 0; i < solids.count; ++i) {
        const auto solid = static_cast<SubstanceIndex>(solids.first + i);
        double &settled = amounts[solid];
        double &floating = amounts[database.suspended_slot(solid)];
        const double all = settled + floating;
        if (all <= 0.0 || (floating <= 0.0 && lift <= 0.0)) {
            continue;
        }
        double &surface = contents.surfaces_m2()[i];
        const double volume_m3 = 1e-6 * all * database.by_slot().molar_volume_mL[solid];
        if (surface <= 0.0) {
            surface = all * database.stocked_surface_m2(solid);
        }
        if (volume_m3 <= 0.0 || surface <= 0.0) {
            continue;
        }
        const double smooth = 6.0 * volume_m3 / (database.rates().digested_grain_mm * 1e-3);
        if (surface > smooth) {
            surface += digested * (smooth - surface);
        }
        const double grain_m = 6.0 * volume_m3 / surface;
        const double heavier =
            1e-3 * database.by_slot().molar_mass_g[solid] * all / volume_m3 - liquid_kg_per_m3;
        // Above a few tenths of a metre per second the law no longer holds, but then a grain is
        // down within a step anyway.
        const double sinking = std::clamp(heavier * standard_gravity_m_per_s2 * grain_m * grain_m /
                                              (18.0 * viscosity),
                                          0.0, 1.0);
        const double up = std::max(lift - sinking, 0.0) / depth;
        const double down = sinking / depth;
        if (up + down <= 0.0) {
            continue;
        }
        const double balance = up / (up + down) * all;
        double after = balance + (floating - balance) * std::exp(-(up + down) * seconds);
        if (up <= 0.0 && after < 1e-3 * all) {
            after = 0.0;
        }
        floating = after;
        settled = all - after;
    }
}

// Through a stopcock at the rate that is set, or through filter paper as fast as the weight of
// the liquid presses it through paper and cake (Darcy's law).
void Stepper::run_out(ActiveContainer &active, double seconds) {
    active.state_.flow_mL_per_s = 0.0;
    Container &from = active.container_;
    ActiveContainer *into =
        active.filter_into_ != nullptr ? active.filter_into_ : active.flow_into_;
    if (into == nullptr || from.stoppered) {
        return;
    }
    double volume_mL = active.flow_mL_per_s_ * seconds;
    if (active.filter_into_ != nullptr) {
        const Contents &contents = from.contents;
        const double free_mL =
            contents.liquid_volume_mL() - from.film_mL() - from.held_by_all_solid_mL();
        if (free_mL <= 1e-6) {
            return;
        }
        const double height_m = from.surface_height_m();
        const double area_m2 = 1e-4 * from.profile().surface_below_cm2(height_m);
        const double viscosity = water_viscosity_Pa_s(contents.temperature_K());
        // Kozeny and Carman: the resistance of a bed of grains, from their surface.
        double solid_m3 = 0.0;
        double grains_m2 = 0.0;
        const SlotRange solids = database.slots(Phase::settled);
        for (std::size_t i = 0; i < solids.count; ++i) {
            const double mol = contents.amount(static_cast<SubstanceIndex>(solids.first + i));
            solid_m3 += 1e-6 * mol * database.by_slot().molar_volume_mL[solids.first + i];
            grains_m2 += contents.surfaces_m2()[i];
        }
        double cake = 0.0;
        if (solid_m3 > 0.0) {
            const double specific = grains_m2 / solid_m3;
            const double thick_m = solid_m3 / (1.0 - porosity) / area_m2;
            cake = 5.0 * specific * specific * (1.0 - porosity) * (1.0 - porosity) /
                   (porosity * porosity * porosity) * thick_m;
        }
        // The head falls from its full height at the tip of the cone to nothing at the edge,
        // where most of the area is: a third of it on average. The liquid in the stem of the
        // funnel pulls as well.
        const double pressure_Pa =
            1000.0 * standard_gravity_m_per_s2 * (height_m / 3.0 + stem_head_m);
        const double speed =
            pressure_Pa / (viscosity * (paper_resistance_per_m / folded_share + cake));
        volume_mL = 1e6 * speed * area_m2 * seconds;
        if (free_mL - volume_mL < 1e-3) { // the last drop
            volume_mL = free_mL;
        }
    }
    wake(*into);
    const Destination to(into->container_, bench);
    const Move move = active.filter_into_ != nullptr ? filter(from, to, volume_mL)
                                                     : drain(from, to, volume_mL);
    if (move.ok()) {
        into->is_dirty_ = true;
        active.has_goal_ = false; // less liquid can hold less
        into->state_.overflow_mL += move.overflow_mL;
        active.state_.flow_mL_per_s = move.moved / seconds;
    }
}

} // namespace chemlab::detail
