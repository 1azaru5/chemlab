#include "doctest.h"
#include "fixtures.h"

#include "chemlab/appearance.h"
#include "chemlab/transfer.h"

#include <cmath>
#include <numbers>

using namespace chemlab;
using doctest::Approx;
using fixtures::database;
using fixtures::index_of;

namespace {

constexpr double pi = std::numbers::pi;
constexpr double celsius_25 = 298.15;

struct Scene {
    Contents spill{database(), celsius_25};
    Container beaker{database(), *database().find_apparatus("beaker_100"), celsius_25};

    void add(std::string_view reagent, double quantity) {
        const ReagentBottle bottle(database(), *database().find_reagent(reagent), celsius_25);
        REQUIRE(add_reagent(bottle, {beaker, spill}, quantity).ok());
    }
};

} // namespace

TEST_CASE("an empty Container shows nothing") {
    const Appearance look = appearance_of(Scene().beaker);
    CHECK(look.liquid_count == 0);
    CHECK(look.level_mL == 0.0);
    CHECK(look.solid.mass_g == 0.0);
    CHECK(look.solid.color.a == 0.0);
}

TEST_CASE("water is colourless and clear") {
    Scene scene;
    scene.add("water", 50.0);
    const Appearance look = appearance_of(scene.beaker);
    REQUIRE(look.liquid_count == 1);
    const LiquidLook &water = look.liquids[0];
    CHECK(water.phase == Phase::aqueous);
    CHECK(water.volume_mL == Approx(50.0));
    CHECK(water.top_m == Approx(0.5 / (6.25 * pi)));
    CHECK(water.color.a == 0.0);
    CHECK(water.color.r == 1.0);
    CHECK(water.cloudiness == 0.0);
    CHECK(look.liquid_volume_mL == Approx(50.0));
    CHECK(look.level_mL == Approx(50.0));
}

TEST_CASE("colour follows the Beer-Lambert law") {
    // 0.01 M permanganate absorbs 200, 2000 and 100 L/(mol cm): 2, 20 and 1 for each cm.
    Scene scene;
    scene.add("kmno4_0.01M", 1.0);
    Appearance look = appearance_of(scene.beaker);
    CHECK(look.liquids[0].absorbance_per_cm[0] == Approx(2.0));
    CHECK(look.liquids[0].absorbance_per_cm[1] == Approx(20.0));
    CHECK(look.liquids[0].absorbance_per_cm[2] == Approx(1.0));
    // 1 cm lets through 10^-2, 10^-20 and 10^-1.
    CHECK(look.liquids[0].color.a == Approx(1.0));
    CHECK(look.liquids[0].color.r == Approx(0.01));
    CHECK(look.liquids[0].color.g == Approx(0.0));
    CHECK(look.liquids[0].color.b == Approx(0.1));

    // Diluted a hundred times: 0.02, 0.2 and 0.01 for each cm. Let through: 0.954993, 0.630957
    // and 0.977237. Absorbed: 0.045007, 0.369043 and 0.022763. Opacity 0.369043, red
    // 1 - 0.045007 / 0.369043 = 0.878044, green 0, blue 0.938319.
    scene.add("water", 99.0);
    look = appearance_of(scene.beaker);
    const LiquidLook &pink = look.liquids[0];
    CHECK(pink.absorbance_per_cm[1] == Approx(0.2).epsilon(1e-6));
    CHECK(pink.color.a == Approx(0.369043).epsilon(1e-5));
    CHECK(pink.color.r == Approx(0.878044).epsilon(1e-5));
    CHECK(pink.color.g == Approx(0.0));
    CHECK(pink.color.b == Approx(0.938319).epsilon(1e-5));

    // The colour alone is enough to work out any depth: 3 cm of it absorb 0.06 of red.
    const double red_through_1cm = 1.0 - pink.color.a * (1.0 - pink.color.r);
    CHECK(std::pow(red_through_1cm, 3.0) == Approx(std::pow(10.0, -0.06)).epsilon(1e-6));
}

TEST_CASE("the faintest tint keeps its hue") {
    // One drop of 0.01 M permanganate in 150 mL absorbs 0.0067 of green for each cm, so the
    // opacity is 1 - 10^-0.006667 = 0.015233. Green is taken up most, blue least.
    Scene scene;
    scene.add("water", 149.95);
    scene.add("kmno4_0.01M", drop_mL);
    const LiquidLook look = appearance_of(scene.beaker).liquids[0];
    CHECK(look.color.a == Approx(0.015233).epsilon(1e-3));
    CHECK(look.color.g == Approx(0.0));
    CHECK(look.color.r == Approx(0.9).epsilon(0.01));
    CHECK(look.color.b == Approx(0.95).epsilon(0.01));
}

