#include "doctest.h"
#include "fixtures.h"

#include "chemlab/constants.h"
#include "chemlab/container.h"
#include "chemlab/contents.h"

#include <cmath>
#include <limits>
#include <numbers>

using namespace chemlab;
using doctest::Approx;
using fixtures::database;
using fixtures::index_of;

namespace {

constexpr double pi = std::numbers::pi;
constexpr double celsius_25 = 298.15;

void put(Contents &contents, std::string_view id, double mol) {
    contents.amounts()[index_of(id)] = mol;
}

Container container(std::string_view apparatus) {
    const Apparatus *found = database().find_apparatus(apparatus);
    REQUIRE(found != nullptr);
    return Container(database(), *found, celsius_25);
}

} // namespace

TEST_CASE("new Contents are empty") {
    const Contents contents(database(), 300.0);
    CHECK(contents.amounts().size() == database().slot_count());
    CHECK(contents.temperature_K() == 300.0);
    CHECK(contents.is_empty());
    CHECK(contents.liquid_volume_mL() == 0.0);
    CHECK(contents.heat_capacity_J_per_K() == 0.0);
    CHECK(contents.liquid_layers().size() == 0);
}

TEST_CASE("the volume of a dilute liquid is that of its water plus what is dissolved") {
    Contents contents(database(), celsius_25);
    // 100 g of water: 100 / 18.015 mol. At 25 C the NIST table gives 0.997043 g/mL.
    put(contents, "H2O(l)", 100.0 / 18.015);
    CHECK(contents.volume_mL(Phase::aqueous) == Approx(100.0 / 0.997043).epsilon(5e-6));
    CHECK(contents.mass_g(Phase::aqueous) == Approx(100.0));

    // 0.1 mol NaCl adds 0.1 * (-1 + 18) = 1.7 mL and 5.844 g.
    put(contents, "Na+(aq)", 0.1);
    put(contents, "Cl-(aq)", 0.1);
    CHECK(contents.volume_mL(Phase::aqueous) == Approx(100.0 / 0.997043 + 1.7).epsilon(5e-6));
    CHECK(contents.mass_g(Phase::aqueous) == Approx(105.844));

    // 0.1 mol ethanol, which mixes with water: 4.6069 g / 0.80 g/mL = 5.7586 mL.
    put(contents, "C2H5OH(l)", 0.1);
    CHECK(contents.volume_mL(Phase::aqueous) ==
          Approx(100.0 / 0.997043 + 1.7 + 5.7586).epsilon(5e-6));
}

TEST_CASE("water expands when it is heated") {
    Contents contents(database(), 277.15);
    put(contents, "H2O(l)", 100.0 / 18.015);
    CHECK(contents.liquid_volume_mL() == Approx(100.0 / 0.999972).epsilon(5e-6)); // NIST, 4 C
    contents.set_temperature_K(303.15);
    CHECK(contents.liquid_volume_mL() == Approx(100.0 / 0.995645).epsilon(5e-6)); // NIST, 30 C
}

TEST_CASE("dissolved Substances never make a volume negative") {
    // Without water, 0.1 mol of OH- alone would count as -0.4 mL.
    Contents contents(database());
    put(contents, "OH-(aq)", 0.1);
    CHECK(contents.volume_mL(Phase::aqueous) == 0.0);
    CHECK(contents.liquid_layers().size() == 0);
}

TEST_CASE("liquids that do not mix lie in the order of their densities") {
    Contents contents(database());
    put(contents, "H2O(l)", 1.0);
    CHECK(contents.liquid_layers().size() == 1);
    CHECK(contents.liquid_layers()[0] == Phase::aqueous);

    // Hexane, 0.66 g/mL, floats on water.
    put(contents, "C6H14(l)", 0.1);
    REQUIRE(contents.liquid_layers().size() == 2);
    CHECK(contents.liquid_layers()[0] == Phase::aqueous);
    CHECK(contents.liquid_layers()[1] == Phase::organic);

    // Dichloromethane, 1.33 g/mL, sinks.
    put(contents, "C6H14(l)", 0.0);
    put(contents, "CH2Cl2(l)", 0.1);
    REQUIRE(contents.liquid_layers().size() == 2);
    CHECK(contents.liquid_layers()[0] == Phase::organic);
    CHECK(contents.liquid_layers()[1] == Phase::aqueous);

    // Together they mix: 1 mL of dichloromethane with 4 mL of hexane is
    // (1.33 + 4 * 0.66) / 5 = 0.794 g/mL and floats again.
    put(contents, "CH2Cl2(l)", 1.33 / 84.93);  // 12.011 + 2 * 1.008 + 2 * 35.45 = 84.927
    put(contents, "C6H14(l)", 2.64 / 86.178);  // 6 * 12.011 + 14 * 1.008 = 86.178
    CHECK(contents.volume_mL(Phase::organic) == Approx(5.0).epsilon(1e-4));
    CHECK(contents.mass_g(Phase::organic) == Approx(3.97).epsilon(1e-4));
    CHECK(contents.liquid_layers()[1] == Phase::organic);

    // Without water the organic liquid is the only one.
    put(contents, "H2O(l)", 0.0);
    REQUIRE(contents.liquid_layers().size() == 1);
    CHECK(contents.liquid_layers()[0] == Phase::organic);
}

