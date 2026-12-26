#include "chemlab/inner_profile.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace chemlab {

namespace {

constexpr double pi = std::numbers::pi;

// Volume of a piece `height` tall whose radius runs from `a` to `b`.
double cone_piece_mL(double height, double a, double b) {
    return pi / 3.0 * height * (a * a + a * b + b * b);
}

// Outer area of the same piece, or of the ring when `height` is 0.
double cone_piece_cm2(double height, double a, double b) {
    return pi * (a + b) * std::hypot(height, b - a);
}

} // namespace

std::optional<InnerProfile> InnerProfile::create(std::span<const ProfilePoint> points,
                                                 std::string &problem) {
    if (points.size() < 2) {
        problem = "the inner profile needs at least two points";
        return std::nullopt;
    }
    for (const ProfilePoint &point : points) {
        if (!std::isfinite(point.height_mm) || !std::isfinite(point.radius_mm)) {
            problem = "the inner profile has a value that is not a number";
            return std::nullopt;
        }
        if (point.radius_mm < 0.0) {
            problem = "the inner profile has a radius below 0";
            return std::nullopt;
        }
    }
    if (points.front().height_mm != 0.0) {
        problem = "the inner profile must start at height 0, the inside bottom";
        return std::nullopt;
    }

    InnerProfile profile;
    profile.knots_.reserve(points.size());
    const double bottom_cm = points.front().radius_mm * 0.1;
    profile.knots_.push_back({0.0, bottom_cm, 0.0, pi * bottom_cm * bottom_cm, 0.0});
    for (const ProfilePoint &point : points.subspan(1)) {
        Knot &below = profile.knots_.back();
        const double height_cm = point.height_mm * 0.1;
        const double radius_cm = point.radius_mm * 0.1;
        const double rise = height_cm - below.height_cm;
        if (rise < 0.0) {
            problem = "the heights of the inner profile must not go down";
            return std::nullopt;
        }
        if (rise > 0.0 && radius_cm == 0.0 && below.radius_cm == 0.0) {
            problem = "the inner profile has a piece with no width";
            return std::nullopt;
        }
        below.slope = rise > 0.0 ? (radius_cm - below.radius_cm) / rise : 0.0;
        const double volume = below.volume_mL + cone_piece_mL(rise, below.radius_cm, radius_cm);
        const double surface =
            below.surface_cm2 + cone_piece_cm2(rise, below.radius_cm, radius_cm);
        profile.knots_.push_back({height_cm, radius_cm, volume, surface, 0.0});
    }
    if (profile.brim_mL() <= 0.0) {
        problem = "the inner profile has no height";
        return std::nullopt;
    }
    return profile;
}

// The last point at or below a height that is inside the Container. Above a ledge this is
// the upper of the two points, the one the next piece starts from.
const InnerProfile::Knot &InnerProfile::knot_below(double height_cm) const {
    const auto above = std::ranges::upper_bound(knots_, height_cm, {}, &Knot::height_cm);
    return *std::prev(above);
}

double InnerProfile::volume_below_mL(double height_m) const {
    const double height_cm = height_m * 100.0;
    if (!(height_cm > 0.0)) {
        return 0.0;
    }
    if (height_cm >= knots_.back().height_cm) {
        return brim_mL();
    }
    const Knot &below = knot_below(height_cm);
    const double rise = height_cm - below.height_cm;
    return below.volume_mL +
           cone_piece_mL(rise, below.radius_cm, below.radius_cm + below.slope * rise);
}

double InnerProfile::height_of_m(double volume_mL) const {
    if (!(volume_mL > 0.0)) {
        return 0.0;
    }
    if (volume_mL >= brim_mL()) {
        return height_m();
    }
    const auto above = std::ranges::upper_bound(knots_, volume_mL, {}, &Knot::volume_mL);
    const Knot &below = *std::prev(above);
    const double volume = volume_mL - below.volume_mL;
    if (volume <= 0.0) {
        return below.height_cm * 0.01;
    }
    // From V = pi (b^3 - a^3) / (3 slope) comes the radius b at the surface. Dividing by the
    // slope to get the height would lose every digit in a near-cylinder, so the height comes
    // from V = pi/3 h (a^2 + a b + b^2) instead.
    const double a = below.radius_cm;
    const double b = std::cbrt(a * a * a + 3.0 * below.slope * volume / pi);
    const double rise = 3.0 * volume / (pi * (a * a + a * b + b * b));
    return std::min(below.height_cm + rise, above->height_cm) * 0.01;
}

double InnerProfile::radius_at_m(double height_m) const {
    const double height_cm = std::clamp(height_m * 100.0, 0.0, knots_.back().height_cm);
    const Knot &below = knot_below(height_cm);
    return (below.radius_cm + below.slope * (height_cm - below.height_cm)) * 0.01;
}

double InnerProfile::surface_below_cm2(double height_m) const {
    const double height_cm = std::clamp(height_m * 100.0, 0.0, knots_.back().height_cm);
    const Knot &below = knot_below(height_cm);
    const double rise = height_cm - below.height_cm;
    return below.surface_cm2 +
           cone_piece_cm2(rise, below.radius_cm, below.radius_cm + below.slope * rise);
}

} // namespace chemlab
