#include "chemlab/transfer.h"

#include "chemlab/water.h"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace chemlab {

namespace {

// Nobody can see a nanolitre or weigh a microgram. When a move would leave less than this
// behind, the remainder goes along, so nothing lingers and nothing is lost.
constexpr double least_mL = 1e-6;
constexpr double least_g = 1e-6;

// Matter arriving in one Contents. It brings its heat with it, and once all of it is there the
// shared temperature follows from the sum.
class Arrival {
public:
    explicit Arrival(Contents &to) : to_(to), heat_J_(to.sensible_heat_J()), dilution_J_(to.heat_of_dilution_J()) {}

    // Moves a fraction of one Phase out of `from`, whose temperature does not change.
    void take(Contents &from, Phase phase, double fraction) {
        assert(&from.database() == &to_.database());
        heat_J_ += fraction * from.heat_capacity_J_per_K(phase) *
                   (from.temperature_K() - reference_temperature_K);
        if (phase == Phase::aqueous) {
            dilution_J_ += fraction * from.heat_of_dilution_J();
        }
        if (phase == Phase::settled || phase == Phase::suspended) {
            take_surface(from, phase, fraction);
        }
        const std::span<double> source = from.amounts(phase);
        const std::span<double> target = to_.amounts(phase);
        for (std::size_t i = 0; i < source.size(); ++i) {
            const double mol = fraction * source[i]; // exactly all of it when fraction is 1
            source[i] -= mol;
            target[i] += mol;
        }
    }

    // Adds `times` everything in `from`, which stays as it is.
    void add(const Contents &from, double times) {
        assert(&from.database() == &to_.database());
        heat_J_ += times * from.sensible_heat_J();
        dilution_J_ += times * from.heat_of_dilution_J();
        const std::span<const double> source = from.amounts();
        const std::span<double> target = to_.amounts();
        for (std::size_t i = 0; i < source.size(); ++i) {
            target[i] += times * source[i];
        }
        for (std::size_t i = 0; i < from.surfaces_m2().size(); ++i) {
            to_.surfaces_m2()[i] += times * from.surfaces_m2()[i];
        }
    }

    void finish() {
        to_.set_heat_content_J(heat_J_ + dilution_J_);
        to_.add_heat_of_mixing_J(dilution_J_ - to_.heat_of_dilution_J());
    }

private:
    // Settled and suspended grains of one solid are alike, so the surface goes with the amount.
    void take_surface(Contents &from, Phase phase, double fraction) {
        const std::span<const double> moving = from.amounts(phase);
        const std::span<const double> other =
            from.amounts(phase == Phase::settled ? Phase::suspended : Phase::settled);
        for (std::size_t i = 0; i < moving.size(); ++i) {
            if (moving[i] <= 0.0 || from.surfaces_m2()[i] <= 0.0) {
                continue;
            }
            const double share = fraction * moving[i] / (moving[i] + other[i]);
            const double surface = share * from.surfaces_m2()[i];
            from.surfaces_m2()[i] -= surface;
            to_.surfaces_m2()[i] += surface;
        }
    }

    Contents &to_;
    double heat_J_;     // sensible
    double dilution_J_; // that strong acid would still give off
};

enum class Order { top_first, bottom_first };

// All the liquid, together with the solid floating in it if that goes along.
double fluid_mL(const Contents &contents, bool with_suspended) {
    return contents.liquid_volume_mL() +
           (with_suspended ? contents.volume_mL(Phase::suspended) : 0.0);
}

// Takes `volume_mL` of that, or all there is, one liquid layer after the other.
void take_liquid(Contents &from, Arrival &arrival, double volume_mL, Order order,
                 bool with_suspended) {
    const LiquidLayers layers = from.liquid_layers();
    const Phase carrier = from.carrier();
    for (std::size_t i = 0; i < layers.size(); ++i) {
        // Rounding must not carry a trace of the next layer along with the last of this one.
        if (volume_mL <= (i == 0 ? 0.0 : least_mL)) {
            return;
        }
        const Phase layer = layers[order == Order::bottom_first ? i : layers.size() - 1 - i];
        const bool cloudy = with_suspended && layer == carrier;
        const double there =
            from.volume_mL(layer) + (cloudy ? from.volume_mL(Phase::suspended) : 0.0);
        const double fraction = there - volume_mL > least_mL ? volume_mL / there : 1.0;
        arrival.take(from, layer, fraction);
        if (cloudy) {
            arrival.take(from, Phase::suspended, fraction);
        }
        volume_mL -= there;
    }
}

Refusal check(const Container *from, const Destination &to, double amount) {
    if (!std::isfinite(amount) || amount <= 0.0) {
        return Refusal::bad_amount;
    }
    if (from != nullptr && &from->contents == &to.contents) {
        return Refusal::same_container;
    }
    if ((from != nullptr && from->stoppered) ||
        (to.container != nullptr && to.container->stoppered)) {
        return Refusal::stoppered;
    }
    return Refusal::none;
}

void before_arrival(const Destination &to) {
    if (to.container != nullptr && to.contents.liquid_volume_mL() <= 0.0) {
        to.container->dry_wall();
    }
}

// Returns what ran over the rim.
double after_arrival(const Destination &to) {
    if (to.container == nullptr) {
        return 0.0;
    }
    const double overflow_mL = run_over(*to.container, *to.spill);
    to.container->wet_wall();
    return overflow_mL;
}

// `kept_mL` is liquid that has to stay in `from`.
Move move_liquid(Container &from, const Destination &to, double volume_mL, Order order,
                 bool with_suspended, double kept_mL) {
    if (const Refusal refusal = check(&from, to, volume_mL); refusal != Refusal::none) {
        return {.refusal = refusal};
    }
    if (from.contents.liquid_volume_mL() <= 0.0) {
        return {.refusal = Refusal::no_liquid};
    }
    const double available = fluid_mL(from.contents, with_suspended) - kept_mL;
    if (available <= least_mL) {
        return {.refusal = Refusal::only_film};
    }
    const double moved = available - volume_mL > least_mL ? volume_mL : available;
    before_arrival(to);
    Arrival arrival(to.contents);
    take_liquid(from.contents, arrival, moved, order, with_suspended);
    arrival.finish();
    return {.moved = moved, .overflow_mL = after_arrival(to)};
}

} // namespace

