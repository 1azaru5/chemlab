#pragma once

#include "chemlab/constants.h"
#include "chemlab/database.h"

#include <array>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace chemlab {

// The liquid Phases that are present, from the bottom up.
class LiquidLayers {
public:
    void push(Phase phase) { phases_[count_++] = phase; }
    std::size_t size() const { return count_; }
    Phase operator[](std::size_t i) const { return phases_[i]; }
    const Phase *begin() const { return phases_.data(); }
    const Phase *end() const { return phases_.data() + count_; }

private:
    std::array<Phase, 2> phases_{};
    std::size_t count_ = 0;
};

// Everything inside one Container: how much there is of each Substance in each Phase, at one
// shared temperature (ADR-0006).
//
// The amounts are one array, in mol, laid out by Database::slots, so every Phase is an unbroken
// run. It is allocated once, by the constructor; nothing else here allocates. Contents also
// serve for matter outside any Container, such as the waste bottle.
//
// Keeps a pointer to the Database, which must outlive it.
class Contents {
public:
    explicit Contents(const Database &database, double temperature_K = reference_temperature_K);

    const Database &database() const { return *database_; }

    // Writing to the amounts leaves the temperature alone. For a reaction, take enthalpy_J()
    // first, change the amounts, then call set_enthalpy_J() with it: the temperature then
    // carries the heat of the reaction.
    std::span<const double> amounts() const { return amounts_; }
    std::span<double> amounts() { return amounts_; }
    std::span<const double> amounts(Phase phase) const {
        return amounts().subspan(database_->slots(phase).first, database_->slots(phase).count);
    }
    std::span<double> amounts(Phase phase) {
        return amounts().subspan(database_->slots(phase).first, database_->slots(phase).count);
    }
    // Of a solid, settled and suspended together.
    double amount(SubstanceIndex substance) const;

    // Surface of each solid in m2, settled and suspended together, in the order of the settled
    // Phase. It travels with the solid. 0 for a solid whose amount was only written to: whoever
    // needs the surface then takes that of the pieces in which it is stocked.
    std::span<const double> surfaces_m2() const { return surfaces_m2_; }
    std::span<double> surfaces_m2() { return surfaces_m2_; }

    bool is_empty() const;
    void clear(); // keeps the temperature

    double temperature_K() const { return temperature_K_; }
    void set_temperature_K(double temperature_K);

    double mass_g(Phase phase) const;
    // Of the matter itself, without gaps between grains. 0 for the gas Phase, which takes
    // whatever room the Container has left.
    double volume_mL(Phase phase) const;
    double liquid_volume_mL() const {
        return volume_mL(Phase::aqueous) + volume_mL(Phase::organic);
    }
    LiquidLayers liquid_layers() const;

    double heat_capacity_J_per_K(Phase phase) const;
    double heat_capacity_J_per_K() const;
    // Heat it would take to bring everything here from 25 C to the present temperature.
    double sensible_heat_J() const {
        return heat_capacity_J_per_K() * (temperature_K_ - reference_temperature_K);
    }
    // Heat that strong acid still gives off when it is diluted, at 25 C.
    double heat_of_dilution_J() const;
    // All heat apart from the enthalpies of formation.
    double heat_content_J() const { return sensible_heat_J() + heat_of_dilution_J(); }
    // Enthalpy of formation plus heat content: conserved by mixing and by reactions.
    double enthalpy_J() const;
    // These change the temperature. Without any heat capacity it stays as it is.
    void set_enthalpy_J(double enthalpy_J);
    void set_heat_content_J(double heat_J);
    // What mixing has given off, in transfers, since the last call. The temperature has it
    // already; this is for telling a Reaction that warms from a warm liquid that was added.
    void add_heat_of_mixing_J(double heat_J) { heat_of_mixing_J_ += heat_J; }
    double take_heat_of_mixing_J() { return std::exchange(heat_of_mixing_J_, 0.0); }

    double charge_mol() const; // 0 up to rounding, unless something went wrong
    // Adds the mol of every Element to `totals`, which has one place for each.
    void add_elements_to(std::span<double> totals) const;

    // The liquid Phase that solid floats in: the aqueous one, or the only one there is.
    Phase carrier() const;
    // Stir up this fraction (0 to 1) of the settled solid, or let this fraction of the
    // suspended solid sink. Nothing floats without a liquid.
    void suspend(double fraction);
    void settle(double fraction);

private:
    const Database *database_;
    std::vector<double> amounts_;
    std::vector<double> surfaces_m2_;
    double temperature_K_;
    double water_mL_per_mol_; // at that temperature
    double heat_of_mixing_J_ = 0.0;
};

} // namespace chemlab
