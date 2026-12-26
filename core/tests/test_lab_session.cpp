// Time, events, the Experiment Log, and whole pieces of work.

#include "doctest.h"
#include "lab_session.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <sstream>

using namespace chemlab;
using doctest::Approx;
using session::Bench;
using session::refused;

namespace {

// Some work with everything that involves chance, at this many frames a second.
std::string work(std::uint64_t seed, int frames_per_second, int scale) {
    Bench bench(seed);
    Lab &lab = bench.lab;
    const auto wait = [&](int half_seconds) { // of real time
        for (int i = 0; i < half_seconds * frames_per_second / 2; ++i) {
            lab.advance(1.0 / frames_per_second);
        }
    };
    const int balance = bench.place("balance");
    const int meter = bench.place("ph_meter");
    const int thermometer = bench.place("thermometer");
    const int burette = bench.with("burette_50", {{"naoh_0_1m", 50.0}});
    const int beaker = bench.with("beaker_250", {{"hcl_1m", 2.0}, {"water", 80.0}});
    lab.insert_probe(meter, beaker);
    lab.insert_probe(thermometer, beaker);
    lab.stir(beaker, 0.5);
    lab.set_time_scale(scale);
    lab.set_flow(burette, beaker, 0.4);
    wait(20);
    lab.set_flow(burette, 0, 0.0);
    lab.add_reagent(beaker, "mg_ribbon", 0.05);
    wait(6);
    lab.place_on(beaker, balance);
    wait(9);
    for (const int id : {balance, meter, thermometer}) {
        lab.write_note(lab.read(id).fields.text("text"));
    }
    return lab.experiment_log();
}

} // namespace

TEST_CASE("the same seed and actions give the same Session at any frame rate") {
    for (const int scale : {1, 60}) {
        const std::string at_60 = work(11, 60, scale);
        CHECK(at_60 == work(11, 60, scale));
        CHECK(at_60 == work(11, 24, scale));
        CHECK(at_60 == work(11, 144, scale));
        CHECK(at_60 != work(12, 60, scale));
    }
}

TEST_CASE("time") {
    Bench bench;
    Lab &lab = bench.lab;
    for (int i = 0; i < 600; ++i) {
        lab.advance(1.0 / 60.0);
    }
    CHECK(lab.clock() == Approx(10.0).epsilon(1e-9));
    Bench::done(lab.set_time_scale(60));
    CHECK(lab.time_scale() == 60);
    CHECK(session::count(lab.take_events(), "time_scale_changed") == 1);
    lab.advance(1.0);
    CHECK(lab.clock() == Approx(70.0));
    for (const int bad : {0, -1, 2, 1000}) {
        refused(lab.set_time_scale(bad), "1, 10 or 60");
    }
    for (const double bad : {0.0, -1.0, std::nan(""), HUGE_VAL}) {
        lab.advance(bad);
    }
    CHECK(lab.clock() == Approx(70.0));
    REQUIRE(lab.start_session({}).ok);
    CHECK(lab.clock() == 0.0);
    CHECK(lab.time_scale() == 1);
    CHECK(lab.items().empty());
}

TEST_CASE("events tell what happens") {
    Bench bench;
    Lab &lab = bench.lab;
    const int beaker = bench.with("beaker_250", {{"bacl2_0_1m", 50.0}});
    bench.wait(5.0);
    lab.take_events();
    Bench::done(lab.add_reagent(beaker, "na2so4_0_1m", 50.0));
    bench.wait(10.0);
    CHECK(session::count(lab.take_events(), "solid_formed") == 1);
    CHECK(lab.take_events().empty());

    const int fizz = bench.with("beaker_250", {{"hcl_1m", 50.0}});
    Bench::done(lab.add_reagent(fizz, "zn_granules", 2.0));
    bench.wait(30.0);
    const List zinc = lab.take_events();
    CHECK(session::count(zinc, "reaction_started") == 1);
    CHECK(session::count(zinc, "gas_released") == 1);
    CHECK(lab.state(fizz).number("bubbling") > 0.0);

    const int base = bench.with("beaker_250", {{"naoh_1m", 50.0}});
    bench.wait(3.0);
    lab.take_events();
    Bench::done(lab.add_reagent(base, "phenolphthalein", 0.5));
    bench.wait(3.0);
    CHECK(session::count(lab.take_events(), "color_changed") == 1);

    const int plate = bench.place("hot_plate");
    const int pan = bench.with("beaker_100", {{"water", 30.0}});
    Bench::done(lab.place_on(pan, plate));
    Bench::done(lab.set_heat(plate, true, 1.0));
    bench.wait(600.0);
    const List heated = lab.take_events();
    CHECK(session::count(heated, "boiling") == 1);
    CHECK(lab.state(pan).number("steam") > 0.5);
    for (const Value &value : heated) {
        const Record &event = std::get<Record>(value.is);
        CHECK(event.number("time") <= lab.clock());
        CHECK_FALSE(event.text("text").empty());
        CHECK(event.find("apparatus") != nullptr);
    }
}

