#include "chemlab/contents.h"

#include "numbers.h"

#include "chemlab/water.h"

#include <algorithm>

namespace chemlab {

using detail::dot;

namespace {

double water_mL_per_mol(const Database &database, double temperature_K) {
    return database.by_slot().molar_mass_g[water_index] / water_density_g_per_mL(temperature_K);
}

// How much of an acid is there as its ions, and how strong it is, as in
// HeatOfDilution. Every sum over it grows in proportion to the Contents.
struct StrongAcid {
    double mol = 0.0;
    double x = 0.0;
};

StrongAcid strong_acid(const Database &database, const HeatOfDilution &heat,
                       std::span<const double> amounts) {
    const double mol = HeatOfDilution::acid_mol(amounts[heat.hydrogen], amounts[heat.anion]);
    if (!(mol > 0.0)) {
        return {};
    }
    const SlotRange dissolved = database.slots(Phase::aqueous);
    const double ions = dot(amounts.subspan(dissolved.first, dissolved.count),
                            database.by_slot().absolute_charge.data() + dissolved.first);
    return {mol, HeatOfDilution::x(ions, amounts[water_index])};
}

} // namespace

Contents::Contents(const Database &database, double temperature_K)
    : database_(&database), amounts_(database.slot_count(), 0.0),
      surfaces_m2_(database.slots(Phase::settled).count, 0.0), temperature_K_(temperature_K),
      water_mL_per_mol_(water_mL_per_mol(database, temperature_K)) {}

double Contents::amount(SubstanceIndex substance) const {
    double total = amounts_[substance];
    if (database_->substance(substance).form == SubstanceForm::solid) {
        total += amounts_[database_->suspended_slot(substance)];
    }
    return total;
}

void Contents::set_temperature_K(double temperature_K) {
    if (temperature_K != temperature_K_) {
        temperature_K_ = temperature_K;
        water_mL_per_mol_ = water_mL_per_mol(*database_, temperature_K);
    }
}

bool Contents::is_empty() const {
    return std::ranges::all_of(amounts_, [](double mol) { return mol == 0.0; });
}

void Contents::clear() {
    std::ranges::fill(amounts_, 0.0);
    std::ranges::fill(surfaces_m2_, 0.0);
}

double Contents::mass_g(Phase phase) const {
    return dot(amounts(phase),
               database_->by_slot().molar_mass_g.data() + database_->slots(phase).first);
}

double Contents::volume_mL(Phase phase) const {
    double volume = dot(amounts(phase), database_->by_slot().molar_volume_mL.data() +
                                            database_->slots(phase).first);
    if (phase == Phase::aqueous) {
        volume += amounts_[water_index] * water_mL_per_mol_;
        // Many ions draw the water around them together, so theirs is a negative volume. It
        // means nothing once the water is gone.
        volume = std::max(volume, 0.0);
    }
    return volume;
}

LiquidLayers Contents::liquid_layers() const {
    const double aqueous = volume_mL(Phase::aqueous);
    const double organic = volume_mL(Phase::organic);
    LiquidLayers layers;
    if (aqueous > 0.0 && organic > 0.0 &&
        mass_g(Phase::organic) * aqueous > mass_g(Phase::aqueous) * organic) {
        layers.push(Phase::organic);
        layers.push(Phase::aqueous);
        return layers;
    }
    if (aqueous > 0.0) {
        layers.push(Phase::aqueous);
    }
    if (organic > 0.0) {
        layers.push(Phase::organic);
    }
    return layers;
}

double Contents::heat_capacity_J_per_K(Phase phase) const {
    const std::span<const double> mol = amounts(phase);
    const double *per_mol =
        database_->by_slot().heat_capacity_J_per_K.data() + database_->slots(phase).first;
    double sum = dot(mol, per_mol);
    if (phase != Phase::aqueous) {
        return sum;
    }
    for (const HeatOfDilution &heat : database_->heats_of_dilution()) {
        if (const StrongAcid acid = strong_acid(*database_, heat, amounts_); acid.mol > 0.0) {
            sum += acid.mol * heat.heat_capacity_J_per_K.at(acid.x);
        }
    }
    // The values for ions hold in dilute solutions, where many are negative because ions keep the
    // water around them from taking up heat. They cannot take more from it than there is. With
    // hardly any water left the ions count like the atoms of a solid salt, by Kopp's rule, and at
    // most half of what water there is may be missing. No solution weaker than a saturated one of
    // the most soluble salts comes near this limit.
    return std::max(sum, dot(mol, database_->by_slot().least_heat_capacity_J_per_K.data() +
                                      database_->slots(phase).first));
}

double Contents::heat_capacity_J_per_K() const {
    double sum = 0.0;
    for (const Phase phase :
         {Phase::aqueous, Phase::organic, Phase::gas, Phase::settled, Phase::suspended}) {
        sum += heat_capacity_J_per_K(phase);
    }
    return sum;
}

double Contents::heat_of_dilution_J() const {
    double sum = 0.0;
    for (const HeatOfDilution &heat : database_->heats_of_dilution()) {
        if (const StrongAcid acid = strong_acid(*database_, heat, amounts_); acid.mol > 0.0) {
            sum += acid.mol * heat.enthalpy_J.at(acid.x);
        }
    }
    return sum;
}

double Contents::enthalpy_J() const {
    return dot(amounts(), database_->by_slot().enthalpy_J.data()) + heat_content_J();
}

void Contents::set_enthalpy_J(double enthalpy_J) {
    set_heat_content_J(enthalpy_J - dot(amounts(), database_->by_slot().enthalpy_J.data()));
}

void Contents::set_heat_content_J(double heat_J) {
    const double heat_capacity = heat_capacity_J_per_K();
    if (heat_capacity > 0.0) {
        set_temperature_K(reference_temperature_K +
                          (heat_J - heat_of_dilution_J()) / heat_capacity);
    }
}

double Contents::charge_mol() const { return dot(amounts(), database_->by_slot().charge.data()); }

void Contents::add_elements_to(std::span<double> totals) const {
    const std::span<const Substance> substances = database_->substances();
    for (std::size_t i = 0; i < substances.size(); ++i) {
        const double mol = amount(static_cast<SubstanceIndex>(i));
        for (const ElementCount &part : substances[i].composition) {
            totals[part.element] += mol * part.count;
        }
    }
}

Phase Contents::carrier() const {
    return volume_mL(Phase::aqueous) > 0.0 ? Phase::aqueous : Phase::organic;
}

namespace {

void move_fraction(std::span<double> from, std::span<double> to, double fraction) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    for (std::size_t i = 0; i < from.size(); ++i) {
        const double mol = fraction * from[i];
        from[i] -= mol;
        to[i] += mol;
    }
}

} // namespace

void Contents::suspend(double fraction) {
    if (liquid_volume_mL() > 0.0) {
        move_fraction(amounts(Phase::settled), amounts(Phase::suspended), fraction);
    }
}

void Contents::settle(double fraction) {
    move_fraction(amounts(Phase::suspended), amounts(Phase::settled), fraction);
}

} // namespace chemlab
