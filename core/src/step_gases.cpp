#include "stepper.h"

#include "chemlab/transfer.h"
#include "chemlab/water.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace chemlab::detail {

namespace {

// Still air that vapour has to cross by diffusion above a liquid, and the slow movement of the
// air in a room, a hundredth of its speed, that carries vapour through an opening. ESTIMATES:
// together they dry a beaker at 25 C and 50 % humidity by 1 to 2 mm a day.
constexpr double air_film_m = 0.005;
constexpr double room_air_m_per_s = 0.2;
constexpr double carried_share = 0.01;

// A bubble has to push against the surface of the liquid: 2 * 0.072 N/m / radius. That is 5 kPa
// for one of 0.03 mm, about the size of the scratches and grains where bubbles start. ESTIMATE.
constexpr double bubble_kPa = 5.0;

double vapour_kPa(const VaporPressure &antoine, double temperature_K) {
    return std::pow(10.0, antoine.a - antoine.b / (std::clamp(temperature_K, 200.0, 700.0) +
                                                   antoine.c));
}

double sum(std::span<const double> amounts) {
    double total = 0.0;
    for (const double mol : amounts) {
        total += mol;
    }
    return total;
}

// kPa mL / mol
double gas_law(double temperature_K) { return 1000.0 * gas_constant_J_per_mol_K * temperature_K; }

} // namespace

double Stepper::room_kPa(const GasEntry &gas) const {
    return room_kPa_[gas.gas - room.first_gas_];
}

double Stepper::pressure_in_room_kPa(const GasEntry &gas) const {
    const RoomConditions &air = room.conditions_;
    const double water_kPa =
        air.relative_humidity *
        vapour_kPa(*database.substance(water_index).vapor_pressure, air.temperature_K);
    if (gas.liquid == water_index) {
        return water_kPa;
    }
    return gas.share_of_dry_air * (air.pressure_kPa - water_kPa);
}

double Stepper::room_density_g_per_mL() const {
    double density = 0.0;
    for (const GasEntry &gas : tables.gases) {
        density += room_kPa(gas) * database.substance(gas.gas).molar_mass_g /
                   gas_law(room.conditions_.temperature_K);
    }
    return density;
}

std::span<const double> Stepper::gas_constants(double temperature_K) const {
    if (gas_constants_at_K_ != temperature_K) {
        gas_constants_.resize(tables.gases.size());
        for (std::size_t i = 0; i < tables.gases.size(); ++i) {
            const GasEntry &gas = tables.gases[i];
            gas_constants_[i] =
                gas.liquid ? vapour_kPa(*database.substance(*gas.liquid).vapor_pressure,
                                        temperature_K)
                : gas.molecule
                    ? standard_atmosphere_kPa / std::exp(gas.solubility.at(temperature_K))
                    : 0.0;
        }
        gas_constants_at_K_ = temperature_K;
    }
    return gas_constants_;
}

double Stepper::balance_kPa(const ActiveContainer &active, std::size_t index) const {
    const GasEntry &gas = tables.gases[index];
    const Contents &contents = active.container_.contents;
    const double temperature = contents.temperature_K();
    const std::span<const double> amounts = contents.amounts();
    if (gas.liquid) {
        const double mol = amounts[*gas.liquid];
        if (mol <= 0.0) {
            return 0.0;
        }
        // Raoult's law among liquids. For water the solver knows what the solutes do to it, but
        // not in the last drops of a drying salt, where no more counts than its share.
        const bool aqueous = database.substance(*gas.liquid).miscible_with_water;
        const std::span<const double> phase =
            contents.amounts(aqueous ? Phase::aqueous : Phase::organic);
        const std::size_t liquids = aqueous ? database.solutes().first : phase.size();
        double share = mol / sum(phase.first(liquids));
        if (*gas.liquid == water_index) {
            if (active.speciation_.known()) {
                share *= active.speciation_.relative_vapour_pressure(contents);
            }
            share = std::min(share, mol / std::max(sum(phase), mol));
        }
        return share * gas_constants(temperature)[index];
    }
    const double water_kg =
        amounts[water_index] * database.by_slot().molar_mass_g[water_index] / 1000.0;
    if (gas.equilibrium == nullptr || water_kg <= 1e-9) {
        return 0.0;
    }
    if (gas.molecule) {
        return std::max(amounts[*gas.molecule], 0.0) / water_kg *
               active.activity_coefficient_[index] * gas_constants(temperature)[index];
    }
    return active.speciation_.known() ? active.speciation_.gas_pressure_kPa(gas.gas) : 0.0;
}

