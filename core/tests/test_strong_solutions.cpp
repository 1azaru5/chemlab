// Strong solutions, solubility and constants away from 25 C, and aluminum in base. The library
// goes through what was measured, so the tests ask for measurements that were not fitted, or for
// what follows from the fitted ones.

#include "doctest.h"
#include "equilibrium_check.h"
#include "lab_bench.h"
#include "molal.h"

#include <cmath>

using namespace chemlab;
using doctest::Approx;
using molal::settle;

namespace {

constexpr ActivityModel model = ActivityModel::debye_huckel;
constexpr double kPa_per_mmHg = 101.325 / 760.0;

// mol of HCl per kg of water in acid of so many per cent by weight.
double acid(double percent) { return percent / 36.461 / (100.0 - percent) * 1000.0; }

double fumes_kPa(double percent, double celsius) {
    const double mol = acid(percent);
    return settle(model, {{"H+(aq)", mol}, {"Cl-(aq)", mol}}, celsius)
        .speciation.gas_pressure_kPa(real::index_of("HCl(g)"));
}

// g per 100 g of water, with 20 mol of the salt given to 1 kg.
double soluble_g(std::string_view solid, double molar_mass, double celsius) {
    return (20.0 - settle(model, {{solid, 20.0}}, celsius).mol(solid)) * molar_mass / 10.0;
}

} // namespace

TEST_CASE("concentrated hydrochloric acid gives off as much HCl as was measured") {
    // International Critical Tables III (1928), page 301, in mmHg. Two numbers were fitted to the
    // whole table from 18 % up. The order of magnitude matters for the Hazard, so 40 % is allowed.
    struct Row {
        double percent, celsius, mmHg;
    };
    for (const Row row : {Row{36, 25, 142}, Row{36, 20, 105.5}, Row{30, 20, 10.6}, Row{20, 25, 0.32},
                          Row{10, 25, 0.0067}, Row{36, 0, 29.0}, Row{36, 40, 322}, Row{30, 60, 124},
                          Row{20, 60, 4.4}, Row{20, 100, 49}, Row{20, 110, 83}, Row{26, 110, 436}}) {
        CAPTURE(row.percent);
        CAPTURE(row.celsius);
        CHECK(fumes_kPa(row.percent, row.celsius) ==
              Approx(row.mmHg * kPa_per_mmHg).epsilon(0.4));
    }
    // The partial pressure of water there, over that of pure water (saturated steam: 23.76 mmHg at
    // 25 C, 149.4 at 60 C, 760 at 100 C). It was not fitted: it follows from the pressure of HCl.
    struct Wet {
        double percent, celsius, share;
    };
    for (const Wet row : {Wet{10, 25, 20.0 / 23.76}, Wet{20, 25, 14.1 / 23.76},
                          Wet{30, 25, 7.52 / 23.76}, Wet{36, 25, 4.41 / 23.76},
                          Wet{30, 60, 53.5 / 149.4}, Wet{20, 100, 510.0 / 760.0},
                          Wet{36, 100, 212.0 / 760.0}}) {
        CAPTURE(row.percent);
        CAPTURE(row.celsius);
        const double mol = acid(row.percent);
        CHECK(settle(model, {{"H+(aq)", mol}, {"Cl-(aq)", mol}}, row.celsius)
                  .speciation.relative_vapour_pressure() == Approx(row.share).epsilon(0.2));
    }
}

TEST_CASE("hydrochloric acid drives chlorides out of solution") {
    // Seidell 1919, page 517, Hicks: water with 17.16 % HCl holds 3.56 % NaCl and 3.80 % KCl when
    // it is saturated with both at 25 C. That leaves 75.48 g of water: 6.235 mol/kg HCl,
    // 0.807 NaCl, 0.675 KCl. The interactions were fitted to other measurements.
    const auto both = settle(
        model, {{"H+(aq)", 6.235}, {"Cl-(aq)", 6.235}, {"NaCl(s)", 5.0}, {"KCl(s)", 5.0}});
    CHECK(both.molality("Na+(aq)") == Approx(0.807).epsilon(0.1));
    CHECK(both.molality("K+(aq)") == Approx(0.675).epsilon(0.1));

    // Page 642, Schreinemakers at 30 C: 12.50 % HCl and 9.35 % NaCl, so 78.15 g of water,
    // 4.387 mol/kg HCl and 2.047 NaCl.
    const auto one =
        settle(model, {{"H+(aq)", 4.387}, {"Cl-(aq)", 4.387}, {"NaCl(s)", 6.0}}, 30.0);
    CHECK(one.molality("Na+(aq)") == Approx(2.047).epsilon(0.1));

    // Page 46, Armstrong and Eyre at 25 C: 18.25 g HCl per 100 g of water, 5.005 mol/kg, then
    // 11.3 % NH4Cl, which is 2.816 mol/kg.
    const auto ammonium =
        settle(model, {{"H+(aq)", 5.005}, {"Cl-(aq)", 5.005}, {"NH4Cl(s)", 6.0}});
    CHECK(ammonium.molality("NH4+(aq)") == Approx(2.816).epsilon(0.1));
}

