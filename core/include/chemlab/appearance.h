#pragma once

// What there is to see in a Container, ready to be drawn.

#include "chemlab/container.h"
#include "chemlab/contents.h"

#include <array>
#include <cstddef>

namespace chemlab {

struct Color {
    double r = 1.0, g = 1.0, b = 1.0, a = 0.0;
};

struct LiquidLook {
    Phase phase = Phase::aqueous;
    double volume_mL = 0.0;
    double top_m = 0.0; // height of its surface above the inside bottom

    // Absorbance per cm for red, green and blue, by the Beer-Lambert law. The share of light
    // that passes through d cm is 10^(-absorbance_per_cm * d), in linear light.
    Rgb absorbance_per_cm{};
    // The same for a depth of 1 cm, as one colour. `a` is the opacity: the share taken from the
    // channel that is absorbed most. The share that passes is 1 - a * (1 - rgb), so ordinary
    // alpha blending over white is exact, and raising it to the power d gives any other depth.
    // Values are linear light, not sRGB. Strong colours saturate here; absorbance_per_cm does
    // not. A colourless liquid is white with a = 0.
    Color color;
    // Share of light scattered by suspended solid over 1 cm: 0 is clear, 1 is milk. The solid's
    // own colour is what it is clouded with.
    double cloudiness = 0.0;
};

struct SolidLook {
    double mass_g = 0.0;    // settled and suspended
    double volume_mL = 0.0; // of the settled part, with the gaps between its grains
    double top_m = 0.0;     // height of the settled part
    // Mean of all the solids by volume, in sRGB as it appears on screen. `a` is 1, or 0 when
    // there is no solid.
    Color color;
    double suspended = 0.0; // share of the mass that floats: 0 settled, 1 all suspended
};

struct Appearance {
    double liquid_volume_mL = 0.0;
    double level_mL = 0.0;                 // what the graduations read at the surface
    std::array<LiquidLook, 2> liquids{};   // bottom to top
    std::size_t liquid_count = 0;
    SolidLook solid;
};

// Allocates nothing.
Appearance appearance_of(const Container &container);

} // namespace chemlab
