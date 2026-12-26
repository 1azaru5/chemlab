#pragma once

namespace chemlab {

// Density of liquid water at 1 atm, within 5 parts per million of the NIST table from 0 to
// 40 C. Above 100 C it follows the boiling line. Below 0 C and above 350 C it holds the
// value reached there.
double water_density_g_per_mL(double temperature_K);

} // namespace chemlab