Stepper::Surface Stepper::surface_of(const ActiveContainer &active) const {
    const Container &container = active.container_;
    const InnerProfile &profile = container.profile();
    const auto disc = [&](double height_m) {
        const double radius = profile.radius_at_m(height_m);
        return std::numbers::pi * radius * radius;
    };
    Surface surface;
    const double liquid_mL = container.contents.liquid_volume_mL();
    if (active.trough_ != nullptr) {
        const double top = profile.height_of_m(container.headspace_mL());
        surface.liquid_m2 = disc(top);
        surface.depth_m = profile.height_m() - top;
        return surface;
    }
    const double top =
        container.fluid_top_m(liquid_mL + container.contents.volume_mL(Phase::suspended));
    if (liquid_mL > 0.0) {
        surface.liquid_m2 = disc(top);
        surface.depth_m = top;
        // Once only the film and what the grains hold are left, all that is wet dries.
        if (liquid_mL <= 1.05 * (container.film_mL() + container.held_by_all_solid_mL())) {
            surface.liquid_m2 =
                std::max(surface.liquid_m2 + 1e-4 * container.wetted_cm2(),
                         disc(container.surface_height_m()));
        }
    }
    if (!container.stoppered && !container.apparatus().has_lid) {
        surface.opening_m2 = disc(profile.height_m());
        double air = room_air_m_per_s;
        if (active.in_hood_) {
            for (const Apparatus &item : database.apparatus()) {
                if (item.fume_hood) {
                    air = std::max(air, item.fume_hood->face_velocity_m_per_s);
                }
            }
        }
        surface.opening_m_per_s = carried_share * air;
    }
    return surface;
}

void Stepper::release(ActiveContainer &active, SubstanceIndex gas, double mol,
                      double temperature_K) {
    room.received_mol_[gas] += mol;
    room.received_J_ += mol * molar_enthalpy_J(gas, temperature_K);
    const std::size_t index = gas - room.first_gas_;
    if (tables.gases[index].is_ordinary || mol == 0.0) {
        return;
    }
    if (mol > 0.0) {
        room.released_mol_[index] += mol;
        if (active.in_hood_) {
            double captured = 0.0;
            for (const Apparatus &item : database.apparatus()) {
                if (item.fume_hood) {
                    captured = std::max(captured, item.fume_hood->capture_fraction);
                }
            }
            room.extracted_mol_[index] += captured * mol;
            mol *= 1.0 - captured;
        }
    }
    for (RoomAir::Cloud &cloud : room.clouds_) {
        if (cloud.from == &active) {
            cloud.position = active.position_;
            cloud.mol[index] = std::max(cloud.mol[index] + mol, 0.0);
            cloud.is_empty = false;
        }
    }
}