TEST_CASE("sodium and potassium chloride together") {
    // Seidell 1919, page 517, Hicks at 25 C: 28.85 g NaCl and 15.76 g KCl per 100 g of water.
    const auto both = settle(model, {{"NaCl(s)", 8.0}, {"KCl(s)", 8.0}});
    CHECK(both.molality("Na+(aq)") * 5.8443 == Approx(28.85).epsilon(0.05));
    CHECK(both.molality("K+(aq)") * 7.4551 == Approx(15.76).epsilon(0.05));
}

TEST_CASE("solubility follows the measurements from 0 to 100 C") {
    // Berkeley 1904, in Seidell 1919, pages 640 and 516. Not the values in the data.
    CHECK(soluble_g("NaCl(s)", 58.443, 15.20) == Approx(35.84).epsilon(0.01));
    CHECK(soluble_g("NaCl(s)", 58.443, 61.70) == Approx(37.28).epsilon(0.01));
    CHECK(soluble_g("NaCl(s)", 58.443, 90.50) == Approx(38.53).epsilon(0.01));
    CHECK(soluble_g("KCl(s)", 74.551, 19.55) == Approx(34.37).epsilon(0.015));
    CHECK(soluble_g("KCl(s)", 74.551, 59.85) == Approx(45.84).epsilon(0.015));
    CHECK(soluble_g("KCl(s)", 74.551, 89.45) == Approx(53.38).epsilon(0.015));
    // Biltz and Marcus 1911, page 44: 31.25 g at 3.5 C and 49.6 g at 50 C.
    CHECK(soluble_g("NH4Cl(s)", 53.491, 3.5) == Approx(31.25).epsilon(0.03));
    CHECK(soluble_g("NH4Cl(s)", 53.491, 50.0) == Approx(49.6).epsilon(0.03));
    // The average curve on page 542, where the data has Berkeley's measurements.
    CHECK(soluble_g("KNO3(s)", 101.10, 10.0) == Approx(20.9).epsilon(0.03));
    CHECK(soluble_g("KNO3(s)", 101.10, 40.0) == Approx(63.9).epsilon(0.03));
    CHECK(soluble_g("KNO3(s)", 101.10, 60.0) == Approx(110.0).epsilon(0.03));
}

TEST_CASE("the constants of water and phthalic acid follow their measured change") {
    // Kw from OpenStax Chemistry 2e, table E2, in units of 1e-14.
    struct Water {
        double celsius, kw;
    };
    for (const Water row : {Water{5, 0.182}, Water{50, 5.297}, Water{75, 19.95}, Water{100, 56.23}}) {
        CAPTURE(row.celsius);
        CHECK(settle(model, {}, row.celsius).pH() ==
              Approx(7.0 - 0.5 * std::log10(row.kw)).epsilon(0.003));
    }
    // 0.05 mol/kg potassium hydrogen phthalate, NBS SP 260-53.
    struct Buffer {
        double celsius, pH;
    };
    for (const Buffer row : {Buffer{5, 3.998}, Buffer{25, 4.004}, Buffer{30, 4.011}, Buffer{50, 4.055}}) {
        CAPTURE(row.celsius);
        const double pH =
            settle(model, {{"K+(aq)", 0.05}, {"C8H5O4-(aq)", 0.05}}, row.celsius).pH();
        CHECK(std::abs(pH - row.pH) < 0.03);
    }
}

TEST_CASE("strong solutions are solved exactly, with warm starts too") {
    EquilibriumSolver solver(real::database(), model);
    EquilibriumCheck check(real::database(), model);
    Speciation speciation(solver);
    Contents contents = molal::contents({{"H+(aq)", 15.4}, {"Cl-(aq)", 15.4}});
    // Salt into concentrated acid, then ammonia and lye until all of it is neutral.
    for (int i = 0; i < 400; ++i) {
        if (i % 4 == 0) {
            contents.amounts()[real::index_of(i < 200 ? "NaCl(s)" : "KCl(s)")] += 0.05;
        } else if (i % 4 == 1) {
            contents.amounts()[real::index_of("NH3(aq)")] += 0.05;
        } else {
            contents.amounts()[real::index_of("Na+(aq)")] += 0.06;
            contents.amounts()[real::index_of("OH-(aq)")] += 0.06;
        }
        check.before(contents);
        REQUIRE(solver.equilibrate_isothermal(contents, speciation) == SolveResult::solved);
        const EquilibriumErrors errors = check.after(contents, speciation);
        CAPTURE(i);
        CHECK(errors.elements < 1e-10);
        CHECK(errors.mass_action < 1e-8);
        CHECK(errors.solids < 1e-7);
        CHECK(errors.pH < 1e-8);
    }
}

