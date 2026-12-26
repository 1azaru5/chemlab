#pragma once

#include "chemlab/contents.h"
#include "chemlab/database.h"
#include "chemlab/inner_profile.h"

namespace chemlab {

// An Apparatus that holds Contents: the Contents, the wall around them, and the geometry that
// turns volumes into heights.
//
// Keeps pointers to the Database and to the Apparatus inside it, so both must outlive it.
class Container {
public:
    // `apparatus` must have an inner profile. Every Apparatus of class container has one.
    // Starts empty, with everything at `temperature_K`.
    Container(const Database &database, const Apparatus &apparatus, double temperature_K);

    const Apparatus &apparatus() const { return *apparatus_; }
    const InnerProfile &profile() const { return *apparatus_->inner_profile; }

    Contents contents;
    // The wall is a separate thermal mass (ADR-0006). Moving matter never changes it: heat
    // passes between wall, Contents and room over time.
    double wall_temperature_K;
    bool stoppered = false;

    double wall_enthalpy_J() const {
        return apparatus_->wall_heat_capacity_J_per_K *
               (wall_temperature_K - reference_temperature_K);
    }

    // The room a settled solid takes up, with the gaps between its grains.
    double settled_bulk_mL() const;
    // What graduations read at the surface: liquid and solid together, or the top of the solid
    // when the liquid does not cover it.
    double level_mL() const;
    double surface_height_m() const { return profile().height_of_m(level_mL()); }
    // Height of the surface of the lowest `volume_mL` of liquid (with any solid suspended in
    // it). Liquid fills the gaps in a settled solid before it covers it.
    double fluid_top_m(double volume_mL) const;

    double headspace_mL() const;
    // By the ideal gas law, from the gas in the headspace. Infinite when there is gas and no
    // room for it.
    double headspace_pressure_kPa() const;

    // Liquid that cannot be poured out: what stays between the grains of a settled solid, and
    // the film that clings to the wall.
    double held_by_solid_mL() const;
    double held_by_all_solid_mL() const; // once the suspended solid has settled too
    double film_mL() const;
    double wetted_cm2() const { return wetted_cm2_; }
    // The film covers what the liquid has touched since the Container was last dry. Code that
    // adds liquid calls dry_wall() before, if there was none, and wet_wall() after.
    void dry_wall() { wetted_cm2_ = 0.0; }
    void wet_wall();

private:
    const Apparatus *apparatus_;
    double film_cm_;          // mean thickness of the film
    double wetted_cm2_ = 0.0; // wall and bottom touched by liquid
};

} // namespace chemlab
