// Concentrated sulfuric acid with water and with salts: how much heat and gas comes of it.

#include "doctest.h"
#include "lab_bench.h"
#include "molal.h"

#include <algorithm>
#include <cmath>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::celsius;
using lab::mol;

namespace {

double released(Bench &bench, std::string_view gas) {
    return bench.processes.room().released_mol(real::index_of(gas));
}

// 1 mol of acid in so much water at 25 C, at equilibrium.
Contents diluted(double water_mol) {
    Contents contents(real::database(), 298.15);
    contents.amounts()[real::index_of("H2SO4(l)")] = 1.0;
    contents.amounts()[water_index] = water_mol;
    EquilibriumSolver &solver = molal::solver(ActivityModel::debye_huckel);
    Speciation speciation(solver);
    REQUIRE(solver.equilibrate_isothermal(contents, speciation) == SolveResult::solved);
    return contents;
}

struct Extremes {
    double hottest = -1e9, coldest = 1e9, water_lost_g = 0.0;
};

Extremes watch(Bench &bench, ActiveContainer &beaker, double seconds) {
    const double before = mol(beaker, "H2O(l)");
    Extremes seen;
    for (int i = 0; i < std::lround(10.0 * seconds); ++i) {
        bench.processes.advance(0.1);
        seen.hottest = std::max(seen.hottest, celsius(beaker));
        seen.coldest = std::min(seen.coldest, celsius(beaker));
    }
    seen.water_lost_g = 18.015 * (before - mol(beaker, "H2O(l)"));
    return seen;
}

} // namespace

TEST_CASE("heat of diluting sulfuric acid") {
    // Enthalpy of formation of 1 mol H2SO4 in n mol of water less that of the liquid, -194.548
    // kcal/mol, from NBS Technical Note 270-3, pages 49 to 51:
    // n = 1: -201.193, so -6.645 kcal = -27.80 kJ, and so on.
    struct Row { double water, kJ; };
    for (const Row &row : {Row{1.0, -27.80}, {2.0, -41.45}, {5.0, -57.49}, {10.0, -66.54},
                           {20.0, -70.93}, {50.0, -72.78}, {200.0, -74.64}, {1000.0, -78.35}}) {
        CAPTURE(row.water);
        Contents apart(real::database(), 298.15);
        apart.amounts()[real::index_of("H2SO4(l)")] = 1.0;
        apart.amounts()[water_index] = row.water;
        const double heat = (diluted(row.water).enthalpy_J() - apart.enthalpy_J()) / 1000.0;
        // From 75 mol of water on it is the ions of the library that give the heat, within 2 %.
        CHECK(heat == Approx(row.kJ).epsilon(0.02));
    }
}

TEST_CASE("heat capacity of diluted sulfuric acid") {
    // International Critical Tables V, page 115: 2.417, 3.467 and 4.002 J/g with 5, 20 and 100 mol
    // of water for each mol of acid, 98.08 g.
    for (const auto &[water, J_per_g_K] : {std::pair{5.0, 2.417}, {20.0, 3.467}, {100.0, 4.002}}) {
        CAPTURE(water);
        const double grams = 98.08 + water * 18.015;
        CHECK(diluted(water).heat_capacity_J_per_K() / grams == Approx(J_per_g_K).epsilon(0.01));
    }
}

TEST_CASE("pouring diluted acid into water gives off the rest of the heat") {
    // 1 mol H2SO4 in 5 mol of water and 5 mol of water, both at 25 C. In 10 mol of water the heat of
    // formation is 2.163 kcal lower (-208.288 to -210.451), 9.05 kJ. The mixture weighs 278.2 g and
    // takes 2.999 J/(g K), 834 J/K: 10.8 K warmer.
    const Apparatus &beaker = lab::apparatus("beaker_600");
    Container strong(real::database(), beaker, 298.15), water(real::database(), beaker, 298.15);
    Contents spill(real::database(), 298.15);
    strong.contents = diluted(5.0);
    water.contents.amounts()[water_index] = 5.0;
    const double before = strong.contents.enthalpy_J() + water.contents.enthalpy_J();
    REQUIRE(pour(strong, {water, spill}, 1000.0).ok());
    CHECK(strong.contents.enthalpy_J() + water.contents.enthalpy_J() ==
          Approx(before).epsilon(1e-12));
    CHECK(water.contents.temperature_K() - 298.15 == Approx(10.8).epsilon(0.05));
    CHECK(water.contents.take_heat_of_mixing_J() == Approx(9050.0).epsilon(0.05));
    CHECK(water.contents.take_heat_of_mixing_J() == 0.0);
}