TEST_CASE("aluminum dissolves in lye and not in salt water") {
    // 2 Al + 2 OH- + 6 H2O -> 2 Al(OH)4- + 3 H2: 0.1000 g is 3.706 mmol, for 5.559 mmol H2. In
    // 1 M base a face loses 0.00117 mm/min x sqrt(1 / 7.5) = 0.43 um a minute (Saluena-Berna 2021,
    // half order), so foil 16 um thick lasts 19 minutes once its skin is gone.
    lab::Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "naoh_1m", 50.0);
    bench.give(beaker, "al_foil", 0.1000);
    beaker.set_stirring(1.0);
    beaker.set_stopper(true);
    const auto mol = [](const ActiveContainer &container, std::string_view substance) {
        return container.container().contents.amount(real::index_of(substance));
    };
    bench.processes.advance(600.0);
    CHECK(mol(beaker, "Al(s)") < 0.75 * 3.706e-3);
    CHECK(mol(beaker, "Al(s)") > 0.25 * 3.706e-3);
    bench.processes.advance(3000.0);
    CHECK(mol(beaker, "Al(s)") < 1e-6);
    CHECK(mol(beaker, "Al(OH)4-(aq)") == Approx(3.706e-3).epsilon(0.01));
    CHECK(mol(beaker, "OH-(aq)") == Approx(0.050 - 3.706e-3).epsilon(0.01));

    ActiveContainer &salt = bench.add("beaker_100");
    bench.give(salt, "water", 50.0);
    bench.give(salt, "nacl", 1.0);
    bench.give(salt, "al_foil", 0.1000);
    bench.processes.advance(3600.0);
    CHECK(mol(salt, "Al(s)") == Approx(3.706e-3).epsilon(1e-3));
}

TEST_CASE("salts that hardly dissolve do not dissolve in strong acid either") {
    // Seidell 1919 at 25 C, in mol per litre. A litre of N molar acid weighs about 1 + 0.0163 N kg
    // (1.189 at 11.64 M), so it holds 1 - 0.0202 N kg of water. The interactions of the complexes
    // were fitted to the same series; a factor of 1.6 is allowed.
    struct Row {
        std::string_view solid;
        double normal, mol_per_L;
    };
    for (const Row row : {Row{"AgCl(s)", 1.300, 0.000126}, Row{"AgCl(s)", 3.576, 0.001358},
                          Row{"AgCl(s)", 4.735, 0.003168}, Row{"AgCl(s)", 11.64, 5.0 / 143.32},
                          Row{"PbCl2(s)", 1.026, 0.00441}, Row{"PbCl2(s)", 3.085, 0.00778},
                          Row{"PbCl2(s)", 5.0, 0.01938}, Row{"PbCl2(s)", 12.05, 0.1643}}) {
        CAPTURE(row.solid);
        CAPTURE(row.normal);
        const double water_kg = 1.0 - 0.0202 * row.normal;
        const double acid = row.normal / water_kg;
        const auto settled =
            settle(model, {{"H+(aq)", acid}, {"Cl-(aq)", acid}, {row.solid, 3.0}});
        const double ratio = (3.0 - settled.mol(row.solid)) * water_kg / row.mol_per_L;
        CHECK(ratio > 1.0 / 1.6);
        CHECK(ratio < 1.6);
    }
    // Banthisch 1884: 0.0086 to 0.0101 g BaSO4 in 100 mL of acid with 7.29 and 18.23 g HCl, which is
    // 2 and 5 M: 3.7e-4 to 4.3e-4 mol/L. A factor of 2 is allowed.
    for (const double normal : {2.0, 5.0}) {
        const double acid = normal / (1.0 - 0.0202 * normal);
        const double dissolved =
            1.0 - settle(model, {{"H+(aq)", acid}, {"Cl-(aq)", acid}, {"BaSO4(s)", 1.0}})
                      .mol("BaSO4(s)");
        CHECK(dissolved > 2.0e-4);
        CHECK(dissolved < 8.6e-4);
    }
}