// Lets gas out until the headspace is at the pressure outside, or room air in. A closed
// Container keeps its gas unless it has a delivery tube.
void Stepper::equalize(ActiveContainer &active) {
    Container &container = active.container_;
    Contents &contents = container.contents;
    const bool closed = container.stoppered;
    if (active.trough_ != nullptr || (closed && !active.has_gas_line_)) {
        return;
    }
    double outside_kPa = room.conditions_.pressure_kPa;
    if (closed) {
        outside_kPa += standard_gravity_m_per_s2 * active.mouth_depth_m_;
    }
    const std::span<double> gas = contents.amounts(Phase::gas);
    const double there = sum(gas);
    const double fits =
        outside_kPa * container.headspace_mL() / gas_law(contents.temperature_K());
    double enthalpy = contents.enthalpy_J();
    const double temperature = contents.temperature_K();
    if (there > fits) {
        ActiveContainer *collector = closed ? active.gas_into_ : nullptr;
        if (collector != nullptr) {
            wake(*collector);
        }
        double arriving_J =
            collector != nullptr ? collector->container_.contents.enthalpy_J() : 0.0;
        const double share = 1.0 - fits / there;
        for (std::size_t i = 0; i < gas.size(); ++i) {
            const double mol = share * gas[i];
            const double heat = mol * molar_enthalpy_J(room.first_gas_ + i, temperature);
            gas[i] -= mol;
            enthalpy -= heat;
            if (collector != nullptr) {
                collector->container_.contents.amounts(Phase::gas)[i] += mol;
                arriving_J += heat;
            } else {
                release(active, static_cast<SubstanceIndex>(room.first_gas_ + i), mol, temperature);
            }
        }
        if (collector != nullptr) {
            collector->container_.contents.set_enthalpy_J(arriving_J);
            if (collector->trough_ != nullptr) {
                balance_column(*collector);
            }
        }
    } else if (!closed && there < fits) {
        for (std::size_t i = 0; i < gas.size(); ++i) {
            const double mol =
                (fits - there) * room_kPa(tables.gases[i]) / room.conditions_.pressure_kPa;
            gas[i] += mol;
            enthalpy += mol * molar_enthalpy_J(room.first_gas_ + i, room.conditions_.temperature_K);
            release(active, static_cast<SubstanceIndex>(room.first_gas_ + i), -mol,
                    room.conditions_.temperature_K);
        }
    }
    contents.set_enthalpy_J(enthalpy);
}

