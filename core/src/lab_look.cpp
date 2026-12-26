#include "lab_internal.h"

#include <algorithm>
#include <cmath>

// What the game draws. Rates become strengths from 0 to 1 here: how thick the steam looks is a
// choice of ours and has no meaning beyond the picture.

namespace chemlab {

namespace {

// At these rates an effect reaches 63 % of its full strength.
constexpr double bubbling_mol_per_s = 2e-5; // 0.5 mL of gas
constexpr double boiling_mol_per_s = 2e-3;  // about 80 W
constexpr double steam_mol_per_s = 3e-4;
constexpr double fumes_kPa = 0.5;
constexpr double burning_W = 200.0;
constexpr Color usual_flame{1.0, 0.7, 0.25, 1.0};
constexpr Color burner_flame{0.3, 0.5, 1.0, 1.0};

double strength(double rate, double typical) {
    const double value = -std::expm1(-std::max(rate, 0.0) / typical);
    return value < 0.005 ? 0.0 : value;
}

bool differs(double a, double b, double enough) {
    // Reaching or leaving 0 is always worth drawing.
    return std::abs(a - b) > enough || ((a == 0.0) != (b == 0.0));
}

bool differs(const Color &a, const Color &b) {
    constexpr double enough = 0.004; // one step of an 8-bit screen
    return std::abs(a.r - b.r) > enough || std::abs(a.g - b.g) > enough ||
           std::abs(a.b - b.b) > enough || std::abs(a.a - b.a) > enough;
}

bool differs(const LabLook &a, const LabLook &b) {
    constexpr double height_m = 2e-5; // a fiftieth of a mark on a burette
    constexpr double volume_mL = 5e-3;
    constexpr double kelvin = 0.05;
    constexpr double effect = 0.02;
    if (a.broken != b.broken || a.stoppered != b.stoppered || a.in_fume_hood != b.in_fume_hood ||
        a.inverted != b.inverted || a.on != b.on || a.support != b.support ||
        a.level != b.level || a.appearance.liquid_count != b.appearance.liquid_count) {
        return true;
    }
    for (std::size_t i = 0; i < a.appearance.liquid_count; ++i) {
        const LiquidLook &x = a.appearance.liquids[i];
        const LiquidLook &y = b.appearance.liquids[i];
        if (x.phase != y.phase || differs(x.volume_mL, y.volume_mL, volume_mL) ||
            differs(x.top_m, y.top_m, height_m) || differs(x.color, y.color) ||
            differs(x.cloudiness, y.cloudiness, 0.004)) {
            return true;
        }
    }
    const SolidLook &x = a.appearance.solid;
    const SolidLook &y = b.appearance.solid;
    return differs(x.mass_g, y.mass_g, 1e-3) || differs(x.volume_mL, y.volume_mL, volume_mL) ||
           differs(x.top_m, y.top_m, height_m) || differs(x.color, y.color) ||
           differs(x.suspended, y.suspended, 0.01) ||
           differs(a.temperature_C, b.temperature_C, kelvin) ||
           differs(a.wall_temperature_C, b.wall_temperature_C, kelvin) ||
           differs(a.gas_volume_mL, b.gas_volume_mL, volume_mL) ||
           differs(a.bubbling, b.bubbling, effect) || differs(a.boiling, b.boiling, effect) ||
           differs(a.steam, b.steam, effect) || differs(a.fumes, b.fumes, effect) ||
           differs(a.burning, b.burning, effect) ||
           differs(a.flow_mL_per_s, b.flow_mL_per_s, 1e-3) ||
           differs(a.flame_color, b.flame_color) || differs(a.fume_color, b.fume_color);
}

} // namespace

void Lab::look_at(LabItem &item) {
    item.needs_look = false;
    LabLook look;
    look.broken = item.broken;
    look.in_fume_hood = item.in_fume_hood;
    look.support = item.support;
    const double room_C = processes_->room().conditions().temperature_K - zero_celsius_K;
    look.temperature_C = look.wall_temperature_C = room_C;
    if (item.heat != nullptr) {
        look.on = item.on;
        look.level = item.level;
        look.temperature_C = look.wall_temperature_C = item.heat->temperature_K() - zero_celsius_K;
        const HeatOutput &heat = *item.apparatus->heat;
        // The flame is out as soon as the gas is off, though the heat takes a moment longer.
        look.burning = item.on ? std::clamp(item.heat->flame_W() /
                                                (heat.max_power_W * heat.efficiency),
                                            0.0, 1.0)
                               : 0.0;
        look.flame_color = burner_flame;
    }
    if (item.container != nullptr) {
        const ActiveContainer &active = *item.container;
        const Container &container = active.container();
        const ProcessState &now = active.state();
        look.appearance = appearance_of(container);
        look.temperature_C = container.contents.temperature_K() - zero_celsius_K;
        look.wall_temperature_C = container.wall_temperature_K - zero_celsius_K;
        look.stoppered = container.stoppered;
        look.inverted = active.is_inverted();
        if (look.inverted) {
            // Heights run from the closed end, which is on top now: the gas fills the tube up to
            // there, and the liquid all the rest.
            look.gas_volume_mL = active.gas_volume_mL();
            for (std::size_t i = 0; i < look.appearance.liquid_count; ++i) {
                look.appearance.liquids[i].top_m =
                    container.profile().height_of_m(look.gas_volume_mL);
            }
        }
        look.flow_mL_per_s = now.flow_mL_per_s;
        if (!active.at_rest()) {
            look.bubbling = strength(now.bubbling_mol_per_s, bubbling_mol_per_s);
            look.boiling = strength(now.boiling_mol_per_s, boiling_mol_per_s);
            look.steam = strength(now.boiling_mol_per_s + now.evaporating_mol_per_s,
                                  steam_mol_per_s);
        }
        if (now.burning != nullptr) {
            look.burning = std::max(strength(now.burning_W, burning_W), 0.1);
            const auto &color = now.burning->flame_color;
            look.flame_color = color ? Color{(*color)[0], (*color)[1], (*color)[2], 1.0}
                                     : usual_flame;
        }
        const double room_mL = container.headspace_mL();
        if (!container.stoppered && room_mL > 0.0) {
            for (const Gas &gas : fuming_) {
                const double kPa = 1000.0 * container.contents.amount(gas.substance) *
                                   gas_constant_J_per_mol_K * container.contents.temperature_K() /
                                   room_mL;
                if (const double fumes = strength(kPa, fumes_kPa); fumes > look.fumes) {
                    look.fumes = fumes;
                    look.fume_color = gas.color;
                }
            }
        }
    }
    if (item.revision == 0 || differs(look, item.look)) {
        item.look = look;
        ++item.revision;
    }
}

int Lab::revision(int id) const {
    const LabItem *item = find(id);
    return item != nullptr ? item->revision : 0;
}

Record Lab::state(int id) const {
    const LabItem *item = find(id);
    if (item == nullptr) {
        return {};
    }
    const LabLook &look = item->look;
    List liquids;
    for (std::size_t i = 0; i < look.appearance.liquid_count; ++i) {
        const LiquidLook &liquid = look.appearance.liquids[i];
        liquids.push_back(Record()
                              .set("volume_mL", liquid.volume_mL)
                              .set("top_m", liquid.top_m)
                              .set("color", liquid.color)
                              .set("cloudiness", liquid.cloudiness));
    }
    const SolidLook &solid = look.appearance.solid;
    Record state;
    state.set("kind", item->apparatus->id)
        .set("temperature_C", look.temperature_C)
        .set("wall_temperature_C", look.wall_temperature_C)
        .set("broken", look.broken)
        .set("stoppered", look.stoppered)
        .set("in_fume_hood", look.in_fume_hood)
        .set("volume_mL", look.appearance.level_mL)
        .set("capacity_mL", item->apparatus->capacity_mL)
        .set("liquids", std::move(liquids))
        .set("solid", Record()
                          .set("mass_g", solid.mass_g)
                          .set("volume_mL", solid.volume_mL)
                          .set("top_m", solid.top_m)
                          .set("color", solid.color)
                          .set("suspended", solid.suspended))
        .set("bubbling", look.bubbling)
        .set("boiling", look.boiling)
        .set("steam", look.steam)
        .set("fumes", look.fumes)
        .set("fume_color", look.fume_color)
        .set("burning", look.burning)
        .set("flame_color", look.flame_color)
        .set("flow_mL_per_s", look.flow_mL_per_s)
        .set("inverted", look.inverted)
        .set("gas_volume_mL", look.gas_volume_mL)
        .set("support", look.support)
        .set("on", look.on)
        .set("level", look.level)
        .set("revision", item->revision);
    return state;
}

} // namespace chemlab
