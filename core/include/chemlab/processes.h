#pragma once

// Everything that changes with time in and around Containers: heat, the slow steps of Reactions,
// metals that dissolve or displace each other, burning, gases, filtering and drying.
//
// Processes owns the Containers that a student has taken out and steps them at a fixed rate of
// simulated time, so the result does not depend on the frame rate or the time scale. A Container
// in which little happens is stepped less often, and one at rest not at all.
//
// The headspace of a Container here is filled with real air. Matter and heat that leave for the
// room are entered in RoomAir, so nothing is ever lost.

#include "chemlab/container.h"
#include "chemlab/database.h"
#include "chemlab/equilibrium.h"

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace chemlab {

class Processes;
namespace detail {
class Stepper;
}

struct Position { // m
    double x = 0.0, y = 0.0, z = 0.0;
};

struct RoomConditions {
    double temperature_K = reference_temperature_K;
    double pressure_kPa = standard_atmosphere_kPa;
    double relative_humidity = 0.5;
    // breathing_volume and clearing_time_open_bench of toxic_gas in hazards.json.
    double breathing_volume_m3 = 2.0;
    double clearing_time_s = 300.0;
};

// What has got into the air of the room, and where. Nitrogen, oxygen and water vapour are part
// of ordinary air and are not followed as clouds.
class RoomAir {
public:
    RoomAir(const Database &database, const RoomConditions &conditions);

    const RoomConditions &conditions() const { return conditions_; }

    // Added to the ordinary air at this place, in parts per million by volume. `gas` is the
    // SubstanceIndex of a gas.
    double concentration_ppm(SubstanceIndex gas, Position at) const;
    // In the air of the room now, over everything released so far, and what the hood took.
    double airborne_mol(SubstanceIndex gas) const;
    double released_mol(SubstanceIndex gas) const { return released_mol_[gas - first_gas_]; }
    double extracted_mol(SubstanceIndex gas) const { return extracted_mol_[gas - first_gas_]; }

    // The balance with all Containers: what they gave to the room less what they took from it,
    // in mol for each slot of a Contents and in J. The heat counts enthalpies of formation.
    std::span<const double> received_mol() const { return received_mol_; }
    double received_J() const { return received_J_; }

private:
    friend class detail::Stepper;
    struct Cloud {
        const void *from = nullptr; // the ActiveContainer; null once that is gone
        Position position;
        std::vector<double> mol; // by gas
        bool is_empty = true;
    };

    RoomConditions conditions_;
    std::size_t first_gas_;
    std::vector<Cloud> clouds_;
    std::vector<double> released_mol_, extracted_mol_, received_mol_;
    double received_J_ = 0.0;
};

// A burner, hot plate or drying oven that is standing in the lab.
class HeatSource {
public:
    HeatSource(const Apparatus &apparatus, const RoomConditions &room);

    const Apparatus &apparatus() const { return *apparatus_; }
    void set(bool on, double level); // level 0 to 1
    void set_oven(double temperature_K);

    bool is_on() const { return on_; }
    // Of the plate, or of the air in the oven.
    double temperature_K() const { return temperature_K_; }
    double flame_W() const { return flame_W_; } // that reaches the glass
    // False once it is off and has cooled down.
    bool is_active() const;

private:
    friend class detail::Stepper;
    void step(double seconds);

    const Apparatus *apparatus_;
    double room_K_;
    bool on_ = false;
    double level_ = 0.0;
    double oven_K_;
    double temperature_K_;
    double flame_W_ = 0.0;
    double drawn_J_ = 0.0; // by what stands on it, since the last step
};

// What went on in a Container during its last step.
struct ProcessState {
    double bubbling_mol_per_s = 0.0;
    double boiling_mol_per_s = 0.0;
    double evaporating_mol_per_s = 0.0; // below 0 when vapour condenses
    double metal_reacting_mol_per_s = 0.0;
    double solid_forming_mol_per_s = 0.0;
    double solid_dissolving_mol_per_s = 0.0;
    // Warming by Reactions alone, not by the wall or a heat source.
    double reaction_heating_K_per_s = 0.0;
    double flow_mL_per_s = 0.0; // through a stopcock or filter paper
    double overflow_mL = 0.0;   // in total, onto the bench
    double escaped_gas_mL = 0.0; // in total, out of the mouth of a full gas collection tube
    double burning_W = 0.0;
    const CuratedReaction *burning = nullptr;
    double pressure_kPa = 0.0;         // of the headspace
    double heat_from_sources_J = 0.0;  // in total
    std::uint32_t unsolved = 0;        // times the equilibrium solver found no answer
};

enum class Ignition : std::uint8_t {
    nothing,
    flash,   // the gas in the headspace burned at once
    burning, // the solid or liquid has caught fire and goes on burning
};

// A Container that takes part in time. Its address does not change until it is removed.
class ActiveContainer {
public:
    // For looking. While it rests or changes slowly this can lie a little behind the clock.
    const Container &container() const { return container_; }
    // For every action, such as those in transfer.h: brings it up to date and wakes it up.
    Container &touch();

    // pH and saturation. known() is false when there is no water.
    const Speciation &speciation() const { return speciation_; }
    const ProcessState &state() const { return state_; }
    bool at_rest() const { return resting_; }

    void set_stirring(double intensity); // 0 to 1
    double stirring() const { return stirring_; }
    // Shuts in the air that is there.
    void set_stopper(bool closed);
    void set_position(Position position, bool in_fume_hood);
    Position position() const { return position_; }
    bool in_fume_hood() const { return in_hood_; }
    // Null takes it off.
    void place_on(HeatSource *support);

    // Holds a flame to it. Tells what caught fire.
    Ignition apply_flame();
    void extinguish();

    // What a balance shows: the Apparatus and its Contents. Air has no weight in air, so gas
    // counts only behind a stopper, and only by how much it differs from the air of the room.
    double weighable_mass_g() const;
    // Of a collection tube that is_inverted(): the volume of gas in it.
    bool is_inverted() const { return trough_ != nullptr; }
    double gas_volume_mL() const { return container_.headspace_mL(); }

private:
    friend class Processes;
    friend class detail::Stepper;
    ActiveContainer(detail::Stepper &stepper, const Apparatus &apparatus);

    detail::Stepper *stepper_;
    Container container_;
    Speciation speciation_;
    Speciation target_;  // with every solid at equilibrium
    Speciation partial_; // with those at equilibrium that form while others still dissolve
    ProcessState state_;

    double stirring_ = 0.0;
    Position position_;
    bool in_hood_ = false;
    HeatSource *support_ = nullptr;

    ActiveContainer *filter_into_ = nullptr;
    ActiveContainer *flow_into_ = nullptr;
    double flow_mL_per_s_ = 0.0;
    ActiveContainer *gas_into_ = nullptr;
    bool has_gas_line_ = false;
    double mouth_depth_m_ = 0.0;
    ActiveContainer *trough_ = nullptr; // it is upside down in this one
    double immersion_m_ = 0.0;

    std::vector<double> activity_coefficient_; // of each dissolved gas at the last solve
    double solved_at_K_ = 0.0;
    bool is_dirty_ = true;     // something changed since the last solve
    bool solids_open_ = true;  // a solid may still have to form or dissolve
    double drift_mol_ = 0.0;   // small changes since then, added up
    double used_up_ = 0.0;     // share of an oxidant that metals have taken since then
    // Where the solids are going without heat from outside, when has_goal_: how much of each, at
    // which temperature, and whether one turns into another there. How far that temperature is from
    // left_at_K_ is kept without has_goal_ too, to look for the next goal from there.
    std::vector<double> goal_mol_;
    double goal_K_ = 0.0;
    bool is_goal_between_ = false;
    bool has_goal_ = false;
    double left_at_K_ = 0.0; // after the last step towards it, less what has drifted since
    double slow_gas_mol_per_s_ = 0.0;
    double skin_ = 1.0;        // what is left of the oxide skin on a passive metal
    double skinned_mol_ = 0.0; // of that metal at the last step

    std::uint64_t last_step_ = 0, next_step_ = 0;
    bool resting_ = false;
};

// All the ActiveContainers and HeatSources of one Session, and the clock that drives them.
// The Database must outlive it. Not for use by two threads at once.
class Processes {
public:
    // Simulated time of one step.
    static constexpr double step_s = 0.1;

    explicit Processes(const Database &database, const RoomConditions &room = {},
                       ActivityModel model = ActivityModel::debye_huckel);
    ~Processes();
    Processes(const Processes &) = delete;
    Processes &operator=(const Processes &) = delete;

    // `apparatus` must have an inner profile, or a heat output for a heat source. Starts at the
    // temperature of the room, filled with its air.
    ActiveContainer &add(const Apparatus &apparatus);
    void remove(ActiveContainer &container);
    HeatSource &add_heat_source(const Apparatus &apparatus);
    void remove(HeatSource &source);

    // Lets filter paper drain into a Container. Null stops it.
    void filter_into(ActiveContainer &paper, ActiveContainer *receiver);
    // A stopcock: runs until it is set to 0 or nothing is left.
    void set_flow(ActiveContainer &from, ActiveContainer *to, double mL_per_s);
    // A delivery tube from a Container, which it closes with a stopper, to a collection tube.
    // Its mouth lies `mouth_depth_m` below the water. Without a collector the gas bubbles into
    // the room. disconnect_gas takes the tube off and leaves the stopper to the caller.
    void connect_gas(ActiveContainer &from, ActiveContainer *collector,
                     double mouth_depth_m = 0.02);
    void disconnect_gas(ActiveContainer &from);
    // Turns a tube that was filled with water upside down in a trough, or takes it out again.
    // `immersion_m` is how deep its mouth lies below the water of the trough, whose level counts
    // as constant. At the depth where the levels inside and outside are equal, the gas is at the
    // pressure of the room.
    void invert(ActiveContainer &tube, ActiveContainer *trough, double immersion_m = 0.03);

    // Whole steps are taken; the rest waits for the next call.
    void advance(double seconds);
    double clock_s() const;

    RoomAir &room();
    // Whatever runs over a rim lands here.
    Contents &bench();
    EquilibriumSolver &solver();
    // Steps taken by Containers so far, for measurements.
    std::uint64_t container_steps() const;

private:
    std::unique_ptr<detail::Stepper> stepper_;
};

} // namespace chemlab