// Gas passes between liquid and headspace, and between headspace and room. Each step is solved
// backwards in time for both at once, which holds for any length of step: a long one ends in
// balance and never beyond it.
void Stepper::exchange_gases(ActiveContainer &active, double seconds, bool at_rest) {
    Container &container = active.container_;
    Contents &contents = container.contents;
    const std::span<double> amounts = contents.amounts();
    const Surface surface = surface_of(active);
    const double temperature = contents.temperature_K();
    const double room_K = room.conditions_.temperature_K;
    const double mix = agitation(active);
    active.state_.bubbling_mol_per_s = 0.0;
    active.state_.boiling_mol_per_s = 0.0;
    active.state_.evaporating_mol_per_s = 0.0;
    active.slow_gas_mol_per_s_ = 0.0;

    double enthalpy = contents.enthalpy_J();
    const double headspace_m3 = 1e-6 * std::max(container.headspace_mL(), 1.0);
    // mol/m3 for each kPa
    const double per_kPa = 1e6 / gas_law(temperature);
    const ProcessRates &rates = database.rates();
    const double liquid_m_per_s =
        (rates.gas_transfer_still_m_per_s +
         mix * (rates.gas_transfer_stirred_m_per_s - rates.gas_transfer_still_m_per_s)) *
        diffusion_factor(temperature);
    const double above_m =
        std::max(container.profile().height_m() - surface.depth_m, air_film_m);
    const double aqueous_m3 = 1e-6 * contents.volume_mL(Phase::aqueous);
    const LiquidLayers layers = contents.liquid_layers();
    const bool water_on_top = layers.size() > 0 && layers[layers.size() - 1] == Phase::aqueous;

    // Sulfuric acid or ethanol by itself takes up the first trace of water from the air too. With a
    // dry salt in it the acid reacts without water (attack_salts), and what forms lies there as ions, so
    // no water may appear between them.
    const std::span<const double> aqueous = contents.amounts(Phase::aqueous);
    const std::size_t liquids = database.solutes().first;
    const bool is_dry_liquid = amounts[water_index] <= 0.0 &&
                               sum(aqueous.subspan(1, liquids - 1)) > 0.0 &&
                               sum(aqueous.subspan(liquids)) <= 0.0 &&
                               sum(contents.amounts(Phase::settled)) <= 0.0 &&
                               sum(contents.amounts(Phase::suspended)) <= 0.0;
    const double warmer_air = std::pow(temperature / reference_temperature_K, 1.75);
    for (std::size_t i = 0; i < tables.gases.size(); ++i) {
        const GasEntry &gas = tables.gases[i];
        double &above = amounts[gas.gas];
        const double in_air = gas.diffusion_m2_per_s * warmer_air;
        const double opening = surface.opening_m2 *
                               (surface.opening_m_per_s + in_air / above_m) * seconds /
                               headspace_m3;
        const double outside = room_kPa(gas) * per_kPa * headspace_m3; // mol if it were as outside
        double pass = surface.liquid_m2 * in_air / air_film_m; // m3/s of gas through the film
        double rise = 0.0;
        const double balance = balance_kPa(active, i);
        if (gas.molecule && aqueous_m3 > 0.0) {
            // Gas in balance with one mol in the liquid, in mol/m3.
            const double water_kg = amounts[water_index] *
                                    database.by_slot().molar_mass_g[water_index] / 1000.0;
            if (water_kg <= 1e-9 || !rates.given) {
                pass = 0.0;
            } else {
                double &pool = amounts[*gas.molecule];
                const double per_mol = active.activity_coefficient_[i] *
                                       gas_constants(temperature)[i] / water_kg * per_kPa;
                // Resistance of the air film, and of the liquid film as seen from the gas.
                const double liquid_side =
                    surface.liquid_m2 * liquid_m_per_s / (per_mol * aqueous_m3);
                pass = pass > 0.0 && liquid_side > 0.0 ? 1.0 / (1.0 / pass + 1.0 / liquid_side)
                                                       : 0.0;
                const double up = pass * seconds * per_mol;
                const double down = pass * seconds / headspace_m3;
                const double before = std::max(pool, 0.0);
                const double after = (above + opening * outside + up / (1.0 + up) * before) /
                                     (1.0 + opening + down / (1.0 + up));
                rise = before - (before + down * after) / (1.0 + up);
                pool -= rise;
                if (gas.reacts) {
                    active.drift_mol_ += std::abs(rise);
                }
            }
        } else if (gas.liquid || (gas.equilibrium != nullptr && active.speciation_.known())) {
            const bool covered = gas.liquid && layers.size() > 1 &&
                                 database.substance(*gas.liquid).miscible_with_water !=
                                     water_on_top;
            const bool is_wet =
                gas.liquid ? amounts[*gas.liquid] > 0.0 || (*gas.liquid == water_index && is_dry_liquid)
                           : aqueous_m3 > 0.0;
            if (!covered && is_wet) {
                const double down = pass * seconds / headspace_m3;
                const double source = pass * seconds * balance * per_kPa;
                const double after =
                    (above + opening * outside + source) / (1.0 + opening + down);
                rise = source - down * after;
                if (gas.liquid) {
                    rise = std::min(rise, amounts[*gas.liquid]);
                    amounts[*gas.liquid] -= rise;
                    active.state_.evaporating_mol_per_s += rise / seconds;
                    if (*gas.liquid == water_index) {
                        // Losing a ten-thousandth of the water counts like a real change.
                        active.drift_mol_ +=
                            std::abs(rise) / std::max(amounts[water_index], 1e-12) * 1e-5;
                    }
                } else {
                    // The pressure falls with the ions, so they never run out.
                    double pool = 1e300;
                    for (const ReactionTerm &term : gas.equilibrium->reaction) {
                        if (term.substance != gas.gas && term.coefficient > 0.0) {
                            pool = std::min(pool, std::max(amounts[term.substance], 0.0) /
                                                      term.coefficient);
                        }
                    }
                    if (rise > 0.0) {
                        rise = pool > 0.0 ? -std::expm1(-rise / pool) * pool : 0.0;
                    }
                    for (const ReactionTerm &term : gas.equilibrium->reaction) {
                        if (term.substance != gas.gas) {
                            amounts[term.substance] -= term.coefficient * rise;
                        }
                    }
                    active.drift_mol_ += std::abs(rise);
                }
            }
        }
        const double after = (above + rise + opening * outside) / (1.0 + opening);
        const double out = above + rise - after;
        above = after;
        // Air that comes in brings the heat of the room, gas that leaves takes its own.
        const double at_K = out > 0.0 ? temperature : room_K;
        enthalpy -= out * molar_enthalpy_J(gas.gas, at_K);
        release(active, gas.gas, out, at_K);
        if (!gas.is_ordinary && !gas.liquid) {
            active.slow_gas_mol_per_s_ += std::abs(rise) / seconds;
        }
    }
    if (at_rest) {
        // The temperature stays; the room gives what that takes.
        room.received_J_ -= contents.enthalpy_J() - enthalpy;
    } else {
        contents.set_enthalpy_J(enthalpy);
        if (rates.given) {
            bubble(active, seconds);
        }
        boil(active, seconds);
    }
    equalize(active);
    active.state_.pressure_kPa = container.headspace_pressure_kPa();
    const double water_kg =
        amounts[water_index] * database.by_slot().molar_mass_g[water_index] / 1000.0;
    if (active.drift_mol_ > 1e-7 * std::max(water_kg, 1e-9)) {
        active.is_dirty_ = true;
    }
}

