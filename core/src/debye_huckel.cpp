#include "debye_huckel.h"

#include "chemlab/constants.h"
#include "chemlab/water.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace chemlab::detail {

namespace {

// Relative dielectric constant of water at 1 atm: D. J. Bradley and K. S. Pitzer, J. Phys. Chem.
// 83, 1599 (1979), as in calc_dielectrics of USGS PHREEQC (utilities.cpp, public domain).
double dielectric_constant(double temperature_K) {
    const double at_1000_bar =
        342.79 * std::exp(temperature_K * (-5.0866e-3 + temperature_K * 9.469e-7));
    const double c = -2.0525 + 3115.9 / (temperature_K - 182.89);
    const double b = -8032.5 + 4.2142e6 / temperature_K + 2.1417 * temperature_K;
    constexpr double one_atm_in_bar = 1.01325;
    return at_1000_bar + c * std::log((b + one_atm_in_bar) / (b + 1000.0));
}

} // namespace

DebyeHuckel debye_huckel(double temperature_K) {
    const double temperature = std::clamp(temperature_K, zero_celsius_K, zero_celsius_K + 110.0);
    // The distance at which two elementary charges in water repel each other with the energy kT.
    // The factor is e^2 / (4 pi epsilon_0 k).
    constexpr double in_vacuum_cm_K = 1.671008e-3;
    const double bjerrum_length_cm =
        in_vacuum_cm_K / (dielectric_constant(temperature) * temperature);
    constexpr double avogadro_per_mol = 6.02214076e23;
    const double per_cm = std::sqrt(8.0 * std::numbers::pi * avogadro_per_mol * bjerrum_length_cm *
                                    water_density_g_per_mL(temperature) / 1000.0);
    constexpr double cm_per_angstrom = 1e-8;
    return {.a = per_cm * bjerrum_length_cm / (2.0 * std::numbers::ln10),
            .b = per_cm * cm_per_angstrom};
}

} // namespace chemlab::detail
