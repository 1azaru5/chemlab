// Hazards, safety rules, the Safety Score and Incident Reports. The expected penalties, limits
// and times are those in data/hazards.json.

#include "doctest.h"
#include "lab_session.h"

#include <cmath>

using namespace chemlab;
using doctest::Approx;
using session::Bench;
using session::refused;

namespace {

void dress(Lab &lab) {
    for (const char *item : {"goggles", "gloves", "lab_coat"}) {
        Bench::done(lab.wear(item, true));
    }
}
double score(const Lab &lab) { return lab.safety().number("score"); }
List active(const Lab &lab) { return std::get<List>(lab.safety().find("active")->is); }
Record only(const Lab &lab) {
    const List all = active(lab);
    REQUIRE(all.size() == 1);
    return std::get<Record>(all[0].is);
}
int hazard(const Lab &lab) {
    return static_cast<int>(std::get<std::int64_t>(only(lab).find("id")->is));
}
// Every severe Hazard: the Session has ended with a report whose texts are complete.
void ended(Lab &lab, const char *title, double at_most = 40.0) {
    CHECK_FALSE(lab.is_running());
    CHECK(score(lab) <= at_most);
    const Record report = lab.incident_report();
    CHECK_MESSAGE(report.text("title") == title, report.text("title"));
    for (const char *part : {"what_happened", "why", "correct_practice"}) {
        const std::string text = report.text(part);
        CHECK_FALSE(text.empty());
        CHECK_MESSAGE(text.find('{') == std::string::npos, text);
        CHECK_MESSAGE(text.find('?') == std::string::npos, text);
        CHECK_FALSE(std::islower(static_cast<unsigned char>(text[0])));
    }
    MESSAGE(report.text("what_happened"));
    REQUIRE(report.find("timeline") != nullptr);
    const List timeline = std::get<List>(report.find("timeline")->is);
    CHECK(timeline.size() >= 2);
    std::string before;
    for (const Value &line : timeline) {
        const std::string text = std::get<Record>(line.is).text("text");
        CHECK(text != before);
        before = text;
    }
    CHECK(session::count(lab.take_events(), "session_ended") == 1);
    CHECK(only(lab).text("severity") == "severe");
    refused(lab.respond(1, "eyewash"), "ended");
}

} // namespace

TEST_CASE("rules for goggles, gloves and lab coat") {
    Bench bench;
    Lab &lab = bench.lab;
    CHECK(score(lab) == 100.0);
    refused(lab.wear("hat", true), "goggles, gloves and a lab coat");
    const int beaker = bench.with("beaker_250", {{"water", 50.0}});
    bench.wait(60.0);
    CHECK(score(lab) == 100.0); // water needs nothing
    Bench::done(lab.add_reagent(beaker, "nacl", 1.0));
    bench.wait(4.0);
    CHECK(score(lab) == 100.0); // within the 5 s of grace
    bench.wait(3.0);
    CHECK(score(lab) == 95.0);
    CHECK(session::count(lab.take_events(), "score_changed") == 1);
    bench.wait(50.0);
    CHECK(score(lab) == 95.0);
    bench.wait(15.0);
    CHECK(score(lab) == 90.0); // again after a minute
    Bench::done(lab.wear("goggles", true));
    CHECK(std::get<Record>(lab.safety().find("ppe")->is).flag("goggles"));
    CHECK_FALSE(std::get<Record>(lab.safety().find("ppe")->is).flag("gloves"));
    bench.wait(100.0);
    CHECK(score(lab) == 90.0);
    Bench::done(lab.add_reagent(beaker, "naoh_1m", 5.0)); // corrosive: gloves and coat, 3 each
    bench.wait(8.0);
    CHECK(score(lab) == 84.0);
    CHECK(active(lab).empty()); // a broken rule is no Hazard
    REQUIRE(lab.start_session({}).ok);
    CHECK(score(lab) == 100.0);
}

TEST_CASE("waiting at 60 times the speed does not count as an hour without goggles") {
    Bench bench;
    Lab &lab = bench.lab;
    bench.with("beaker_250", {{"nacl", 1.0}, {"water", 50.0}});
    Bench::done(lab.set_time_scale(60));
    lab.advance(30.0); // half an hour in the lab, half a minute for the student
    CHECK(lab.clock() == Approx(1800.0));
    CHECK(score(lab) == 95.0);
}

