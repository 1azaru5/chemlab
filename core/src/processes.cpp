#include "chemlab/processes.h"

#include "stepper.h"

#include "chemlab/transfer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace chemlab {

namespace {

// Heat passes from a surface to still air at this rate, as in the notes of apparatus.json.
constexpr double air_W_per_m2_K = 10.0;

} // namespace

// ---- RoomAir --------------------------------------------------------------------------

RoomAir::RoomAir(const Database &database, const RoomConditions &conditions)
    : conditions_(conditions), first_gas_(database.slots(Phase::gas).first),
      released_mol_(database.slots(Phase::gas).count, 0.0),
      extracted_mol_(database.slots(Phase::gas).count, 0.0),
      received_mol_(database.slot_count(), 0.0) {}

double RoomAir::concentration_ppm(SubstanceIndex gas, Position at) const {
    const double volume = conditions_.breathing_volume_m3;
    // Spread evenly through a ball of that volume, and thinning out beyond it as the same
    // amount in ever larger balls does.
    const double radius = std::cbrt(3.0 * volume / (4.0 * std::numbers::pi));
    double mol = 0.0;
    for (const Cloud &cloud : clouds_) {
        if (cloud.is_empty) {
            continue;
        }
        const double distance = std::hypot(at.x - cloud.position.x, at.y - cloud.position.y,
                                           at.z - cloud.position.z);
        const double thinner = distance > radius ? std::pow(radius / distance, 3.0) : 1.0;
        mol += thinner * cloud.mol[gas - first_gas_];
    }
    const double air_mol = conditions_.pressure_kPa * 1000.0 * volume /
                           (gas_constant_J_per_mol_K * conditions_.temperature_K);
    return 1e6 * mol / air_mol;
}

double RoomAir::airborne_mol(SubstanceIndex gas) const {
    double mol = 0.0;
    for (const Cloud &cloud : clouds_) {
        mol += cloud.mol[gas - first_gas_];
    }
    return mol;
}

// ---- HeatSource -----------------------------------------------------------------------

HeatSource::HeatSource(const Apparatus &apparatus, const RoomConditions &room)
    : apparatus_(&apparatus), room_K_(room.temperature_K),
      oven_K_(apparatus.heat ? apparatus.heat->default_temperature_K : room.temperature_K),
      temperature_K_(room.temperature_K) {}

void HeatSource::set(bool on, double level) {
    on_ = on;
    level_ = std::isfinite(level) ? std::clamp(level, 0.0, 1.0) : 0.0;
}

void HeatSource::set_oven(double temperature_K) {
    if (std::isfinite(temperature_K) && apparatus_->heat) {
        oven_K_ = std::clamp(temperature_K, apparatus_->heat->min_temperature_K,
                             apparatus_->heat->max_temperature_K);
    }
}

bool HeatSource::is_active() const {
    return on_ || flame_W_ > 0.0 || std::abs(temperature_K_ - room_K_) > 0.05;
}

void HeatSource::step(double seconds) {
    if (!apparatus_->heat || !is_active()) {
        drawn_J_ = 0.0;
        return;
    }
    const HeatOutput &heat = *apparatus_->heat;
    if (heat.is_plate()) {
        const std::array<double, 3> &size = apparatus_->size_mm;
        const double surface_m2 =
            1e-6 * (size[0] * size[2] + 2.0 * size[1] * (size[0] + size[2]));
        const double lost_W = air_W_per_m2_K * surface_m2 * (temperature_K_ - room_K_);
        const double drawn_W = drawn_J_ / seconds;
        double power_W = 0.0;
        if (on_) {
            const double wanted_K = room_K_ + level_ * (heat.max_temperature_K - room_K_);
            // The thermostat closes the gap within about 10 s where the power allows it.
            power_W = std::clamp(lost_W + drawn_W + heat.plate_heat_capacity_J_per_K *
                                                        (wanted_K - temperature_K_) / 10.0,
                                 0.0, heat.max_power_W);
        }
        temperature_K_ +=
            (power_W - lost_W - drawn_W) * seconds / heat.plate_heat_capacity_J_per_K;
    } else {
        const double share =
            heat.time_constant_s > 0.0 ? -std::expm1(-seconds / heat.time_constant_s) : 1.0;
        if (heat.is_oven()) {
            temperature_K_ += share * ((on_ ? oven_K_ : room_K_) - temperature_K_);
        } else {
            const double wanted_W = on_ ? level_ * heat.max_power_W * heat.efficiency : 0.0;
            flame_W_ += share * (wanted_W - flame_W_);
            if (!on_ && flame_W_ < 0.01) {
                flame_W_ = 0.0;
            }
        }
    }
    drawn_J_ = 0.0;
}

