#include "doctest.h"

#include "chemlab/inner_profile.h"

#include <cmath>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using chemlab::InnerProfile;
using chemlab::ProfilePoint;

namespace {

constexpr double pi = std::numbers::pi;

InnerProfile make(const std::vector<ProfilePoint> &points) {
    std::string problem;
    const auto profile = InnerProfile::create(points, problem);
    REQUIRE_MESSAGE(profile.has_value(), problem);
    return *profile;
}

std::string refusal(const std::vector<ProfilePoint> &points) {
    std::string problem;
    CHECK_FALSE(InnerProfile::create(points, problem).has_value());
    return problem;
}

} // namespace

TEST_CASE("a cylinder holds pi r^2 h") {
    // r = 2 cm, h = 10 cm. V = pi * 4 * 10 = 125.66 mL, so 12.566 mL for each cm.
    const InnerProfile cylinder = make({{0, 20}, {100, 20}});
    CHECK(cylinder.brim_mL() == doctest::Approx(40 * pi));
    CHECK(cylinder.height_m() == doctest::Approx(0.10));
    CHECK(cylinder.volume_below_mL(0.05) == doctest::Approx(20 * pi));
    // 50 mL stands 50 / (4 pi) = 3.9789 cm high.
    CHECK(cylinder.height_of_m(50.0) == doctest::Approx(0.0397887).epsilon(1e-6));
    CHECK(cylinder.radius_at_m(0.05) == doctest::Approx(0.02));
}

TEST_CASE("a cone standing on its tip holds pi r^2 h / 3") {
    // r = 3 cm at h = 9 cm, so r = h / 3. V = pi * 9 * 9 / 3 = 27 pi = 84.82 mL.
    const InnerProfile cone = make({{0, 0}, {90, 30}});
    CHECK(cone.brim_mL() == doctest::Approx(27 * pi));
    // At 3 cm the radius is 1 cm: V = pi * 1 * 3 / 3 = pi mL.
    CHECK(cone.volume_below_mL(0.03) == doctest::Approx(pi));
    CHECK(cone.height_of_m(pi) == doctest::Approx(0.03));
    // Half the volume stands at 9 * cbrt(1/2) = 7.1433 cm.
    CHECK(cone.height_of_m(13.5 * pi) == doctest::Approx(0.0714330).epsilon(1e-6));
}

TEST_CASE("a cone standing on its base narrows towards the top") {
    // r = 4 cm at the bottom, 1.5 cm at 10 cm.
    // V = pi h / 3 (R^2 + R r + r^2) = pi * 10 / 3 * (16 + 6 + 2.25) = 253.95 mL.
    const InnerProfile flask = make({{0, 40}, {100, 15}});
    CHECK(flask.brim_mL() == doctest::Approx(pi * 10 / 3 * 24.25));
    // At 4 cm the radius is 3 cm: V = pi * 4 / 3 * (16 + 12 + 9) = 154.99 mL.
    CHECK(flask.volume_below_mL(0.04) == doctest::Approx(pi * 4 / 3 * 37));
    CHECK(flask.height_of_m(pi * 4 / 3 * 37) == doctest::Approx(0.04));
    CHECK(flask.radius_at_m(0.04) == doctest::Approx(0.03));
}

TEST_CASE("a flat bottom may be drawn from the axis outwards") {
    const InnerProfile from_axis = make({{0, 0}, {0, 20}, {100, 20}});
    CHECK(from_axis.brim_mL() == doctest::Approx(40 * pi));
    CHECK(from_axis.height_of_m(20 * pi) == doctest::Approx(0.05));
    CHECK(from_axis.radius_at_m(0.0) == doctest::Approx(0.02));
}

TEST_CASE("pieces stack: a cone under a cylinder, with a ledge between them") {
    // Cone to r = 1 cm at 3 cm (pi mL), a ledge out to 2 cm, then 5 cm of cylinder (20 pi mL).
    const InnerProfile stacked = make({{0, 0}, {30, 10}, {30, 20}, {80, 20}});
    CHECK(stacked.brim_mL() == doctest::Approx(21 * pi));
    CHECK(stacked.height_of_m(pi) == doctest::Approx(0.03));
    CHECK(stacked.height_of_m(9 * pi) == doctest::Approx(0.05));
    CHECK(stacked.volume_below_mL(0.05) == doctest::Approx(9 * pi));
}

