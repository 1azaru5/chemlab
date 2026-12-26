#pragma once

// One step of time for one Container, and the clock that hands the steps out. See processes.h.

#include "process_tables.h"

#include "chemlab/processes.h"

#include <memory>
#include <span>
#include <vector>

namespace chemlab::detail {

class Stepper {
public:
    Stepper(const Database &database, const RoomConditions &conditions, ActivityModel model);

    ActiveContainer &add(const Apparatus &apparatus);
    void remove(ActiveContainer &active);
    void advance(double seconds);

    // Brings a Container up to the clock and has it stepped every time from now on.
    void wake(ActiveContainer &active);
    Ignition ignite(ActiveContainer &active);
    void equalize(ActiveContainer &active);
    double room_density_g_per_mL() const;

    const Database &database;
    EquilibriumSolver solver;
    ProcessTables tables;
    RoomAir room;
    Contents bench;
    std::vector<std::unique_ptr<ActiveContainer>> containers;
    std::vector<std::unique_ptr<HeatSource>> sources;
    std::uint64_t clock = 0; // steps
    double waiting_s = 0.0;
    std::uint64_t container_steps = 0;

private:
    struct Surface {
        double liquid_m2 = 0.0;
        double depth_m = 0.0;   // of the liquid
        double opening_m2 = 0.0;
        double opening_m_per_s = 0.0; // for water vapour, from the headspace to the room
    };

    void step();
    void run(ActiveContainer &active, double seconds);
    void plan(ActiveContainer &active, double seconds, double contents_K, double wall_K);

    // step_heat.cpp
    void exchange_heat(ActiveContainer &active, double seconds);
    // step_reactions.cpp
    // False when there is no water or no answer; the Contents are unchanged then.
    bool solve(ActiveContainer &active);
    void dissolve_metals(ActiveContainer &active, double seconds);
    void relax_solids(ActiveContainer &active, double seconds);
    SolveResult settle_solids(const Contents &from, Speciation &speciation, double &goal_K,
                              const std::vector<SubstanceIndex> *only);
    void attack_salts(ActiveContainer &active, double seconds);
    void burn(ActiveContainer &active, double seconds);
    bool can_burn(const ActiveContainer &active, const Fuel &fuel) const;
    bool flash(ActiveContainer &active, const Fuel &fuel);
    // Turns this much of a dissolved Substance into its master species.
    void take_apart(Contents &contents, const Equilibrium &definition, double mol) const;
    double hydrogen_molar(const Contents &contents, double volume_m3) const; // mol/L
    void move_grains(ActiveContainer &active, double seconds);
    void changed_solid(Contents &contents, SubstanceIndex solid, double before) const;
    // step_gases.cpp
    Surface surface_of(const ActiveContainer &active) const;
    // Pressure at which the liquid is in balance with this gas.
    double balance_kPa(const ActiveContainer &active, std::size_t gas) const;
    void exchange_gases(ActiveContainer &active, double seconds, bool at_rest);
    void bubble(ActiveContainer &active, double seconds);
    void boil(ActiveContainer &active, double seconds);
    void balance_column(ActiveContainer &active);
    void release(ActiveContainer &active, SubstanceIndex gas, double mol, double temperature_K);
    double room_kPa(const GasEntry &gas) const;
    double pressure_in_room_kPa(const GasEntry &gas) const; // the same, worked out
    void run_out(ActiveContainer &active, double seconds);

    double molar_enthalpy_J(std::size_t slot, double temperature_K) const;
    // How well the liquid is mixed, 0 to 1: by stirring, bubbles or boiling.
    double agitation(const ActiveContainer &active) const;
    // Extent of a solid's defining reaction backwards: this much of it forms.
    void form(Contents &contents, const SlowSolid &solid, double mol) const;

    // What depends on nothing but the temperature, for each gas: the pressure over 1 mol/kg of
    // it, or the vapour pressure of its liquid, in kPa.
    std::span<const double> gas_constants(double temperature_K) const;

    std::vector<double> room_kPa_; // by gas
    mutable std::vector<double> gas_constants_;
    mutable double gas_constants_at_K_ = 0.0;
    Contents before_; // to go back to when the solver finds no answer
    Contents target_; // with the solids at equilibrium
    Contents colder_, warmer_; // the same at the nearest temperatures on both sides
    bool is_goal_between_ = false; // so target_ is a mixture of those two
    std::vector<SubstanceIndex> forming_;
};

} // namespace chemlab::detail
