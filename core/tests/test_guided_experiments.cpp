// Plays every Guided Experiment through the Lab, once carefully and once with the mistakes
// students make. The true values that the careful one must come near are, worked out by hand:
//   titration     the label's 0.1 mol/L times the hidden strength of the bottle
//   calorimetry   -55.8 kJ/mol, 13,345 cal/mol x 4.184 (Parker, NSRDS-NBS 2)
//   gravimetric   the label's 0.08 mol/L times the hidden strength
//   gas           8.314 x 298.15 / 101.325 = 24.47 L/mol
// Molar masses from standard atomic weights: KHP 204.22, BaSO4 233.38, Mg 24.305 g/mol.

#include "doctest.h"
#include "guided_student.h"

#include <cmath>

using namespace chemlab;
using doctest::Approx;
using session::refused;
using session::Student;

namespace {

bool step_done(const Lab &lab, std::string_view id) {
    const Record state = lab.guided_state();
    for (const Value &step : std::get<List>(state.find("steps")->is)) {
        if (std::get<Record>(step.is).text("id") == id) {
            return std::get<Record>(step.is).flag("done");
        }
    }
    FAIL("no such step");
    return false;
}

double alpha(const Lab &lab, int id) { // how strongly the liquid is coloured
    const auto liquids = std::get<List>(lab.state(id).find("liquids")->is);
    return std::get<Color>(std::get<Record>(liquids.at(0).is).find("color")->is).a;
}

double titrate_carefully(Student &s, double khp_g, bool other_order) {
    Lab &lab = s.lab;
    const int balance = s.take("balance");
    const int boat = s.take("weighing_boat");
    const int flask = s.take("flask_250");
    int burette = 0;
    double start = 0.0;
    const auto fill = [&] {
        burette = s.take("burette_50", "naoh_0_1m", 53.0);
        start = s.write("burette, start", s.level(burette), "mL");
    };
    if (other_order) {
        fill();
        Student::done(lab.add_reagent(flask, "water", 40.0));
        Student::done(lab.add_reagent(flask, "phenolphthalein", 0.1));
    }
    s.wait(5.0);
    Student::done(lab.place_on(boat, balance));
    s.read(balance);
    Student::done(lab.tare(balance));
    Student::done(lab.add_reagent(boat, "khp", khp_g));
    s.wait(3.0);
    const double mass = s.write("KHP", s.read(balance), "g");
    // As the hand does it, bit by bit: the last grains count as much as the first.
    for (int i = 0; i < 200 && lab.transfer_solid(boat, flask, 0.013).ok; ++i) {
    }
    if (!other_order) {
        Student::done(lab.add_reagent(flask, "water", 50.0));
        Student::done(lab.add_reagent(flask, "phenolphthalein", 0.1));
        fill();
    }
    Student::done(lab.stir(flask, 0.6));
    s.wait(1.5);
    CHECK_FALSE(step_done(lab, "dissolve")); // the crystals are still there
    s.wait_long(900.0);
    CHECK(step_done(lab, "dissolve"));
    const double expected_mL = mass / 204.22 / 0.106 * 1000.0; // sure to be before the end
    Student::done(lab.set_flow(burette, flask, 0.4));
    s.wait((expected_mL - 1.0) / 0.4);
    Student::done(lab.set_flow(burette, 0, 0.0));
    for (int i = 0; i < 120 && alpha(lab, flask) < 0.02; ++i) {
        Student::done(lab.release_drop(burette, flask));
        s.wait(1.0);
    }
    const double end = s.write("burette, end", s.level(burette), "mL");
    const double strength = mass / 204.22 / ((end - start) / 1000.0);
    Student::done(lab.submit_answer("khp_mass", mass));
    Student::done(lab.submit_answer("volume", end - start));
    Student::done(lab.submit_answer("concentration", strength));
    s.wait(1.0);
    return strength;
}

} // namespace

