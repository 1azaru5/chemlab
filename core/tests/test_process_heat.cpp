// Heat: Reactions and dissolving in a coffee cup, warming, cooling, evaporating and boiling.

#include "doctest.h"
#include "lab_bench.h"

#include <algorithm>
#include <cmath>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::celsius;
using lab::mol;

namespace {

// Highest or lowest temperature within some minutes of stirring, in K from the start.
double change_K(Bench &bench, ActiveContainer &cup, double seconds, double start_C = 25.0) {
    double most = 0.0;
    for (double t = 0.0; t < seconds; t += 1.0) {
        bench.processes.advance(1.0);
        const double change = celsius(cup) - start_C;
        most = std::abs(change) > std::abs(most) ? change : most;
    }
    return most;
}

} // namespace

// Heat capacities below: water 75.291 J/(mol K), 4.179 J/(g K); cup 7.8 J/K; ions from the NBS
// tables, in J/(mol K): Na+ 46.4, NH4+ 79.9, Cl- -136.4, OH- -148.5. Enthalpies of formation from
// the same tables, in kJ/mol: Na+ -240.12, OH- -229.994, NH4+ -132.51, Ca+2 -542.83,
// Cl- -167.159, H2O -285.830.

TEST_CASE("neutralization in the coffee-cup calorimeter") {
    // 0.0500 mol H+ + OH- -> H2O gives (285.830 - 229.994) = 55.836 kJ/mol, so 2792 J.
    // 100 mL of 0.5 mol/L NaCl: ions fill 0.8 mL, so 98.9 g of water, 413 J/K, less 4.5 J/K for
    // the ions, plus the cup: 416 J/K. 2792 / 416 = 6.7 K, less what the cup loses:
    // 0.1 W/K * 6.7 K for some seconds.
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "hcl_1m", 50.0);
    bench.give(cup, "naoh_1m", 50.0);
    cup.set_stirring(0.5);
    const double highest = change_K(bench, cup, 60.0);
    CHECK(highest == Approx(6.7).epsilon(0.02));
    // Neutral, or a little below once some carbon dioxide has come in from the air.
    CHECK(cup.speciation().pH() < 7.05);
    CHECK(cup.speciation().pH() > 6.0);
    // After ten minutes it has lost about 0.1 W/K * 6.5 K * 600 s = 390 J, or 0.9 K.
    bench.processes.advance(540.0);
    CHECK(highest - (celsius(cup) - 25.0) == Approx(0.9).epsilon(0.1));
}

TEST_CASE("dissolving in the coffee-cup calorimeter") {
    struct Case {
        const char *reagent;
        double grams;
        double change_K;
    };
    // 100 mL of water: 99.70 g, 416.7 J/K; with the cup 424.5 J/K.
    // NaOH: 2 g = 0.0500 mol. -240.12 - 229.994 + 425.609 = -44.505 kJ/mol, 2225 J.
    //   Ions -5.1 J/K: 2225 / 419.4 = +5.31 K.
    // NH4Cl: 5 g = 0.09347 mol. -132.51 - 167.159 + 314.43 = +14.76 kJ/mol, -1380 J.
    //   Ions -5.3 J/K: -1380 / 419.2 = -3.29 K.
    // CaCl2: 5 g = 0.04505 mol. -542.83 - 2 * 167.159 + 795.8 = -81.35 kJ/mol, 3665 J.
    //   Ions about -13.5 J/K: 3665 / 411 = +8.9 K.
    // The cup exchanges at most 0.1 W/K * 9 K * 60 s = 54 J, 0.13 K, while they dissolve.
    for (const Case &test : {Case{"naoh_solid", 2.0, 5.31}, Case{"nh4cl", 5.0, -3.29},
                             Case{"cacl2", 5.0, 8.9}}) {
        CAPTURE(test.reagent);
        Bench bench;
        ActiveContainer &cup = bench.add("calorimeter");
        bench.give(cup, "water", 100.0);
        bench.give(cup, test.reagent, test.grams);
        cup.set_stirring(1.0);
        CHECK(change_K(bench, cup, 180.0) == Approx(test.change_K).epsilon(0.03));
        CHECK(cup.container().contents.mass_g(Phase::settled) +
                  cup.container().contents.mass_g(Phase::suspended) ==
              Approx(0.0).epsilon(1e-6));
    }
}

TEST_CASE("concentrated sulfuric acid heats up as it is diluted") {
    // 5 mL of the acid, 9.15 g or 0.0933 mol, in 95 mL of water. It gives off between
    // 73.35 kJ/mol (1000 mol of water per mol, NBS: -813.989 to about -887.6, in part HSO4-) and
    // the full 95.28 kJ/mol to SO4-2: 6.8 to 8.9 kJ over about 415 J/K, 16 to 21.5 K.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 95.0);
    bench.give(beaker, "h2so4_conc", 5.0);
    bench.processes.advance(3.0);
    CHECK(celsius(beaker) > 35.0);
    CHECK(celsius(beaker) < 46.5);
}

