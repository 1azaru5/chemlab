// Every action of the Lab and every way in which it can be refused.

#include "doctest.h"
#include "lab_session.h"

#include <cmath>
#include <limits>

using namespace chemlab;
using doctest::Approx;
using session::Bench;
using session::refused;

namespace {

constexpr double not_a_number = std::numeric_limits<double>::quiet_NaN();
constexpr double inf = std::numeric_limits<double>::infinity();

} // namespace

TEST_CASE("nothing works before there is data and a Session") {
    Lab lab;
    refused(lab.start_session({}), "data");
    CHECK(lab.place("beaker_250") == 0);
    refused(lab.pour(1, 2, 5.0), "Start a Session");
    lab.advance(1.0);
    CHECK(lab.clock() == 0.0);
    CHECK(lab.elements().empty());
    CHECK(lab.state(1).fields().empty());
    const std::vector<DataFile> broken{{"sources.json", "{"}};
    CHECK(lab.load_data(broken).find("sources.json") != std::string::npos);
    REQUIRE(lab.load_data(real::files()) == "");
    refused(lab.start_session({.ambient_C = 80.0}), "room");
    refused(lab.start_session({.ambient_C = not_a_number}), "room");
    refused(lab.start_session({.pressure_kPa = 0.0}), "pressure");
    CHECK(lab.start_session({}).ok);
}

TEST_CASE("invalid ids are refused by every action") {
    Bench bench;
    Lab &lab = bench.lab;
    const int beaker = bench.with("beaker_250", {{"water", 50.0}});
    CHECK(lab.place("bucket") == 0);
    for (const int bad : {0, -1, 99}) {
        for (const ActionResult &result :
             {lab.remove(bad), lab.set_position(bad, {}, false), lab.add_reagent(bad, "water", 1.0),
              lab.pour(bad, beaker, 1.0), lab.transfer_solid(bad, beaker, 1.0), lab.stir(bad, 1.0),
              lab.set_stopper(bad, true), lab.set_flow(bad, beaker, 1.0),
              lab.release_drop(bad, beaker), lab.draw_up(bad, beaker, 1.0),
              lab.dispense(bad, beaker, 1.0), lab.fit_filter_paper(bad, beaker),
              lab.set_drain(bad, beaker), lab.connect_gas(bad, beaker), lab.drop(bad, 1.0),
              lab.set_heat(bad, true, 1.0), lab.set_oven(bad, 100.0), lab.place_on(bad, beaker),
              lab.apply_flame(bad), lab.insert_probe(bad, beaker), lab.tare(bad),
              lab.calibrate(bad, 7.0), lab.read(bad)}) {
            refused(result, "not in the lab");
        }
        CHECK(lab.state(bad).fields().empty());
        CHECK(lab.revision(bad) == 0);
        if (bad != 0) {
            refused(lab.pour(beaker, bad, 1.0), "not in the lab");
            refused(lab.place_on(beaker, bad), "not in the lab");
        }
    }
    CHECK(bench.volume_mL(beaker) == Approx(50.0).epsilon(1e-3));
}

TEST_CASE("Reagents") {
    Bench bench;
    Lab &lab = bench.lab;
    const int beaker = bench.place("beaker_100");
    CHECK(Bench::done(lab.add_reagent(beaker, "hcl_1m", 20.0)).number("added") == Approx(20.0));
    CHECK(bench.mol(beaker, "Cl-(aq)") == Approx(0.020)); // 20 mL of 1 mol/L
    refused(lab.add_reagent(beaker, "coffee", 1.0), "shelf");
    for (const double bad : {0.0, -1.0, not_a_number, inf}) {
        refused(lab.add_reagent(beaker, "water", bad), "above zero");
    }
    refused(lab.add_reagent(bench.place("hot_plate"), "water", 1.0), "Nothing can be put");
    refused(lab.add_reagent(bench.place("pipette_10"), "water", 1.0), "drawing up");
    refused(lab.add_reagent(bench.place("burette_50"), "nacl", 1.0), "block");
    const int flask = bench.place("flask_125");
    Bench::done(lab.set_stopper(flask, true));
    refused(lab.add_reagent(flask, "water", 1.0), "stopper");

    lab.take_events();
    const ActionResult over = Bench::done(lab.add_reagent(beaker, "water", 200.0));
    // Up to the rim it holds more than 100 mL and less than 200.
    CHECK(over.number("overflow_mL") > 50.0);
    CHECK(session::count(lab.take_events(), "overflow") == 1);
}