TEST_CASE("heat capacity adds up over all Phases") {
    Contents contents(database());
    put(contents, "H2O(l)", 10.0);  // 750 J/K
    put(contents, "Na+(aq)", 1.0);  //  45
    put(contents, "Cl-(aq)", 1.0);  // -135
    put(contents, "BaSO4(s)", 0.5); //  51
    put(contents, "O2(g)", 0.01);   //   0.29
    CHECK(contents.heat_capacity_J_per_K() == Approx(711.29));
    // A suspended solid counts like a settled one.
    contents.amounts()[database().suspended_slot(index_of("BaSO4(s)"))] = 0.5;
    CHECK(contents.heat_capacity_J_per_K() == Approx(762.29));
}

TEST_CASE("a very strong solution still takes up heat") {
    // The heat capacities of ions hold for dilute solutions. In 1 mol of water with 5 mol of
    // NaCl they would add up to 75 + 5 * (45 - 135) = -375 J/K, and heating it would cool it.
    Contents contents(database(), 300.0);
    put(contents, "H2O(l)", 1.0);
    put(contents, "Na+(aq)", 5.0);
    put(contents, "Cl-(aq)", 5.0);
    // Never less than half of what the parts with a positive value take up: (75 + 225) / 2.
    CHECK(contents.heat_capacity_J_per_K() == Approx(150.0));
    contents.set_enthalpy_J(contents.enthalpy_J() + 300.0);
    CHECK(contents.temperature_K() == Approx(302.0));
}

TEST_CASE("enthalpy counts formation at 25 C and warming from there") {
    Contents contents(database(), celsius_25 + 10.0);
    put(contents, "H2O(l)", 2.0);
    // 2 * (-286000 J + 75 J/K * 10 K) = -570500 J.
    CHECK(contents.enthalpy_J() == Approx(-570500.0));
    contents.set_enthalpy_J(-570500.0 + 300.0);
    CHECK(contents.temperature_K() == Approx(celsius_25 + 12.0));
}

TEST_CASE("setting the enthalpy after a reaction gives the heat of the reaction") {
    // 0.05 mol H+ and OH- meet in 100 g of water at 25 C. In the fixture the neutralization
    // gives off 56 kJ/mol, so 2800 J. What is left is (100 / 18.015 + 0.05) mol of water with
    // 0.05 mol each of Na+ and Cl-: 416.32 + 3.75 + 2.25 - 6.75 = 415.57 J/K, a rise of 6.738 K.
    Contents contents(database(), celsius_25);
    put(contents, "H2O(l)", 100.0 / 18.015);
    for (const char *ion : {"H+(aq)", "OH-(aq)", "Na+(aq)", "Cl-(aq)"}) {
        put(contents, ion, 0.05);
    }
    const double before = contents.enthalpy_J();
    put(contents, "H+(aq)", 0.0);
    put(contents, "OH-(aq)", 0.0);
    put(contents, "H2O(l)", 100.0 / 18.015 + 0.05);
    contents.set_enthalpy_J(before);
    CHECK(contents.temperature_K() == Approx(celsius_25 + 6.738).epsilon(1e-5));
    CHECK(contents.enthalpy_J() == Approx(before).epsilon(1e-14));
}

TEST_CASE("Contents without any heat capacity keep their temperature") {
    Contents contents(database(), 310.0);
    contents.set_enthalpy_J(1000.0);
    CHECK(contents.temperature_K() == 310.0);
}

TEST_CASE("Elements and charge are counted over all Phases") {
    Contents contents(database());
    put(contents, "H2O(l)", 2.0);
    put(contents, "SO4-2(aq)", 0.5);
    put(contents, "Na+(aq)", 0.7);
    put(contents, "BaSO4(s)", 0.1);
    put(contents, "O2(g)", 0.25);
    std::vector<double> totals(database().elements().size(), 0.0);
    contents.add_elements_to(totals);
    CHECK(totals[3] == Approx(2.0 + 2.0 + 0.4 + 0.5)); // O
    CHECK(totals[0] == Approx(4.0));                   // H
    CHECK(totals[5] == Approx(0.6));                   // S
    CHECK(contents.charge_mol() == Approx(-0.3));
    CHECK(contents.amount(index_of("BaSO4(s)")) == Approx(0.1));
    contents.amounts()[database().suspended_slot(index_of("BaSO4(s)"))] = 0.2;
    CHECK(contents.amount(index_of("BaSO4(s)")) == Approx(0.3));
}