TEST_CASE("a closed flask cools by Newton's law") {
    // 100 mL of water at 60 C, 98.32 g: 410.9 J/K, and the glass 49.16 J/K, at first at 25 C.
    // Together (410.9 * 60 + 49.16 * 25) / 460.1 = 56.26 C. The glass passes 0.177 W/K on to the
    // room; from the water to the glass it is some 3 W/K, so water runs about 6 % warmer
    // relative to the room than the glass. After 1800 s:
    // 31.26 K * exp(-0.177 * 0.95 * 1800 / 460.1) = 16.2 K.
    Bench bench;
    ActiveContainer &flask = bench.add("flask_125");
    bench.give(flask, "water", 100.0, 60.0);
    flask.set_stopper(true);
    bench.processes.advance(1800.0);
    CHECK(celsius(flask) == Approx(41.2).epsilon(0.015));
    CHECK(flask.container().wall_temperature_K < flask.container().contents.temperature_K());
}

TEST_CASE("water on a hot plate boils and stays at its boiling point") {
    for (const double pressure_kPa : {101.325, 90.0}) {
        CAPTURE(pressure_kPa);
        // 101.325 kPa: 99.97 C. 90 kPa: 96.7 C (saturation tables: 90 kPa at 96.69 C). The
        // vapour pressure in the data is good to 0.3 %, which is 0.1 K.
        const double boiling_C = pressure_kPa > 100.0 ? 99.97 : 96.69;
        Bench bench({.pressure_kPa = pressure_kPa});
        HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 100.0);
        beaker.place_on(&plate);
        plate.set(true, 1.0);
        double hottest = 0.0;
        for (int i = 0; i < 600 && beaker.state().boiling_mol_per_s <= 0.0; ++i) {
            bench.processes.advance(1.0);
        }
        REQUIRE(beaker.state().boiling_mol_per_s > 0.0);
        // Once it boils steadily, the heat that comes in and is not lost through the wall makes
        // steam: 40.66 kJ/mol at 100 C (40.8 at 97 C).
        bench.processes.advance(30.0);
        const double water = mol(beaker, "H2O(l)");
        const double heat = beaker.state().heat_from_sources_J;
        double lost = 0.0;
        for (int i = 0; i < 60; ++i) {
            bench.processes.advance(1.0);
            hottest = std::max(hottest, celsius(beaker));
            lost += 0.24 * (beaker.container().wall_temperature_K - 298.15);
        }
        CHECK(hottest == Approx(boiling_C).epsilon(0.002));
        CHECK(celsius(beaker) == Approx(boiling_C).epsilon(0.002));
        const double steam = water - mol(beaker, "H2O(l)");
        const double used = beaker.state().heat_from_sources_J - heat - lost;
        CHECK(steam > 0.1);
        CHECK(used / steam == Approx(40700.0).epsilon(0.03));
    }
}

TEST_CASE("a burner boils water, and dry glass gets much hotter than wet glass") {
    Bench bench;
    HeatSource &burner = bench.processes.add_heat_source(lab::apparatus("bunsen_burner"));
    ActiveContainer &wet = bench.add("beaker_250");
    ActiveContainer &dry = bench.add("beaker_250");
    bench.give(wet, "water", 100.0);
    wet.place_on(&burner);
    dry.place_on(&burner);
    burner.set(true, 1.0);
    bench.processes.advance(240.0);
    CHECK(celsius(wet) == Approx(99.97).epsilon(0.002));
    CHECK(dry.container().wall_temperature_K > wet.container().wall_temperature_K + 200.0);
    burner.set(false, 0.0);
    bench.processes.advance(60.0);
    CHECK(celsius(wet) < 99.0);
}

TEST_CASE("water evaporates slowly, cools a little, and slower where the air is damp") {
    const auto lost_mm_per_day = [](double humidity) {
        Bench bench({.relative_humidity = humidity});
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 200.0);
        bench.processes.advance(7200.0); // temperature settles
        const double before = beaker.container().contents.mass_g(Phase::aqueous);
        CHECK(celsius(beaker) < 25.0);
        CHECK(celsius(beaker) > 22.0);
        bench.processes.advance(36000.0);
        beaker.touch();
        const double area_cm2 = 3.14159 * 3.39 * 3.39;
        return (before - beaker.container().contents.mass_g(Phase::aqueous)) / area_cm2 * 10.0 *
               2.4;
    };
    const double dry = lost_mm_per_day(0.5);
    // Open water indoors loses one to a few mm a day.
    CHECK(dry > 0.5);
    CHECK(dry < 4.0);
    // The driving pressure falls from about 1/2 to 1/5 of that of water at 25 C, less the
    // cooling, which is smaller too.
    CHECK(lost_mm_per_day(0.8) / dry == Approx(0.4).epsilon(0.15));
}
