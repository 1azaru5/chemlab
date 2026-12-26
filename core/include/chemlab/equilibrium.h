#pragma once

// Chemical equilibrium in the aqueous Phase. Acid-base reactions, complexes and solubility are
// one calculation (ADR-0007), so they cannot disagree with each other.
//
// Concentrations are in mol per kg of water. The constants of the Database hold at 25 C, and the
// van 't Hoff equation takes them to the temperature of the Contents, or a formula fitted to
// measurements where the Database has one.
//
// Neither activity model is exact in strong solutions, so the constant of a solid whose
// solubility was measured is shifted until pure water is saturated at exactly that amount, at
// every temperature it was measured at.

#include "chemlab/contents.h"
#include "chemlab/database.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace chemlab {

namespace detail {
class ReactionTable;
}
class EquilibriumSolver;

enum class ActivityModel : std::uint8_t {
    // Activity equals concentration, as in textbook problems that leave ionic strength out.
    ideal,
    // The extended Debye-Huckel equation, and the Davies equation for Substances that have no
    // parameters for it. Neither holds above an ionic strength I of about 1 mol/kg, so from there
    // on their part of the activity coefficients stays as it is. What is added above that is
    // Database::interactions(), as in the specific interaction theory: for each Substance
    //     log10 of the activity coefficient += (1 - 1 / I) * sum of (coefficient * molality)
    // over what it interacts with, plus (1 - 1 / I) * its strong_solution_shift. At 16 mol/kg both
    // stop growing.
    debye_huckel,
};

// Which solids dissolve and form during a solve.
enum class Solids : std::uint8_t {
    all,  // each one until it is at equilibrium
    fast, // only those without a relaxation time; the slow ones stay as they are
    none, // only what is dissolved reacts
};

enum class SolveResult : std::uint8_t {
    solved,
    no_water, // nothing to do: every reaction here happens in water
    failed,   // no equilibrium was found, and the Contents are unchanged
};

// What a solve found out about one aqueous Phase. Keep one with each Contents and pass it to
// every solve. The next one starts from it, which makes a small change cheap.
//
// Constructing one allocates memory; copying onto an existing one does not. It refers to the
// solver it was made for, which must outlive it.
class Speciation {
public:
    explicit Speciation(const EquilibriumSolver &solver);

    // False before the first solve and when there was no water. Nothing below has a meaning then.
    bool known() const { return known_; }

    // Minus the logarithm of the activity of H+, which is what a pH meter measures.
    double pH() const;
    double ionic_strength() const { return ionic_strength_; } // mol/kg
    // Relative to pure water, as the equilibria in the solution see it: it leaves out what
    // interactions do to the water.
    double water_activity() const;
    // The same with the interactions, by the Gibbs-Duhem equation. Leaves out other liquids, such
    // as ethanol: multiply by the share of water in the liquids.
    // Over strong acid it goes by the measured pressure instead.
    double relative_vapour_pressure() const;
    // For these Contents if they have changed a little since, as while they boil.
    double relative_vapour_pressure(const Contents &now) const;
    double activity(SubstanceIndex dissolved) const; // mol/kg; 0 when there is none

    // log10 of the ion product over the solubility product: 0 at equilibrium, above 0 when the
    // solid can form, minus infinity when an ion it needs is missing.
    double log10_saturation(SubstanceIndex solid) const;
    // The pressure at which as much gas escapes as dissolves. Where there is less of the gas
    // than this above the liquid, it escapes; where there is more, it dissolves.
    double gas_pressure_kPa(SubstanceIndex gas) const;

private:
    friend class EquilibriumSolver;

    // Over the solubility product, or over that at 1 atm of the gas.
    double ln_ion_product(SubstanceIndex solid_or_gas) const;

    const detail::ReactionTable *table_;
    bool known_ = false;
    double temperature_K_ = 0.0;
    double ionic_strength_ = 0.0;
    double ln_water_activity_ = 0.0;
    double ln_interacting_water_ = 0.0; // what interactions add to it
    double log10_acid_water_ = 0.0;     // and what measurements over strong acid add
    std::vector<double> ln_activity_; // of each master species; minus infinity when absent
    std::vector<double> log10_gas_shift_; // by entry of Database::salting_out_of_gases()
    std::vector<std::uint8_t> fate_;  // by solid: what became of it, a detail::SolidFate
};

// One is enough for a whole Lab, whatever the number of Containers, but not for two threads at
// once. Keeps a pointer to the Database, which must outlive it. Only constructing it allocates.
class EquilibriumSolver {
public:
    explicit EquilibriumSolver(const Database &database,
                               ActivityModel model = ActivityModel::debye_huckel);
    ~EquilibriumSolver();
    EquilibriumSolver(EquilibriumSolver &&) noexcept;
    EquilibriumSolver &operator=(EquilibriumSolver &&) noexcept;

    // Brings the aqueous Phase, and the solids that take part, to equilibrium at the temperature
    // of the Contents, which does not change. Conserves every Element and the charge to rounding
    // error. Solid that forms is suspended; solid that dissolves is taken from the settled and
    // the suspended part alike.
    //
    // A reaction may leave less than nothing of a dissolved Substance, as long as enough of its
    // Elements is there in other forms: taking H+ out of acetic acid is fine.
    SolveResult equilibrate_isothermal(Contents &contents, Speciation &speciation,
                                       Solids solids = Solids::all);
    // The same with these solids only. The others stay as they are.
    SolveResult equilibrate_isothermal(Contents &contents, Speciation &speciation,
                                       const std::vector<SubstanceIndex> &only);

    // Newton steps taken by the last call, for tests and measurements.
    int steps() const;

private:
    void fit_measured_solubilities();
    void fit_water_over_acids();

    friend class Speciation;
    struct Implementation;
    std::unique_ptr<Implementation> implementation_;
};

} // namespace chemlab