TEST_CASE("the inner surface is the bottom plus the wall") {
    // Cylinder r = 2 cm: bottom 4 pi, wall 2 pi r h = 4 pi for each cm.
    const InnerProfile cylinder = make({{0, 20}, {100, 20}});
    CHECK(cylinder.surface_below_cm2(0.0) == doctest::Approx(4 * pi));
    CHECK(cylinder.surface_below_cm2(0.05) == doctest::Approx(24 * pi));
    const InnerProfile from_axis = make({{0, 0}, {0, 20}, {100, 20}});
    CHECK(from_axis.surface_below_cm2(0.05) == doctest::Approx(24 * pi));
    // Cone r = 3 cm, h = 4 cm: slant 5 cm, wall pi r s = 15 pi. Half way up it is a quarter.
    const InnerProfile cone = make({{0, 0}, {40, 30}});
    CHECK(cone.surface_below_cm2(0.04) == doctest::Approx(15 * pi));
    CHECK(cone.surface_below_cm2(0.02) == doctest::Approx(3.75 * pi));
}

TEST_CASE("heights and volumes stop at the bottom and at the rim") {
    const InnerProfile cylinder = make({{0, 20}, {100, 20}});
    CHECK(cylinder.volume_below_mL(-1.0) == 0.0);
    CHECK(cylinder.volume_below_mL(5.0) == cylinder.brim_mL());
    CHECK(cylinder.height_of_m(-1.0) == 0.0);
    CHECK(cylinder.height_of_m(1e9) == cylinder.height_m());
    CHECK(cylinder.height_of_m(0.0) == 0.0);
}

TEST_CASE("volume to height and back returns the same volume") {
    const std::vector<std::vector<ProfilePoint>> shapes = {
        {{0, 20}, {100, 20}},
        {{0, 0}, {90, 30}},
        {{0, 40}, {100, 15}, {130, 15}},
        {{0, 0}, {2, 5}, {6, 7.5}, {150, 7.5}},
        // Nearly a cylinder, where the exact formula for a cone loses its digits.
        {{0, 20}, {100, 20.0000001}},
    };
    std::mt19937 random(7);
    for (const auto &shape : shapes) {
        const InnerProfile profile = make(shape);
        std::uniform_real_distribution<double> volume(0.0, profile.brim_mL());
        double worst = 0.0;
        for (int i = 0; i < 2000; ++i) {
            const double v = volume(random);
            worst = std::max(worst, std::abs(profile.volume_below_mL(profile.height_of_m(v)) - v));
        }
        CHECK(worst < 1e-11 * profile.brim_mL());
    }
}

TEST_CASE("a taller fill is always a larger volume") {
    const InnerProfile profile = make({{0, 0}, {0, 12}, {30, 10}, {30, 20}, {80, 5}});
    double last = -1.0;
    for (int i = 0; i <= 1000; ++i) {
        const double height = profile.height_of_m(profile.brim_mL() * i / 1000.0);
        CHECK(height >= last);
        last = height;
    }
    CHECK(last == doctest::Approx(0.08));
}

TEST_CASE("points that cannot describe a Container are refused with a reason") {
    CHECK(refusal({{0, 20}}).find("two points") != std::string::npos);
    CHECK(refusal({{5, 20}, {100, 20}}).find("start at height 0") != std::string::npos);
    CHECK(refusal({{0, 20}, {50, 20}, {40, 20}}).find("go down") != std::string::npos);
    CHECK(refusal({{0, 20}, {50, -1}}).find("radius") != std::string::npos);
    CHECK(refusal({{0, 0}, {50, 0}, {60, 10}}).find("no width") != std::string::npos);
    CHECK(refusal({{0, 0}, {0, 20}}).find("no height") != std::string::npos);
    CHECK(refusal({{0, 20}, {std::nan(""), 20}}).find("number") != std::string::npos);
}