// Where the gases in a liquid together press harder than what lies on it, bubbles form and carry
// off the excess, each filled with water vapour as well.
void Stepper::bubble(ActiveContainer &active, double seconds) {
    Container &container = active.container_;
    Contents &contents = container.contents;
    const bool open = !container.stoppered && active.trough_ == nullptr;
    const double above_kPa =
        open ? room.conditions_.pressure_kPa : std::min(container.headspace_pressure_kPa(), 1e4);
    double dissolved_kPa = 0.0;
    double vapour = 0.0;
    std::optional<std::size_t> steam;
    for (std::size_t i = 0; i < tables.gases.size(); ++i) {
        if (tables.gases[i].molecule) {
            dissolved_kPa += balance_kPa(active, i);
        } else if (tables.gases[i].liquid == water_index) {
            vapour = balance_kPa(active, i);
            steam = i;
        }
    }
    const double total = dissolved_kPa + vapour;
    if (dissolved_kPa <= 0.0 || total <= above_kPa + bubble_kPa || vapour >= above_kPa) {
        return;
    }
    const double share =
        -std::expm1(-seconds / database.rates().bubble_time_s) *
        (1.0 - (above_kPa + bubble_kPa) / total);
    const double enthalpy = contents.enthalpy_J();
    const std::span<double> amounts = contents.amounts();
    double risen = 0.0;
    for (const GasEntry &gas : tables.gases) {
        if (gas.molecule) {
            const double mol = share * std::max(amounts[*gas.molecule], 0.0);
            amounts[*gas.molecule] -= mol;
            amounts[gas.gas] += mol;
            risen += mol;
            if (gas.reacts) {
                active.drift_mol_ += mol;
            }
        }
    }
    if (steam) {
        const double mol =
            std::min(risen * vapour / dissolved_kPa, 0.01 * amounts[water_index]);
        amounts[water_index] -= mol;
        amounts[tables.gases[*steam].gas] += mol;
    }
    contents.set_enthalpy_J(enthalpy);
    active.state_.bubbling_mol_per_s = risen / seconds;
}

