// Gases: the headspace, pressure behind a stopper, collection over water, the air of the room.

#include "doctest.h"
#include "lab_bench.h"

#include <cmath>
#include <string>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::celsius;
using lab::mol;

namespace {

constexpr double R = gas_constant_J_per_mol_K;
// Vapour pressure of water at 25 C, OpenStax Chemistry 2e, appendix E: 23.8 torr.
constexpr double damp_kPa = 23.8 * 101.325 / 760.0;

double gas_mol(const ActiveContainer &active) {
    double sum = 0.0;
    for (const double amount : active.container().contents.amounts(Phase::gas)) {
        sum += amount;
    }
    return sum;
}

SubstanceIndex gas(const char *id) { return real::index_of(id); }

} // namespace

TEST_CASE("an empty Container is full of ordinary air and rests") {
    Bench bench;
    ActiveContainer &flask = bench.add("flask_250");
    const double volume = flask.container().profile().brim_mL();
    CHECK(gas_mol(flask) == Approx(101.325 * volume / 1000.0 / (R * 298.15)).epsilon(1e-9));
    CHECK(mol(flask, "O2(g)") / gas_mol(flask) == Approx(0.206).epsilon(0.01)); // 50 % humid
    // Air has no weight on a balance, because the flask was full of it when it was tared.
    CHECK(flask.weighable_mass_g() ==
          Approx(flask.container().apparatus().mass_g).epsilon(1e-9));
    bench.processes.advance(1.0);
    CHECK(flask.at_rest());
}

TEST_CASE("a stoppered flask builds up pressure") {
    // 0.1 g of CaCO3 = 0.999 mmol gives as much CO2 in 25 mL of 1 M acid. The headspace is
    // what is left up to the brim. Some CO2 dissolves by Henry's law, 0.034 mol/(kg atm).
    Bench bench;
    ActiveContainer &flask = bench.add("flask_125");
    bench.give(flask, "hcl_1m", 25.0);
    bench.give(flask, "caco3", 0.1);
    flask.set_stopper(true);
    flask.set_stirring(1.0);
    bench.processes.advance(7200.0);
    const double room_mL = flask.container().headspace_mL();
    const double n = 0.1 / 100.09;
    const double per_kPa = room_mL / 1000.0 / (R * 298.15) + 0.025 * 0.034 / 101.325;
    // The air shut in stays, but it was half dry and now is damp: + 1.58 kPa.
    const double expected = 101.325 + n / per_kPa + 0.5 * damp_kPa;
    CHECK(flask.state().pressure_kPa == Approx(expected).epsilon(0.005));
    CHECK(flask.at_rest());
    // Out comes the stopper, and the excess with it.
    flask.set_stopper(false);
    bench.processes.advance(0.2);
    CHECK(flask.container().headspace_pressure_kPa() == Approx(101.325).epsilon(1e-6));
    CHECK(bench.processes.room().released_mol(gas("CO2(g)")) > 1e-5);
}

TEST_CASE("dissolved gas and headspace end in balance by Henry's law") {
    Bench bench;
    ActiveContainer &flask = bench.add("flask_125");
    bench.give(flask, "nh3_1m", 60.0);
    flask.set_stopper(true);
    flask.set_stirring(1.0);
    bench.processes.advance(3600.0);
    const double above_kPa = mol(flask, "NH3(g)") / gas_mol(flask) * flask.state().pressure_kPa;
    CHECK(above_kPa ==
          Approx(flask.speciation().gas_pressure_kPa(gas("NH3(g)"))).epsilon(1e-3));
    // About 60 mol/(kg atm), so 1 mol/kg has 1.7 kPa above it.
    CHECK(above_kPa == Approx(1.7).epsilon(0.1));
}

