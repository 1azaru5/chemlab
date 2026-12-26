#pragma once

// Checks an equilibrium from outside the solver. Everything is worked out again here, from the
// amounts in the Contents and the equilibria in the Database: ionic strength, activity
// coefficients, constants at the temperature, and then whether each reaction is at equilibrium.

#include "debye_huckel.h"

#include "chemlab/constants.h"
#include "chemlab/contents.h"
#include "chemlab/equilibrium.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

struct EquilibriumErrors {
    double elements = 0.0; // of each Element, relative to how much there is of it
    double charge = 0.0;   // relative to all charges without their sign, those in solids too
    double mass_action = 0.0;    // of each dissolved Substance, in ln
    double solids = 0.0;         // how far a solid is from saturation when it should be at it, or
                                 // above it when it should have formed; in ln
    double water_activity = 0.0; // relative to the largest film allowed
    double pH = 0.0;
    double least_amount = 0.0; // mol; negative if there is less than nothing of something
    std::string element, mass_action_of, solid; // where the worst one is
};

class EquilibriumCheck {
public:
    EquilibriumCheck(const chemlab::Database &database, chemlab::ActivityModel model)
        : database_(database), model_(model), hydrogen_(*database.find_substance("H+(aq)")),
          before_(database.elements().size()), after_(before_.size()),
          ln_activity_(database.substances().size()) {
        for (const chemlab::Equilibrium &equilibrium : database.equilibria()) {
            ln_k_.push_back({{298.15, equilibrium.log10_k * std::numbers::ln10}});
        }
        // The constant of a solid with a measured solubility is its ion product in 1 kg of water
        // that holds that much of it, water of crystallization included in the 1 kg. With
        // measurements at several temperatures there are as many constants. In between, how far
        // they are from the van 't Hoff equation changes along straight lines.
        chemlab::EquilibriumSolver solver(database, model);
        for (std::size_t e = 0; e < ln_k_.size(); ++e) {
            const chemlab::Equilibrium &equilibrium = database.equilibria()[e];
            const chemlab::Substance &solid = database.substance(equilibrium.defines);
            if (!solid.solubility_mol_per_kg) {
                continue;
            }
            std::vector<chemlab::MeasuredSolubility> measured = solid.solubility_elsewhere;
            measured.push_back({298.15, *solid.solubility_mol_per_kg});
            std::ranges::sort(measured, {}, &chemlab::MeasuredSolubility::temperature_K);
            ln_k_[e].clear();
            for (const auto &[kelvin, mol] : measured) {
                chemlab::Contents contents(database, kelvin);
                contents.amounts()[chemlab::water_index] =
                    1000.0 / database.substance(chemlab::water_index).molar_mass_g;
                for (const chemlab::ReactionTerm &term : equilibrium.reaction) {
                    if (term.substance != equilibrium.defines) {
                        contents.amounts()[term.substance] += term.coefficient * mol;
                    }
                }
                if (const std::size_t colon = solid.id.find(':'); colon != std::string::npos) {
                    contents.amounts()[chemlab::water_index] -=
                        std::stod(solid.id.substr(colon + 1)) * mol;
                }
                chemlab::Speciation speciation(solver);
                REQUIRE(solver.equilibrate_isothermal(contents, speciation, chemlab::Solids::none) ==
                        chemlab::SolveResult::solved);
                EquilibriumErrors ignored;
                activities(contents, speciation, ignored);
                double ln_k = -vant_hoff(equilibrium, kelvin);
                for (const chemlab::ReactionTerm &term : equilibrium.reaction) {
                    if (term.substance != equilibrium.defines) {
                        ln_k += term.coefficient * ln_activity_[term.substance];
                    }
                }
                ln_k_[e].push_back({kelvin, ln_k});
            }
        }
    }

    void before(const chemlab::Contents &contents, chemlab::Solids solids = chemlab::Solids::all) {
        solids_ = solids;
        std::ranges::fill(before_, 0.0);
        contents.add_elements_to(before_);
        charge_before_ = contents.charge_mol();
        start_.assign(contents.amounts().begin(), contents.amounts().end());
    }