// ---- ActiveContainer ------------------------------------------------------------------

ActiveContainer::ActiveContainer(detail::Stepper &stepper, const Apparatus &apparatus)
    : stepper_(&stepper),
      container_(stepper.database, apparatus, stepper.room.conditions().temperature_K),
      speciation_(stepper.solver), target_(stepper.solver),
      partial_(stepper.solver),
      activity_coefficient_(stepper.tables.gases.size(), 1.0),
      goal_mol_(stepper.tables.solids.size(), 0.0) {}

Container &ActiveContainer::touch() {
    stepper_->wake(*this);
    is_dirty_ = true;
    return container_;
}

void ActiveContainer::set_stirring(double intensity) {
    touch();
    stirring_ = std::isfinite(intensity) ? std::clamp(intensity, 0.0, 1.0) : 0.0;
}

void ActiveContainer::set_stopper(bool closed) {
    touch();
    if (closed && !container_.stoppered) {
        stepper_->equalize(*this); // what was poured in has pushed air out
        extinguish();
    }
    container_.stoppered = closed;
}

void ActiveContainer::set_position(Position position, bool in_fume_hood) {
    touch();
    position_ = position;
    in_hood_ = in_fume_hood;
}

void ActiveContainer::place_on(HeatSource *support) {
    touch();
    support_ = support;
}

Ignition ActiveContainer::apply_flame() { return stepper_->ignite(*this); }

void ActiveContainer::extinguish() { state_.burning = nullptr; }

double ActiveContainer::weighable_mass_g() const {
    double mass = container_.apparatus().mass_g;
    for (const Phase phase :
         {Phase::aqueous, Phase::organic, Phase::settled, Phase::suspended}) {
        mass += container_.contents.mass_g(phase);
    }
    if (container_.stoppered) {
        mass += container_.contents.mass_g(Phase::gas) -
                container_.headspace_mL() * stepper_->room_density_g_per_mL();
    }
    return mass;
}

// ---- Processes ------------------------------------------------------------------------

Processes::Processes(const Database &database, const RoomConditions &room, ActivityModel model)
    : stepper_(std::make_unique<detail::Stepper>(database, room, model)) {}
Processes::~Processes() = default;

ActiveContainer &Processes::add(const Apparatus &apparatus) { return stepper_->add(apparatus); }
void Processes::remove(ActiveContainer &container) { stepper_->remove(container); }

HeatSource &Processes::add_heat_source(const Apparatus &apparatus) {
    stepper_->sources.push_back(
        std::make_unique<HeatSource>(apparatus, stepper_->room.conditions()));
    return *stepper_->sources.back();
}

void Processes::remove(HeatSource &source) {
    for (const auto &active : stepper_->containers) {
        if (active->support_ == &source) {
            active->place_on(nullptr);
        }
    }
    std::erase_if(stepper_->sources, [&](const auto &other) { return other.get() == &source; });
}

void Processes::filter_into(ActiveContainer &paper, ActiveContainer *receiver) {
    paper.touch();
    paper.filter_into_ = receiver == &paper ? nullptr : receiver;
}

void Processes::set_flow(ActiveContainer &from, ActiveContainer *to, double mL_per_s) {
    from.touch();
    const bool runs = to != nullptr && to != &from && std::isfinite(mL_per_s) && mL_per_s > 0.0;
    from.flow_into_ = runs ? to : nullptr;
    from.flow_mL_per_s_ = runs ? mL_per_s : 0.0;
}

void Processes::connect_gas(ActiveContainer &from, ActiveContainer *collector,
                            double mouth_depth_m) {
    from.set_stopper(true);
    from.has_gas_line_ = true;
    from.gas_into_ = collector == &from ? nullptr : collector;
    from.mouth_depth_m_ = std::max(mouth_depth_m, 0.0);
}

void Processes::disconnect_gas(ActiveContainer &from) {
    from.touch();
    from.has_gas_line_ = false;
    from.gas_into_ = nullptr;
}

void Processes::invert(ActiveContainer &tube, ActiveContainer *trough, double immersion_m) {
    tube.touch();
    if (trough != nullptr && trough != &tube) {
        if (tube.trough_ == nullptr) {
            stepper_->equalize(tube);
        }
        tube.immersion_m_ = std::clamp(immersion_m, 0.0, tube.container_.profile().height_m());
        tube.trough_ = trough;
    } else {
        tube.trough_ = nullptr;
    }
}

void Processes::advance(double seconds) { stepper_->advance(seconds); }
double Processes::clock_s() const { return static_cast<double>(stepper_->clock) * step_s; }
RoomAir &Processes::room() { return stepper_->room; }
Contents &Processes::bench() { return stepper_->bench; }
EquilibriumSolver &Processes::solver() { return stepper_->solver; }
std::uint64_t Processes::container_steps() const { return stepper_->container_steps; }

} // namespace chemlab