TEST_CASE("magnesium in acid, and the hydrogen collected over water") {
    Bench bench;
    ActiveContainer &flask = bench.add("flask_125");
    ActiveContainer &tube = bench.add("gas_tube_50");
    ActiveContainer &trough = bench.add("water_trough");
    bench.give(trough, "water", 3000.0);
    bench.give(tube, "water", tube.container().profile().brim_mL());
    bench.processes.invert(tube, &trough);
    bench.processes.advance(1.0);
    CHECK(tube.gas_volume_mL() < 0.05);
    CHECK(tube.is_inverted());

    bench.give(flask, "hcl_1m", 50.0);
    bench.processes.advance(60.0); // the headspace becomes damp
    bench.give(flask, "mg_ribbon", 0.0400);
    bench.processes.connect_gas(flask, &tube);
    flask.set_stirring(1.0);
    bench.processes.advance(1200.0);
    CHECK(mol(flask, "Mg(s)") == 0.0);
    // Mg + 2 H+ -> Mg+2 + H2: 0.0400 / 24.305 = 1.646 mmol. The acid keeps some: 50 mL take up
    // to 0.039 mmol at 1 atm of H2 (0.78 mmol/L).
    // Levels made equal, so that the gas is at the pressure of the room and holds 3.17 kPa of
    // water vapour: V = n R T / (101.325 - 3.17) = 41.6 mL for all of it, 1.0 mL less for what
    // stays dissolved at most. The air in the flask, 90 mL, pushes some more over as it gets
    // fully damp (up to 1.2 mL) and stays a little warmer than the room (0.3 mL for each K).
    for (int i = 0; i < 5; ++i) {
        const InnerProfile &profile = tube.container().profile();
        bench.processes.invert(tube, &trough,
                               profile.height_m() - profile.height_of_m(tube.gas_volume_mL()));
        bench.processes.advance(120.0);
    }
    CHECK(tube.state().pressure_kPa == Approx(101.325).epsilon(1e-3));
    const double all_mL = 1.646e-3 * R * 298.15 / (101.325 - damp_kPa) * 1000.0;
    CHECK(tube.gas_volume_mL() < all_mL + 1.5);
    CHECK(tube.gas_volume_mL() > all_mL - 1.6);
    CHECK(mol(tube, "H2O(g)") / gas_mol(tube) * 101.325 == Approx(damp_kPa).epsilon(0.03));
    // All the hydrogen is somewhere.
    double hydrogen = bench.processes.room().released_mol(gas("H2(g)"));
    for (const ActiveContainer *active : bench.all) {
        hydrogen += mol(*active, "H2(g)") + mol(*active, "H2(aq)");
    }
    CHECK(hydrogen == Approx(1.6458e-3).epsilon(1e-4));
    // With a column of water left in the tube the pressure is lower and the gas takes more room.
    const double level = tube.gas_volume_mL();
    bench.processes.invert(tube, &trough, 0.02);
    bench.processes.advance(10.0);
    CHECK(tube.gas_volume_mL() > level);
    CHECK(tube.state().pressure_kPa < 101.3);
}

TEST_CASE("hydrogen in a test tube burns with a pop, air alone does not") {
    Bench bench;
    ActiveContainer &tube = bench.add("test_tube");
    CHECK(tube.apply_flame() == Ignition::nothing);
    bench.give(tube, "hcl_1m", 5.0);
    bench.give(tube, "mg_ribbon", 0.01);
    bench.processes.advance(20.0);
    const double before = mol(tube, "H2(g)");
    REQUIRE(before / gas_mol(tube) > 0.04);
    REQUIRE(before / gas_mol(tube) < 0.75);
    CHECK(tube.apply_flame() == Ignition::flash);
    CHECK(mol(tube, "H2(g)") < 0.5 * before);
}