    EquilibriumErrors after(const chemlab::Contents &contents,
                            const chemlab::Speciation &speciation) {
        EquilibriumErrors errors;
        conservation(contents, errors);
        activities(contents, speciation, errors);
        const double temperature =
            std::clamp(contents.temperature_K(), chemlab::zero_celsius_K,
                       chemlab::zero_celsius_K + 110.0);
        for (std::size_t e = 0; e < ln_k_.size(); ++e) {
            const chemlab::Equilibrium &equilibrium = database_.equilibria()[e];
            const chemlab::SubstanceForm form = database_.substance(equilibrium.defines).form;
            if (form == chemlab::SubstanceForm::gas || form == chemlab::SubstanceForm::liquid) {
                continue;
            }
            // How far the reaction is from equilibrium, without the solid it may define.
            double sum = -ln_constant(e, temperature);
            bool complete = true;
            for (const chemlab::ReactionTerm &term : equilibrium.reaction) {
                if (database_.substance(term.substance).form == chemlab::SubstanceForm::solid) {
                    continue;
                }
                complete = complete && contents.amount(term.substance) > 1e-280;
                sum += term.coefficient * ln_activity_[term.substance];
            }
            const bool dissolves = std::ranges::any_of(
                equilibrium.reaction, [&](const chemlab::ReactionTerm &term) {
                    return term.substance == equilibrium.defines && term.coefficient < 0.0;
                });
            if (form == chemlab::SubstanceForm::aqueous) {
                if (complete && std::abs(sum) > errors.mass_action) {
                    errors.mass_action = std::abs(sum);
                    errors.mass_action_of = equilibrium.id;
                }
                continue;
            }
            if (solids_ == chemlab::Solids::none ||
                (solids_ == chemlab::Solids::fast && equilibrium.relaxation_time_s)) {
                continue;
            }
            const double saturation = dissolves ? sum : -sum;
            const double there = contents.amount(equilibrium.defines);
            const double at_start = start_[equilibrium.defines] +
                                    start_[database_.suspended_slot(equilibrium.defines)];
            double error = 0.0;
            if (there <= 0.0) {
                const bool should_form = complete && equilibrium.precipitates;
                error = should_form ? std::max(saturation, 0.0) : 0.0;
            } else if (!complete) {
                error = 1e300; // there, but one of its ions is not
            } else if (!equilibrium.precipitates && there >= at_start * (1.0 - 1e-12)) {
                error = std::max(-saturation, 0.0);
                if (there > at_start * (1.0 + 1e-9)) {
                    error = 1e300; // it formed after all
                }
            } else {
                error = std::abs(saturation);
            }
            if (error > errors.solids) {
                errors.solids = error;
                errors.solid = equilibrium.id;
            }
        }
        return errors;
    }

private:
    struct ConstantAt {
        double kelvin;
        double ln_k; // without what the van 't Hoff equation adds
    };

    static double vant_hoff(const chemlab::Equilibrium &equilibrium, double kelvin) {
        return equilibrium.enthalpy_J.value_or(0.0) / 8.314462618 * (1.0 / 298.15 - 1.0 / kelvin);
    }

    double ln_constant(std::size_t e, double kelvin) const {
        const chemlab::Equilibrium &equilibrium = database_.equilibria()[e];
        const std::vector<ConstantAt> &known = ln_k_[e];
        double ln_k = kelvin <= known.front().kelvin ? known.front().ln_k : known.back().ln_k;
        for (std::size_t i = 0; i + 1 < known.size(); ++i) {
            const ConstantAt &a = known[i], &b = known[i + 1];
            if (a.kelvin <= kelvin && kelvin <= b.kelvin) {
                ln_k = (a.ln_k * (b.kelvin - kelvin) + b.ln_k * (kelvin - a.kelvin)) /
                       (b.kelvin - a.kelvin);
            }
        }
        if (equilibrium.curve) {
            // The formula as far as it was measured, and the van 't Hoff equation from there.
            const double end =
                std::clamp(kelvin, equilibrium.curve->least_K, equilibrium.curve->most_K);
            return ln_k + vant_hoff(equilibrium, kelvin) - vant_hoff(equilibrium, end) +
                   std::numbers::ln10 *
                       (equilibrium.curve->log10_k(end) - equilibrium.curve->log10_k(298.15));
        }
        return ln_k + vant_hoff(equilibrium, kelvin);
    }