TEST_CASE("titration: a careful student") {
    for (const bool other_order : {false, true}) {
        Student s("titration", other_order ? 4 : 3);
        s.dress();
        const double found = titrate_carefully(s, 0.5105, other_order);
        CHECK(found == Approx(0.1 * s.strength("naoh_0_1m")).epsilon(0.01));
        CHECK(s.steps_done() == s.steps());
        CHECK(s.grade() > 97.0);
        CHECK(s.score["Safety"] == Approx(1.0));
        CHECK(s.lab.guided_state().flag("finished"));
        refused(s.lab.submit_answer("volume", 1.0), "graded");
    }
}

TEST_CASE("titration: with a pH meter the end point is where the pH rises fastest") {
    // It can only be found by going past it, so what left the burette is more than the answer.
    // KHP needs 0.5105 / 204.22 = 2.4998 mmol of base.
    for (const bool calibrated : {true, false}) {
        Student s("titration", 5);
        Lab &lab = s.lab;
        s.dress();
        const int balance = s.take("balance");
        const int boat = s.take("weighing_boat");
        const int beaker = s.take("beaker_250");
        Student::done(lab.place_on(boat, balance));
        s.read(balance);
        Student::done(lab.tare(balance));
        Student::done(lab.add_reagent(boat, "khp", 0.5105));
        const double mass = s.write("KHP", s.read(balance), "g");
        Student::done(lab.transfer_solid(boat, beaker, 1.0));
        Student::done(lab.add_reagent(beaker, "water", 95.0));
        const int meter = s.take("ph_meter");
        if (calibrated) {
            const int buffer = s.take("beaker_100", "buffer_7", 60.0);
            Student::done(lab.insert_probe(meter, buffer));
            s.read(meter);
            Student::done(lab.calibrate(meter, 7.0));
        }
        Student::done(lab.insert_probe(meter, beaker));
        Student::done(lab.stir(beaker, 0.6));
        s.wait_long(900.0);
        CHECK(step_done(lab, "indicator") == calibrated);
        const int burette = s.take("burette_50", "naoh_0_1m", 53.0);
        const double start = s.write("start", s.level(burette), "mL");
        const double before_mL = mass / 204.22 / 0.106 * 1000.0 - 1.0;
        Student::done(lab.set_flow(burette, beaker, 0.4));
        s.wait(before_mL / 0.4);
        Student::done(lab.set_flow(burette, 0, 0.0));
        double last = s.read(meter);
        const double low = last;
        double steepest = 0.0;
        double end = 0.0;
        for (int i = 0; i < 160 && last < low + 4.6; ++i) {
            const double was = s.level(burette);
            Student::done(lab.release_drop(burette, beaker));
            const double now = s.read(meter);
            if (now - last > steepest) {
                steepest = now - last;
                end = 0.5 * (was + s.level(burette));
            }
            last = now;
        }
        for (int i = 0; i < 20; ++i) { // well past it, to see the curve level off
            Student::done(lab.release_drop(burette, beaker));
            s.wait(0.5);
        }
        const double volume = end - start;
        CHECK(s.level(burette) - end > 0.9);
        s.write("end", end, "mL");
        Student::done(lab.submit_answer("khp_mass", mass));
        Student::done(lab.submit_answer("volume", volume));
        Student::done(lab.submit_answer("concentration", mass / 204.22 / volume * 1000.0));
        s.wait(1.0);
        s.grade();
        CHECK(volume == Approx(mass / 204.22 / 0.1 / s.strength("naoh_0_1m") * 1000.0).epsilon(0.01));
        if (calibrated) {
            s.lost_only_in({});
        } else {
            s.lost_only_in({"Seeing the end point"});
            CHECK(s.comment["Seeing the end point"].find("never calibrated") != std::string::npos);
        }
        CHECK(s.comment["End point"].find("rises fastest") != std::string::npos);
    }
}