TEST_CASE("the fume hood, and gloves at a flame") {
    Bench bench;
    Lab &lab = bench.lab;
    dress(lab);
    const int inside = bench.place("beaker_250");
    Bench::done(lab.set_position(inside, {5.0, 0.9, 0.0}, true));
    Bench::done(lab.add_reagent(inside, "hcl_6m", 20.0));
    bench.wait(30.0);
    CHECK(score(lab) == 100.0);
    Bench::done(lab.remove(inside));
    const int outside = bench.place("beaker_250");
    Bench::done(lab.set_position(outside, {0.0, 0.9, 0.0}, false));
    Bench::done(lab.add_reagent(outside, "hcl_6m", 20.0));
    bench.wait(8.0);
    CHECK(score(lab) <= 95.0);

    REQUIRE(lab.start_session({}).ok);
    dress(lab);
    const int burner = bench.place("bunsen_burner");
    Bench::done(lab.set_heat(burner, true, 0.5));
    bench.wait(8.0);
    CHECK(score(lab) == 98.0);
    Bench::done(lab.wear("gloves", false));
    Bench::done(lab.set_student_position({0.5, 1.0, 0.0}));
    bench.wait(100.0);
    CHECK(score(lab) == 98.0);
    Bench::done(lab.set_student_position({4.0, 1.0, 0.0})); // more than 3 m from the flame
    bench.wait(12.0);
    CHECK(score(lab) == 93.0);
}

TEST_CASE("a small fire is put out in time") {
    Bench bench;
    Lab &lab = bench.lab;
    dress(lab);
    Bench::done(lab.wear("gloves", false)); // they melt near a flame
    const int cup = bench.with("beaker_100", {{"ethanol", 20.0}});
    bench.wait(2.0);
    REQUIRE(lab.apply_flame(cup).fields.flag("ignited"));
    Bench::done(lab.set_time_scale(60));
    lab.advance(0.05);
    CHECK(lab.time_scale() == 1);
    CHECK(only(lab).text("kind") == "fire");
    CHECK(only(lab).text("severity") == "minor");
    CHECK(only(lab).text("text").find("100 mL beaker") != std::string::npos);
    CHECK(score(lab) == 85.0);
    const int id = hazard(lab);
    const ActionResult wrong = lab.respond(id, "eyewash");
    CHECK(wrong.ok);
    CHECK_FALSE(wrong.fields.flag("works"));
    CHECK(wrong.message.find("eyewash is for eyes") != std::string::npos);
    CHECK(score(lab) == 83.0);
    refused(lab.respond(id, "dance"), "not one of the things");
    refused(lab.respond(99, "extinguisher"), "over");
    CHECK(lab.respond(id, "extinguisher").fields.flag("works"));
    refused(lab.respond(id, "extinguisher"), "already");
    CHECK(lab.state(cup).number("burning") > 0.0);
    lab.take_events();
    bench.wait(7.0); // it takes 5 s
    CHECK(lab.state(cup).number("burning") == 0.0);
    CHECK(active(lab).empty());
    CHECK(session::count(lab.take_events(), "hazard_cleared") == 1);
    CHECK(score(lab) == Approx(90.5)); // half of the 15 comes back
    CHECK(lab.is_running());
    CHECK(lab.incident_report().fields().empty());
}

TEST_CASE("severe fires") {
    SUBCASE("nobody fights it") {
        Bench bench;
        dress(bench.lab);
        const int cup = bench.with("beaker_100", {{"ethanol", 20.0}});
        REQUIRE(bench.lab.apply_flame(cup).fields.flag("ignited"));
        bench.wait(29.0);
        CHECK(bench.lab.is_running());
        bench.wait(3.0);
        ended(bench.lab, "A small fire was left to spread");
    }
    SUBCASE("a wide pool near a burner") {
        // The 4.5 L trough is much wider than 80 cm2, and hexane burns at room temperature.
        Bench bench;
        Lab &lab = bench.lab;
        dress(lab);
        const int trough = bench.with("water_trough", {{"hexane", 200.0}});
        const int burner = bench.place("bunsen_burner");
        Bench::done(lab.set_position(burner, {3.0, 0.9, 0.0}, false));
        Bench::done(lab.set_heat(burner, true, 0.5));
        bench.wait(5.0);
        CHECK(lab.state(trough).number("burning") == 0.0); // 3 m away
        CHECK(lab.is_running());
        Bench::done(lab.set_position(burner, {0.5, 0.9, 0.0}, false));
        bench.wait(2.0);
        ended(lab, "Flammable liquid caught fire");
    }
    SUBCASE("carbon dioxide on magnesium") {
        Bench bench;
        Lab &lab = bench.lab;
        dress(lab);
        const int boat = bench.with("weighing_boat", {{"mg_ribbon", 0.3}});
        REQUIRE(lab.apply_flame(boat).fields.flag("ignited"));
        bench.wait(0.5);
        const ActionResult result = lab.respond(hazard(lab), "extinguisher");
        CHECK_FALSE(result.fields.flag("works"));
        ended(lab, "Burning magnesium got out of control");
    }
}

