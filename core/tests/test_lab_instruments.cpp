// Instruments show what a real one would: late, a little wrong and with a flickering last digit.

#include "doctest.h"
#include "lab_session.h"

#include <cmath>
#include <vector>

using namespace chemlab;
using doctest::Approx;
using session::Bench;
using session::refused;

namespace {

double shown(const Bench &bench, int instrument) {
    return bench.lab.read(instrument).number("value");
}
bool stable(const Bench &bench, int instrument) {
    return bench.lab.read(instrument).fields.flag("stable");
}
std::string text(const Bench &bench, int instrument) {
    return bench.lab.read(instrument).fields.text("text");
}

} // namespace

TEST_CASE("the balance") {
    Bench bench;
    Lab &lab = bench.lab;
    const int balance = bench.place("balance");
    const int boat = bench.place("weighing_boat");
    bench.wait(5.0);
    CHECK(std::abs(shown(bench, balance)) < 0.006); // noise of 0.001 g
    Bench::done(lab.place_on(boat, balance));
    bench.wait(0.6); // with a time constant of 0.5 s: 2 g x (1 - exp(-1.2)) = 1.398 g
    CHECK(shown(bench, balance) == Approx(1.398).epsilon(0.01));
    CHECK_FALSE(stable(bench, balance));
    refused(lab.tare(balance), "steady");
    bench.wait(10.0);
    CHECK(stable(bench, balance));
    CHECK(shown(bench, balance) == Approx(2.0).epsilon(0.005));
    CHECK(text(bench, balance).size() == 5); // "2.001"
    Bench::done(lab.tare(balance));
    CHECK(text(bench, balance) == "0.000");
    Bench::done(lab.add_reagent(boat, "khp", 0.5105));
    bench.wait(10.0);
    CHECK(shown(bench, balance) == Approx(0.5105).epsilon(0.01));

    // The last digit flickers by about 0.001 g.
    double sum = 0.0, squares = 0.0;
    constexpr int times = 400;
    for (int i = 0; i < times; ++i) {
        bench.wait(0.5);
        sum += shown(bench, balance);
        squares += shown(bench, balance) * shown(bench, balance);
    }
    const double mean = sum / times;
    const double deviation = std::sqrt(squares / times - mean * mean);
    // Rounding to 0.001 g adds 0.001 / sqrt(12): sqrt(1 + 1/12) = 1.04 mg.
    CHECK(deviation == Approx(0.00104).epsilon(0.2));

    refused(lab.place_on(bench.place("beaker_100"), balance), "off the balance");
    Bench::done(lab.place_on(boat, 0));
    bench.wait(10.0);
    CHECK(shown(bench, balance) == Approx(-2.0).epsilon(0.005));
    Bench::done(lab.place_on(bench.with("beaker_600", {{"water", 400.0}}), balance));
    bench.wait(10.0);
    CHECK(text(bench, balance) == "Overload"); // 118 + 399 g on a balance for 420 g
    refused(lab.tare(balance), "too much");
    refused(lab.tare(boat), "not a balance");
}

TEST_CASE("the pH meter is wrong until it is calibrated") {
    for (const std::uint64_t seed : {1, 2, 3}) {
        Bench bench(seed);
        Lab &lab = bench.lab;
        const int meter = bench.place("ph_meter");
        const int seven = bench.with("beaker_100", {{"buffer_7", 50.0}});
        const int four = bench.with("beaker_100", {{"buffer_4", 50.0}});
        const int ten = bench.with("beaker_100", {{"buffer_10", 50.0}});
        const int unknown = bench.with("beaker_100", {{"acetic_1m", 50.0}});
        bench.wait(1.0);
        CHECK(text(bench, meter) == "----");
        refused(lab.calibrate(meter, 7.0), "into the buffer");
        const auto measure = [&](int beaker) {
            Bench::done(lab.insert_probe(meter, beaker));
            bench.wait(120.0);
            CHECK(stable(bench, meter));
            return shown(bench, meter);
        };
        // The offset is 0.075 to 0.15.
        CHECK(std::abs(measure(seven) - 7.0) > 0.05);
        CHECK(std::abs(shown(bench, meter) - 7.0) < 0.2);
        refused(lab.calibrate(meter, 4.0), "recognize");
        refused(lab.calibrate(meter, 20.0), "between 0 and 14");
        refused(lab.calibrate(meter, std::nan("")), "between 0 and 14");
        CHECK(Bench::done(lab.calibrate(meter, 7.0)).number("points") == 1.0);
        measure(four);
        CHECK(Bench::done(lab.calibrate(meter, 4.01)).number("points") == 2.0);
        measure(ten);
        CHECK(Bench::done(lab.calibrate(meter, 10.01)).number("points") == 3.0);
        CHECK(measure(seven) == Approx(7.0).epsilon(0.006));
        // 1 mol/L acetic acid: pH = (4.757 - log 1.0) / 2 = 2.38.
        CHECK(measure(unknown) == Approx(2.38).epsilon(0.02));
        refused(lab.calibrate(seven, 7.0), "not a pH meter");
        refused(lab.tare(meter), "not a balance");
    }
}