TEST_CASE("titration: a pH meter does not excuse answering with what ran in at the end") {
    Student s("titration", 6);
    Lab &lab = s.lab;
    s.dress();
    const int beaker = s.take("beaker_250", "khp", 0.5);
    Student::done(lab.add_reagent(beaker, "water", 95.0));
    Student::done(lab.insert_probe(s.take("ph_meter"), beaker));
    Student::done(lab.stir(beaker, 0.6));
    s.wait_long(900.0);
    const int burette = s.take("burette_50", "naoh_0_1m", 53.0);
    const double start = s.level(burette);
    Student::done(lab.set_flow(burette, beaker, 0.4));
    s.wait(75.0); // 30 mL, some 5 mL too much
    Student::done(lab.set_flow(burette, 0, 0.0));
    const double used = s.level(burette) - start;
    Student::done(lab.submit_answer("volume", used));
    Student::done(lab.submit_answer("concentration", 0.5 / 204.22 / used * 1000.0));
    s.grade();
    CHECK(s.score["Volume of sodium hydroxide"] == Approx(1.0));
    CHECK(s.score["End point"] == 0.0);
    CHECK(s.comment["End point"].find("past") != std::string::npos);
}

TEST_CASE("titration: a second trial makes good for a spoiled one") {
    Student s("titration", 9);
    s.dress();
    const int spoiled = s.take("flask_250", "khp", 0.5);
    Student::done(s.lab.add_reagent(spoiled, "water", 50.0));
    const int burette = s.take("burette_50", "naoh_0_1m", 53.0);
    Student::done(s.lab.set_flow(burette, spoiled, 0.45));
    s.wait(100.0);
    Student::done(s.lab.pour(spoiled, 0, 500.0));
    titrate_carefully(s, 0.45, false);
    CHECK(s.grade() > 97.0);
}

TEST_CASE("titration: a careless student") {
    // No protection, KHP straight from the jar, one stream of base far past the end point, no
    // readings written down, and milliliters in the last formula.
    Student s("titration");
    Lab &lab = s.lab;
    const int flask = s.take("flask_250", "khp", 0.5105);
    Student::done(lab.add_reagent(flask, "water", 50.0));
    Student::done(lab.add_reagent(flask, "phenolphthalein", 0.1));
    const int burette = s.take("burette_50", "naoh_0_1m", 53.0);
    const double start = s.level(burette);
    Student::done(lab.stir(flask, 0.6));
    Student::done(lab.set_flow(burette, flask, 0.4));
    s.wait(75.0); // 30 mL, some 5 mL too much
    Student::done(lab.set_flow(burette, 0, 0.0));
    const double used = s.level(burette) - start;
    Student::done(lab.submit_answer("khp_mass", 0.51));
    Student::done(lab.submit_answer("volume", used));
    Student::done(lab.submit_answer("concentration", 0.51 / 204.22 / used));
    CHECK(s.grade() < 75.0);
    s.lost_only_in({"Concentration", "End point", "Weighing the KHP", "Burette readings", "Safety"});
    CHECK(s.score["Concentration"] == Approx(0.5));
    CHECK(s.score["End point"] == 0.0);
    CHECK(s.comment["End point"].find("past") != std::string::npos);
    CHECK(s.comment["Concentration"].find("liters") != std::string::npos);
}

TEST_CASE("calorimetry: a careful student") {
    for (const bool base_first : {false, true}) {
        Student s("calorimetry", 5);
        Lab &lab = s.lab;
        s.dress();
        const char *first = base_first ? "naoh_1m" : "hcl_1m";
        const char *second = base_first ? "hcl_1m" : "naoh_1m";
        const int one = s.take("cylinder_100", first, 50.0);
        const int two = s.take("cylinder_100", second, 50.0);
        const double volume = s.write("first", s.level(one), "mL") + s.level(two);
        const int cup = s.take("calorimeter");
        const int thermometer = s.take("thermometer");
        Student::done(lab.pour(one, cup, 100.0));
        Student::done(lab.insert_probe(thermometer, cup));
        s.wait(20.0);
        const double before = s.write("before", s.read(thermometer), "°C");
        Student::done(lab.pour(two, cup, 100.0));
        Student::done(lab.stir(cup, 0.8));
        double highest = before;
        for (int i = 0; i < 90; ++i) {
            s.wait(1.0);
            highest = std::max(highest, lab.read(thermometer).number("value"));
        }
        s.write("highest", highest, "°C");
        const double rise = highest - before;
        const double heat = (volume * 4.18 + 7.8) * rise / 1000.0;
        const double enthalpy = -heat / 0.050;
        CHECK(enthalpy == Approx(-55.8).epsilon(0.05));
        Student::done(lab.submit_answer("rise", rise));
        Student::done(lab.submit_answer("heat", heat));
        Student::done(lab.submit_answer("enthalpy", enthalpy));
        s.wait(1.0);
        CHECK(s.steps_done() == s.steps());
        CHECK(s.grade() > 97.0);
    }
}