TEST_CASE("a little water in much acid gets hotter than a little acid in much water") {
    // 5 mL of water in 50 mL of acid: 0.277 mol in 0.934 mol of acid. In the limit of little water each
    // mol of it gives at least the 27.8 kJ of the hydrate: 7.7 kJ over 130 + 21 J/K and the glass.
    // 5 mL of acid in 50 mL of water: 0.0934 x 72 kJ = 6.7 kJ over 209 + 11 J/K and the glass.
    double hottest[2];
    for (const bool acid_first : {false, true}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_stirring(1.0);
        bench.give(beaker, acid_first ? "h2so4_conc" : "water", 50.0);
        bench.give(beaker, acid_first ? "water" : "h2so4_conc", 5.0);
        hottest[acid_first] = watch(bench, beaker, 5.0).hottest;
    }
    CHECK(hottest[false] > 40.0);
    CHECK(hottest[false] < 25.0 + 6700.0 / 209.0);
    CHECK(hottest[true] > hottest[false] + 10.0);
    CHECK(hottest[true] < 25.0 + 7700.0 / 130.0);
}

TEST_CASE("what starts far above its boiling point ends at it, not below") {
    // Water with a solute in it boils above 100 C under 1 atm, so none of these may be seen below
    // that after a step in which it boiled, and never colder than what went in.
    struct Mixture { const char *first, *second; double first_mL, second_mL; };
    for (const Mixture &one : {Mixture{"water", "h2so4_conc", 100.0, 50.0},
                               {"water", "h2so4_conc", 20.0, 10.0},
                               {"water", "h2so4_conc", 40.0, 20.0},
                               {"water", "h2so4_conc", 10.0, 30.0},
                               {"hcl_6m", "h2so4_conc", 50.0, 30.0},
                               {"hcl_conc", "h2so4_conc", 20.0, 20.0},
                               {"naoh_1m", "h2so4_conc", 50.0, 25.0}}) {
        CAPTURE(one.first);
        CAPTURE(one.first_mL);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, one.first, one.first_mL);
        bench.give(beaker, one.second, one.second_mL);
        const double before_J = bench.energy_J();
        for (int i = 0; i < 100; ++i) {
            bench.processes.advance(0.1);
            const bool boiled = beaker.state().boiling_mol_per_s > 1e-6;
            // Water vapour and HCl share the pressure, so with much HCl it can boil in the cold.
            if (boiled && std::string_view(one.first) == "water") {
                CHECK(celsius(beaker) > 99.0);
            }
            CHECK(celsius(beaker) > 24.0);
            CHECK(celsius(beaker) < 337.0); // where the acid itself boils
        }
        CHECK(bench.energy_J() == Approx(before_J).epsilon(1e-9));
        CHECK(beaker.state().unsolved == 0);
    }
}

TEST_CASE("HCl over sulfuric acid") {
    // Solubility of HCl under 1 atm in sulfuric acid, g in 100 g of the saturated solution: Coppadoro
    // 1909 in Seidell 1919, page 315. Over each of these solutions the pressure should be 1 atm. The
    // fit is one curve for all temperatures and holds within a factor of 3.5; without it the strongest
    // ones were 50 to 340 times too low.
    struct Row { double celsius, h2so4, hcl; };
    for (const Row &row : {Row{17, 44.6, 15.0}, {17, 59.4, 6.26}, {17, 73.7, 0.62}, {17, 77.5, 0.11},
                           {40, 44.2, 11.5}, {40, 61.1, 3.35}, {40, 73.2, 0.17}, {40, 81.4, 0.032},
                           {70, 48.0, 6.99}, {70, 62.7, 1.56}, {70, 83.0, 0.035}}) {
        CAPTURE(row.celsius);
        CAPTURE(row.h2so4);
        const double water_kg = (100.0 - row.h2so4 - row.hcl) / 1000.0;
        const double acid = row.h2so4 / 98.08 / water_kg, chloride = row.hcl / 36.46 / water_kg;
        const auto settled = molal::settle(ActivityModel::debye_huckel,
                                           {{"H+(aq)", 2.0 * acid + chloride},
                                            {"SO4-2(aq)", acid},
                                            {"Cl-(aq)", chloride}},
                                           row.celsius);
        const double kPa = settled.speciation.gas_pressure_kPa(real::index_of("HCl(g)"));
        CHECK(kPa > 101.3 / 3.5);
        CHECK(kPa < 101.3 * 3.5);
    }
}