TEST_CASE("the strength of a solution to be standardized is hidden and comes from the seed") {
    const auto strength = [](std::uint64_t seed) {
        Bench bench(seed);
        // 100 mL of a solution labelled 0.1 mol/L.
        const int beaker = bench.with("beaker_250", {{"naoh_0_1m", 100.0}});
        return bench.mol(beaker, "Na+(aq)") / 0.010;
    };
    const double first = strength(1);
    CHECK(first == strength(1));
    CHECK(first != Approx(strength(2)));
    for (std::uint64_t seed = 1; seed < 8; ++seed) {
        CHECK(std::abs(strength(seed) - 1.0) <= 0.05); // concentration_spread
    }
    Bench bench;
    for (const Value &one : bench.lab.reagents()) {
        CHECK(std::get<Record>(one.is).find("concentration_spread") == nullptr);
    }
}

TEST_CASE("pouring, also away") {
    Bench bench;
    Lab &lab = bench.lab;
    const int from = bench.with("beaker_250", {{"water", 100.0}});
    const int to = bench.place("flask_250");
    CHECK(Bench::done(lab.pour(from, to, 40.0)).number("poured_mL") == Approx(40.0));
    CHECK(bench.volume_mL(to) == Approx(40.0).epsilon(1e-3));
    Bench::done(lab.pour(from, 0, 30.0));
    CHECK(lab.waste()->liquid_volume_mL() == Approx(30.0).epsilon(1e-3));
    // More than there is gives all but the film.
    CHECK(Bench::done(lab.pour(from, to, 500.0)).number("poured_mL") < 30.0);
    refused(lab.pour(from, to, 5.0), "film");
    refused(lab.pour(to, to, 5.0), "same");
    refused(lab.pour(to, from, 0.0), "above zero");
    refused(lab.pour(to, from, not_a_number), "above zero");
    refused(lab.pour(bench.place("beaker_100"), to, 5.0), "no liquid");
    refused(lab.pour(to, bench.place("pipette_25"), 5.0), "drawing up");
    Bench::done(lab.set_stopper(to, true));
    refused(lab.pour(to, from, 5.0), "stopper");
}

TEST_CASE("solids") {
    Bench bench;
    Lab &lab = bench.lab;
    const int boat = bench.with("weighing_boat", {{"nacl", 5.0}});
    const int beaker = bench.place("beaker_100");
    CHECK(Bench::done(lab.transfer_solid(boat, beaker, 2.0)).number("moved_g") == Approx(2.0));
    CHECK(bench.mol(beaker, "NaCl(s)") == Approx(2.0 / 58.44).epsilon(1e-3));
    Bench::done(lab.transfer_solid(boat, 0, 1.0));
    CHECK(bench.mol(boat, "NaCl(s)") == Approx(2.0 / 58.44).epsilon(1e-3));
    refused(lab.transfer_solid(boat, beaker, -1.0), "above zero");
    refused(lab.transfer_solid(bench.place("beaker_250"), boat, 1.0), "no solid");
    refused(lab.transfer_solid(boat, bench.place("burette_50"), 1.0), "block");
    refused(lab.transfer_solid(lab.place("burette_50"), boat, 1.0), "spatula");
}

TEST_CASE("stirring and stoppers") {
    Bench bench;
    Lab &lab = bench.lab;
    const int beaker = bench.with("beaker_250", {{"water", 100.0}});
    Bench::done(lab.stir(beaker, 0.5));
    CHECK(lab.find(beaker)->container->stirring() == 0.5);
    for (const double bad : {-0.1, 1.1, not_a_number}) {
        refused(lab.stir(beaker, bad), "between 0 and 1");
    }
    refused(lab.stir(bench.place("pipette_10"), 0.5), "no room");
    refused(lab.set_stopper(beaker, true), "No stopper fits");
    const int flask = bench.place("flask_125");
    const int probe = bench.place("thermometer");
    Bench::done(lab.insert_probe(probe, flask));
    refused(lab.set_stopper(flask, true), "thermometer");
    Bench::done(lab.insert_probe(probe, 0));
    Bench::done(lab.set_stopper(flask, true));
    CHECK(lab.state(flask).flag("stoppered"));
    refused(lab.insert_probe(probe, flask), "stopper");
    Bench::done(lab.set_stopper(flask, false));
    CHECK_FALSE(lab.state(flask).flag("stoppered"));
}