TEST_CASE("calorimetry: a careless student") {
    // A beaker instead of the calorimeter, nothing measured or stirred, the starting temperature
    // forgotten, and a plus sign where a minus belongs.
    Student s("calorimetry");
    Lab &lab = s.lab;
    s.dress();
    const int beaker = s.take("beaker_250", "hcl_1m", 50.0);
    Student::done(lab.add_reagent(beaker, "naoh_1m", 50.0));
    const int thermometer = s.take("thermometer");
    Student::done(lab.insert_probe(thermometer, beaker));
    s.wait(15.0);
    const double after = s.write("after", s.read(thermometer), "°C");
    const double rise = after - 25.0; // guessed
    const double heat = 100.0 * 4.18 * rise / 1000.0;
    Student::done(lab.submit_answer("rise", rise));
    Student::done(lab.submit_answer("heat", heat));
    Student::done(lab.submit_answer("enthalpy", heat / 0.050));
    CHECK(s.grade() < 80.0);
    for (const char *part : {"Keeping the heat in", "Starting temperature", "Stirring",
                             "Measuring the volumes"}) {
        CHECK_MESSAGE(s.score[part] == 0.0, part);
    }
    // At most 0.6 for the wrong sign, and less because the glass had taken up some of the heat.
    CHECK(s.score["Enthalpy of neutralization"] > 0.2);
    CHECK(s.score["Enthalpy of neutralization"] <= 0.6);
    CHECK(s.comment["Enthalpy of neutralization"].find("negative") != std::string::npos);
    CHECK(s.score["Safety"] == Approx(1.0));
}

namespace {

// Pours in portions, as the paper has room.
void filter(Student &s, int beaker, int funnel, int paper) {
    for (int i = 0; i < 60; ++i) {
        const double room_mL = 22.0 - s.lab.state(paper).number("volume_mL");
        const double left_mL = s.lab.state(beaker).number("volume_mL");
        if (left_mL < 1.0) {
            break;
        }
        if (room_mL > 3.0) {
            s.lab.pour(beaker, funnel, room_mL);
        }
        s.wait_long(60.0);
    }
}

} // namespace

TEST_CASE("gravimetric: a careful student") {
    Student s("gravimetric");
    Lab &lab = s.lab;
    s.dress();
    const int balance = s.take("balance");
    const int paper = s.take("filter_paper");
    Student::done(lab.place_on(paper, balance));
    s.wait(3.0);
    CHECK_FALSE(step_done(lab, "paper"));
    const double empty = s.write("paper", s.read(balance), "g");
    s.wait(1.5);
    CHECK(step_done(lab, "paper")); // before anything is in it
    const int funnel = s.take("filter_funnel");
    Student::done(lab.fit_filter_paper(paper, funnel));
    Student::done(lab.set_drain(funnel, s.take("beaker_600")));

    const int cup = s.take("beaker_100", "sulfate_unknown", 40.0);
    const int pipette = s.take("pipette_25");
    Student::done(lab.draw_up(pipette, cup, 25.0));
    const int beaker = s.take("beaker_250");
    // As the hand does it, 0.07 mL at a time.
    for (int i = 0; i < 400 && lab.state(pipette).number("volume_mL") > 1e-6; ++i) {
        Student::done(lab.dispense(pipette, beaker, 0.07));
    }
    const int cylinder = s.take("cylinder_100", "bacl2_0_1m", 30.0);
    Student::done(lab.stir(beaker, 1.0));
    Student::done(lab.pour(cylinder, beaker, 40.0));
    s.wait_long(180.0);
    filter(s, beaker, funnel, paper);
    for (int i = 0; i < 4; ++i) {
        Student::done(lab.add_reagent(beaker, "water", 12.0));
        s.wait(10.0);
        filter(s, beaker, funnel, paper);
    }
    s.wait_long(600.0);
    const int oven = s.take("drying_oven");
    Student::done(lab.place_on(paper, oven));
    Student::done(lab.set_oven(oven, 110.0));
    s.wait_long(3.0 * 3600.0);
    Student::done(lab.set_heat(oven, false, 0.0));
    Student::done(lab.place_on(paper, 0));
    s.wait_long(900.0);
    Student::done(lab.place_on(paper, balance));
    s.wait(3.0);
    const double full = s.write("paper and solid", s.read(balance), "g");
    const double solid = full - empty;
    const double strength = solid / 233.38 / 0.02500;
    CHECK(strength == Approx(0.08 * s.strength("sulfate_unknown")).epsilon(0.025));
    Student::done(lab.submit_answer("solid", solid));
    Student::done(lab.submit_answer("concentration", strength));
    s.wait(1.0);
    CHECK(s.steps_done() == s.steps());
    CHECK(s.grade() > 96.0);
}

