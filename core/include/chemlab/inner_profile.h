#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace chemlab {

// One point of `inner_profile_mm` in apparatus.json.
struct ProfilePoint {
    double height_mm;
    double radius_mm;
};

// The inside of a Container: points joined by straight lines and turned about the vertical
// axis, so every piece is a cylinder or part of a cone. The 3D model, the liquid mesh and
// these volumes all come from the same points (ADR-0008).
//
// Heights are measured from the inside bottom. Volumes and heights outside the Container
// are held at its bottom and its rim.
class InnerProfile {
public:
    // Returns nothing, and says why in `problem`, when the points cannot describe a
    // Container. Two points at the same height make a flat bottom or a ledge.
    static std::optional<InnerProfile> create(std::span<const ProfilePoint> points,
                                              std::string &problem);

    double height_m() const { return knots_.back().height_cm * 0.01; }
    // Volume up to the rim, which is more than the marked capacity.
    double brim_mL() const { return knots_.back().volume_mL; }

    double volume_below_mL(double height_m) const;
    double height_of_m(double volume_mL) const;
    double radius_at_m(double height_m) const;
    // Area of the bottom and the wall that a liquid of this height touches.
    double surface_below_cm2(double height_m) const;

private:
    // Everything below one point, and how the radius grows above it.
    struct Knot {
        double height_cm;
        double radius_cm;
        double volume_mL;
        double surface_cm2;
        double slope; // cm of radius for each cm of height
    };

    InnerProfile() = default;
    const Knot &knot_below(double height_cm) const;

    std::vector<Knot> knots_;
};

} // namespace chemlab
