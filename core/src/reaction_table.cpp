#include "reaction_table.h"

#include "chemlab/constants.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace chemlab::detail {

Warmth::Warmth(double kelvin)
    : temperature_K(std::clamp(kelvin, least_K, most_K)),
      from_25_C(1.0 / reference_temperature_K - 1.0 / temperature_K) {}

double Correction::at(double temperature_K) const {
    if (curve != nullptr) {
        // Beyond the measurements the van 't Hoff equation takes over from the last one.
        const double kelvin = std::clamp(temperature_K, curve->least_K, curve->most_K);
        return times * (curve->log10_k(kelvin) - curve->log10_k(reference_temperature_K)) -
               slope_K * (1.0 / reference_temperature_K - 1.0 / kelvin);
    }
    const auto next = std::ranges::upper_bound(points, temperature_K, {}, &Point::temperature_K);
    if (next == points.begin()) {
        return points.front().ln_k;
    }
    if (next == points.end()) {
        return points.back().ln_k;
    }
    const Point &before = *(next - 1);
    return std::lerp(before.ln_k, next->ln_k,
                     (temperature_K - before.temperature_K) /
                         (next->temperature_K - before.temperature_K));
}

void ReactionTable::shift_constant(std::uint16_t phase, std::vector<Correction::Point> points) {
    phases_[phase].makeup.constant.correction = static_cast<std::uint16_t>(corrections_.size());
    corrections_.push_back({.points = std::move(points)});
}

ReactionTable::ReactionTable(const Database &database, ActivityModel model)
    : database_(&database), model_(model), master_of_(database.substances().size(), none),
      index_(database.substances().size(), none) {
    std::vector<const Equilibrium *> definition(database.substances().size(), nullptr);
    for (const Equilibrium &equilibrium : database.equilibria()) {
        definition[equilibrium.defines] = &equilibrium;
    }

    const SlotRange solutes = database.solutes();
    for (std::size_t i = solutes.first; i < solutes.first + solutes.count; ++i) {
        if (definition[i] == nullptr) {
            master_of_[i] = static_cast<std::uint16_t>(masters_.size());
            masters_.push_back(static_cast<SubstanceIndex>(i));
        }
    }
    if (const auto hydrogen_ion = database.find_substance("H+(aq)")) {
        hydrogen_ion_ = master_of_[*hydrogen_ion];
    }

    for (std::size_t i = 0; i < database.substances().size(); ++i) {
        const auto index = static_cast<SubstanceIndex>(i);
        const Substance &substance = database.substance(index);
        const Equilibrium *equilibrium = definition[i];
        if (substance.form == SubstanceForm::aqueous) {
            DissolvedSubstance entry;
            entry.substance = index;
            if (equilibrium != nullptr) {
                entry.makeup = makeup_of(*equilibrium);
            } else {
                entry.makeup.first_part = static_cast<std::uint32_t>(parts_.size());
                entry.makeup.part_count = 1;
                parts_.push_back({master_of_[i], 1.0});
            }
            const std::span<const Part> made_of = parts(entry.makeup);
            if (made_of.size() == 1 && made_of[0].count == -1.0) {
                hydroxide_ion_ = static_cast<std::uint16_t>(dissolved_.size());
            }
            entry.charge_squared = substance.charge * substance.charge;
            if (model == ActivityModel::debye_huckel) {
                if (substance.activity) {
                    entry.diameter = substance.activity->a;
                    entry.linear = substance.activity->b * std::numbers::ln10;
                } else if (substance.charge != 0) {
                    entry.is_davies = true;
                } else {
                    // What PHREEQC assumes of an uncharged Substance about which it knows no more.
                    entry.linear = 0.1 * std::numbers::ln10;
                }
            }
            index_[i] = static_cast<std::uint16_t>(dissolved_.size());
            dissolved_.push_back(entry);
        } else if (equilibrium != nullptr) {
            const Makeup makeup = makeup_of(*equilibrium);
            if (substance.form == SubstanceForm::liquid) {
                liquids_.push_back({index, makeup});
            } else {
                index_[i] = static_cast<std::uint16_t>(phases_.size());
                phases_.push_back({.substance = index,
                                   .makeup = makeup,
                                   .is_gas = substance.form == SubstanceForm::gas,
                                   .can_form = equilibrium->precipitates,
                                   .is_slow = equilibrium->relaxation_time_s.has_value()});
            }
        }
    }
}

// The reaction may be written either way round, as the formation of what it defines or as its
// dissolution, and for any number of moles.
Makeup ReactionTable::makeup_of(const Equilibrium &equilibrium) {
    double own_count = 0.0;
    for (const ReactionTerm &term : equilibrium.reaction) {
        if (term.substance == equilibrium.defines) {
            own_count = term.coefficient;
        }
    }
    Makeup makeup;
    makeup.first_part = static_cast<std::uint32_t>(parts_.size());
    for (const ReactionTerm &term : equilibrium.reaction) {
        if (term.substance == water_index) {
            makeup.water = -term.coefficient / own_count;
        } else if (term.substance != equilibrium.defines) {
            parts_.push_back({master_of_[term.substance], -term.coefficient / own_count});
        }
    }
    makeup.part_count = static_cast<std::uint32_t>(parts_.size()) - makeup.first_part;
    const bool dissolved =
        database_->substance(equilibrium.defines).form == SubstanceForm::aqueous;
    // One mole forming has the constant of the reaction to the power 1 / own_count, and one mole
    // dissolving has the inverse of that.
    const double times = (dissolved ? 1.0 : -1.0) / own_count;
    makeup.constant.ln_k = times * equilibrium.log10_k * std::numbers::ln10;
    makeup.constant.slope_K =
        times * equilibrium.enthalpy_J.value_or(0.0) / gas_constant_J_per_mol_K;
    if (equilibrium.curve) {
        makeup.constant.correction = static_cast<std::uint16_t>(corrections_.size());
        corrections_.push_back({.points = {},
                                .curve = &*equilibrium.curve,
                                .times = times * std::numbers::ln10,
                                .slope_K = makeup.constant.slope_K});
    }
    return makeup;
}

double ReactionTable::log10_water_shift(std::span<const double> amounts,
                                        double temperature_K) const {
    double sum = 0.0;
    for (const WaterOverAcidShift &shift : water_over_acids_) {
        const double ions = std::min(amounts[shift.hydrogen], amounts[shift.anion]);
        if (ions <= 0.0) {
            continue;
        }
        const double x = ions / (ions + std::max(amounts[water_index], 0.0));
        const VaporPressure &water = *database_->substance(water_index).vapor_pressure;
        const double cold = 1.0 / reference_temperature_K, warm = 1.0 / Warmth::most_K;
        const double share =
            std::clamp((cold - 1.0 / temperature_K) / (cold - warm), 0.0, 1.0);
        const double own = shift.cold.at(x) + share * (shift.warm.at(x) - shift.cold.at(x));
        const double kelvin = std::clamp(temperature_K, 200.0, 700.0);
        const double measured = shift.a.at(x) - shift.b.at(x) / kelvin -
                                (water.a - water.b / (kelvin + water.c));
        // Below the weakest acid of the table it fades away.
        sum += (measured - own) * std::min(x / shift.a.points.front().x, 1.0);
    }
    return sum;
}

} // namespace chemlab::detail
