#pragma once

namespace chemlab::detail {

// What the Debye-Huckel equation needs to know about water. For an ion of charge z and effective
// diameter d, log10 of the activity coefficient is -a z^2 sqrt(I) / (1 + b d sqrt(I)).
struct DebyeHuckel {
    double a; // (mol/kg)^-0.5
    double b; // (mol/kg)^-0.5 per angstrom
};
// At 1 atm. Outside 0 to 100 C it gives the values for the nearer end.
DebyeHuckel debye_huckel(double temperature_K);

} // namespace chemlab::detail