TEST_CASE("the revision changes with what can be seen, and only then") {
    Bench bench;
    Lab &lab = bench.lab;
    const int beaker = bench.with("beaker_250", {{"water", 100.0}});
    const int other = bench.place("beaker_100");
    bench.wait(60.0);
    const int before = lab.revision(beaker);
    const int empty = lab.revision(other);
    bench.wait(5.0);
    CHECK(lab.revision(beaker) == before);
    Bench::done(lab.pour(beaker, other, 10.0));
    CHECK(lab.revision(beaker) > before);
    CHECK(lab.revision(other) > empty);
    CHECK(lab.state(other).number("revision") == lab.revision(other));
    const Record state = lab.state(other);
    for (const char *name :
         {"kind", "temperature_C", "wall_temperature_C", "broken", "stoppered", "in_fume_hood",
          "volume_mL", "capacity_mL", "liquids", "solid", "bubbling", "boiling", "steam", "fumes",
          "fume_color", "burning", "flame_color", "flow_mL_per_s", "revision"}) {
        CHECK_MESSAGE(state.find(name) != nullptr, name);
    }
}

TEST_CASE("the Experiment Log holds every action, refusals too") {
    Bench bench(42);
    Lab &lab = bench.lab;
    const int beaker = bench.with("beaker_250", {{"hcl_1m", 100.0}});
    bench.wait(1.0);
    lab.pour(beaker, 99, 5.0);
    lab.write_note("It said \"4.2\"\n\\ done");
    refused(lab.record_reading("pH", std::nan(""), ""), "a number");
    Bench::done(lab.record_reading("burette, start", 0.35, "mL"));
    std::istringstream lines(lab.experiment_log());
    std::vector<std::string> all;
    for (std::string line; std::getline(lines, line);) {
        CHECK(line.front() == '{');
        CHECK(line.back() == '}');
        all.push_back(line);
    }
    REQUIRE(all.size() == 8);
    const auto has = [&](std::size_t i, const char *part) {
        CHECK_MESSAGE(all[i].find(part) != std::string::npos, all[i]);
    };
    has(0, R"("entry":"session")");
    has(0, R"("seed":"42")");
    has(0, R"("naoh_0_1m":)");
    has(1, R"("action":"place","apparatus":"beaker_250","ok":true,"id":1)");
    has(2, R"("reagent":"hcl_1m","quantity":100,"ok":true,"added":100)");
    has(3, R"("entry":"sample","apparatus":1)");
    // 0.1 mol of HCl in 100 mL: pH -log10(0.1 to 1 times its activity coefficient, about 0.8).
    has(3, R"("pH":0.)");
    has(3, R"j("Cl-(aq)":0.)j");
    has(4, R"("ok":false,"message":"That is not in the lab.")");
    has(5, R"("text":"It said \"4.2\"\n\\ done")");
    has(6, R"("value":null)");
    has(7, R"("value":0.35,"unit":"mL","ok":true)");
}