TEST_CASE("hydrogen pops when there is little and explodes when there is much") {
    // At 25 C and 101.3 kPa 1 mmol of hydrogen takes 24.5 mL. More than 100 mL is severe.
    for (const double wanted_mL : {30.0, 110.0}) {
        CAPTURE(wanted_mL);
        Bench bench;
        Lab &lab = bench.lab;
        dress(lab);
        Bench::done(lab.wear("gloves", false));
        const int flask = bench.with("flask_250", {{"hcl_1m", 50.0}, {"mg_ribbon", 0.5}});
        for (int i = 0; i < 1000 && bench.mol(flask, "H2(g)") * 24465.0 < wanted_mL; ++i) {
            bench.wait(0.1);
        }
        REQUIRE(lab.apply_flame(flask).fields.flag("ignited"));
        bench.wait(0.1);
        if (wanted_mL < 100.0) {
            CHECK(only(lab).text("kind") == "fire");
            CHECK(score(lab) == 85.0);
            bench.wait(1.0);
            CHECK(lab.is_running());
        } else {
            CHECK(lab.state(flask).flag("broken"));
            ended(lab, "Hydrogen exploded");
        }
    }
}

TEST_CASE("toxic gas") {
    SUBCASE("ammonia on the open bench, answered with the fans") {
        Bench bench;
        Lab &lab = bench.lab;
        dress(lab);
        const int dish = bench.with("beaker_600", {{"nh3_conc", 200.0}});
        for (int i = 0; i < 3000 && active(lab).empty(); ++i) {
            bench.wait(1.0);
        }
        CHECK(only(lab).text("kind") == "toxic_gas");
        CHECK(only(lab).text("text").find("ammonia") != std::string::npos);
        const double before = score(lab);
        CHECK(lab.respond(hazard(lab), "ventilate").ok);
        Bench::done(lab.pour(dish, 0, 600.0));
        for (int i = 0; i < 100 && !active(lab).empty(); ++i) {
            bench.wait(1.0);
        }
        CHECK(active(lab).empty()); // without the fans it would take minutes
        CHECK(score(lab) >= before); // half of the penalty is back, less what the bench cost
        CHECK(lab.is_running());
    }
    SUBCASE("ammonia set free by mixing") {
        Bench bench;
        Lab &lab = bench.lab;
        dress(lab);
        const int beaker = bench.with("beaker_600", {{"nh4cl", 50.0}, {"water", 100.0}});
        const int plate = bench.place("hot_plate");
        Bench::done(lab.place_on(beaker, plate));
        Bench::done(lab.set_heat(plate, true, 1.0));
        Bench::done(lab.add_reagent(beaker, "naoh_solid", 38.0));
        Bench::done(lab.stir(beaker, 1.0));
        for (int i = 0; i < 1500 && lab.is_running(); ++i) {
            bench.wait(1.0);
        }
        CHECK_FALSE(lab.is_running());
        const std::string kind = lab.incident_report().text("kind");
        CAPTURE(lab.incident_report().text("what_happened"));
        CHECK(kind == "toxic_gas");
        ended(lab, "Mixing released a dangerous gas");
    }
    SUBCASE("the fume hood takes it away") {
        Bench bench;
        Lab &lab = bench.lab;
        dress(lab);
        const int dish = bench.place("beaker_600");
        Bench::done(lab.set_position(dish, {0.0, 0.9, 0.0}, true));
        Bench::done(lab.add_reagent(dish, "nh3_conc", 200.0));
        bench.wait(600.0);
        CHECK(active(lab).empty());
        CHECK(score(lab) == 100.0);
    }
}

TEST_CASE("diluting concentrated sulfuric acid") {
    Bench bench;
    Lab &lab = bench.lab;
    dress(lab);
    SUBCASE("half as much acid as water at once comes to a boil") {
        // It gets close to 100 C by its own heat (textbook C15).
        const int beaker = bench.with("beaker_250", {{"water", 100.0}});
        Bench::done(lab.stir(beaker, 1.0));
        Bench::done(lab.add_reagent(beaker, "h2so4_conc", 50.0));
        bench.wait(5.0);
        CHECK_FALSE(lab.is_running());
        CHECK(lab.incident_report().text("kind") == "thermal_runaway");
    }
    SUBCASE("the same amounts are safe a little at a time") {
        // 8 mL into 300 mL: 0.149 mol x 75 kJ = 11 kJ over 1270 J/K, 9 K.
        const int beaker = bench.with("beaker_600", {{"water", 300.0}});
        const int cylinder = bench.with("cylinder_10", {{"h2so4_conc", 8.0}});
        Bench::done(lab.pour(cylinder, beaker, 10.0));
        bench.wait(10.0);
        CHECK(active(lab).empty());
        CHECK(bench.celsius(beaker) == Approx(33.5).epsilon(0.05));
    }
    SUBCASE("little water into the acid is worse, whatever the order of the rest") {
        const int beaker = bench.with("beaker_250", {{"h2so4_conc", 20.0}});
        Bench::done(lab.add_reagent(beaker, "water", 5.0));
        bench.wait(0.2);
        // 0.277 mol x 28 kJ/mol = 7.7 kJ over 73 J/K and the glass: it boils, whatever one wears.
        CHECK(lab.incident_report().text("title") == "Water was added to concentrated acid");
    }
    SUBCASE("heat that comes free while pouring counts") {
        // 60 mL of acid with 40 mL of water has cooled down. 60 mL more water make it hot again:
        // from 2.0 to 5.0 mol of water per mol of acid, 1.12 mol x 16 kJ/mol = 18 kJ over 510 J/K.
        const int beaker = bench.with("beaker_250", {{"h2so4_conc", 60.0}});
        const auto acid = bench.contents(beaker).amounts()[real::index_of("H2SO4(l)")];
        Contents &contents = lab.find(beaker)->container->touch().contents;
        contents.amounts()[real::index_of("H2SO4(l)")] = 0.0;
        contents.amounts()[real::index_of("H+(aq)")] = acid;
        contents.amounts()[real::index_of("HSO4-(aq)")] = acid;
        contents.amounts()[water_index] = 2.0 * acid;
        bench.wait(1.0);
        const double before = bench.celsius(beaker);
        Bench::done(lab.add_reagent(beaker, "water", 60.0));
        bench.wait(0.1);
        const auto &state = lab.find(beaker)->container->state();
        CHECK(bench.celsius(beaker) > before + 25.0);
        CHECK(state.reaction_heating_K_per_s * 0.1 ==
              Approx(bench.celsius(beaker) - before).epsilon(0.1));
    }
}