TEST_CASE("gravimetric: a careless student") {
    // Too little barium chloride, no washing, the paper not weighed first, and weighed wet.
    Student s("gravimetric");
    Lab &lab = s.lab;
    s.dress();
    const int paper = s.take("filter_paper");
    const int funnel = s.take("filter_funnel");
    Student::done(lab.fit_filter_paper(paper, funnel));
    Student::done(lab.set_drain(funnel, s.take("beaker_600")));
    const int beaker = s.take("beaker_250", "sulfate_unknown", 25.0);
    Student::done(lab.stir(beaker, 1.0));
    Student::done(lab.add_reagent(beaker, "bacl2_0_1m", 12.0));
    s.wait_long(120.0);
    filter(s, beaker, funnel, paper);
    s.wait_long(600.0);
    const int balance = s.take("balance");
    Student::done(lab.place_on(paper, balance));
    s.wait(3.0);
    const double solid = s.read(balance) - 0.95;
    Student::done(lab.submit_answer("solid", solid));
    Student::done(lab.submit_answer("concentration", solid / 233.38 / 0.02500));
    CHECK(s.grade() < 85.0);
    CHECK(s.score["Enough barium chloride"] < 0.7);
    CHECK(s.score["Washing"] == 0.0);
    CHECK(s.score["Drying"] == 0.0);
    CHECK(s.score["Weighing the empty paper"] == 0.0);
    CHECK(s.score["Safety"] == Approx(1.0));
    // What was calculated from the poor measurements is right all the same.
    CHECK(s.score["Mass of barium sulfate"] == Approx(1.0));
    CHECK(s.score["Concentration of sulfate"] == Approx(1.0));
}

namespace {

int gas_setup(Student &s, double water_mL) {
    const int trough = s.take("water_trough", "water", 3000.0);
    const int tube = s.take("gas_tube_50", "water", water_mL);
    Student::done(s.lab.place_on(tube, trough));
    return tube;
}

} // namespace