    void conservation(const chemlab::Contents &contents, EquilibriumErrors &errors) {
        std::ranges::fill(after_, 0.0);
        contents.add_elements_to(after_);
        for (std::size_t e = 0; e < after_.size(); ++e) {
            if (before_[e] != 0.0 || after_[e] != 0.0) {
                const double error = std::abs(after_[e] - before_[e]) / std::abs(before_[e]);
                if (error > errors.elements) {
                    errors.elements = error;
                    errors.element = database_.elements()[e].symbol;
                }
            }
        }
        double charges = 0.0; // those in solids count too: their ions were or will be dissolved
        const std::span<const double> amounts = contents.amounts();
        const chemlab::SlotRange solutes = database_.solutes();
        for (std::size_t i = 0; i < amounts.size(); ++i) {
            const bool is_solid = i >= solutes.first + solutes.count;
            const double charge = is_solid ? 1.0 : std::abs(database_.by_slot().charge[i]);
            charges += charge * std::max(amounts[i], start_[i]);
            errors.least_amount = std::min(errors.least_amount, amounts[i]);
            if (!std::isfinite(amounts[i])) {
                errors.least_amount = -1e300;
            }
        }
        errors.charge = std::abs(contents.charge_mol() - charge_before_) / charges;
    }

    void activities(const chemlab::Contents &contents, const chemlab::Speciation &speciation,
                    EquilibriumErrors &errors) {
        const std::span<const double> amounts = contents.amounts();
        const chemlab::SlotRange solutes = database_.solutes();
        const std::size_t end = solutes.first + solutes.count;
        const double water_mol = amounts[chemlab::water_index];
        double strength = 0.0, dissolved = 0.0;
        for (std::size_t i = solutes.first; i < end; ++i) {
            const double charge = database_.by_slot().charge[i];
            strength += 0.5 * charge * charge * amounts[i];
            dissolved += amounts[i];
        }
        // Concentrations are per kg of water, and what is dissolved lowers ln of the water
        // activity by its amount per amount of water. Below an activity of 1/e there is more
        // dissolved than there is water. Then the activity is the share of water among all
        // particles times 2/e, and half of all particles count as the water, which joins up.
        // A film may keep the last millionth of the water.
        const double activity = speciation.water_activity();
        const bool crowded = activity < 1.0 / std::numbers::e;
        const double solvent_mol = crowded ? water_mol / (std::numbers::e * activity) : water_mol;
        const double film = crowded ? 2.0 * solvent_mol - water_mol - dissolved
                                    : -std::log(activity) * water_mol - dissolved;
        double all_water = water_mol + dissolved; // more than it can be, but never too little
        for (std::size_t i = 0; i < database_.substances().size(); ++i) {
            const auto index = static_cast<chemlab::SubstanceIndex>(i);
            for (const chemlab::ElementCount &element : database_.substance(index).composition) {
                if (database_.elements()[element.element].symbol == "O") {
                    all_water += element.count * contents.amount(index);
                }
            }
        }
        errors.water_activity =
            std::max(-film / (water_mol + dissolved) * 1e9, film / (1e-6 * all_water));

        const double water_kg = solvent_mol *
                                database_.substance(chemlab::water_index).molar_mass_g / 1000.0;
        strength /= water_kg;
        const chemlab::detail::DebyeHuckel water =
            chemlab::detail::debye_huckel(contents.temperature_K());
        // The coefficients are held above 1 mol/kg. From there to 16 mol/kg interactions grow.
        const double root = std::sqrt(std::min(strength, 1.0));
        for (std::size_t i = solutes.first; i < end; ++i) {
            const chemlab::Substance &substance =
                database_.substance(static_cast<chemlab::SubstanceIndex>(i));
            double log10_gamma = 0.0;
            if (model_ == chemlab::ActivityModel::debye_huckel) {
                const double az2 = water.a * substance.charge * substance.charge;
                if (substance.activity) {
                    log10_gamma = -az2 * root / (1.0 + water.b * substance.activity->a * root) +
                                  substance.activity->b * root * root;
                } else if (substance.charge != 0) {
                    log10_gamma = -az2 * (root / (1.0 + root) - 0.3 * root * root);
                } else {
                    log10_gamma = 0.1 * root * root;
                }
            }
            if (model_ == chemlab::ActivityModel::debye_huckel && strength > 1.0) {
                for (const chemlab::Interaction &pair : database_.interactions()) {
                    if (pair.first == i || pair.second == i) {
                        const std::size_t other = pair.first == i ? pair.second : pair.first;
                        const double kelvin = std::clamp(contents.temperature_K(), 273.15, 383.15);
                        const double coefficient =
                            pair.kg_per_mol + pair.per_inverse_K * (1.0 / kelvin - 1.0 / 298.15);
                        log10_gamma += (std::min(strength, 16.0) - 1.0) / strength *
                                       coefficient * amounts[other] / water_kg;
                    }
                }
                for (const chemlab::StrongSolutionShift &shift :
                     database_.strong_solution_shifts()) {
                    if (shift.substance == i) {
                        log10_gamma += (1.0 - 1.0 / std::min(strength, 16.0)) *
                                       shift.log10_coefficient;
                    }
                }
            }
            // van 't Hoff for the heat that strong acid gives off when it is diluted.
            double by_heat = 0.0;
            if (model_ == chemlab::ActivityModel::debye_huckel) {
                const double kelvin = std::clamp(contents.temperature_K(), 273.15, 383.15);
                for (const chemlab::HeatOfDilution &heat : database_.heats_of_dilution()) {
                    const double h = amounts[heat.hydrogen], a = amounts[heat.anion];
                    const double charge = std::abs(database_.substance(i).charge);
                    if (charge == 0.0 || !(std::min(h, a) > 0.0)) {
                        continue;
                    }
                    // The acid is one over the root mean square of 1 / amount of its two ions, n.
                    // By Young's rule its heat is n h(s / (s + water)), where s is half the charge of
                    // all ions. This is its change with one more mol of the ion: dn h + ds dh/ds n,
                    // where the measured partial heat p gives s dh/ds = p - h.
                    const double acid = std::sqrt(2.0 / (1.0 / (h * h) + 1.0 / (a * a)));
                    double half_charge = 0.0;
                    for (std::size_t k = solutes.first; k < end; ++k) {
                        half_charge += 0.5 * std::abs(database_.by_slot().charge[k]) * amounts[k];
                    }
                    const double strength = half_charge / (half_charge + solvent_mol);
                    const double heat_J = heat.enthalpy_J.at(strength);
                    double grows = 0.0;
                    if (i == heat.hydrogen || i == heat.anion) {
                        grows = 0.5 * std::pow(acid / (i == heat.hydrogen ? h : a), 3.0);
                    }
                    by_heat += (grows * heat_J + 0.5 * charge * acid / half_charge *
                                                     (heat.partial_J.at(strength) - heat_J)) /
                               8.314462618 * (1.0 / kelvin - 1.0 / 298.15);
                }
            }
            ln_activity_[i] = std::log(amounts[i] / water_kg) + std::numbers::ln10 * log10_gamma +
                              by_heat;
        }
        ln_activity_[chemlab::water_index] = std::log(speciation.water_activity());
        errors.pH = std::abs(speciation.pH() + ln_activity_[hydrogen_] / std::numbers::ln10);
    }

    const chemlab::Database &database_;
    chemlab::ActivityModel model_;
    chemlab::SubstanceIndex hydrogen_;
    chemlab::Solids solids_ = chemlab::Solids::all;
    std::vector<double> before_, after_, start_;
    std::vector<double> ln_activity_;
    std::vector<std::vector<ConstantAt>> ln_k_; // of each equilibrium, from cold to hot
    double charge_before_ = 0.0;
};