TEST_CASE("concentrated sulfuric acid turns iodide into iodine and sulfur dioxide") {
    // 2 KI + 3 H2SO4 -> I2 + SO2 + 2 KHSO4 + 2 H2O with the acid in excess (Prescott and Johnson
    // 1917, article 280). 5.00 g KI is 30.12 mmol and 10 mL of acid hold 187 mmol: 15.06 mmol SO2.
    for (const double water : {0.0, 1.0}) { // some of the salt dissolves in it
        CAPTURE(water);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, "ki", 5.00);
        if (water > 0.0) {
            bench.give(beaker, "water", water);
            bench.processes.advance(5.0);
        }
        bench.give(beaker, "h2so4_conc", 10.0);
        const auto elements = bench.elements();
        const double energy = bench.energy_J();
        bench.processes.advance(3600.0);
        CHECK(released(bench, "SO2(g)") == Approx(0.01506).epsilon(0.02));
        CHECK(mol(beaker, "I2(s)") + mol(beaker, "I2(aq)") + mol(beaker, "I3-(aq)") ==
              Approx(0.01506).epsilon(0.02));
        CHECK(beaker.container().contents.surfaces_m2()[
                  real::index_of("I2(s)") - real::database().slots(Phase::settled).first] > 0.0);
        const auto after = bench.elements();
        for (std::size_t i = 0; i < after.size(); ++i) {
            CHECK(after[i] == Approx(elements[i]).epsilon(1e-9));
        }
        CHECK(bench.energy_J() == Approx(energy).epsilon(1e-9));
    }
    // Dilute acid does nothing to it.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "ki", 5.00);
    bench.give(beaker, "h2so4_1m", 50.0);
    bench.processes.advance(600.0);
    CHECK(released(bench, "SO2(g)") == 0.0);
    CHECK(mol(beaker, "I-(aq)") == Approx(0.03012).epsilon(0.01));
}

TEST_CASE("strong sulfuric acid holds on to its water") {
    // Total vapour pressure in mm Hg, International Critical Tables, volume 3, page 303. Pure water:
    // 23.76 at 25 C, 149.4 at 60 C, 760 at 100 C.
    struct Row { double percent, celsius, mmHg, water_mmHg; };
    EquilibriumSolver &solver = molal::solver(ActivityModel::debye_huckel);
    for (const Row &row : {Row{50, 25, 8.45, 23.76}, {60, 25, 3.97, 23.76}, {70, 25, 1.03, 23.76},
                           {80, 25, 0.124, 23.76}, {90, 25, 0.00765, 23.76}, {70, 60, 9.12, 149.4},
                           {80, 60, 1.47, 149.4}, {90, 60, 0.120, 149.4}, {50, 100, 326, 760.0},
                           {70, 100, 67.0, 760.0}, {80, 100, 13.9, 760.0}, {90, 100, 1.49, 760.0}}) {
        CAPTURE(row.percent);
        CAPTURE(row.celsius);
        Contents acid(real::database(), 273.15 + row.celsius);
        acid.amounts()[real::index_of("H2SO4(l)")] = row.percent / 98.08;
        acid.amounts()[water_index] = (100.0 - row.percent) / 18.015;
        Speciation speciation(solver);
        REQUIRE(solver.equilibrate_isothermal(acid, speciation) == SolveResult::solved);
        CHECK(speciation.relative_vapour_pressure() ==
              Approx(row.mmHg / row.water_mmHg).epsilon(0.05));
        CHECK(speciation.relative_vapour_pressure(acid) ==
              Approx(speciation.relative_vapour_pressure()).epsilon(1e-9));
    }
}

TEST_CASE("sulfuric acid gets hotter all the way while its water boils off") {
    // Boiling points under 760 mm Hg, same page: 140 C at 60 %, 165 at 70, 202 at 80. Stronger acid
    // loses its last water on this plate before it can boil.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    beaker.set_position({}, true);
    bench.give(beaker, "h2so4_1m", 100.0);
    beaker.place_on(&plate);
    plate.set(true, 1.0);
    struct Row { double percent, celsius; };
    for (const Row &row : {Row{60.0, 140.0}, {70.0, 165.0}, {80.0, 202.0}}) {
        CAPTURE(row.percent);
        const double water = 9.808 * (100.0 - row.percent) / row.percent / 18.015;
        for (int i = 0; i < 6000 && mol(beaker, "H2O(l)") > water; ++i) {
            bench.processes.advance(1.0);
        }
        CHECK(std::abs(celsius(beaker) - row.celsius) < 4.0);
    }
    CHECK(beaker.state().unsolved == 0);
}