TEST_CASE("gases in the room are followed by amount and place") {
    Bench bench;
    ActiveContainer &open = bench.add("beaker_250");
    ActiveContainer &hood = bench.add("beaker_250");
    open.set_position({0.0, 1.0, 0.0}, false);
    hood.set_position({5.0, 1.0, 0.0}, true);
    for (ActiveContainer *beaker : {&open, &hood}) {
        bench.give(*beaker, "nh3_conc", 100.0);
    }
    bench.processes.advance(60.0);
    RoomAir &room = bench.processes.room();
    const SubstanceIndex ammonia = gas("NH3(g)");
    const double near = room.concentration_ppm(ammonia, {0.0, 1.0, 0.0});
    const double at_hood = room.concentration_ppm(ammonia, {5.0, 1.0, 0.0});
    CHECK(near > 5.0);
    CHECK(room.concentration_ppm(ammonia, {-3.0, 1.0, 0.0}) < 0.1 * near);
    CHECK(at_hood < 0.1 * near);
    CHECK(room.extracted_mol(ammonia) > 0.4 * room.released_mol(ammonia));
    // Within the ball of 2 m3 the open beaker's cloud makes n / (P V / R T) of the air.
    // 101325 Pa * 2 m3 / (R * 298.15 K) = 81.75 mol of air.
    CHECK(near * 1e-6 * 81.75 == Approx(room.airborne_mol(ammonia)).epsilon(0.05));
    // Take the beakers away and the air clears with a time constant of 300 s.
    bench.processes.remove(open);
    bench.processes.remove(hood);
    bench.all.clear();
    const double full = room.airborne_mol(ammonia);
    bench.processes.advance(300.0);
    CHECK(room.airborne_mol(ammonia) == Approx(full * std::exp(-1.0)).epsilon(1e-6));
}

TEST_CASE("concentrated sulfuric acid draws water from the air, and dry solids do not") {
    // Its first drop of water must not have to come from a bottle. The table of page 304 of [ICT] that
    // the water over the acid was fitted to gives 43 % acid at a relative humidity of 50 %, so 5 mL, 9.17 g,
    // end at 21 g. Under hexane, which floats on it, no air reaches it. Chalk hardly
    // notices the first of that water: 10 minutes bring in some 0.04 g for 37 g of acid.
    Bench bench;
    ActiveContainer &open = bench.add("beaker_250");
    ActiveContainer &wetted = bench.add("beaker_250");
    ActiveContainer &covered = bench.add("beaker_250");
    ActiveContainer &closed = bench.add("beaker_250");
    for (ActiveContainer *beaker : {&open, &wetted, &covered, &closed}) {
        bench.give(*beaker, "h2so4_conc", 5.0);
    }
    bench.give(wetted, "water", 0.01);
    bench.give(covered, "hexane", 60.0);
    closed.set_stopper(true);
    const double before = open.weighable_mass_g(), before_wetted = wetted.weighable_mass_g();
    bench.processes.advance(3600.0);
    CHECK(mol(covered, "H2O(l)") == 0.0);
    CHECK(mol(covered, "C6H14(l)") > 0.0);
    // The air in the closed one had no more than 1.58 kPa of water, 0.64 mol/m3.
    CHECK(mol(closed, "H2O(l)") < 0.65e-6 * closed.container().headspace_mL());
    bench.processes.advance(86400.0 - 3600.0);
    CHECK(open.weighable_mass_g() - before > 0.1);
    CHECK(open.weighable_mass_g() - before ==
          Approx(wetted.weighable_mass_g() - before_wetted).epsilon(0.02));
    CHECK(open.state().unsolved == 0);
    for (ActiveContainer *other : {&wetted, &covered, &closed}) {
        bench.processes.remove(*other);
    }
    bench.processes.advance(9.0 * 86400.0);
    CHECK(9.17 / (9.17 + open.weighable_mass_g() - before) == Approx(0.43).epsilon(0.05));
    ActiveContainer &chalk = bench.add("beaker_100");
    bench.give(chalk, "h2so4_conc", 20.0);
    bench.processes.advance(10.0);
    CHECK(mol(chalk, "H2O(l)") > 0.0);
    bench.give(chalk, "caco3", 2.0);
    bench.processes.advance(600.0);
    CHECK(mol(chalk, "CaCO3(s)") > 0.95 * 2.0 / 100.09);
    bench.processes.remove(open);
    bench.processes.remove(chalk);
    for (const char *dry : {"cacl2", "naoh_solid", "na2so4", "nacl"}) {
        CAPTURE(std::string(dry));
        ActiveContainer &dish = bench.add("beaker_100");
        bench.give(dish, dry, 5.0);
        const double mass_g = dish.weighable_mass_g();
        bench.processes.advance(86400.0);
        CHECK(dish.weighable_mass_g() == Approx(mass_g).epsilon(1e-9));
    }
}