TEST_CASE("gas: a careful student") {
    Student s("gas");
    Lab &lab = s.lab;
    s.dress();
    const int balance = s.take("balance");
    const int boat = s.take("weighing_boat");
    Student::done(lab.place_on(boat, balance));
    s.wait(3.0);
    s.read(balance);
    Student::done(lab.tare(balance));
    Student::done(lab.add_reagent(boat, "mg_ribbon", 0.0400));
    s.wait(3.0);
    double sum = 0.0; // several readings, because the last digit flickers
    for (int i = 0; i < 10; ++i) {
        sum += s.read(balance);
        s.wait(1.0);
    }
    const double mass = s.write("magnesium", sum / 10.0, "g");
    const int tube = gas_setup(s, 60.0);
    const int flask = s.take("flask_125", "hcl_1m", 50.0);
    Student::done(lab.stir(flask, 1.0));
    Student::done(lab.transfer_solid(boat, flask, 1.0));
    s.wait(3.0);
    Student::done(lab.connect_gas(flask, tube));
    s.wait_long(900.0);
    const double volume = s.write("gas", s.level(tube), "mL");
    const int barometer = s.take("barometer");
    s.wait(5.0);
    const double pressure = s.write("room", s.read(barometer), "kPa");
    const double moles = mass / 24.305;
    const double molar = volume / 1000.0 * (pressure - 3.17) / pressure / moles;
    MESSAGE("molar volume " << molar << " L/mol from " << volume << " mL and " << mass << " g");
    CHECK(molar == Approx(24.47).epsilon(0.06));
    Student::done(lab.submit_answer("moles", moles));
    Student::done(lab.submit_answer("volume", volume));
    Student::done(lab.submit_answer("molar_volume", molar));
    s.wait(1.0);
    CHECK(s.steps_done() == s.steps());
    CHECK(s.grade() > 97.0);
}

TEST_CASE("gas: a careless student") {
    // Air in the tube, half a minute before the flask is closed, no weighing, moles forgotten.
    Student s("gas");
    Lab &lab = s.lab;
    s.dress();
    const int tube = gas_setup(s, 40.0);
    const int flask = s.take("flask_125", "hcl_1m", 50.0);
    Student::done(lab.add_reagent(flask, "mg_ribbon", 0.0300));
    s.wait(40.0);
    Student::done(lab.connect_gas(flask, tube));
    s.wait_long(900.0);
    const double volume = s.level(tube);
    Student::done(lab.submit_answer("moles", 0.0300 / 24.305));
    Student::done(lab.submit_answer("volume", volume));
    CHECK(s.grade() < 65.0);
    s.lost_only_in({"Molar volume", "Weighing the magnesium", "No air in the tube",
                    "Losing no gas"});
    CHECK(s.score["Molar volume"] == 0.0);
    CHECK(s.comment["Molar volume"] == "You gave no answer.");
}

TEST_CASE("gas: a wrong molar volume is not praised, although it follows from the readings") {
    // 0.089 g of magnesium give 0.089 / 24.305 x 24.47 L = 89.6 mL, far more than the tube holds.
    // With 0.020 g (20 mL) and more than 10 mL of air in the tube, a third is not hydrogen.
    struct Case {
        double magnesium_g, water_mL;
        const char *says;
        bool volume_counts;
    };
    for (const Case &one : {Case{0.089, 60.0, "bubbled out", false},
                            Case{0.020, 40.0, "air was counted", true}}) {
        Student s("gas");
        Lab &lab = s.lab;
        s.dress();
        const int balance = s.take("balance");
        const int boat = s.take("weighing_boat");
        Student::done(lab.place_on(boat, balance));
        s.read(balance);
        Student::done(lab.tare(balance));
        Student::done(lab.add_reagent(boat, "mg_ribbon", one.magnesium_g));
        s.wait(3.0);
        const int tube = gas_setup(s, one.water_mL);
        const int flask = s.take("flask_125", "hcl_1m", 50.0);
        Student::done(lab.stir(flask, 1.0));
        Student::done(lab.transfer_solid(boat, flask, 1.0));
        s.wait(1.0);
        Student::done(lab.connect_gas(flask, tube));
        s.wait_long(900.0);
        const double volume = lab.state(tube).number("gas_volume_mL");
        const double moles = one.magnesium_g / 24.305;
        Student::done(lab.submit_answer("moles", moles));
        Student::done(lab.submit_answer("volume", volume));
        Student::done(lab.submit_answer("molar_volume",
                                        volume / 1000.0 * (101.325 - 3.17) / 101.325 / moles));
        s.wait(1.0);
        MESSAGE("total " << s.grade() << " with " << volume << " mL");
        CHECK(s.score["Molar volume"] == Approx(0.5));
        CHECK(s.comment["Molar volume"].find(one.says) != std::string::npos);
        CHECK(s.score["Moles of hydrogen"] == Approx(1.0));
        CHECK(s.score["Volume of gas"] == Approx(one.volume_counts ? 1.0 : 0.0));
        CHECK(s.score["Losing no gas"] == Approx(one.volume_counts ? 1.0 : 0.0));
    }
}

