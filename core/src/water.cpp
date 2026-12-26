#include "chemlab/water.h"

#include "chemlab/constants.h"

#include <algorithm>
#include <cmath>

namespace chemlab {

double water_density_g_per_mL(double temperature_K) {
    const double temperature = std::clamp(temperature_K, zero_celsius_K, zero_celsius_K + 350.0);

    // Along the boiling line: IAPWS SR1-86(1992), equation 2, in kg/m3. The exponents are
    // thirds, so one cube root replaces six calls to pow.
    const double t = 1.0 - temperature / 647.096;
    const double t_1_3 = std::cbrt(t);
    const double t_2_3 = t_1_3 * t_1_3;
    const double t2 = t * t;
    const double t4 = t2 * t2;
    const double t5 = t4 * t;
    const double t9 = t5 * t4;
    const double t14 = t9 * t5;
    const double t18 = t9 * t9;
    const double t36 = t18 * t18;
    const double boiling_line =
        322.0 * (1.0 + 1.99274064 * t_1_3 + 1.09965342 * t_2_3 - 0.510839303 * t * t_2_3 -
                 1.75493479 * t5 * t_1_3 - 45.5170352 * t14 * t_1_3 - 6.74694450e5 * t36 * t_2_3);

    // Squeezed from its vapour pressure up to 1 atm: the first-order term of the fit in USGS
    // PHREEQC (calc_rho_0 in utilities.cpp), in kg/m3 per atm. At 1 atm its higher terms are
    // below 1 part in 10^8.
    const double c = temperature - zero_celsius_K;
    const double vapour_pressure_atm = std::exp(11.6702 - 3816.44 / (temperature - 46.13));
    const double per_atm =
        5.1880000e-2 +
        c * (-4.1885519e-4 + c * (6.6780748e-6 + c * (-3.6648699e-8 + c * 8.3501912e-11)));
    const double squeezed = std::max(0.0, 1.0 - vapour_pressure_atm) * per_atm;

    return (boiling_line + squeezed) * 1e-3;
}

} // namespace chemlab