TEST_CASE("potassium iodide and concentrated sulfuric acid on the open bench") {
    // 5 g KI give up to 15 mmol of sulfur dioxide: 180 ppm in the 2 m3 around the student. More than
    // 5 ppm is a Hazard, and 100 ppm ends the Session (NIOSH).
    Bench bench;
    Lab &lab = bench.lab;
    dress(lab);
    const int beaker = bench.with("beaker_250", {{"ki", 5.0}});
    Bench::done(lab.add_reagent(beaker, "h2so4_conc", 10.0));
    Bench::done(lab.stir(beaker, 1.0));
    bool warned = false;
    for (int i = 0; i < 900 && lab.is_running(); ++i) {
        bench.wait(1.0);
        warned = warned || !active(lab).empty();
    }
    const Record report = lab.incident_report();
    MESSAGE("warned " << warned << ", ended " << !lab.is_running() << ": " << report.text("title"));
    CHECK((warned || !lab.is_running()));
    if (!lab.is_running()) {
        CHECK(report.text("kind") == "toxic_gas");
        CHECK(report.text("why").find("ulfur dioxide") != std::string::npos);
    }
}

TEST_CASE("water gets into concentrated acid in more ways than by pouring") {
    // 40 mL of acid, stirred, and a student who wears everything. Whichever way it comes, 10 mL of
    // water make it boil (0.75 mol x 33 kJ/mol = 25 kJ, over 150 J/K and the glass), and the report
    // names the mistake.
    Bench bench;
    Lab &lab = bench.lab;
    dress(lab);
    const int acid = bench.with("beaker_250", {{"h2so4_conc", 40.0}});
    Bench::done(lab.stir(acid, 1.0));
    const auto boils = [&] {
        for (int i = 0; i < 120 && lab.is_running(); ++i) {
            bench.wait(0.5);
        }
        CHECK_FALSE(lab.is_running());
        CHECK(lab.incident_report().text("title") == "Water was added to concentrated acid");
        for (const Value &event : lab.take_events()) {
            CHECK(std::get<Record>(event.is).text("text").find('?') == std::string::npos);
        }
    };
    SUBCASE("a burette that runs slowly") {
        const int burette = bench.with("burette_50", {{"water", 45.0}});
        Bench::done(lab.set_flow(burette, acid, 1.0));
        boils();
    }
    SUBCASE("a pipette") {
        const int water = bench.with("beaker_250", {{"water", 50.0}});
        const int pipette = bench.place("pipette_25");
        Bench::done(lab.draw_up(pipette, water, 25.0));
        Bench::done(lab.dispense(pipette, acid, 25.0));
        boils();
    }
    SUBCASE("many small portions") {
        const int water = bench.with("beaker_250", {{"water", 50.0}});
        for (int i = 0; i < 60 && lab.is_running(); ++i) {
            Bench::done(lab.pour(water, acid, 0.4));
            bench.wait(0.2);
        }
        boils();
    }
    SUBCASE("water that has a little acid in it") {
        const int water = bench.with("beaker_250", {{"water", 100.0}});
        Bench::done(lab.add_reagent(water, "h2so4_conc", 2.0));
        bench.wait(5.0);
        Bench::done(lab.pour(water, acid, 30.0));
        boils();
    }
}