TEST_CASE("no stopper goes on while something runs into the Container") {
    Bench bench;
    Lab &lab = bench.lab;
    const int flask = bench.with("flask_250", {{"water", 50.0}});
    const int burette = bench.with("burette_50", {{"water", 50.0}});
    Bench::done(lab.set_flow(burette, flask, 0.1));
    CHECK_FALSE(lab.set_stopper(flask, true).ok);
    Bench::done(lab.set_flow(burette, 0, 0.0));
    Bench::done(lab.set_stopper(flask, true));
    Bench::done(lab.set_stopper(flask, false));
    const int funnel = bench.place("filter_funnel");
    Bench::done(lab.set_drain(funnel, flask));
    const ActionResult refused = lab.set_stopper(flask, true);
    CHECK_FALSE(refused.ok);
    CHECK_FALSE(refused.message.empty());
    Bench::done(lab.set_drain(funnel, 0));
    Bench::done(lab.set_stopper(flask, true));
}

TEST_CASE("a burette runs at the speed of its stopcock and gives single drops") {
    Bench bench;
    Lab &lab = bench.lab;
    const int burette = bench.with("burette_50", {{"water", 50.0}});
    const int flask = bench.place("flask_125");
    Bench::done(lab.set_flow(burette, flask, 0.2));
    bench.wait(10.0); // 0.2 mL/s for 10 s
    CHECK(lab.state(burette).number("flow_mL_per_s") == Approx(0.2).epsilon(1e-3));
    Bench::done(lab.set_flow(burette, 0, 0.0));
    CHECK(bench.volume_mL(flask) == Approx(2.0).epsilon(1e-3));
    bench.wait(5.0);
    CHECK(bench.volume_mL(flask) == Approx(2.0).epsilon(5e-3));
    CHECK(Bench::done(lab.release_drop(burette, flask)).number("released_mL") == Approx(0.05));
    Bench::done(lab.release_drop(burette, 0));
    CHECK(bench.volume_mL(burette) == Approx(50.0 - 2.0 - 0.10).epsilon(1e-3));
    // Wide open it empties at 0.45 mL/s, whatever the hand asks for.
    CHECK(lab.set_flow(burette, flask, 100.0).number("flow_mL_per_s") == Approx(0.45));
    Bench::done(lab.remove(flask));
    bench.wait(1.0);
    CHECK(lab.find(burette)->flows_into == 0);
    refused(lab.set_flow(burette, 0, 0.1), "under the burette");
    refused(lab.set_flow(burette, burette, 0.1), "same");
    refused(lab.set_flow(burette, burette, -0.1), "below zero");
    refused(lab.set_flow(burette, burette, not_a_number), "below zero");
    const int beaker = bench.place("beaker_100");
    refused(lab.set_flow(beaker, burette, 0.1), "stopcock");
    refused(lab.release_drop(beaker, burette), "stopcock");
    refused(lab.release_drop(bench.place("burette_50"), beaker), "no liquid");
    const int closed = bench.place("flask_125");
    Bench::done(lab.set_stopper(closed, true));
    refused(lab.set_flow(burette, closed, 0.1), "stopper");
}

TEST_CASE("a pipette delivers what it has drawn up") {
    Bench bench;
    Lab &lab = bench.lab;
    const int beaker = bench.with("beaker_100", {{"hcl_1m", 50.0}});
    const int pipette = bench.place("pipette_25");
    const int flask = bench.place("flask_125");
    CHECK(Bench::done(lab.draw_up(pipette, beaker, 25.0)).number("drawn_mL") == Approx(25.0));
    CHECK(Bench::done(lab.dispense(pipette, flask, 25.0)).number("dispensed_mL") == Approx(25.0));
    CHECK(bench.mol(flask, "Cl-(aq)") == Approx(0.025)); // no film stays behind
    refused(lab.dispense(pipette, flask, 1.0), "no liquid");
    Bench::done(lab.draw_up(pipette, beaker, 1000.0));
    CHECK(bench.volume_mL(pipette) < 28.0); // up to its upper end
    Bench::done(lab.dispense(pipette, 0, 100.0));
    refused(lab.draw_up(pipette, beaker, 0.0), "above zero");
    refused(lab.draw_up(pipette, beaker, not_a_number), "above zero");
    refused(lab.draw_up(beaker, flask, 1.0), "Only a pipette");
    refused(lab.dispense(beaker, flask, 1.0), "not a pipette");
    refused(lab.draw_up(pipette, pipette, 1.0), "does not reach");
    refused(lab.pour(pipette, flask, 1.0), "run out");
}

