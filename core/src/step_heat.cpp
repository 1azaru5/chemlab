#include "stepper.h"

#include <algorithm>
#include <cmath>

namespace chemlab::detail {

namespace {

// Between the wall and what touches it, in W/(m2 K). ESTIMATES: free convection in water, and
// what vigorous stirring or boiling adds; grains without liquid; gas.
constexpr double liquid_W_per_m2_K = 300.0;
constexpr double stirred_W_per_m2_K = 1500.0;
constexpr double grains_W_per_m2_K = 50.0;
constexpr double gas_W_per_m2_K = 10.0;

} // namespace

// The Contents and the wall are two masses that exchange heat with each other, and the wall also
// does so with the room or the oven and with a hot plate or flame. All conductances are constant
// during a step, so it is solved exactly, whatever its length.
void Stepper::exchange_heat(ActiveContainer &active, double seconds) {
    Container &container = active.container_;
    Contents &contents = container.contents;
    const InnerProfile &profile = container.profile();
    const double all_m2 = 1e-4 * profile.surface_below_cm2(profile.height_m());

    const double liquid_mL = contents.liquid_volume_mL();
    double touched_m2 = 0.0;
    double film = grains_W_per_m2_K;
    if (active.trough_ != nullptr) {
        const double gas_m2 =
            1e-4 * profile.surface_below_cm2(profile.height_of_m(container.headspace_mL()));
        touched_m2 = all_m2 - gas_m2;
        film = liquid_W_per_m2_K;
    } else {
        touched_m2 = 1e-4 * profile.surface_below_cm2(container.surface_height_m());
        if (container.level_mL() <= 0.0) {
            touched_m2 = 0.0;
        }
        if (liquid_mL > 0.0) {
            film = liquid_W_per_m2_K +
                   agitation(active) * (stirred_W_per_m2_K - liquid_W_per_m2_K);
        }
    }
    const double inside = film * touched_m2 + gas_W_per_m2_K * std::max(all_m2 - touched_m2, 0.0);

    double surroundings_K = room.conditions_.temperature_K;
    double outside = container.apparatus().loss_W_per_K;
    double contact = 0.0;
    double source_K = surroundings_K;
    double flame_W = 0.0;
    HeatSource *support = active.support_;
    const bool in_oven = support != nullptr && support->apparatus().heat->is_oven();
    if (support != nullptr) {
        const HeatOutput &heat = *support->apparatus().heat;
        source_K = support->temperature_K();
        if (in_oven) {
            surroundings_K = source_K;
            outside = std::max(outside, heat.heat_transfer_W_per_m2_K * all_m2);
        } else if (heat.is_plate()) {
            contact = heat.contact_W_per_K;
        } else {
            flame_W = support->flame_W() *
                      std::clamp((heat.max_temperature_K - container.wall_temperature_K) /
                                     (heat.max_temperature_K - room.conditions_.temperature_K),
                                 0.0, 1.0);
        }
    }

    const double wall_J_per_K = container.apparatus().wall_heat_capacity_J_per_K;
    // Without any heat capacity the Contents simply have the temperature of the wall.
    const double contents_J_per_K = contents.heat_capacity_J_per_K();
    const double lost = outside + contact;
    const double final_K = (outside * surroundings_K + contact * source_K + flame_W) / lost;
    const double x = contents.temperature_K() - final_K;
    const double y = container.wall_temperature_K - final_K;
    double x_after = 0.0;
    double y_after = 0.0;
    if (contents_J_per_K > 1e-9) {
        // d(x, y)/dt = M (x, y). Both eigenvalues are real and negative.
        const double a = inside / contents_J_per_K;
        const double b = inside / wall_J_per_K;
        const double d = b + lost / wall_J_per_K;
        const double root = std::sqrt((a - d) * (a - d) + 4.0 * a * b);
        const double slow = -2.0 * a * (d - b) / (a + d + root);
        const double fast = -0.5 * (a + d + root);
        const double e_slow = std::exp(slow * seconds);
        const double e_fast = std::exp(fast * seconds);
        const double p = (e_slow - e_fast) / root;
        const double q = (slow * e_fast - fast * e_slow) / root;
        x_after = (q - p * a) * x + p * a * y;
        y_after = p * b * x + (q - p * d) * y;
        contents.set_temperature_K(final_K + x_after);
    } else {
        y_after = y * std::exp(-lost / wall_J_per_K * seconds);
        contents.set_temperature_K(final_K + y_after);
        x_after = x;
    }
    container.wall_temperature_K = final_K + y_after;

    // Adding the two equations up gives the mean excess of the wall over its final temperature.
    const double gained_J =
        (contents_J_per_K > 1e-9 ? contents_J_per_K * (x_after - x) : 0.0) +
        wall_J_per_K * (y_after - y);
    const double wall_K_s = final_K * seconds - gained_J / lost;
    const double from_surroundings_J = outside * (surroundings_K * seconds - wall_K_s);
    const double from_source_J = in_oven ? gained_J : gained_J - from_surroundings_J;
    active.state_.heat_from_sources_J += from_source_J;
    room.received_J_ -= gained_J - from_source_J;
    if (support != nullptr) {
        support->drawn_J_ += from_source_J;
    }
}

} // namespace chemlab::detail