TEST_CASE("the catalog, and what the student may see") {
    Student s("titration");
    Lab &lab = s.lab;
    const List all = lab.guided_experiments();
    REQUIRE(all.size() == 4);
    for (const Value &value : all) {
        const Record &one = std::get<Record>(value.is);
        for (const char *name : {"id", "title", "objective", "background"}) {
            CHECK_FALSE(one.text(name).empty());
        }
        CHECK_FALSE(std::get<List>(one.find("needs")->is).empty());
        CHECK(lab.start_session({.guided = one.text("id")}).ok);
        CHECK(lab.guided_state().text("id") == one.text("id"));
        CHECK(lab.guided_state().number("step") == 0.0);
    }
    refused(lab.start_session({.guided = "alchemy"}), "no such Guided");
    REQUIRE(lab.start_session({}).ok);
    CHECK(lab.guided_state().fields().empty());
    refused(lab.submit_answer("volume", 1.0), "Sandbox");
    refused(lab.finish_guided(), "Sandbox");

    REQUIRE(lab.start_session({.seed = 3, .guided = "titration"}).ok);
    refused(lab.submit_answer("nonsense", 1.0), "asked");
    refused(lab.submit_answer("volume", std::nan("")), "number");
    const std::string state = to_json(lab.guided_state());
    for (const char *hidden : {"expected", "strength", "overshoot", "points"}) {
        CHECK(state.find(hidden) == std::string::npos);
    }
    // Nothing done and nothing answered gives no more than the points for safety.
    CHECK(s.grade() == Approx(15.0));
}

TEST_CASE("the report holds what the student wrote, safely, and no true values") {
    Student s("titration");
    Lab &lab = s.lab;
    Student::done(lab.write_note("<script>alert('x')</script> & pink\nat last"));
    Student::done(lab.record_reading("burette <start>", 0.35, "mL", "0.350"));
    s.write("other", 1.25, "mL");
    Student::done(lab.record_reading("false", 1.5, "mL", "<b>"));
    s.take("beaker_250", "hcl_1m", 10.0);
    s.wait(20.0); // without goggles
    Student::done(lab.submit_answer("concentration", 0.1023));
    std::string page = lab.report_html();
    CHECK(page.find("Not graded yet") != std::string::npos);
    s.grade();
    page = lab.report_html();
    CHECK(page.starts_with("<!DOCTYPE html>"));
    CHECK(page.find("<script") == std::string::npos);
    CHECK(page.find("&lt;script&gt;") != std::string::npos);
    CHECK(page.find("pink<br>at last") != std::string::npos);
    CHECK(page.find("burette &lt;start&gt;") != std::string::npos);
    CHECK(page.find("0.350 mL") != std::string::npos); // as it was written
    CHECK(page.find("0.1023 mol/L") != std::string::npos);
    CHECK(page.find("95 of 100") != std::string::npos);
    CHECK(page.find("Put on your goggles") != std::string::npos);
    CHECK(page.find("http") == std::string::npos);
    CHECK(page.find("src=") == std::string::npos);
    const double strength = s.strength("naoh_0_1m");
    for (const double hidden : {strength, 0.1 * strength}) {
        CHECK(page.find(std::to_string(hidden).substr(0, 6)) == std::string::npos);
    }
    REQUIRE(lab.start_session({}).ok);
    CHECK(lab.report_html().find("Sandbox Session") != std::string::npos);
}