TEST_CASE("acid that goes into water is not taken for the opposite") {
    Bench bench;
    Lab &lab = bench.lab;
    dress(lab);
    SUBCASE("from a burette, drop by drop and in portions") {
        const int beaker = bench.with("beaker_600", {{"water", 300.0}});
        Bench::done(lab.stir(beaker, 1.0));
        const int burette = bench.with("burette_50", {{"h2so4_conc", 10.0}});
        Bench::done(lab.release_drop(burette, beaker));
        Bench::done(lab.set_flow(burette, beaker, 0.2));
        bench.wait(20.0);
        Bench::done(lab.set_flow(burette, beaker, 0.0));
        bench.wait(5.0);
        CHECK(lab.is_running());
        CHECK(active(lab).empty());
    }
    SUBCASE("concentrated acid into acid that holds a little water") {
        const int beaker = bench.with("beaker_250", {{"water", 2.0}});
        const int bottle = bench.with("beaker_250", {{"h2so4_conc", 30.0}});
        Bench::done(lab.pour(bottle, beaker, 5.0));
        Bench::done(lab.pour(bottle, beaker, 20.0));
        bench.wait(1.0);
        // It may well boil, but not because water was added.
        CHECK(lab.incident_report().text("title") != "Water was added to concentrated acid");
        for (const Value &event : lab.take_events()) {
            CHECK(std::get<Record>(event.is).text("kind") != "splash");
        }
    }
}

TEST_CASE("splashes") {
    Bench bench;
    Lab &lab = bench.lab;
    SUBCASE("water into concentrated acid, without goggles") {
        const int beaker = bench.with("beaker_250", {{"h2so4_conc", 20.0}});
        Bench::done(lab.add_reagent(beaker, "water", 5.0));
        bench.wait(0.2);
        ended(lab, "Water was added to concentrated acid");
    }
    SUBCASE("acid into water is right") {
        dress(lab);
        const int beaker = bench.with("beaker_600", {{"water", 300.0}});
        const int cylinder = bench.with("cylinder_10", {{"h2so4_conc", 8.0}});
        Bench::done(lab.pour(cylinder, beaker, 10.0));
        bench.wait(10.0);
        CHECK(active(lab).empty());
        CHECK(score(lab) == 100.0);
    }
    SUBCASE("pouring from too high") {
        dress(lab);
        const int from = bench.with("beaker_100", {{"hcl_1m", 50.0}});
        const int to = bench.place("beaker_250");
        Bench::done(lab.set_position(from, {0.0, 1.05, 0.0}, false));
        Bench::done(lab.set_position(to, {0.0, 0.90, 0.0}, false)); // some 9 cm high
        Bench::done(lab.pour(from, to, 10.0));
        bench.wait(1.0);
        CHECK(active(lab).empty()); // 5 cm above the rim
        Bench::done(lab.set_position(from, {0.0, 1.30, 0.0}, false));
        Bench::done(lab.pour(from, to, 10.0));
        bench.wait(1.0);
        CHECK(only(lab).text("kind") == "splash");
        CHECK(only(lab).text("severity") == "minor"); // because of goggles, gloves and coat
        CHECK(score(lab) == 92.0);
        CHECK(lab.respond(hazard(lab), "eyewash").ok);
        bench.wait(16.0);
        CHECK(active(lab).empty());
        CHECK(score(lab) == 96.0);
    }
    SUBCASE("into bare eyes") {
        const int from = bench.with("beaker_100", {{"hcl_1m", 50.0}});
        const int to = bench.place("beaker_250");
        Bench::done(lab.set_position(from, {0.0, 1.5, 0.0}, false));
        Bench::done(lab.pour(from, to, 10.0));
        bench.wait(0.2);
        ended(lab, "Liquid in the eyes without goggles");
    }
    SUBCASE("an eye that is not rinsed") {
        const int from = bench.with("beaker_100", {{"cacl2", 3.0}, {"water", 50.0}}); // irritant
        const int to = bench.place("beaker_250");
        Bench::done(lab.set_position(from, {0.0, 1.5, 0.0}, false));
        bench.wait(1.0);
        Bench::done(lab.pour(from, to, 10.0));
        bench.wait(1.0);
        CHECK(only(lab).text("kind") == "splash");
        bench.wait(12.0);
        CHECK(lab.is_running());
        bench.wait(4.0); // more than 15 s
        ended(lab, "Liquid in the eyes without goggles");
    }
    SUBCASE("a stream of more than 50 mL/s, but not one that is slower") {
        dress(lab);
        const int from = bench.with("beaker_600", {{"hcl_1m", 500.0}});
        const int to = bench.place("beaker_600");
        for (int i = 0; i < 30; ++i) {
            Bench::done(lab.pour(from, to, 3.0)); // 30 mL/s
            bench.wait(0.1);
        }
        CHECK(active(lab).empty());
        for (int i = 0; i < 15; ++i) {
            Bench::done(lab.pour(from, to, 8.0));
            bench.wait(0.1);
        }
        CHECK(only(lab).text("kind") == "splash");
    }
    SUBCASE("too fast out of a Reagent bottle") {
        const int to = bench.place("beaker_600");
        for (int i = 0; i < 15; ++i) {
            Bench::done(lab.add_reagent(to, "water", 8.0)); // a tap does that
            bench.wait(0.1);
        }
        CHECK(active(lab).empty());
        dress(lab);
        bench.wait(2.0);
        for (int i = 0; i < 20; ++i) {
            Bench::done(lab.add_reagent(to, "hcl_1m", 3.0)); // 30 mL/s
            bench.wait(0.1);
        }
        CHECK(active(lab).empty());
        bench.wait(12.0);
        Bench::done(lab.wear("goggles", false));
        int steps = 0;
        for (; steps < 20 && lab.is_running(); ++steps) {
            lab.add_reagent(to, "hcl_1m", 8.0);
            bench.wait(0.1);
        }
        ended(lab, "Liquid in the eyes without goggles");
        // Every step at the bottle adds to one line: 80 mL/s for as long as it went on.
        const Record report = lab.incident_report();
        int lines = 0;
        for (const Value &line : std::get<List>(report.find("timeline")->is)) {
            const std::string text = std::get<Record>(line.is).text("text");
            MESSAGE(text);
            lines += text.starts_with("Added") && text.find("hydrochloric") != std::string::npos;
        }
        CHECK(lines == 2);
    }
    SUBCASE("running over") {
        dress(lab);
        const int tube = bench.with("test_tube", {{"water", 60.0}});
        bench.wait(1.0);
        CHECK(active(lab).empty()); // only water
        Bench::done(lab.remove(tube));
        bench.with("test_tube", {{"naoh_1m", 60.0}});
        bench.wait(1.0);
        CHECK(only(lab).text("kind") == "splash");
    }
}

