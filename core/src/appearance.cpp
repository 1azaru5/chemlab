#include "chemlab/appearance.h"

#include "numbers.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace chemlab {

using detail::dot;

namespace {

// Less than this is not drawn as a liquid layer.
constexpr double least_visible_mL = 1e-6;

// The sRGB curve of IEC 61966-2-1, from linear light to what a screen is sent.
double srgb(double linear) {
    return linear <= 0.0031308 ? 12.92 * linear : 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055;
}

Color color_of(const Rgb &absorbance_per_cm) {
    Rgb absorbed{};
    for (std::size_t channel = 0; channel < 3; ++channel) {
        // 1 - 10^-A, written so that the faintest tint keeps its digits.
        absorbed[channel] = -std::expm1(-std::numbers::ln10 * absorbance_per_cm[channel]);
    }
    const double most = std::ranges::max(absorbed);
    if (most <= 0.0) {
        return {};
    }
    return {1.0 - absorbed[0] / most, 1.0 - absorbed[1] / most, 1.0 - absorbed[2] / most, most};
}

LiquidLook look_of_liquid(const Contents &contents, Phase phase, double volume_mL) {
    const Database &data = contents.database();
    LiquidLook look;
    look.phase = phase;
    look.volume_mL = volume_mL;
    for (std::size_t channel = 0; channel < 3; ++channel) {
        const double *absorptivity =
            data.by_slot().absorptivity[channel].data() + data.slots(phase).first;
        // mol/mL to mol/L.
        look.absorbance_per_cm[channel] =
            1000.0 * dot(contents.amounts(phase), absorptivity) / volume_mL;
    }
    look.color = color_of(look.absorbance_per_cm);
    return look;
}

SolidLook look_of_solid(const Container &container, double suspended_mL) {
    const Contents &contents = container.contents;
    const Database &data = contents.database();
    const SlotProperties &by_slot = data.by_slot();
    const double suspended_g = contents.mass_g(Phase::suspended);
    SolidLook look;
    look.mass_g = contents.mass_g(Phase::settled) + suspended_g;
    if (look.mass_g <= 0.0) {
        return look;
    }
    look.suspended = suspended_g / look.mass_g;
    look.volume_mL = container.settled_bulk_mL();
    look.top_m = container.profile().height_of_m(look.volume_mL);

    Rgb light{};
    for (const Phase phase : {Phase::settled, Phase::suspended}) {
        const std::span<const double> mol = contents.amounts(phase);
        const std::size_t first = data.slots(phase).first;
        for (std::size_t i = 0; i < mol.size(); ++i) {
            const double volume = mol[i] * by_slot.molar_volume_mL[first + i];
            for (std::size_t channel = 0; channel < 3; ++channel) {
                light[channel] += volume * by_slot.color[channel][first + i];
            }
        }
    }
    const double solid_mL = contents.volume_mL(Phase::settled) + suspended_mL;
    look.color = {srgb(light[0] / solid_mL), srgb(light[1] / solid_mL), srgb(light[2] / solid_mL),
                  1.0};
    return look;
}

} // namespace

Appearance appearance_of(const Container &container) {
    const Contents &contents = container.contents;
    const Database &data = contents.database();
    const double suspended_mL = contents.volume_mL(Phase::suspended);
    const Phase carrier = contents.carrier();

    Appearance look;
    look.level_mL = container.level_mL();
    look.solid = look_of_solid(container, suspended_mL);
    double fluid_mL = 0.0; // everything liquid so far, from the bottom up
    for (const Phase phase : contents.liquid_layers()) {
        const double volume_mL = contents.volume_mL(phase);
        look.liquid_volume_mL += volume_mL;
        fluid_mL += volume_mL;
        if (volume_mL < least_visible_mL) {
            continue;
        }
        LiquidLook &liquid = look.liquids[look.liquid_count++];
        liquid = look_of_liquid(contents, phase, volume_mL);
        if (phase == carrier && suspended_mL > 0.0) {
            fluid_mL += suspended_mL;
            const double scattering_cm2 =
                dot(contents.amounts(Phase::suspended), data.by_slot().scattering_cm2.data() +
                                                            data.slots(Phase::suspended).first);
            liquid.cloudiness = -std::expm1(-scattering_cm2 / (volume_mL + suspended_mL));
        }
        liquid.top_m = container.fluid_top_m(fluid_mL);
    }
    return look;
}

} // namespace chemlab