TEST_CASE("a funnel with paper keeps the solid back") {
    Bench bench;
    Lab &lab = bench.lab;
    const int funnel = bench.place("filter_funnel");
    const int paper = bench.place("filter_paper");
    const int below = bench.place("beaker_250");
    const int cup = bench.with("beaker_100", {{"caco3", 1.0}, {"water", 25.0}});
    Bench::done(lab.stir(cup, 1.0));
    bench.wait(5.0);
    refused(lab.pour(cup, funnel, 25.0), "under the funnel");
    refused(lab.add_reagent(paper, "water", 1.0), "into a funnel");
    Bench::done(lab.set_drain(funnel, below));
    refused(lab.transfer_solid(cup, paper, not_a_number), "above zero");
    refused(lab.fit_filter_paper(cup, funnel), "not a filter paper");
    refused(lab.fit_filter_paper(paper, below), "goes into a funnel");
    Bench::done(lab.fit_filter_paper(paper, funnel));
    refused(lab.fit_filter_paper(bench.place("filter_paper"), funnel), "already");
    Bench::done(lab.pour(cup, funnel, 25.0));
    bench.wait(600.0);
    CHECK(bench.mol(paper, "CaCO3(s)") > 0.8 / 100.09);
    CHECK(bench.mol(below, "CaCO3(s)") == Approx(0.0));
    CHECK(bench.volume_mL(below) > 15.0);
    refused(lab.pour(paper, below, 1.0), "by itself");
    refused(lab.set_drain(below, funnel), "Only a funnel");
    refused(lab.set_drain(funnel, funnel), "does not fit on");
    // The paper comes out and can stand anywhere, such as in the oven.
    const int oven = bench.place("drying_oven");
    Bench::done(lab.place_on(paper, oven));
    CHECK(lab.find(funnel)->paper == 0);
    Bench::done(lab.set_drain(funnel, 0));
    refused(lab.add_reagent(funnel, "nacl", 1.0), "filter paper");
    // Without paper everything runs straight through.
    Bench::done(lab.set_drain(funnel, below));
    const double before = bench.volume_mL(below);
    Bench::done(lab.add_reagent(funnel, "water", 10.0));
    CHECK(bench.volume_mL(below) == Approx(before + 10.0).epsilon(1e-3));
}

TEST_CASE("hydrogen collects in the inverted tube") {
    Bench bench;
    Lab &lab = bench.lab;
    const int trough = bench.place("water_trough");
    const int tube = bench.with("gas_tube_50", {{"water", 60.0}}); // brim full
    const int flask = bench.with("flask_125", {{"hcl_1m", 50.0}});
    refused(lab.connect_gas(flask, tube), "upside down");
    refused(lab.connect_gas(flask, 0), "no delivery tube");
    refused(lab.place_on(tube, trough), "trough with water");
    Bench::done(lab.add_reagent(trough, "water", 3000.0));
    refused(lab.place_on(flask, trough), "gas collection tube");
    Bench::done(lab.place_on(tube, trough));
    CHECK(lab.state(tube).flag("inverted"));
    refused(lab.add_reagent(tube, "water", 1.0), "upside down");
    refused(lab.pour(tube, flask, 1.0), "upside down");
    Bench::done(lab.stir(flask, 1.0));
    refused(lab.connect_gas(bench.place("beaker_100"), tube), "does not fit");
    Bench::done(lab.add_reagent(flask, "mg_ribbon", 0.0300));
    Bench::done(lab.connect_gas(flask, tube));
    CHECK(lab.state(flask).flag("stoppered"));
    bench.wait(900.0);
    // 0.0300 g Mg = 1.234 mmol of H2, 31.2 mL over water at the pressure of the room
    // (test_textbook_gas). The water still standing in the tube, some 25 cm high, lowers the
    // pressure by 2.4 kPa and makes it 2.5 % more. Up to 1 mL stays dissolved.
    const Record state = lab.state(tube);
    const double collected = state.number("gas_volume_mL");
    CHECK(collected == Approx(31.9).epsilon(0.06));
    const auto *liquids = std::get_if<List>(&state.find("liquids")->is);
    REQUIRE(liquids->size() == 1);
    // The gas column: bore 1.000 cm2 (radius 5.642 mm), 10 mm for each mL, and 1.9 mm more for
    // the round end.
    CHECK(std::get<Record>((*liquids)[0].is).number("top_m") ==
          Approx(0.01 * collected + 0.0019).epsilon(0.005));
    Bench::done(lab.connect_gas(flask, 0));
    CHECK_FALSE(lab.state(flask).flag("stoppered"));
    Bench::done(lab.place_on(tube, 0));
    CHECK_FALSE(lab.state(tube).flag("inverted"));
}

