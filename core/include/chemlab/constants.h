#pragma once

// Units inside the library: mol, g, mL, K, J, kPa, s, and m for every height or length.
// A name ends in its unit, so nothing has to be guessed at a call site.

namespace chemlab {

// Exact, because the 2019 SI fixes both factors: 6.02214076e23 / mol * 1.380649e-23 J/K.
inline constexpr double gas_constant_J_per_mol_K = 8.31446261815324;
inline constexpr double standard_atmosphere_kPa = 101.325;
inline constexpr double standard_gravity_m_per_s2 = 9.80665;
inline constexpr double zero_celsius_K = 273.15;
// Enthalpies of formation are given at this temperature.
inline constexpr double reference_temperature_K = 298.15;

} // namespace chemlab