// ---- Stepper --------------------------------------------------------------------------

namespace chemlab::detail {

namespace {

constexpr std::uint64_t never = std::numeric_limits<std::uint64_t>::max();

} // namespace

Stepper::Stepper(const Database &data, const RoomConditions &conditions, ActivityModel model)
    : database(data), solver(data, model), tables(data, solver), room(data, conditions),
      bench(data, conditions.temperature_K), before_(data), target_(data),
      colder_(data), warmer_(data) {
    forming_.reserve(tables.solids.size());
    for (const GasEntry &gas : tables.gases) {
        room_kPa_.push_back(pressure_in_room_kPa(gas));
    }
}

ActiveContainer &Stepper::add(const Apparatus &apparatus) {
    containers.push_back(
        std::unique_ptr<ActiveContainer>(new ActiveContainer(*this, apparatus)));
    ActiveContainer &active = *containers.back();
    active.last_step_ = clock;
    active.next_step_ = clock + 1;
    RoomAir::Cloud *cloud = nullptr;
    for (RoomAir::Cloud &old : room.clouds_) {
        if (old.from == nullptr && old.is_empty) {
            cloud = &old;
        }
    }
    if (cloud == nullptr) {
        cloud = &room.clouds_.emplace_back();
        cloud->mol.assign(tables.gases.size(), 0.0);
    }
    cloud->from = &active;
    equalize(active);
    return active;
}

void Stepper::remove(ActiveContainer &active) {
    for (const auto &other : containers) {
        if (other->filter_into_ == &active || other->flow_into_ == &active ||
            other->gas_into_ == &active || other->trough_ == &active) {
            wake(*other);
            for (ActiveContainer **link : {&other->filter_into_, &other->flow_into_,
                                           &other->gas_into_, &other->trough_}) {
                *link = *link == &active ? nullptr : *link;
            }
        }
    }
    for (RoomAir::Cloud &cloud : room.clouds_) {
        if (cloud.from == &active) {
            cloud.from = nullptr;
        }
    }
    std::erase_if(containers, [&](const auto &other) { return other.get() == &active; });
}

void Stepper::advance(double seconds) {
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return;
    }
    waiting_s += seconds;
    // Many small calls must add up to the same number of steps as one large one.
    constexpr double rounding = 1e-6;
    while (waiting_s >= Processes::step_s * (1.0 - rounding)) {
        waiting_s = std::max(waiting_s - Processes::step_s, 0.0);
        step();
    }
}

void Stepper::step() {
    for (const auto &active : containers) {
        if (active->support_ != nullptr && active->support_->is_active() &&
            active->next_step_ > clock + 1) {
            wake(*active);
        }
    }
    ++clock;
    for (const auto &source : sources) {
        source->step(Processes::step_s);
    }
    for (std::size_t i = 0; i < containers.size(); ++i) {
        ActiveContainer &active = *containers[i];
        if (active.next_step_ > clock) {
            continue;
        }
        if (active.resting_) {
            wake(active);
        }
        if (const std::uint64_t steps = clock - active.last_step_; steps > 0) {
            run(active, static_cast<double>(steps) * Processes::step_s);
        } else {
            active.next_step_ = clock + 1;
        }
    }
    const double left = std::exp(-Processes::step_s / room.conditions_.clearing_time_s);
    for (RoomAir::Cloud &cloud : room.clouds_) {
        if (cloud.is_empty) {
            continue;
        }
        double most = 0.0;
        for (double &mol : cloud.mol) {
            mol *= left;
            most = std::max(most, mol);
        }
        if (most < 1e-12) {
            std::ranges::fill(cloud.mol, 0.0);
            cloud.is_empty = true;
        }
    }
}

void Stepper::wake(ActiveContainer &active) {
    const double seconds = static_cast<double>(clock - active.last_step_) * Processes::step_s;
    if (active.resting_) {
        active.resting_ = false;
        active.last_step_ = clock;
        ++container_steps;
        // Nothing went on but evaporation, and the room made up for its heat all the while.
        exchange_gases(active, seconds, true);
        active.is_dirty_ = true;
    } else if (seconds > 0.0) {
        run(active, seconds);
    }
    active.next_step_ = clock + 1;
}

