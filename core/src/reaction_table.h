#pragma once

// The equilibria of a Database, rewritten so that every Substance is made of master species, and
// laid out for the solver.

#include "chemlab/database.h"
#include "chemlab/equilibrium.h"

#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace chemlab::detail {

// How many of one master species go into something.
struct Part {
    std::uint16_t master;
    double count; // only that of H+ can be negative
};

// A temperature as the constants need it. They hold from 0 to 110 C, where even strong solutions
// boil; outside it stands for the nearer end.
struct Warmth {
    static constexpr double least_K = 273.15, most_K = 383.15;
    double temperature_K;
    double from_25_C; // 1 / 298.15 K - 1 / temperature

    explicit Warmth(double kelvin);
};

// What measurements add to the van 't Hoff equation for one constant.
struct Correction {
    struct Point {
        double temperature_K;
        double ln_k;
    };
    std::vector<Point> points; // from cold to hot, with straight lines between them
    // Or else a formula for all of the constant, `times` over.
    const ConstantCurve *curve = nullptr;
    double times = 0.0;
    double slope_K = 0.0; // of the van 't Hoff equation it replaces

    double at(double temperature_K) const;
};

// The logarithm of an equilibrium constant by the van 't Hoff equation. ReactionTable::ln_k adds
// the correction.
struct Constant {
    static constexpr std::uint16_t none = std::numeric_limits<std::uint16_t>::max();
    double ln_k = 0.0;    // at 25 C
    double slope_K = 0.0; // enthalpy over the gas constant
    std::uint16_t correction = none;
};

// What something is made of: master species and water. The counts say what it takes to form it,
// or what one gets by dissolving it. They are the same.
struct Makeup {
    std::uint32_t first_part = 0;
    std::uint32_t part_count = 0;
    double water = 0.0;
    Constant constant;
};

// ln activity = constant + the sum over its parts of count * ln activity. A master species is
// made of itself.
struct DissolvedSubstance {
    SubstanceIndex substance = 0;
    Makeup makeup;
    double charge_squared = 0.0;
    // The Davies equation gives the activity coefficient; otherwise it is the extended
    // Debye-Huckel equation, ln activity coefficient = -a z^2 sqrt(I) / (1 + b d sqrt(I)) + c I.
    bool is_davies = false;
    double diameter = 0.0; // d, in angstrom
    double linear = 0.0;   // c, per mol/kg
};

// A solid or a gas. At equilibrium the same sum over its parts equals its constant, plus the
// logarithm of the pressure in atm for a gas.
struct PurePhase {
    SubstanceIndex substance = 0;
    Makeup makeup;
    bool is_gas = false;
    bool can_form = true;
    bool is_slow = false;
};

// A liquid that mixes with water and turns into dissolved Substances there.
struct ReactiveLiquid {
    SubstanceIndex substance = 0;
    Makeup makeup;
};

// What has to be added to log10 of the pressure of water over an acid, as the solver finds it, to
// give the measured one. Goes by x = mol of the acid as its two ions / (that + mol of water).
struct WaterOverAcidShift {
    SubstanceIndex hydrogen = 0, anion = 0;
    MeasuredCurve a, b;       // of the measured pressure: log10 (p / kPa) = a - b / T
    MeasuredCurve cold, warm; // log10 (p / p of water) from the solver at 25 °C and most_K
};

class ReactionTable {
public:
    ReactionTable(const Database &database, ActivityModel model);

    const Database &database() const { return *database_; }
    ActivityModel model() const { return model_; }

    // Substances that everything dissolved is made of.
    std::span<const SubstanceIndex> masters() const { return masters_; }
    std::span<const DissolvedSubstance> dissolved() const { return dissolved_; }
    std::span<const PurePhase> phases() const { return phases_; }
    std::span<const ReactiveLiquid> liquids() const { return liquids_; }
    std::span<const Part> parts(const Makeup &makeup) const {
        return std::span(parts_).subspan(makeup.first_part, makeup.part_count);
    }

    double ln_k(const Makeup &makeup, const Warmth &warmth) const {
        const Constant &constant = makeup.constant;
        double sum = constant.ln_k + constant.slope_K * warmth.from_25_C;
        if (constant.correction != Constant::none) {
            sum += corrections_[constant.correction].at(warmth.temperature_K);
        }
        return sum;
    }

    bool is_master(const DissolvedSubstance &entry) const {
        return master_of_[entry.substance] != none;
    }

    static constexpr std::uint16_t none = std::numeric_limits<std::uint16_t>::max();
    // Index in dissolved() or phases(), or `none`.
    std::uint16_t dissolved_index(SubstanceIndex substance) const { return index_[substance]; }
    std::uint16_t phase_index(SubstanceIndex substance) const { return index_[substance]; }
    // Makes a solid less soluble where ln_k is negative and more soluble where it is positive.
    void shift_constant(std::uint16_t phase, std::vector<Correction::Point> points);
    void add_water_over_acid(WaterOverAcidShift shift) {
        water_over_acids_.push_back(std::move(shift));
    }
    // The sum of all shifts for what the Contents hold now.
    double log10_water_shift(std::span<const double> amounts, double temperature_K) const;
    std::uint16_t hydrogen_ion() const { return hydrogen_ion_; } // a master, or `none`
    // The place in dissolved() of OH-, which water makes out of nothing but itself, or `none`.
    std::uint16_t hydroxide_ion() const { return hydroxide_ion_; }

private:
    Makeup makeup_of(const Equilibrium &equilibrium);

    const Database *database_;
    ActivityModel model_;
    std::vector<SubstanceIndex> masters_;
    std::vector<std::uint16_t> master_of_; // by SubstanceIndex
    std::vector<Part> parts_;
    std::vector<Correction> corrections_;
    std::vector<DissolvedSubstance> dissolved_;
    std::vector<PurePhase> phases_;
    std::vector<ReactiveLiquid> liquids_;
    std::vector<WaterOverAcidShift> water_over_acids_;
    std::vector<std::uint16_t> index_; // by SubstanceIndex
    std::uint16_t hydrogen_ion_ = none;
    std::uint16_t hydroxide_ion_ = none;
};

} // namespace chemlab::detail