TEST_CASE("thermal runaway") {
    Bench bench;
    Lab &lab = bench.lab;
    dress(lab);
    SUBCASE("a stoppered flask bursts") {
        // 0.5 g Mg gives 20.6 mmol of hydrogen in some 200 mL: 255 kPa on top.
        const int flask = bench.with("flask_250", {{"hcl_1m", 100.0}, {"mg_ribbon", 0.5}});
        Bench::done(lab.stir(flask, 1.0));
        Bench::done(lab.set_stopper(flask, true));
        for (int i = 0; i < 200 && lab.is_running(); ++i) {
            bench.wait(1.0);
        }
        CHECK(lab.state(flask).flag("broken"));
        ended(lab, "A closed Container burst", 30.0); // it was minor at 20 kPa first
    }
    SUBCASE("lye in strong acid boils over") {
        const int beaker = bench.place("beaker_250");
        Bench::done(lab.set_position(beaker, {0.0, 0.9, 0.0}, true));
        Bench::done(lab.add_reagent(beaker, "hcl_6m", 50.0));
        Bench::done(lab.stir(beaker, 1.0));
        Bench::done(lab.add_reagent(beaker, "naoh_solid", 12.0));
        for (int i = 0; i < 300 && lab.is_running(); ++i) {
            bench.wait(1.0);
        }
        ended(lab, "A Reaction boiled over");
    }
    SUBCASE("water on a hot plate is no runaway") {
        const int beaker = bench.with("beaker_100", {{"water", 50.0}});
        const int plate = bench.place("hot_plate");
        Bench::done(lab.place_on(beaker, plate));
        Bench::done(lab.set_heat(plate, true, 1.0));
        bench.wait(900.0);
        CHECK(lab.state(beaker).number("boiling") > 0.0);
        CHECK(active(lab).empty());
        CHECK(score(lab) == 100.0);
    }
}