void Stepper::run(ActiveContainer &active, double seconds) {
    ++container_steps;
    active.last_step_ = clock;
    active.next_step_ = clock + 1;
    ProcessState &state = active.state_;
    Contents &contents = active.container_.contents;
    const double contents_K = contents.temperature_K();
    const double wall_K = active.container_.wall_temperature_K;

    exchange_heat(active, seconds);
    // Diluting strong acid heats like a Reaction, but some of it has happened while pouring.
    const double mixing_J = contents.take_heat_of_mixing_J();
    const double before_reactions_K = contents.temperature_K();
    // Constants change by about 0.1 % for this much, less than their sources differ.
    constexpr double tolerance_K = 0.05;
    if (active.is_dirty_ || std::abs(before_reactions_K - active.solved_at_K_) > tolerance_K) {
        active.has_goal_ = false;
        solve(active);
    }
    dissolve_metals(active, seconds);
    relax_solids(active, seconds);
    state.reaction_heating_K_per_s =
        (contents.temperature_K() - before_reactions_K +
         mixing_J / std::max(contents.heat_capacity_J_per_K(), 1e-9)) /
        seconds;
    burn(active, seconds);
    exchange_gases(active, seconds, false);
    attack_salts(active, seconds);
    move_grains(active, seconds);
    if (active.trough_ != nullptr) {
        balance_column(active);
    } else {
        if (!active.container_.stoppered) {
            const double spilled_mL = run_over(active.container_, bench);
            state.overflow_mL += spilled_mL;
            active.has_goal_ = active.has_goal_ && spilled_mL <= 0.0;
        }
        active.container_.wet_wall();
    }
    run_out(active, seconds);
    plan(active, seconds, contents_K, wall_K);
}

// Decides when this Container has its next step.
void Stepper::plan(ActiveContainer &active, double seconds, double contents_K, double wall_K) {
    const ProcessState &state = active.state_;
    const Container &container = active.container_;
    const double warming_K_per_s =
        std::max(std::abs(container.contents.temperature_K() - contents_K),
                 std::abs(container.wall_temperature_K - wall_K)) /
        seconds;
    const double moving = std::max(state.solid_forming_mol_per_s, state.solid_dissolving_mol_per_s);
    const bool busy = state.bubbling_mol_per_s > 1e-9 || state.boiling_mol_per_s > 0.0 ||
                      state.metal_reacting_mol_per_s > 1e-7 || moving > 1e-8 ||
                      state.burning != nullptr || state.flow_mL_per_s > 0.0 ||
                      (active.support_ != nullptr && active.support_->is_active());
    if (busy) {
        return;
    }
    const double water_mol = container.contents.amounts()[water_index];
    // Evaporation that would take a thousandth of the water in less than a minute has to be
    // followed closely.
    const double drying_per_s =
        water_mol > 0.0 ? std::abs(state.evaporating_mol_per_s) / water_mol : 0.0;
    const bool floats = container.contents.volume_mL(Phase::suspended) > 0.0;
    if (warming_K_per_s < 1e-5 && moving <= 0.0 &&
        state.metal_reacting_mol_per_s < 1e-11 && active.slow_gas_mol_per_s_ < 2e-9 &&
        drying_per_s < 1e-3 / 60.0 && !floats && !active.is_dirty_) {
        if (std::abs(container.contents.temperature_K() - active.solved_at_K_) > 1e-3 ||
            active.used_up_ > 0.0) {
            active.is_dirty_ = true; // one last solve, at the final temperature
            return;
        }
        active.resting_ = true;
        const double steps = 1e-3 / Processes::step_s / std::max(drying_per_s, 1e-30);
        active.next_step_ = steps < 1e15 ? clock + static_cast<std::uint64_t>(steps) : never;
        return;
    }
    // Otherwise a step may change the temperature by 0.02 K, and the water by a thousandth.
    const double limit_s =
        std::min(0.02 / std::max(warming_K_per_s, 1e-12), 1e-3 / std::max(drying_per_s, 1e-12));
    active.next_step_ = clock + (limit_s >= 10.0 ? 100 : limit_s >= 1.0 ? 10 : 1);
}

double Stepper::molar_enthalpy_J(std::size_t slot, double temperature_K) const {
    const SlotProperties &by_slot = database.by_slot();
    return by_slot.enthalpy_J[slot] +
           by_slot.heat_capacity_J_per_K[slot] * (temperature_K - reference_temperature_K);
}

double Stepper::agitation(const ActiveContainer &active) const {
    const ProcessState &state = active.state_;
    // Bubbles mix a liquid about half as well as a stirrer once 1 mL/s of gas rises through
    // each cm2 or so. ESTIMATE.
    const double gas_mL_per_s = (state.bubbling_mol_per_s + state.boiling_mol_per_s) * 24500.0;
    return std::max(active.stirring_, 0.5 * std::min(gas_mL_per_s / 10.0, 1.0));
}

} // namespace chemlab::detail