TEST_CASE("heat: plate, burner under a tripod, oven") {
    Bench bench;
    Lab &lab = bench.lab;
    const int plate = bench.place("hot_plate");
    const int beaker = bench.with("beaker_250", {{"water", 100.0}});
    const int above = bench.with("beaker_250", {{"water", 100.0}});
    const int apart = bench.with("beaker_250", {{"water", 100.0}});
    const int burner = bench.place("bunsen_burner");
    const int tripod = bench.place("tripod");
    Bench::done(lab.place_on(beaker, plate));
    Bench::done(lab.set_heat(plate, true, 0.5));
    Bench::done(lab.place_on(above, tripod));
    Bench::done(lab.place_on(burner, tripod));
    Bench::done(lab.set_heat(burner, true, 0.5));
    bench.wait(120.0);
    CHECK(bench.celsius(beaker) > 35.0);
    // 1000 W x 0.3 x 0.5 = 150 W for 120 s = 18 kJ, into 418 + 49 J/K: at most 39 K.
    CHECK(bench.celsius(above) > 45.0);
    CHECK(bench.celsius(above) < 64.0);
    CHECK(bench.celsius(apart) < 25.1);
    CHECK(lab.state(burner).number("burning") == Approx(0.5).epsilon(0.02));
    CHECK(lab.state(burner).flag("on"));
    Bench::done(lab.set_heat(burner, false, 0.0));
    Bench::done(lab.place_on(beaker, 0));
    bench.wait(30.0);
    CHECK(lab.state(burner).number("burning") == 0.0);
    const double after = bench.celsius(beaker);
    bench.wait(600.0);
    CHECK(bench.celsius(beaker) < after);

    const int oven = bench.place("drying_oven");
    Bench::done(lab.place_on(apart, oven));
    Bench::done(lab.set_oven(oven, 60.0));
    bench.wait(7200.0);
    CHECK(bench.celsius(apart) > 40.0);
    refused(lab.set_oven(oven, 500.0), "40 to 250 °C");
    refused(lab.set_oven(oven, not_a_number), "40 to 250 °C");
    refused(lab.set_oven(plate, 100.0), "not an oven");
    refused(lab.set_heat(beaker, true, 0.5), "not a burner");
    for (const double bad : {-0.1, 1.5, not_a_number}) {
        refused(lab.set_heat(plate, true, bad), "between 0 and 1");
    }
    refused(lab.place_on(burner, plate), "heat source on another");
    refused(lab.place_on(beaker, beaker), "on itself");
    refused(lab.place_on(beaker, apart), "Nothing can stand on");
}

TEST_CASE("the flame of a burner is gone as soon as the gas is off") {
    Bench bench;
    Lab &lab = bench.lab;
    const int burner = bench.place("bunsen_burner");
    Bench::done(lab.set_heat(burner, true, 1.0));
    bench.wait(5.0);
    CHECK(lab.state(burner).number("burning") > 0.5);
    const auto before = lab.revision(burner);
    Bench::done(lab.set_heat(burner, false, 1.0));
    CHECK(lab.state(burner).number("burning") == 0.0);
    CHECK(lab.revision(burner) != before);
    bench.wait(0.1);
    CHECK(lab.state(burner).number("burning") == 0.0);
}

TEST_CASE("a flame lights ethanol and not water") {
    Bench bench;
    Lab &lab = bench.lab;
    const int water = bench.with("beaker_100", {{"water", 20.0}});
    const int spirit = bench.with("beaker_100", {{"ethanol", 5.0}});
    bench.wait(60.0);
    lab.take_events();
    CHECK_FALSE(Bench::done(lab.apply_flame(water)).fields.flag("ignited"));
    CHECK(Bench::done(lab.apply_flame(spirit)).fields.flag("ignited"));
    bench.wait(2.0);
    CHECK(lab.state(spirit).number("burning") > 0.0);
    CHECK(session::count(lab.take_events(), "ignited") == 1);
    // Nobody may leave a fire for 30 s: put it out.
    const auto fires = std::get<List>(lab.safety().find("active")->is);
    REQUIRE(fires.size() == 1);
    const auto fire = std::get<std::int64_t>(std::get<Record>(fires[0].is).find("id")->is);
    Bench::done(lab.respond(static_cast<int>(fire), "extinguisher"));
    bench.wait(10.0);
    CHECK(session::count(lab.take_events(), "flame_out") == 1);
    CHECK_FALSE(Bench::done(lab.apply_flame(bench.place("spatula"))).fields.flag("ignited"));
}