ReagentBottle::ReagentBottle(const Database &database, const Reagent &reagent,
                             double temperature_K, double strength)
    : reagent_(&reagent), strength_(strength), one_unit_(database, temperature_K) {
    const SlotProperties &by_slot = database.by_slot();
    const std::span<double> amounts = one_unit_.amounts();
    const auto water_in = [&](double volume_mL) {
        return volume_mL * water_density_g_per_mL(temperature_K) /
               by_slot.molar_mass_g[water_index];
    };
    switch (reagent.form) {
    case ReagentForm::solution: {
        double room_mL = 1.0;
        for (const DissolvedAmount &part : reagent.dissolved) {
            const double mol = part.mol_per_L * strength / 1000.0;
            amounts[part.substance] = mol;
            room_mL -= mol * by_slot.molar_volume_mL[part.substance];
        }
        amounts[water_index] = water_in(std::max(room_mL, 0.0));
        break;
    }
    case ReagentForm::solid:
        amounts[reagent.substance] = 1.0 / by_slot.molar_mass_g[reagent.substance];
        one_unit_.surfaces_m2()[reagent.substance - database.slots(Phase::settled).first] =
            amounts[reagent.substance] * database.stocked_surface_m2(reagent.substance);
        break;
    case ReagentForm::liquid:
        amounts[reagent.substance] = reagent.substance == water_index
                                         ? water_in(1.0)
                                         : 1.0 / by_slot.molar_volume_mL[reagent.substance];
        break;
    }
}

const char *explain(Refusal refusal) {
    switch (refusal) {
    case Refusal::none: return "";
    case Refusal::bad_amount: return "Choose an amount above zero.";
    case Refusal::same_container: return "That is the same container.";
    case Refusal::stoppered: return "Take the stopper out first.";
    case Refusal::no_liquid: return "There is no liquid in it.";
    case Refusal::only_film:
        return "Only a thin film is left, and it will not run out. Rinse it if you need the rest.";
    case Refusal::no_solid: return "There is no solid lying in it to pick up.";
    }
    return "";
}

Move add_reagent(const ReagentBottle &bottle, Destination to, double quantity) {
    if (const Refusal refusal = check(nullptr, to, quantity); refusal != Refusal::none) {
        return {.refusal = refusal};
    }
    before_arrival(to);
    Arrival arrival(to.contents);
    arrival.add(bottle.one_unit(), quantity);
    arrival.finish();
    return {.moved = quantity, .overflow_mL = after_arrival(to)};
}

Move pour(Container &from, Destination to, double volume_mL) {
    return move_liquid(from, to, volume_mL, Order::top_first, true,
                       from.film_mL() + from.held_by_solid_mL());
}

Move drain(Container &from, Destination to, double volume_mL) {
    return move_liquid(from, to, volume_mL, Order::bottom_first, true, 0.0);
}

Move filter(Container &from, Destination to, double volume_mL) {
    const double kept_mL = from.film_mL() + from.held_by_all_solid_mL();
    const double available = from.contents.liquid_volume_mL() - kept_mL;
    const Move move = move_liquid(from, to, volume_mL, Order::bottom_first, false, kept_mL);
    if (move.ok()) {
        from.contents.settle(move.moved / available);
    }
    return move;
}

Move transfer_solid(Container &from, Destination to, double mass_g) {
    if (const Refusal refusal = check(&from, to, mass_g); refusal != Refusal::none) {
        return {.refusal = refusal};
    }
    const double there = from.contents.mass_g(Phase::settled);
    if (there <= 0.0) {
        return {.refusal = Refusal::no_solid};
    }
    const double fraction = there - mass_g > least_g ? mass_g / there : 1.0;
    const double loose_mL = from.contents.liquid_volume_mL() - from.film_mL();
    const double wet_mL = fraction * std::clamp(loose_mL, 0.0, from.held_by_solid_mL());
    before_arrival(to);
    Arrival arrival(to.contents);
    take_liquid(from.contents, arrival, wet_mL, Order::bottom_first, false);
    arrival.take(from.contents, Phase::settled, fraction);
    arrival.finish();
    return {.moved = fraction * there, .overflow_mL = after_arrival(to)};
}

double run_over(Container &container, Contents &spill) {
    const double brim_mL = container.profile().brim_mL();
    if (container.level_mL() - brim_mL <= least_mL) {
        return 0.0;
    }
    Contents &contents = container.contents;
    Arrival arrival(spill);
    // First whatever is heaped above the rim falls off. It is dry, because liquid sinks into a
    // heap.
    const double bulk_mL = container.settled_bulk_mL();
    if (bulk_mL > brim_mL) {
        arrival.take(contents, Phase::settled, 1.0 - brim_mL / bulk_mL);
    }
    // Then the liquid that finds no room between and above the grains.
    const double fluid = fluid_mL(contents, true);
    const double excess_mL =
        std::clamp(contents.volume_mL(Phase::settled) + fluid - brim_mL, 0.0, fluid);
    take_liquid(contents, arrival, excess_mL, Order::top_first, true);
    arrival.finish();
    return excess_mL;
}

} // namespace chemlab
