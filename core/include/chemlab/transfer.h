#pragma once

// Moving matter: adding Reagents, pouring, draining, filtering, spooning solid and running over
// the rim.
//
// Every function here conserves each Substance, the charge and the enthalpy to rounding error,
// and allocates nothing. What leaves one Contents arrives in another: nothing is ever dropped,
// however small. Gas stays where it is, and so does the temperature of the walls.
//
// All the Contents in one call must come from the same Database.

#include "chemlab/container.h"
#include "chemlab/contents.h"
#include "chemlab/database.h"

#include <cstdint>

namespace chemlab {

// A Reagent as it really is in this Session: what one mL of it, or one g of a solid, contains.
// Make these when a Session starts and keep them.
//
// A solution is made up to its volume, as in a volumetric flask: the label's mol per litre hold
// at the temperature of the bottle, and water fills the rest. A volume read at the meniscus
// times the concentration is therefore exactly the amount of Substance. The mass follows from
// the molar volumes, which makes it up to about 0.5 % heavier or lighter than the density on
// the label at 1 mol/L, and more in concentrated acids.
class ReagentBottle {
public:
    // `strength` is the true concentration of a solution relative to its label. The Session
    // draws it from Reagent::concentration_spread. 1 means that the label is exact.
    ReagentBottle(const Database &database, const Reagent &reagent, double temperature_K,
                  double strength = 1.0);

    const Reagent &reagent() const { return *reagent_; }
    double strength() const { return strength_; }
    const Contents &one_unit() const { return one_unit_; }

private:
    const Reagent *reagent_;
    double strength_;
    Contents one_unit_;
};

// Where matter goes.
struct Destination {
    // Into a Container. What runs over its rim lands in `below`, for example on the bench.
    Destination(Container &into, Contents &below)
        : contents(into.contents), container(&into), spill(&below) {}
    // Into something that never fills up, such as the waste bottle or the bench.
    Destination(Contents &sink) : contents(sink) {}

    Contents &contents;
    Container *container = nullptr;
    Contents *spill = nullptr;
};

// Why nothing was moved.
enum class Refusal : std::uint8_t {
    none,
    bad_amount,     // not a number, or not above 0
    same_container, // from a Container into itself
    stoppered,
    no_liquid,
    only_film,  // only the film on the wall and what a settled solid holds are left
    no_solid,   // nothing has settled
};
// In words for the student. "" for none.
const char *explain(Refusal refusal);

// Volumes of liquid include the solid that floats in it, as a graduated cylinder would.
struct Move {
    double moved = 0.0;       // mL of liquid, g of solid, or the unit of the Reagent
    double overflow_mL = 0.0; // liquid that ran over the rim of the destination
    Refusal refusal = Refusal::none;

    bool ok() const { return refusal == Refusal::none; }
};

// About 20 drops make 1 mL.
inline constexpr double drop_mL = 0.05;

// All the functions below move as much as there is when asked for more.

Move add_reagent(const ReagentBottle &bottle, Destination to, double quantity);

// Over the rim, from the top liquid layer down. Suspended solid goes with the liquid it floats
// in. Settled solid stays behind, with the liquid between its grains and a film on the wall.
Move pour(Container &from, Destination to, double volume_mL);

// Out of the bottom, the lowest layer first: a burette, a drop from its tip, or a pipette. These
// are graduated for what they deliver, so no film is held back. Settled solid stays.
Move drain(Container &from, Destination to, double volume_mL);

// Through filter paper in `from`. Every solid stays on it, with the liquid between its grains
// and a film. Suspended solid lands on the paper as fast as the liquid passes, so all of it has
// settled when no more can pass.
Move filter(Container &from, Destination to, double volume_mL);

// With a spatula. Only settled solid can be picked up, all kinds of it in proportion, and wet
// solid takes along the liquid between its grains. `moved` is the solid alone.
Move transfer_solid(Container &from, Destination to, double mass_g);

// Lets everything above the rim go into `spill`: solid that is heaped too high, then liquid from
// the top layer down. Returns the volume of the liquid.
// The functions above do this for their destination. Call it after anything else that raises
// the level: a change of temperature, a reaction, or a thick suspension that settles.
double run_over(Container &container, Contents &spill);

} // namespace chemlab