TEST_CASE("solid is stirred up into the liquid and settles again") {
    Contents contents(database());
    put(contents, "BaSO4(s)", 1.0);
    contents.suspend(0.5);
    // There is nothing for it to float in.
    CHECK(contents.amounts(Phase::suspended)[0] == 0.0);

    put(contents, "H2O(l)", 5.0);
    contents.suspend(0.75);
    CHECK(contents.amounts(Phase::settled)[0] == Approx(0.25));
    CHECK(contents.amounts(Phase::suspended)[0] == Approx(0.75));
    contents.settle(0.5);
    CHECK(contents.amounts(Phase::settled)[0] == Approx(0.625));
    contents.settle(1.0);
    CHECK(contents.amounts(Phase::settled)[0] == 1.0);
    CHECK(contents.amounts(Phase::suspended)[0] == 0.0);
}

TEST_CASE("the surface stands where the inner profile holds liquid and solid together") {
    // 100 mL beaker of the fixture: r = 2.5 cm, 6.25 pi = 19.635 mL for each cm.
    Container beaker = container("beaker_100");
    put(beaker.contents, "H2O(l)", 50.0 * 0.997043 / 18.015); // 50 mL
    CHECK(beaker.level_mL() == Approx(50.0).epsilon(1e-5));
    CHECK(beaker.surface_height_m() == Approx(0.5 / (6.25 * pi)).epsilon(1e-5)); // 2.546 cm

    // 45 g of BaSO4 is 10 mL of solid. Dropped into the water it raises the surface by 10 mL,
    // which is how a student measures the density of a solid.
    put(beaker.contents, "BaSO4(s)", 45.0 / 233.386);
    CHECK(beaker.level_mL() == Approx(60.0).epsilon(1e-5));
    beaker.contents.suspend(1.0);
    CHECK(beaker.level_mL() == Approx(60.0).epsilon(1e-5));
}

TEST_CASE("a settled solid has gaps between its grains, and liquid fills them first") {
    // 46 % of a bed of fine grains is gaps, so 10 mL of BaSO4 takes up 10 / 0.54 = 18.52 mL,
    // of which 8.52 mL is gaps.
    Container beaker = container("beaker_100");
    put(beaker.contents, "BaSO4(s)", 45.0 / 233.386);
    CHECK(beaker.settled_bulk_mL() == Approx(18.5185).epsilon(1e-5));
    CHECK(beaker.level_mL() == Approx(18.5185).epsilon(1e-5));
    CHECK(beaker.held_by_solid_mL() == 0.0);

    // 4 mL of water soaks in: the surface of the bed does not move.
    put(beaker.contents, "H2O(l)", 4.0 * 0.997043 / 18.015);
    CHECK(beaker.level_mL() == Approx(18.5185).epsilon(1e-5));
    CHECK(beaker.held_by_solid_mL() == Approx(4.0).epsilon(1e-5));
    // The water stands 4 / 0.46 = 8.70 mL high between the grains.
    CHECK(beaker.fluid_top_m(4.0) == Approx(8.6957 / 100 / (6.25 * pi)).epsilon(1e-4));

    // 30 mL covers it: 10 mL of solid + 30 mL of water.
    put(beaker.contents, "H2O(l)", 30.0 * 0.997043 / 18.015);
    CHECK(beaker.level_mL() == Approx(40.0).epsilon(1e-5));
    CHECK(beaker.held_by_solid_mL() == Approx(8.5185).epsilon(1e-5));
    CHECK(beaker.fluid_top_m(30.0) == Approx(40.0 / 100 / (6.25 * pi)).epsilon(1e-5));
}

TEST_CASE("the headspace is what is left up to the rim, and follows the ideal gas law") {
    Container beaker = container("beaker_100"); // 50 pi = 157.08 mL to the rim
    CHECK(beaker.headspace_mL() == Approx(50 * pi));
    CHECK(beaker.headspace_pressure_kPa() == 0.0);
    put(beaker.contents, "H2O(l)", 57.08 * 0.997043 / 18.015);
    CHECK(beaker.headspace_mL() == Approx(100.0).epsilon(1e-5));
    // p = nRT/V = 0.004 mol * 8.314463 J/(mol K) * 298.15 K / 1e-4 m3 = 99.158 kPa.
    put(beaker.contents, "O2(g)", 0.003);
    put(beaker.contents, "H2(g)", 0.001);
    CHECK(beaker.headspace_pressure_kPa() == Approx(99.158).epsilon(2e-5));
}

TEST_CASE("a Container that is full to the rim has no headspace") {
    Container beaker = container("beaker_100");
    put(beaker.contents, "H2O(l)", 200.0 * 0.997043 / 18.015);
    CHECK(beaker.headspace_mL() == 0.0);
    CHECK(beaker.headspace_pressure_kPa() == 0.0);
    put(beaker.contents, "O2(g)", 0.001);
    CHECK(beaker.headspace_pressure_kPa() == std::numeric_limits<double>::infinity());
}