TEST_CASE("broken glassware") {
    Bench bench;
    Lab &lab = bench.lab;
    SUBCASE("swept up in time") {
        Bench::done(lab.wear("goggles", true));
        const int beaker = bench.with("beaker_250", {{"water", 50.0}});
        REQUIRE(lab.drop(beaker, 3.0).fields.flag("broke"));
        bench.wait(1.0);
        CHECK(only(lab).text("kind") == "broken_glassware");
        CHECK(score(lab) == 92.0);
        CHECK(lab.respond(hazard(lab), "clean_up").ok);
        bench.wait(11.0);
        CHECK(active(lab).empty());
        CHECK(lab.find(beaker) == nullptr);
        CHECK(lab.processes()->bench().is_empty());
        CHECK(lab.waste()->liquid_volume_mL() == Approx(50.0).epsilon(0.01));
        CHECK(score(lab) == 96.0);
    }
    SUBCASE("left lying costs again, once") {
        dress(lab);
        const int beaker = bench.place("beaker_250");
        REQUIRE(lab.drop(beaker, 3.0).fields.flag("broke"));
        bench.wait(59.0);
        CHECK(score(lab) == 92.0);
        bench.wait(100.0);
        CHECK(score(lab) == 84.0);
    }
    SUBCASE("picked up with bare hands") {
        const int beaker = bench.place("beaker_250");
        REQUIRE(lab.drop(beaker, 3.0).fields.flag("broke"));
        bench.wait(1.0);
        Bench::done(lab.remove(beaker));
        bench.wait(0.2);
        // It was empty, so no Contents have reached anybody.
        CHECK(lab.experiment_log().find("You cut yourself on the pieces") != std::string::npos);
        CHECK(lab.experiment_log().find("Contents have reached you") == std::string::npos);
        ended(lab, "Cut by broken glass");
    }
    SUBCASE("with acid in it, unprotected") {
        const int beaker = bench.with("beaker_250", {{"hcl_1m", 100.0}});
        bench.wait(1.0);
        REQUIRE(lab.drop(beaker, 3.0).fields.flag("broke"));
        bench.wait(0.2);
        ended(lab, "Glassware fell and broke");
    }
    SUBCASE("cracked by cold acid") {
        dress(lab);
        Bench::done(lab.wear("gloves", false));
        const int beaker = bench.place("beaker_250");
        const int burner = bench.place("bunsen_burner");
        Bench::done(lab.place_on(beaker, burner));
        Bench::done(lab.set_heat(burner, true, 1.0));
        bench.wait(120.0);
        Bench::done(lab.add_reagent(beaker, "hcl_1m", 100.0));
        REQUIRE(lab.state(beaker).flag("broken"));
        bench.wait(0.2);
        ended(lab, "Glass broke from a sudden change of temperature");
    }
}

TEST_CASE("hot glass is not for bare hands") {
    // Limit 54 °C, as for hot water on skin. The penalty of 2 is our choice, in hazards.json.
    Bench bench;
    Lab &lab = bench.lab;
    dress(lab);
    const int beaker = bench.with("beaker_250", {{"water", 100.0}});
    const int plate = bench.place("hot_plate");
    Bench::done(lab.place_on(beaker, plate));
    bench.wait(1.0);
    Bench::done(lab.place_on(beaker, 0)); // still cold
    bench.wait(1.0);
    CHECK(score(lab) == 100.0);
    Bench::done(lab.place_on(beaker, plate));
    Bench::done(lab.set_heat(plate, true, 1.0));
    bench.wait(900.0);
    REQUIRE(lab.state(beaker).number("wall_temperature_C") > 60.0);
    Bench::done(lab.place_on(beaker, 0));
    bench.wait(1.0);
    CHECK(score(lab) == 98.0);
    CHECK(lab.is_running());
    bench.wait(200.0); // holding it costs no more
    CHECK(score(lab) == 98.0);
}

TEST_CASE("the student's place") {
    Bench bench;
    Lab &lab = bench.lab;
    refused(lab.set_student_position({std::nan(""), 0.0, 0.0}), "not a place");
    Bench::done(lab.set_student_position({0.0, 0.0, 0.0}));
    const std::string before = lab.experiment_log();
    for (int i = 0; i < 100; ++i) {
        Bench::done(lab.set_student_position({0.001 * i, 0.0, 0.0}));
    }
    CHECK(lab.experiment_log() == before); // not a line for every frame
    // Salt water on a bench 4 m away needs no goggles.
    const int beaker = bench.with("beaker_250", {{"nacl", 1.0}, {"water", 50.0}});
    Bench::done(lab.set_position(beaker, {4.0, 0.9, 0.0}, false));
    bench.wait(30.0);
    CHECK(score(lab) == 100.0);
}