TEST_CASE("what hardly any water is left of still takes up heat") {
    // Kopp's rule: the molar heat capacity of a salt is the sum over its atoms. For solids of NBS TN
    // 270-3 with the ions of NH4HSO4: NH4Cl 84.1 less NaCl 50.5 plus Na 26 gives NH4+ some 60, and
    // (NH4)2SO4 187.5 less that twice gives SO4 68. With H at about 10, 1 mol NH4HSO4 needs some
    // 138 J/K; a liquid salt needs a little more than the solid. The dilute values, 79.9 and
    // -83.7, would give -4.
    Contents melt(real::database(), 298.15);
    melt.amounts()[real::index_of("NH4+(aq)")] = 1.0;
    melt.amounts()[real::index_of("HSO4-(aq)")] = 1.0;
    CHECK(melt.heat_capacity_J_per_K() == Approx(150.0).epsilon(0.15));
    // In a solution as strong as it gets nothing changes: saturated NaCl, 6.146 mol/kg, from the
    // values of its ions and water.
    Contents brine(real::database(), 298.15);
    brine.amounts()[water_index] = 1000.0 / 18.015;
    brine.amounts()[real::index_of("Na+(aq)")] = 6.146;
    brine.amounts()[real::index_of("Cl-(aq)")] = 6.146;
    CHECK(brine.heat_capacity_J_per_K() ==
          Approx(75.29 * 1000.0 / 18.015 + 6.146 * (46.44 - 136.4)).epsilon(1e-6));
}

TEST_CASE("a salt of strong acid forms on the side that takes up its heat") {
    // Le Chatelier: if forming (NH4)2SO4 out of a solution of NH4HSO4 with little water takes up
    // heat, there has to be more of it when it is hot, and the other way round. When this fails, the
    // salt forms while it cools, cools it further, and dissolves with a jump of 150 K. The heats of
    // formation and the constants come from different tables, so the balance may be off by a tenth of
    // what it takes to warm the liquid itself.
    EquilibriumSolver &solver = molal::solver(ActivityModel::debye_huckel);
    struct End { double kelvin, heat_J, J_per_K; };
    const auto settled_at = [&](double kelvin) {
        Contents melt(real::database(), kelvin);
        melt.amounts()[real::index_of("NH4+(aq)")] = 0.148;
        melt.amounts()[real::index_of("H+(aq)")] = 0.039;
        melt.amounts()[real::index_of("HSO4-(aq)")] = 0.187;
        melt.amounts()[water_index] = 0.030;
        Speciation speciation(solver);
        REQUIRE(solver.equilibrate_isothermal(melt, speciation) == SolveResult::solved);
        melt.set_temperature_K(298.15);
        CHECK(melt.amount(real::index_of("(NH4)2SO4(s)")) > 0.001);
        return End{kelvin, melt.enthalpy_J(), melt.heat_capacity_J_per_K()};
    };
    End before = settled_at(298.15);
    for (const double kelvin : {310.0, 330.0, 350.0, 370.0}) {
        CAPTURE(kelvin);
        const End now = settled_at(kelvin);
        CHECK(now.heat_J - before.heat_J > -0.1 * now.J_per_K * (now.kelvin - before.kelvin));
        before = now;
    }
}

TEST_CASE("ammonia and sulfuric acid get hot once, whatever their amounts") {
    // Nothing but the heat of the reaction warms them, and it is over within a second. Then they
    // cool, not below the wet bulb temperature (18 C at 50 % humidity). Of the salt that dissolves or
    // forms on the way, a few K may come back.
    for (const auto &[ammonia_mL, acid_mL] :
         {std::pair{3.0, 10.0}, {8.0, 10.0}, {10.0, 10.0}, {15.0, 10.0}, {20.0, 10.0}}) {
        CAPTURE(ammonia_mL);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, "nh3_conc", ammonia_mL);
        bench.give(beaker, "h2so4_conc", acid_mL);
        bench.processes.advance(2.0);
        double coldest = celsius(beaker), rise = 0.0;
        for (int i = 0; i < 1800; ++i) {
            bench.processes.advance(0.1);
            coldest = std::min(coldest, celsius(beaker));
            rise = std::max(rise, celsius(beaker) - coldest);
        }
        CHECK(coldest > 18.0);
        CHECK(rise < 5.0);
        CHECK(beaker.state().unsolved == 0);
    }
}