// A liquid whose vapours press harder than what lies on it boils: the heat above its boiling
// point turns into vapour within the step, so the temperature stays there. A gas that is made of
// ions in water, HCl, is one of these vapours: it leaves with the steam until both leave in the
// proportion in which they are there.
void Stepper::boil(ActiveContainer &active, double seconds) {
    Container &container = active.container_;
    Contents &contents = container.contents;
    const std::span<double> amounts = contents.amounts();
    const bool open = !container.stoppered && active.trough_ == nullptr;
    const auto is_vapour = [&](const GasEntry &gas) {
        return gas.liquid || (gas.equilibrium != nullptr && !gas.molecule);
    };
    // Of one with ions: how much of it they can make.
    const auto pool = [&](const GasEntry &gas) {
        double most = 1e300;
        for (const ReactionTerm &term : gas.equilibrium->reaction) {
            if (term.substance != gas.gas && term.coefficient > 0.0 &&
                term.substance != water_index) {
                most = std::min(most, std::max(amounts[term.substance], 0.0) / term.coefficient);
            }
        }
        return most;
    };
    const auto heat_of_vapour_J = [&](const GasEntry &gas, double temperature) {
        double sum = molar_enthalpy_J(gas.gas, temperature);
        if (gas.liquid) {
            return sum - molar_enthalpy_J(*gas.liquid, temperature);
        }
        for (const ReactionTerm &term : gas.equilibrium->reaction) {
            if (term.substance != gas.gas) {
                sum -= term.coefficient * molar_enthalpy_J(term.substance, temperature);
            }
        }
        return sum;
    };
    std::array<double, 4> pool_at_start{};
    {
        std::size_t n = 0;
        for (const GasEntry &gas : tables.gases) {
            if (is_vapour(gas) && n < pool_at_start.size()) {
                pool_at_start[n++] = gas.liquid ? 0.0 : pool(gas);
            }
        }
    }
    const auto pressures = [&](std::array<double, 4> &each) {
        const double temperature = contents.temperature_K();
        double total = 0.0;
        std::size_t n = 0;
        for (std::size_t i = 0; i < tables.gases.size() && n < each.size(); ++i) {
            const GasEntry &gas = tables.gases[i];
            if (!is_vapour(gas)) {
                continue;
            }
            each[n] = balance_kPa(active, i);
            if (!gas.liquid && each[n] > 0.0) {
                // The solver's answer is from the start of the step. Since then the liquid may
                // have cooled, and lost some of the gas, of which it has two ions.
                const double left =
                    pool_at_start[n] > 0.0 ? pool(gas) / pool_at_start[n] : 0.0;
                each[n] *= left * left *
                           std::exp(heat_of_vapour_J(gas, temperature) / gas_constant_J_per_mol_K *
                                    (1.0 / active.solved_at_K_ - 1.0 / temperature));
            }
            total += each[n++];
        }
        return total;
    };
    const auto evaporate = [&](const std::array<double, 4> &mol, double sign) {
        std::size_t n = 0;
        for (std::size_t i = 0; i < tables.gases.size() && n < mol.size(); ++i) {
            const GasEntry &gas = tables.gases[i];
            if (!is_vapour(gas)) {
                continue;
            }
            if (gas.liquid) {
                amounts[*gas.liquid] = std::max(amounts[*gas.liquid] - sign * mol[n], 0.0);
            } else {
                for (const ReactionTerm &term : gas.equilibrium->reaction) {
                    if (term.substance != gas.gas) {
                        amounts[term.substance] -= sign * term.coefficient * mol[n];
                    }
                }
                active.drift_mol_ += mol[n];
            }
            amounts[gas.gas] = std::max(amounts[gas.gas] + sign * mol[n], 0.0);
            ++n;
        }
    };
    const double enthalpy = contents.enthalpy_J();
    std::array<double, 4> each{};
    constexpr double most_share = 0.5; // of a liquid, in one round
    double caution = 1.0;
    // Each round goes for the boiling point by Newton on the logarithm of the pressure, which is
    // nearly a straight line, and starts from what the round before has left. Starting far above
    // the boiling point, or with little liquid, the line leads too far. Vapour does not come back,
    // so such a round is undone and the next one goes less far.
    for (int round = 0; round < 100; ++round) {
        const double temperature = contents.temperature_K();
        const double above_kPa = open ? room.conditions_.pressure_kPa
                                      : std::min(container.headspace_pressure_kPa(), 1e6);
        const double total = pressures(each);
        if (total <= above_kPa * (1.0 + 1e-7)) {
            break;
        }
        double slope = 0.0;  // kPa/K
        double heat_J = 0.0; // for one mol of the mixed vapours, times the total
        double extent = 1e300; // mol per kPa
        std::size_t n = 0;
        for (const GasEntry &gas : tables.gases) {
            if (!is_vapour(gas) || n == each.size()) {
                continue;
            }
            const double pressure = each[n++];
            const double heat = heat_of_vapour_J(gas, temperature);
            heat_J += pressure * heat;
            if (gas.liquid) {
                const VaporPressure &antoine = *database.substance(*gas.liquid).vapor_pressure;
                const double shifted = std::clamp(temperature, 200.0, 700.0) + antoine.c;
                slope += pressure * std::numbers::ln10 * antoine.b / (shifted * shifted);
            } else {
                slope += pressure * heat / (gas_constant_J_per_mol_K * temperature * temperature);
            }
            if (pressure > 0.0) {
                // The pressure of ions falls steeply with their amount.
                extent = std::min(extent, (gas.liquid ? most_share * amounts[*gas.liquid]
                                                      : 0.05 * most_share * pool(gas)) /
                                              pressure);
            }
        }
        if (slope <= 0.0 || heat_J <= 0.0) {
            break;
        }
        const double excess_K = std::log(total / above_kPa) * total / slope;
        extent = std::min(extent, contents.heat_capacity_J_per_K() * excess_K / heat_J);
        if (!open) {
            extent = std::min(extent, (total - above_kPa) *
                                          std::max(container.headspace_mL(), 1.0) /
                                          gas_law(temperature) / total);
        }
        extent *= caution;
        std::array<double, 4> mol{};
        double boiled = 0.0;
        for (std::size_t i = 0; i < mol.size(); ++i) {
            mol[i] = extent * each[i];
            boiled += mol[i];
        }
        if (boiled < 1e-13) {
            break;
        }
        evaporate(mol, 1.0);
        contents.set_enthalpy_J(enthalpy);
        std::array<double, 4> now{};
        if (contents.temperature_K() < 200.0 || pressures(now) < above_kPa * (1.0 - 1e-3)) {
            evaporate(mol, -1.0);
            contents.set_enthalpy_J(enthalpy);
            caution *= 0.5;
            continue;
        }
        caution = std::min(2.0 * caution, 1.0);
        // The steam sweeps dissolved gases out in proportion to their pressures.
        for (std::size_t i = 0; i < tables.gases.size(); ++i) {
            const GasEntry &gas = tables.gases[i];
            if (gas.molecule && amounts[*gas.molecule] > 0.0) {
                double &in_water = amounts[*gas.molecule];
                const double swept =
                    -std::expm1(-boiled * balance_kPa(active, i) / (total * in_water)) * in_water;
                in_water -= swept;
                amounts[gas.gas] += swept;
            }
        }
        contents.set_enthalpy_J(enthalpy);
        active.drift_mol_ += boiled * 1e-3;
        active.state_.boiling_mol_per_s += boiled / seconds;
    }
}