TEST_CASE("silver chloride in the chlorides of several cations") {
    // Forbes 1911 in Seidell 1919, pages 605 to 610, 25 C, equivalents per litre. A litre holds
    // 0.997 (1 - V N / 1000) kg of water, with V mL for an equivalent of the salt in solution. The
    // interactions and the activity of AgCl3-2 were fitted to these series, by one set of numbers for
    // all chlorides. The last two salts have no interaction and were not fitted by hand.
    struct Row { std::string_view cation; int charge; double volume, normal, mol_per_L; };
    for (const Row &row :
         {Row{"NH4+(aq)", 1, 38, 0.926, 0.000113}, Row{"NH4+(aq)", 1, 38, 1.141, 0.000172},
          Row{"NH4+(aq)", 1, 38, 2.143, 0.000842}, Row{"NH4+(aq)", 1, 38, 4.363, 0.009353},
          Row{"NH4+(aq)", 1, 38, 5.764, 0.03017}, Row{"K+(aq)", 1, 29, 1.111, 0.000141},
          Row{"K+(aq)", 1, 29, 1.713, 0.000391}, Row{"K+(aq)", 1, 29, 3.424, 0.003602},
          Row{"Na+(aq)", 1, 19, 0.933, 0.000086}, Row{"Na+(aq)", 1, 19, 5.039, 0.006039},
          Row{"Ca+2(aq)", 2, 11, 3.264, 0.001463}, Row{"Ba+2(aq)", 2, 14, 1.610, 0.000339}}) {
        CAPTURE(row.cation);
        CAPTURE(row.normal);
        const double water_kg = 0.997 * (1.0 - row.volume * row.normal / 1000.0);
        const double chloride = row.normal / water_kg;
        const auto settled = settle(model, {{row.cation, chloride / row.charge},
                                            {"Cl-(aq)", chloride}, {"AgCl(s)", 1.0}});
        const double ratio = (1.0 - settled.mol("AgCl(s)")) * water_kg / row.mol_per_L;
        CHECK(ratio > 1.0 / 1.4);
        CHECK(ratio < 1.4);
    }
}

TEST_CASE("concentrated sulfuric acid drives volatile acids out of dry salts") {
    // NaCl + H2SO4 -> NaHSO4 + HCl, and so on. With acid in excess everything reacts: 2.922 g NaCl
    // is 50.0 mmol HCl, 2.775 g CaCl2 (110.98 g/mol) 50.0 mmol, 2.650 g Na2CO3 (105.99) 25.0 mmol CO2.
    // 20 mL of acid is 20 * 1.8302 / 98.08 = 373 mmol.
    struct Row {
        const char *reagent;
        double grams;
        const char *solid, *gas;
        double mol;
    };
    for (const Row &row : {Row{"nacl", 2.922, "NaCl(s)", "HCl(g)", 0.0500},
                           Row{"cacl2", 2.775, "CaCl2(s)", "HCl(g)", 0.0500},
                           Row{"na2co3", 2.650, "Na2CO3(s)", "CO2(g)", 0.0250}}) {
        CAPTURE(row.reagent);
        lab::Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        beaker.set_position({}, true);
        bench.give(beaker, "h2so4_conc", 20.0);
        bench.give(beaker, row.reagent, row.grams);
        beaker.set_stirring(1.0);
        const auto before = bench.elements();
        const double energy_J = bench.energy_J();
        bench.processes.advance(5.0);
        CHECK(beaker.state().bubbling_mol_per_s > 1e-4);
        CHECK(beaker.container().contents.amount(real::index_of(row.solid)) > 0.0);
        bench.processes.advance(1800.0);
        CHECK(beaker.container().contents.amount(real::index_of(row.solid)) == 0.0);
        CHECK(bench.processes.room().released_mol(real::index_of(row.gas)) ==
              Approx(row.mol).epsilon(0.03));
        const auto after = bench.elements();
        for (std::size_t i = 0; i < before.size(); ++i) {
            CHECK(after[i] == Approx(before[i]).epsilon(1e-9));
        }
        CHECK(std::abs(bench.energy_J() - energy_J) < 1.0);
        CHECK(beaker.state().unsolved == 0);
    }
    // The salt of a strong acid that is not volatile stays, and so does chalk, under its gypsum.
    for (const char *reagent : {"na2so4", "caco3"}) {
        lab::Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        bench.give(beaker, "h2so4_conc", 20.0);
        bench.give(beaker, reagent, 2.0);
        bench.processes.advance(600.0);
        CHECK(lab::celsius(beaker) == Approx(25.0).epsilon(0.01));
    }
}