TEST_CASE("the solver finds an answer for salts in hot strong acid") {
    // Mixtures on which it once gave up. Each boils, fumes or crystallizes within the minute.
    struct Mix { std::string_view first; double g; std::string_view second; double amount, acid_mL; };
    for (const Mix &mix : {Mix{"naoh_solid", 5.0, "water", 0.0, 5.0}, {"nahco3", 5.0, "water", 0.0, 10.0},
                           {"nahco3", 7.0, "water", 0.0, 9.8}, {"na2so4", 2.25, "water", 1.0, 8.2},
                           {"na2so4", 4.7, "ki_0_1m", 3.5, 13.2}, {"khp", 3.0, "kcl", 3.1, 8.2},
                           {"na2co3", 5.5, "kcl", 0.5, 15.5}}) {
        CAPTURE(mix.first);
        CAPTURE(mix.g);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, "h2so4_conc", mix.acid_mL);
        bench.give(beaker, mix.first, mix.g);
        if (mix.amount > 0.0) {
            bench.give(beaker, mix.second, mix.amount);
        }
        const auto before = bench.elements();
        bench.processes.advance(120.0);
        CHECK(beaker.state().unsolved == 0);
        CHECK(bench.elements()[10] == Approx(before[10]).epsilon(1e-9)); // sodium
    }
}

TEST_CASE("gypsum in sulfuric acid, cold and warm") {
    // Cameron and Breazeale 1903 in Seidell 1919, page 218: g CaSO4 per litre of solution at 25, 35 and
    // 43 C, by g H2SO4 per litre. The water in a litre is its mass at 25 C less the acid; 98.08 g/mol, and
    // 136.14 for CaSO4. It dissolves more when warm, but never several times as much. A factor of 1.5.
    struct Row { double acid_g, litre_g, at_25, at_35, at_43; };
    for (const Row &row : {Row{0.0, 999.1, 2.126, 0.0, 2.145}, {4.87, 1002.6, 2.144, 2.451, 2.456},
                           {48.67, 1030.2, 2.727, 3.397, 3.843}, {97.35, 1075.6, 2.779, 3.606, 0.0},
                           {194.7, 1113.4, 2.313, 0.0, 3.551}, {292.02, 1168.1, 1.541, 0.0, 2.481}}) {
        CAPTURE(row.acid_g);
        const double water_kg = (row.litre_g - row.acid_g) / 1000.0;
        const double acid = row.acid_g / 98.08 / water_kg;
        for (const auto &[celsius, measured] :
             {std::pair{25.0, row.at_25}, {35.0, row.at_35}, {43.0, row.at_43}}) {
            if (measured == 0.0) {
                continue;
            }
            CAPTURE(celsius);
            const double left =
                molal::settle(ActivityModel::debye_huckel,
                              {{"H+(aq)", acid}, {"HSO4-(aq)", acid}, {"CaSO4:2H2O(s)", 0.5}}, celsius)
                    .mol("CaSO4:2H2O(s)");
            const double ratio = (0.5 - left) * 136.14 * water_kg / measured;
            CHECK(ratio > 1.0 / 1.5);
            CHECK(ratio < 1.5);
        }
    }
}

TEST_CASE("calcium chloride and concentrated sulfuric acid make gypsum") {
    // CaCl2 + H2SO4 -> CaSO4 + 2 HCl, with acid in excess, so hardly any calcium stays dissolved: even
    // the most in the table above, 4.15 g/L, is 1.8 mmol in 60 mL. At 100 C it may be a few times that.
    // CaCl2 is 110.98 g/mol. 2 mL of water leave room for all 18 mmol to form.
    struct Row { double salt_g, water_mL, acid_mL; };
    for (const Row &row : {Row{8.0, 20.0, 10.0}, {8.0, 20.0, 20.0}, {8.0, 50.0, 20.0}, {2.0, 20.0, 10.0}}) {
        CAPTURE(row.salt_g);
        CAPTURE(row.water_mL);
        CAPTURE(row.acid_mL);
        lab::Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, "water", row.water_mL);
        bench.give(beaker, "cacl2", row.salt_g);
        bench.give(beaker, "h2so4_conc", row.acid_mL);
        bench.processes.advance(1800.0);
        CHECK(lab::mol(beaker, "CaCl2(s)") == 0.0);
        CHECK(lab::mol(beaker, "CaSO4:2H2O(s)") > row.salt_g / 110.98 - 0.0018);
        CHECK(beaker.state().unsolved == 0);
    }
}