TEST_CASE("calorimetry: a second later with the thermometer does not decide over the marks") {
    // In an open beaker or flask the peak falls off faster than in the cup, so there the reading and
    // the true peak are far apart by the time a thermometer has missed it.
    for (const char *kind : {"beaker_250", "flask_250", "calorimeter"}) {
        CAPTURE(kind);
        double last = 1.0;
        for (const double late_s : {30.0, 58.0, 60.0, 62.0, 75.0, 90.0}) {
            CAPTURE(late_s);
            Student s("calorimetry", 3);
            Lab &lab = s.lab;
            s.dress();
            const int cup = s.take(kind);
            const int acid = s.take("cylinder_100", "hcl_1m", 50.0);
            const int base = s.take("cylinder_100", "naoh_1m", 50.0);
            const int thermometer = s.take("thermometer");
            Student::done(lab.pour(acid, cup, 100.0));
            Student::done(lab.stir(cup, 0.6));
            Student::done(lab.insert_probe(thermometer, cup));
            s.wait(20.0);
            const double before = s.write("before", s.read(thermometer), "°C");
            Student::done(lab.insert_probe(thermometer, 0));
            Student::done(lab.pour(base, cup, 100.0));
            s.wait(late_s);
            Student::done(lab.insert_probe(thermometer, cup));
            double highest = before;
            for (int i = 0; i < 400; ++i) {
                s.wait(0.1);
                highest = std::max(highest, lab.read(thermometer).number("value"));
            }
            s.write("highest", highest, "°C");
            Student::done(lab.submit_answer("rise", highest - before));
            s.wait(1.0);
            s.grade();
            const double now = s.score["Change of temperature"];
            CHECK(std::abs(now - last) < 0.25);
            if (late_s <= 60.0) {
                CHECK(now > 0.99);
            }
            last = now;
        }
    }
}

TEST_CASE("calorimetry: the thermometer decides what the highest temperature was") {
    // 40 mL of acid and 50 mL of base. 40.0 mmol x 57.6 kJ/mol = 2.30 kJ in 90 mL, 383 J/K with the cup:
    // 6.0 K. When the base comes in portions the first 80 mL are 6.7 K warmer for a moment, which no
    // thermometer follows. Whatever the display said at its highest is right, and 1.5 K more is not.
    struct Way { int portions; double seconds, late_s, wrong_K; };
    for (const Way &way : {Way{1, 0.0, -20.0, 0.0}, {5, 1.0, -20.0, 0.0}, {5, 2.0, -20.0, 0.0},
                           {10, 0.5, -20.0, 0.0}, {5, 1.0, 15.0, 0.0}, {5, 1.0, -20.0, 1.5}}) {
        CAPTURE(way.portions);
        CAPTURE(way.seconds);
        CAPTURE(way.late_s);
        Student s("calorimetry", 3);
        Lab &lab = s.lab;
        s.dress();
        const int cup = s.take("calorimeter");
        const int acid = s.take("cylinder_100", "hcl_1m", 40.0);
        const int base = s.take("cylinder_100", "naoh_1m", 50.0);
        const int first = s.take("thermometer"), second = s.take("thermometer");
        Student::done(lab.pour(acid, cup, 100.0));
        Student::done(lab.stir(cup, 0.6));
        // Either thermometer may be the one that is read. The first may leave before the base comes.
        Student::done(lab.insert_probe(first, cup));
        s.wait(20.0);
        const double before = s.write("before", s.read(first), "°C");
        if (way.late_s > 0.0) {
            Student::done(lab.insert_probe(first, 0));
        }
        double highest = before;
        for (int i = 0; i < 900; ++i) {
            for (int k = 0; k < way.portions; ++k) {
                if (i == static_cast<int>(std::lround(k * way.seconds * 10.0))) {
                    Student::done(lab.pour(base, cup, 50.0 / way.portions));
                }
            }
            if (way.late_s > 0.0 && i == static_cast<int>(way.late_s * 10.0)) {
                Student::done(lab.insert_probe(second, cup));
            }
            s.wait(0.1);
            if (way.late_s < 0.0 || i > way.late_s * 10.0) {
                highest = std::max(highest,
                                   lab.read(way.late_s < 0.0 ? first : second).number("value"));
            }
        }
        s.write("highest", highest, "°C");
        Student::done(lab.submit_answer("rise", highest - before + way.wrong_K));
        s.wait(1.0);
        s.grade();
        if (way.wrong_K > 0.0) {
            CHECK(s.score["Change of temperature"] < 0.5);
        } else {
            CHECK(s.score["Change of temperature"] > 0.99);
        }
    }
}