TEST_CASE("what is said about water in the acid is true") {
    Bench bench;
    Lab &lab = bench.lab;
    const auto report = [&] {
        for (int i = 0; i < 40 && lab.is_running(); ++i) {
            bench.wait(0.5);
        }
        return lab.is_running() ? Record() : lab.incident_report();
    };
    const auto no_gloves = [&] {
        Bench::done(lab.wear("goggles", true));
        Bench::done(lab.wear("lab_coat", true));
    };
    SUBCASE("a little water without gloves: it spat, but it did not boil") {
        // 1 mL, 55 mmol, in 40 mL of acid. At most 41 kJ/mol (the first mol of water, [NBS]): 2.3 kJ over
        // 73 g x 1.4 J/(g K) = 102 J/K and the glass, less than 23 K.
        no_gloves();
        const int beaker = bench.with("beaker_250", {{"h2so4_conc", 40.0}});
        Bench::done(lab.add_reagent(beaker, "water", 1.0));
        const Record told = report();
        CHECK(told.text("title") == "Water was added to concentrated acid");
        CHECK(told.text("what_happened").find("your hands") != std::string::npos);
        CHECK(told.text("what_happened").find("boil") == std::string::npos);
        CHECK(told.text("what_happened").find('{') == std::string::npos);
        CHECK(bench.celsius(beaker) < 50.0);
    }
    SUBCASE("ten times as much does boil") {
        no_gloves();
        const int beaker = bench.with("beaker_250", {{"h2so4_conc", 40.0}});
        Bench::done(lab.add_reagent(beaker, "water", 10.0));
        const Record told = report();
        CHECK(told.text("title") == "Water was added to concentrated acid");
        CHECK(told.text("what_happened").find("boiled") != std::string::npos);
        CHECK(bench.celsius(beaker) > 98.0);
    }
    SUBCASE("rinsing a beaker with a last drop of acid is not that mistake") {
        // 2 mL, 36 mmol x 74 kJ/mol = 2.7 kJ, warm 100 mL of water by 6 K.
        no_gloves();
        const int beaker = bench.with("beaker_250", {{"h2so4_conc", 2.0}});
        Bench::done(lab.add_reagent(beaker, "water", 100.0));
        CHECK(report().text("title") == "");
        CHECK(bench.celsius(beaker) < 40.0);
    }
    SUBCASE("other liquids are not water") {
        dress(lab);
        const int beaker = bench.with("beaker_250", {{"h2so4_conc", 40.0}});
        Bench::done(lab.add_reagent(beaker, "hexane", 15.0));
        Bench::done(lab.add_reagent(beaker, "ethanol", 15.0));
        CHECK(report().text("title") == "");
        CHECK(active(lab).empty());
        // And below them the acid is as strong as before.
        Bench::done(lab.add_reagent(beaker, "water", 10.0));
        bench.wait(0.5);
        CHECK((!lab.is_running() || !active(lab).empty()));
    }
    SUBCASE("lye, ammonia and dilute acid are mostly water") {
        dress(lab);
        for (const char *wet : {"naoh_1m", "nh3_1m", "h2so4_1m", "nacl_unknown"}) {
            if (real::database().find_reagent(wet) == nullptr) {
                continue;
            }
            CAPTURE(std::string(wet));
            Bench other;
            dress(other.lab);
            const int beaker = other.with("beaker_250", {{"h2so4_conc", 40.0}});
            Bench::done(other.lab.stir(beaker, 1.0));
            Bench::done(other.lab.add_reagent(beaker, wet, 15.0));
            other.wait(5.0);
            CHECK_FALSE(other.lab.is_running());
            CHECK(other.lab.incident_report().text("title") == "Water was added to concentrated acid");
        }
    }
    SUBCASE("dilute acid that has been boiled down is concentrated acid") {
        // 150 mL of 1 M acid hold 0.15 mol, 8 mL of acid. When the hot plate has taken most of the water,
        // 10 mL of cold water set it boiling: 0.15 mol x 60 kJ/mol = 9 kJ over some 60 J/K.
        dress(lab);
        const int beaker = bench.with("beaker_250", {{"h2so4_1m", 150.0}});
        const int plate = bench.place("hot_plate");
        Bench::done(lab.place_on(beaker, plate));
        Bench::done(lab.set_heat(plate, 250.0, true));
        for (int i = 0; i < 400 && bench.contents(beaker).amount(water_index) > 0.05; ++i) {
            bench.wait(10.0);
        }
        Bench::done(lab.set_heat(plate, 0.0, false));
        Bench::done(lab.place_on(beaker, 0));
        for (int i = 0; i < 400 && bench.celsius(beaker) > 35.0; ++i) {
            bench.wait(10.0);
        }
        REQUIRE(lab.is_running());
        Bench::done(lab.add_reagent(beaker, "water", 10.0));
        CHECK(report().text("title") == "Water was added to concentrated acid");
    }
}

TEST_CASE("the Incident Report starts from the temperature there was") {
    // Everything at 25 C, or water that had been warmed to 40 C, with the acid from its bottle. 20 mL of
    // water at 40 C and 30 mL of acid at 25 C, 84 and 77 J/K, mix at 25 + 15 x 84 / 161 = 33 C at least, as
    // the glass is warm too, and at 40 C at most.
    for (const bool warm : {false, true}) {
        CAPTURE(warm);
        Bench bench;
        Lab &lab = bench.lab;
        dress(lab);
        const int beaker = bench.with("beaker_250", {{"water", 20.0}});
        if (warm) {
            Contents &contents = lab.find(beaker)->container->touch().contents;
            contents.set_temperature_K(zero_celsius_K + 40.0);
        }
        Bench::done(lab.stir(beaker, 1.0));
        Bench::done(lab.add_reagent(beaker, "h2so4_conc", 30.0));
        bench.wait(5.0);
        REQUIRE_FALSE(lab.is_running());
        const std::string text = lab.incident_report().text("what_happened");
        CAPTURE(text);
        REQUIRE(text.find("from ") != std::string::npos);
        const double start = std::stod(text.substr(text.find("from ") + 5));
        CHECK(start >= (warm ? 32.0 : 24.0));
        CHECK(start <= (warm ? 40.0 : 26.0));
    }
}