TEST_CASE("two liquid layers are listed from the bottom up") {
    Scene scene;
    scene.add("kmno4_0.01M", 40.0);
    scene.add("hexane", 20.0);
    const Appearance look = appearance_of(scene.beaker);
    REQUIRE(look.liquid_count == 2);
    CHECK(look.liquids[0].phase == Phase::aqueous);
    CHECK(look.liquids[0].top_m == Approx(0.4 / (6.25 * pi)));
    CHECK(look.liquids[1].phase == Phase::organic);
    CHECK(look.liquids[1].volume_mL == Approx(20.0));
    CHECK(look.liquids[1].top_m == Approx(0.6 / (6.25 * pi)));
    // Permanganate does not dissolve in hexane.
    CHECK(look.liquids[1].color.a == 0.0);
    CHECK(look.liquids[0].color.a > 0.99);
}

TEST_CASE("suspended solid clouds the liquid it floats in") {
    // 0.045 g of BaSO4 is 0.01 mL. In 99.99 mL of water that is 1 part in 10000 by volume. Grains
    // of 5 um cast shadows of 3 / d = 6000 cm2 for each cm3, so 1 cm scatters 1 - e^-0.6 = 0.4512.
    Scene scene;
    scene.add("water", 99.99);
    scene.add("baso4", 0.045);
    CHECK(appearance_of(scene.beaker).liquids[0].cloudiness == 0.0);
    CHECK(appearance_of(scene.beaker).solid.suspended == 0.0);

    scene.beaker.contents.suspend(1.0);
    Appearance look = appearance_of(scene.beaker);
    CHECK(look.liquids[0].cloudiness == Approx(0.451188).epsilon(1e-5));
    CHECK(look.liquids[0].top_m == Approx(1.0 / (6.25 * pi)));
    CHECK(look.solid.suspended == Approx(1.0));
    CHECK(look.solid.mass_g == Approx(0.045));
    CHECK(look.solid.volume_mL == 0.0);

    // Hexane above the water stays clear.
    scene.add("hexane", 10.0);
    look = appearance_of(scene.beaker);
    CHECK(look.liquids[0].cloudiness == Approx(0.451188).epsilon(1e-5));
    CHECK(look.liquids[1].cloudiness == 0.0);
}

TEST_CASE("coarse grains cloud a liquid less than fine ones") {
    // The fixture gives NaCl grains of 300 um, 60 times as wide as the 5 um assumed for BaSO4.
    // 0.02 g of it is also 0.01 mL: 1 - e^-0.01 = 0.00995.
    Scene scene;
    scene.add("water", 99.99);
    scene.add("nacl", 0.02);
    scene.beaker.contents.suspend(1.0);
    CHECK(appearance_of(scene.beaker).liquids[0].cloudiness == Approx(0.00995017).epsilon(1e-5));
}

TEST_CASE("a settled solid shows its bulk volume and its height") {
    // 45 g of BaSO4 is 10 mL, or 18.5185 mL with 46 % gaps.
    Scene scene;
    scene.add("baso4", 45.0);
    scene.add("water", 40.0);
    scene.beaker.contents.suspend(0.2);
    const SolidLook solid = appearance_of(scene.beaker).solid;
    CHECK(solid.mass_g == Approx(45.0));
    CHECK(solid.volume_mL == Approx(0.8 * 18.5185).epsilon(1e-5));
    CHECK(solid.top_m == Approx(0.8 * 18.5185 / 100 / (6.25 * pi)).epsilon(1e-5));
    CHECK(solid.suspended == Approx(0.2));
    CHECK(solid.color.a == 1.0);
    CHECK(solid.color.r == Approx(0.96));
    CHECK(solid.color.b == Approx(0.95));
}

TEST_CASE("mixed solids take the mean colour of their volumes") {
    // 2 g of white NaCl and 5 g of black MnO2 are 1 mL each. Half the light comes back, which is
    // 1.055 * 0.5^(1/2.4) - 0.055 = 0.735357 in sRGB.
    Scene scene;
    scene.add("nacl", 2.0);
    scene.beaker.contents.amounts()[index_of("MnO2(s)")] = 5.0 / 86.936;
    const SolidLook solid = appearance_of(scene.beaker).solid;
    CHECK(solid.color.r == Approx(0.735357).epsilon(1e-5));
    CHECK(solid.color.g == Approx(0.735357).epsilon(1e-5));
}

TEST_CASE("traces too small to see are not listed as liquids") {
    Scene scene;
    scene.beaker.contents.amounts()[index_of("H2O(l)")] = 1e-9;
    CHECK(appearance_of(scene.beaker).liquid_count == 0);
}