TEST_CASE("breaking") {
    Bench bench;
    Lab &lab = bench.lab;
    for (const char *item : {"goggles", "gloves", "lab_coat"}) {
        Bench::done(lab.wear(item, true)); // or it would end the Session
    }
    const int burette = bench.with("burette_50", {{"water", 50.0}});
    const int beaker = bench.with("beaker_250", {{"cuso4_0_1m", 100.0}});
    const int balance = bench.place("balance");
    Bench::done(lab.place_on(beaker, balance));
    Bench::done(lab.set_flow(burette, beaker, 0.2));
    CHECK_FALSE(lab.drop(beaker, 1.0).fields.flag("broke"));
    refused(lab.drop(beaker, -1.0), "below zero");
    refused(lab.drop(beaker, inf), "below zero");
    lab.take_events();
    CHECK(lab.drop(beaker, 3.0).fields.flag("broke")); // it stands 2 m/s
    CHECK(session::count(lab.take_events(), "broke") == 1);
    CHECK(lab.state(beaker).flag("broken"));
    CHECK(bench.volume_mL(beaker) == Approx(0.0));
    CHECK(lab.processes()->bench().amount(real::index_of("Cu+2(aq)")) == Approx(0.010));
    CHECK(lab.find(burette)->flows_into == 0);
    CHECK(lab.find(beaker)->support == 0);
    refused(lab.add_reagent(beaker, "water", 1.0), "broken");
    refused(lab.drop(beaker, 3.0), "broken");
    bench.wait(5.0);
    Bench::done(lab.remove(beaker));
    refused(lab.remove(beaker), "not in the lab");
    CHECK_FALSE(lab.drop(balance, 10.0).fields.flag("broke")); // no limit in the data
}

TEST_CASE("cold water cracks glass that a flame has made very hot") {
    Bench bench;
    Lab &lab = bench.lab;
    const int beaker = bench.place("beaker_250");
    const int warm = bench.place("beaker_250");
    const int burner = bench.place("bunsen_burner");
    Bench::done(lab.place_on(beaker, burner));
    Bench::done(lab.set_heat(burner, true, 1.0));
    bench.wait(120.0);
    REQUIRE(lab.state(beaker).number("wall_temperature_C") > 300.0); // more than 166 K apart
    CHECK_FALSE(lab.state(beaker).flag("broken"));                   // slow heating is harmless
    lab.take_events();
    Bench::done(lab.add_reagent(beaker, "water", 100.0));
    CHECK(lab.state(beaker).flag("broken"));
    CHECK(session::count(lab.take_events(), "broke") == 1);
    Bench::done(lab.add_reagent(warm, "water", 100.0));
    CHECK_FALSE(lab.state(warm).flag("broken"));
    const int plate = bench.place("hot_plate");
    Bench::done(lab.set_heat(plate, true, 1.0));
    bench.wait(900.0);
    const int cold = bench.place("beaker_100");
    Bench::done(lab.place_on(cold, plate));
    CHECK(lab.state(cold).flag("broken"));
}

TEST_CASE("removing and moving") {
    Bench bench;
    Lab &lab = bench.lab;
    const int beaker = bench.with("beaker_250", {{"water", 100.0}, {"nacl", 1.0}});
    Bench::done(lab.set_position(beaker, {1.0, 0.9, -2.0}, true));
    CHECK(lab.state(beaker).flag("in_fume_hood"));
    CHECK(lab.find(beaker)->container->position().z == -2.0);
    refused(lab.set_position(beaker, {not_a_number, 0.0, 0.0}, false), "not a place");
    Bench::done(lab.remove(beaker));
    CHECK(lab.find(beaker) == nullptr);
    // 1 g of NaCl, dissolved or not.
    const Contents &waste = *lab.waste();
    CHECK(waste.amount(real::index_of("NaCl(s)")) + waste.amount(real::index_of("Cl-(aq)")) ==
          Approx(1.0 / 58.44).epsilon(1e-3));
    CHECK(bench.place("beaker_250") != beaker); // ids are never used twice
}