// Gas in an upside-down tube takes the volume at which its pressure and the column of water
// below it balance the air outside. Water leaves for the trough or comes back from it.
void Stepper::balance_column(ActiveContainer &active) {
    Container &container = active.container_;
    Contents &contents = container.contents;
    const InnerProfile &profile = container.profile();
    const double brim = profile.brim_mL();
    const auto pressure_kPa = [&](double gas_mL) {
        const double column_m =
            profile.height_m() - profile.height_of_m(gas_mL) - active.immersion_m_;
        return room.conditions_.pressure_kPa - standard_gravity_m_per_s2 * column_m *
                                                   water_density_g_per_mL(contents.temperature_K());
    };
    const std::span<double> gas = contents.amounts(Phase::gas);
    const double there = sum(gas);
    const double product = there * gas_law(contents.temperature_K());
    double volume = brim;
    const double most = pressure_kPa(brim) * brim;
    if (product > most) { // the tube is full; the rest bubbles out of its mouth
        const double temperature = contents.temperature_K();
        const double share = 1.0 - most / product;
        active.state_.escaped_gas_mL += share * product / room.conditions_.pressure_kPa;
        double enthalpy = contents.enthalpy_J();
        for (std::size_t i = 0; i < gas.size(); ++i) {
            const double mol = share * gas[i];
            gas[i] -= mol;
            enthalpy -= mol * molar_enthalpy_J(room.first_gas_ + i, temperature);
            release(active, static_cast<SubstanceIndex>(room.first_gas_ + i), mol, temperature);
        }
        contents.set_enthalpy_J(enthalpy);
    } else {
        double low = 0.0;
        double high = brim;
        for (int i = 0; i < 40; ++i) {
            volume = 0.5 * (low + high);
            (pressure_kPa(volume) * volume < product ? low : high) = volume;
        }
    }
    const double water_mL = container.level_mL() - (brim - volume);
    if (std::abs(water_mL) > 1e-6) {
        ActiveContainer &trough = *active.trough_;
        wake(trough);
        trough.is_dirty_ = true;
        active.is_dirty_ = true;
        const bool was_closed = container.stoppered;
        container.stoppered = false;
        if (water_mL > 0.0) {
            drain(container, Destination(trough.container_, bench), water_mL);
        } else {
            drain(trough.container_, Destination(container, bench), -water_mL);
        }
        container.stoppered = was_closed;
    }
    active.state_.pressure_kPa = container.headspace_pressure_kPa();
}

} // namespace chemlab::detail