TEST_CASE("an observer hears everything and can stop the Session") {
    struct Watcher : LabObserver {
        explicit Watcher(Lab &watched) : lab(watched) { lab.attach(*this); }
        ~Watcher() override { lab.detach(*this); }
        void on_entry(const Record &entry) override {
            ++entries[entry.text("entry")];
            if (entry.text("type") == "solid_formed") {
                Bench::done(lab.set_time_scale(1));
            }
            if (entry.text("action") == "write_note") {
                lab.end_session("That is enough.");
            }
        }
        void on_step(double seconds) override { time += seconds; }
        Lab &lab;
        std::map<std::string, int> entries;
        double time = 0.0;
    };
    Bench bench;
    Lab &lab = bench.lab;
    Watcher watcher(lab);
    const int beaker = bench.with("beaker_250", {{"bacl2_0_1m", 50.0}, {"na2so4_0_1m", 50.0}});
    Bench::done(lab.set_time_scale(60));
    lab.advance(1.0); // the solid forms at once, and the rest of the minute is dropped
    CHECK(lab.time_scale() == 1);
    CHECK(lab.clock() < 5.0);
    CHECK(watcher.time == Approx(lab.clock()));
    CHECK(watcher.entries["action"] >= 4);
    CHECK(watcher.entries["sample"] >= 1);
    CHECK(watcher.entries["event"] >= 2);
    lab.write_note("stop");
    CHECK_FALSE(lab.is_running());
    CHECK(session::count(lab.take_events(), "session_ended") == 1);
    refused(lab.pour(beaker, 0, 1.0), "ended");
    const double end = lab.clock();
    lab.advance(1.0);
    CHECK(lab.clock() == end);
    CHECK_FALSE(lab.state(beaker).fields().empty()); // the game can still draw it
    CHECK(lab.start_session({}).ok);
    CHECK(lab.is_running());
}

TEST_CASE("the catalogs") {
    Bench bench;
    const Lab &lab = bench.lab;
    REQUIRE(lab.elements().size() == 118);
    const Record iron = std::get<Record>(lab.elements()[25].is);
    CHECK(iron.text("symbol") == "Fe");
    CHECK(iron.number("atomic_mass") == Approx(55.845));
    CHECK(lab.apparatus().size() == lab.database()->apparatus().size());
    bool found = false;
    for (const Value &value : lab.reagents()) {
        const Record &reagent = std::get<Record>(value.is);
        for (const char *name : {"id", "name", "form", "unit", "label"}) {
            CHECK_FALSE(reagent.text(name).empty());
        }
        CHECK(reagent.find("hazards") != nullptr);
        if (reagent.text("id") == "cuso4_0_1m") {
            found = true;
            const Color color = std::get<Color>(reagent.find("color")->is);
            CHECK(color.b > color.r); // blue
            CHECK(reagent.text("unit") == "mL");
        }
    }
    CHECK(found);
}

TEST_CASE("a titration finds the strength of the sodium hydroxide") {
    // 0.5105 g of KHP (204.22 g/mol) is 2.500 mmol, so the end point comes after 2.500 mmol of
    // NaOH: 25.00 mL / strength. Phenolphthalein turns within a drop or two of it.
    Bench bench(7);
    Lab &lab = bench.lab;
    const int flask = bench.with("flask_250", {{"khp", 0.5105}, {"water", 50.0},
                                               {"phenolphthalein", 0.1}});
    const int burette = bench.with("burette_50", {{"naoh_0_1m", 53.83}});
    Bench::done(lab.stir(flask, 0.6));
    bench.wait(900.0);
    REQUIRE(bench.mol(flask, "KC8H5O4(s)") < 1e-9); // the KHP has dissolved
    const double start = bench.volume_mL(burette);
    Bench::done(lab.set_flow(burette, flask, 0.4));
    bench.wait(55.0); // 22 mL
    Bench::done(lab.set_flow(burette, 0, 0.0));
    bench.wait(2.0);
    lab.take_events();
    int drops = 0;
    while (drops < 120) {
        Bench::done(lab.release_drop(burette, flask));
        ++drops;
        bench.wait(1.0);
        const auto liquids = std::get<List>(lab.state(flask).find("liquids")->is);
        const Color color = std::get<Color>(std::get<Record>(liquids.at(0).is).find("color")->is);
        if (color.a > 0.02) { // the first pink that lasts
            break;
        }
    }
    double strength = 0.0;
    for (const ReagentBottle &bottle : lab.bottles()) {
        strength = bottle.reagent().id == "naoh_0_1m" ? bottle.strength() : strength;
    }
    const double used = start - bench.volume_mL(burette);
    MESSAGE("end point at " << used << " mL, equivalence at " << 25.0 / strength);
    CHECK(std::abs(used - 25.0 / strength) < 0.15);
}

