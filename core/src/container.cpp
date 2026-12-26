#include "chemlab/container.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace chemlab {

namespace {

// Share of a settled solid that is gaps. Mean of 85 measurements on repacked silt, whose grains
// are as fine as a precipitate or a ground salt: USGS Water-Supply Paper 1839-D (1967), table 6.
constexpr double porosity = 0.46;

// Between the grains of this much solid once it has settled.
double gaps_mL(double solid_mL) { return solid_mL * porosity / (1.0 - porosity); }

// Mean thickness of the film left on a wall of this height by water that has drained for a
// while. A film h thick runs down at rho g h^2 / (3 mu) on average, which gives
// h = sqrt(nu z / (g t)) at a distance z from the top after a time t (Jeffreys 1930), and a mean
// of 2/3 of the value at the bottom.
double film_thickness_cm(double wall_height_m) {
    // Kinematic viscosity at 25 C: 889.7 uPa s (IAPWS R12-08, table 4) / 997.05 kg/m3.
    constexpr double viscosity_m2_per_s = 8.924e-7;
    // How long NIST has a Container drain after pouring: IR 7383, SOP 14, appendix C.
    constexpr double drain_time_s = 10.0;
    const double at_bottom_m = std::sqrt(viscosity_m2_per_s * wall_height_m /
                                         (standard_gravity_m_per_s2 * drain_time_s));
    return 2.0 / 3.0 * at_bottom_m * 100.0;
}

} // namespace

Container::Container(const Database &database, const Apparatus &apparatus, double temperature_K)
    : contents(database, temperature_K), wall_temperature_K(temperature_K), apparatus_(&apparatus),
      film_cm_(film_thickness_cm(apparatus.inner_profile->height_m())) {}

double Container::settled_bulk_mL() const {
    return contents.volume_mL(Phase::settled) / (1.0 - porosity);
}

double Container::level_mL() const {
    const double matter = contents.liquid_volume_mL() + contents.volume_mL(Phase::settled) +
                          contents.volume_mL(Phase::suspended);
    return std::max(matter, settled_bulk_mL());
}

double Container::fluid_top_m(double volume_mL) const {
    const double solid = contents.volume_mL(Phase::settled);
    return profile().height_of_m(volume_mL < gaps_mL(solid) ? volume_mL / porosity
                                                            : volume_mL + solid);
}

double Container::headspace_mL() const {
    return std::max(profile().brim_mL() - level_mL(), 0.0);
}

double Container::headspace_pressure_kPa() const {
    double mol = 0.0;
    for (const double amount : contents.amounts(Phase::gas)) {
        mol += amount;
    }
    if (mol <= 0.0) {
        return 0.0;
    }
    const double volume = headspace_mL();
    if (volume <= 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    // J/mL is MPa.
    return 1000.0 * mol * gas_constant_J_per_mol_K * contents.temperature_K() / volume;
}

double Container::held_by_solid_mL() const {
    return std::min(gaps_mL(contents.volume_mL(Phase::settled)), contents.liquid_volume_mL());
}

double Container::held_by_all_solid_mL() const {
    const double solid = contents.volume_mL(Phase::settled) + contents.volume_mL(Phase::suspended);
    return std::min(gaps_mL(solid), contents.liquid_volume_mL());
}

double Container::film_mL() const { return film_cm_ * wetted_cm2_; }

void Container::wet_wall() {
    const double liquid_mL = contents.liquid_volume_mL();
    if (liquid_mL > 0.0) {
        const double top_m = fluid_top_m(liquid_mL + contents.volume_mL(Phase::suspended));
        wetted_cm2_ = std::max(wetted_cm2_, profile().surface_below_cm2(top_m));
    }
}

} // namespace chemlab