TEST_CASE("the electrode follows slowly and has to be covered") {
    Bench bench;
    Lab &lab = bench.lab;
    const int meter = bench.place("ph_meter");
    const int acid = bench.with("beaker_100", {{"hcl_1m", 50.0}});
    Bench::done(lab.insert_probe(meter, acid));
    bench.wait(6.7); // one time constant from pH 7 to about 0.1: 63 % of the way, at 2.6
    CHECK(shown(bench, meter) == Approx(2.6).epsilon(0.12));
    CHECK_FALSE(stable(bench, meter));
    refused(lab.calibrate(meter, 4.0), "steady");
    // 10 mL stand 6 mm high in a 100 mL beaker, and the electrode needs 20.
    Bench::done(lab.insert_probe(meter, bench.with("beaker_100", {{"hcl_1m", 10.0}})));
    bench.wait(1.0);
    CHECK(text(bench, meter) == "----");
    const auto why = [&] { return lab.read(meter).message; };
    CHECK_MESSAGE(why().find("not deep enough") != std::string::npos, why());
    CHECK_MESSAGE(why().find("20 mm") != std::string::npos, why());
    refused(lab.calibrate(meter, 4.0), "not deep enough");
    Bench::done(lab.insert_probe(meter, bench.place("beaker_100")));
    bench.wait(1.0);
    CHECK_MESSAGE(why().find("no liquid") != std::string::npos, why());
    Bench::done(lab.insert_probe(meter, 0));
    bench.wait(1.0);
    CHECK_MESSAGE(why().find("not in anything") != std::string::npos, why());
    Bench::done(lab.insert_probe(meter, acid));
    bench.wait(1.0);
    CHECK(why().empty());
}

TEST_CASE("the thermometer") {
    Bench bench(4, 21.0);
    Lab &lab = bench.lab;
    const int thermometer = bench.place("thermometer");
    const int plate = bench.place("hot_plate");
    const int beaker = bench.with("beaker_250", {{"water", 150.0}});
    bench.wait(1.0);
    CHECK(shown(bench, thermometer) == Approx(21.0).epsilon(0.015)); // accuracy 0.2
    CHECK(lab.read(thermometer).fields.text("unit") == "°C");
    Bench::done(lab.place_on(beaker, plate));
    Bench::done(lab.set_heat(plate, true, 0.6));
    bench.wait(600.0);
    const double hot = bench.celsius(beaker);
    REQUIRE(hot > 40.0);
    Bench::done(lab.insert_probe(thermometer, beaker));
    bench.wait(3.1); // 63 % of the way
    CHECK(shown(bench, thermometer) == Approx(21.0 + 0.632 * (hot - 21.0)).epsilon(0.05));
    bench.wait(30.0);
    CHECK(shown(bench, thermometer) == Approx(bench.celsius(beaker)).epsilon(0.02));
    Bench::done(lab.insert_probe(thermometer, 0));
    bench.wait(3.1); // in air it takes 50 times as long
    CHECK(shown(bench, thermometer) > hot - 5.0);
    refused(lab.insert_probe(plate, beaker), "Only a thermometer");
    refused(lab.insert_probe(thermometer, bench.place("pipette_10")), "does not fit");
    refused(lab.read(plate), "not an instrument");
}

TEST_CASE("the barometer") {
    Lab lab;
    REQUIRE(lab.load_data(real::files()) == "");
    REQUIRE(lab.start_session({.seed = 5, .guided = "", .pressure_kPa = 99.0}).ok);
    const int barometer = lab.place("barometer");
    lab.advance(5.0);
    // Accuracy 0.05 kPa and four times the noise of 0.01.
    CHECK(std::abs(lab.read(barometer).number("value") - 99.0) < 0.10);
    CHECK(lab.read(barometer).fields.flag("stable"));
}