TEST_CASE("a budget spreads the steps over the frames and changes nothing else") {
    std::vector<double> ends[2];
    for (const bool limited : {false, true}) {
        Bench bench;
        Lab &lab = bench.lab;
        std::vector<int> ids;
        for (const char *solid : {"caco3", "zn_granules", "cuso4_5h2o"}) {
            ids.push_back(bench.with("beaker_250", {{"hcl_1m", 60.0}, {solid, 3.0}}));
        }
        const int meter = bench.place("ph_meter");
        Bench::done(lab.insert_probe(meter, ids[0]));
        Bench::done(lab.set_time_scale(60));
        if (limited) {
            // No time at all: one step a frame, and at most 5 s stay behind.
            lab.advance(0.25, 0.0);
            CHECK(lab.clock() == Approx(0.1));
            for (int i = 0; i < 50; ++i) {
                lab.advance(1e-9, 0.0);
            }
            CHECK(lab.clock() == Approx(5.1));
        }
        while (lab.clock() < 299.95) {
            limited ? lab.advance(1.0 / 60.0, 0.05) : lab.advance(1.0 / 600.0);
        }
        while (lab.clock() < 600.0) { // ends on the same step
            lab.advance(1.0 / 600.0);
        }
        ends[limited].push_back(lab.clock());
        for (const int id : ids) {
            ends[limited].push_back(bench.celsius(id));
            ends[limited].push_back(bench.mol(id, "H+(aq)"));
        }
        ends[limited].push_back(lab.read(meter).fields.number("value"));
    }
    CHECK(ends[0] == ends[1]);
}

TEST_CASE("one frame with 12 active Containers") {
    // The budgets in ARCHITECTURE.md are 2 ms at 1x and 4 ms on average at 60x. Measure with
    // tools/alone.sh build/core/core/test_lab_session -tc="one frame*". The check itself is
    // loose, so that a busy computer does not break the build.
    for (const int scale : {1, 10, 60}) {
        Bench bench;
        Lab &lab = bench.lab;
        const int plate = bench.place("hot_plate");
        Bench::done(lab.set_heat(plate, true, 0.5));
        for (int i = 0; i < 2; ++i) {
            Bench::done(lab.place_on(
                bench.with("beaker_250", {{"water", 200.0}, {"cuso4_5h2o", 5.0}}), plate));
            const int fizzing = bench.with(
                "beaker_250", {{"acetic_1m", 100.0}, {"nahco3", 5.0}, {"zn_granules", 5.0}});
            const int zinc = bench.with("beaker_250", {{"cuso4_0_1m", 100.0}, {"zn_granules", 5.0}});
            Bench::done(lab.stir(zinc, 0.5));
            bench.with("flask_250", {{"hcl_1m", 100.0}, {"fe_filings", 2.0}});
            const int funnel = bench.place("filter_funnel");
            const int paper = bench.place("filter_paper");
            Bench::done(lab.set_drain(funnel, bench.place("beaker_250")));
            Bench::done(lab.fit_filter_paper(paper, funnel));
            Bench::done(lab.add_reagent(funnel, "bacl2_0_1m", 12.0));
            Bench::done(lab.add_reagent(funnel, "na2so4_0_1m", 12.0));
            Bench::done(lab.insert_probe(bench.place("ph_meter"), fizzing));
            Bench::done(lab.insert_probe(bench.place("thermometer"), zinc));
        }
        bench.wait(5.0);
        Bench::done(lab.set_time_scale(scale));
        std::vector<double> times;
        double sum = 0.0;
        for (int i = 0; i < (scale == 1 ? 1200 : 300); ++i) {
            const auto start = std::chrono::steady_clock::now();
            lab.advance(1.0 / 60.0);
            const std::chrono::duration<double, std::milli> time =
                std::chrono::steady_clock::now() - start;
            times.push_back(time.count());
            sum += time.count();
        }
        std::ranges::sort(times);
        MESSAGE(scale << "x: mean " << sum / static_cast<double>(times.size()) << " ms, 99 % below "
                      << times[times.size() * 99 / 100] << ", worst " << times.back());
#ifndef __SANITIZE_ADDRESS__
        CHECK(sum / static_cast<double>(times.size()) < 40.0);
#endif
    }
}