TEST_CASE("hydrochloric acid boils as a mixture of two vapours") {
    // Page 301 again: over 30 % acid HCl and water together reach 760 mmHg between 80 C (340 + 136)
    // and 90 C (542 + 207), so it boils at 90 C and most of what leaves is HCl.
    lab::Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    beaker.set_position({}, true);
    bench.give(beaker, "hcl_conc", 100.0);
    const double water_g = beaker.container().contents.amount(water_index) * 18.015;
    beaker.place_on(&plate);
    plate.set(true, 1.0);
    const auto percent = [&] {
        const Contents &contents = beaker.container().contents;
        const double acid_g = contents.amount(real::index_of("H+(aq)")) * 36.461;
        return 100.0 * acid_g / (acid_g + contents.amount(water_index) * 18.015);
    };
    for (int i = 0; i < 1200 && percent() > 30.0; ++i) {
        bench.processes.advance(1.0);
    }
    CHECK(percent() < 30.0);
    CHECK(std::abs(lab::celsius(beaker) - 90.0) < 4.0);
    CHECK(beaker.state().boiling_mol_per_s > 0.0);
    const double released = bench.processes.room().released_mol(real::index_of("HCl(g)"));
    // 100 mL holds 1.164 mol HCl. With 30 g for each 70 g of water, the water from the bottle could
    // keep no more than this, and less once some of it has boiled off too.
    const double kept = water_g * 30.0 / 70.0 / 36.461;
    CHECK(released > 1.164 - kept);
    CHECK(released < 0.5);
    CHECK(beaker.state().unsolved == 0);
}

TEST_CASE("calcium chloride makes its own ions and others more active") {
    // The mean activity coefficient of CaCl2 at 25 C by the Pitzer equations with the parameters of
    // pitzer.dat (USGS): B0 0.3159, B1 1.614, C0 -0.00034, A 0.3915. Worked out for this test: 0.80 at 2,
    // 1.47 at 3 and 2.86 at 4 mol/kg. Without the interaction it would stay at 0.45.
    for (const auto &[molal, expected] : {std::pair{2.0, 0.802}, {3.0, 1.469}, {4.0, 2.863}}) {
        CAPTURE(molal);
        const auto settled = settle(model, {{"Ca+2(aq)", molal}, {"Cl-(aq)", 2.0 * molal}});
        const double cation = settled.speciation.activity(real::index_of("Ca+2(aq)")) / molal;
        const double anion = settled.speciation.activity(real::index_of("Cl-(aq)")) / (2.0 * molal);
        CHECK(std::cbrt(cation * anion * anion) == Approx(expected).epsilon(0.3));
    }
    // Gypsum in brine at 26 C, Cameron 1901 in Seidell 1919, page 219: g NaCl and g CaSO4 per 100 mL,
    // and the density. 58.44 and 136.14 g/mol. It passes through a highest value and falls again.
    struct Brine { double salt_g, gypsum_g, density; };
    for (const Brine &row : {Brine{9.115, 0.666, 1.0644}, {14.399, 0.718, 1.0981},
                             {17.650, 0.712, 1.1196}, {22.876, 0.679, 1.1488}, {26.417, 0.650, 1.1707}}) {
        CAPTURE(row.salt_g);
        const double water_kg = (100.0 * row.density - row.salt_g - row.gypsum_g) / 1000.0;
        const double salt = row.salt_g / 58.44 / water_kg;
        const double left = settle(model, {{"Na+(aq)", salt}, {"Cl-(aq)", salt},
                                           {"CaSO4:2H2O(s)", 1.0}}, 26.0).mol("CaSO4:2H2O(s)");
        CHECK((1.0 - left) * 136.14 * water_kg == Approx(row.gypsum_g).epsilon(0.15));
    }
    // Salt in calcium chloride at 25 C, Cameron, Bell and Robinson 1907 in Seidell 1919, page 197: g CaCl2
    // and g NaCl per 100 g of water.
    for (const auto &[calcium_g, sodium_g] :
         {std::pair{3.92, 32.48}, {19.53, 18.85}, {30.08, 10.70}, {36.80, 7.77}}) {
        CAPTURE(calcium_g);
        const double calcium = calcium_g * 10.0 / 110.98;
        const double left = settle(model, {{"Ca+2(aq)", calcium}, {"Cl-(aq)", 2.0 * calcium},
                                           {"NaCl(s)", 10.0}}).mol("NaCl(s)");
        CHECK((10.0 - left) * 5.844 == Approx(sodium_g).epsilon(0.25));
    }
}
