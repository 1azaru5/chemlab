// Independent checks of heat against measured heats of solution and neutralization.
//
// Every expected value was worked out before the library was run. Sources:
//   [Parker]   V. B. Parker, Thermal Properties of Aqueous Uni-univalent Electrolytes,
//              NSRDS-NBS 2 (1965): table XXI (heats of solution at infinite dilution), tables
//              XI to XV (heat content of solutions, phi_L), and 13,345 cal/mol for
//              H+ + OH- -> H2O. 1 cal = 4.184 J.
//   [OpenStax] Chemistry 2e, appendices E and G.
// A dilute solution takes up about as much heat as the water in it, or up to 3 % less.
// The calorimeter itself takes 7.8 J/K (Apparatus data), and loses 0.1 W/K, about 1 % in the
// first minutes. Tolerances of 5 % cover the heat capacity of the solution and those losses.

#include "doctest.h"
#include "guided_student.h"
#include "lab_bench.h"

#include <algorithm>
#include <cmath>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;

namespace {

// The furthest the temperature gets from 25 C in five minutes of stirring.
double peak(Bench &bench, ActiveContainer &cup) {
    cup.set_stopper(false);
    cup.set_stirring(1.0);
    double furthest = 0.0;
    for (int i = 0; i < 300; ++i) {
        bench.processes.advance(1.0);
        const double change = lab::celsius(cup) - 25.0;
        if (std::abs(change) > std::abs(furthest)) {
            furthest = change;
        }
    }
    return furthest;
}

double dissolve(const char *reagent, double grams, double water_mL = 100.0) {
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "water", water_mL);
    bench.give(cup, reagent, grams);
    return peak(bench, cup);
}

} // namespace

TEST_CASE("textbook C01: neutralization of 1 M HCl with 1 M NaOH") {
    // For 1 M solutions that end as 0.5 M NaCl, phi_L at those strengths [Parker]:
    //   -13345 + 57 (NaCl) - 405 (HCl) - 78 (NaOH) = -13771 cal/mol = -57.6 kJ/mol.
    // 0.05 mol: 2881 J. The 99.8 g of water take 417 J/K, the cup 7.8: 6.78 K.
    // (Leaving out the heat of dilution gives 55.84 kJ/mol and 6.57 K.)
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "hcl_1m", 50.0);
    bench.give(cup, "naoh_1m", 50.0);
    CHECK(peak(bench, cup) == Approx(6.78).epsilon(0.05));
}

TEST_CASE("textbook C02: the order of mixing does not change the heat, half the acid halves it") {
    // 25 mL of acid: 0.025 mol. Same reasoning, final I = 0.67: 1440 J / (74.6 g x 4.184 + 7.8)
    // = 4.50 K for 25 mL of acid in 50 mL of base.
    double rise[2];
    for (int i = 0; i < 2; ++i) {
        Bench bench;
        ActiveContainer &cup = bench.add("calorimeter");
        bench.give(cup, i == 0 ? "hcl_1m" : "naoh_1m", i == 0 ? 25.0 : 50.0);
        bench.give(cup, i == 0 ? "naoh_1m" : "hcl_1m", i == 0 ? 50.0 : 25.0);
        rise[i] = peak(bench, cup);
    }
    CHECK(rise[0] == Approx(4.50).epsilon(0.05));
    CHECK(rise[0] == Approx(rise[1]).epsilon(0.01));
}

TEST_CASE("textbook C03: heats of solution") {
    // Table XXI and phi_L at the final strength, both cal/mol, 25 C [Parker]. In 100 mL (99.7 g)
    // of water, 417 J/K less the few J/K that the ions take away, plus the cup.
    //   NaOH  4.000 g, 0.1 mol:  -10637 + 78   = -44.2 kJ/mol, 4418 J / 419 = +10.5 K
    //   NH4Cl 5.349 g, 0.1 mol:    3533 + 136  =  15.35,       1535 J / 419 =  -3.66
    //   KCl   7.455 g, 0.1 mol:    4115 - 20   =  17.13,       1713 J / 417 =  -4.11
    //   KI    8.300 g, 0.05 mol:   4860 + 0    =  20.33,       1017 J / 421 =  -2.42
    //   NaCl  5.844 g, 0.1 mol:     928 - 23   =   3.79,        379 J / 417 =  -0.91
    // phi_L of KCl at 1 mol/kg lies between 50 (0.55) and -32 (1.11); KI is close to 0. Both are
    // below 1 % of the heat of solution.
    CHECK(dissolve("naoh_solid", 4.000) == Approx(10.5).epsilon(0.05));
    CHECK(dissolve("nh4cl", 5.349) == Approx(-3.66).epsilon(0.05));
    CHECK(dissolve("kcl", 7.455) == Approx(-4.11).epsilon(0.05));
    CHECK(dissolve("ki", 8.300) == Approx(-2.42).epsilon(0.05));
    CHECK(std::abs(dissolve("nacl", 5.844) - -0.91) < 0.10);
}

TEST_CASE("textbook C04: magnesium in acid") {
    // Mg + 2 H+ -> Mg+2 + H2, -466.9 kJ/mol [OpenStax]. 0.1215 g / 24.305 = 5.00 mmol: 2334 J.
    // 100 mL of 1 M HCl hold 98 g of water, 410 J/K, less 4 for the ions, plus the cup: 5.64 K.
    // The gas carries some off, and the slower rise loses more: 7 %.
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "hcl_1m", 100.0);
    bench.give(cup, "mg_ribbon", 0.1215);
    CHECK(peak(bench, cup) == Approx(5.64).epsilon(0.07));
}

TEST_CASE("textbook C05: heat of precipitation of silver chloride") {
    // Ag+ + Cl- -> AgCl: -127.0 - 105.6 + 167.2 = -65.4 kJ/mol [OpenStax]. Salt taken as solid
    // first costs +3.88 kJ/mol [Parker]. 5.00 mmol: -307.6 J in 50 mL (208 J/K) and the cup: 1.42 K.
    // The OpenStax value for Ag+ is rounded to 0.1, the rest is heat capacity: 7 %.
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "agno3_0_1m", 50.0);
    bench.give(cup, "nacl", 0.2922);
    CHECK(peak(bench, cup) == Approx(1.42).epsilon(0.07));
}

TEST_CASE("textbook C06: hot water into cold") {
    // 50 mL at 80 C weigh 48.59 g, 50 mL at 20 C 49.91 g (densities 0.9718 and 0.9982,
    // [OpenStax]): (48.59 x 80 + 49.91 x 20) / 98.50 = 49.60 C before the walls take any heat.
    // The specific heat of water varies by 0.3 % over this range: 0.1 C.
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "water", 50.0, 80.0);
    bench.give(cup, "water", 50.0, 20.0);
    CHECK(std::abs(lab::celsius(cup) - 49.60) < 0.15);
    // With the walls, which start at 25 C: (98.50 x 4.184 x 49.60 + 7.8 x 25) / 419.9 = 49.14, less
    // about 0.1 for the first half minute.
    cup.set_stirring(1.0);
    bench.processes.advance(60.0);
    CHECK(std::abs(lab::celsius(cup) - 49.0) < 0.6);
}

TEST_CASE("textbook C07: concentrated sulfuric acid in water, either way round") {
    // 10 mL of the liquid, 1.83 g/mL: 0.187 mol in 5.55 mol of water. H2SO4(l) -> H+ + HSO4-:
    // -885.75 + 813.99 = -71.8 kJ/mol; what goes on to SO4-2 gives 23.6 more [OpenStax]. At
    // 1.9 mol/kg that is at most a quarter: 72 to 78 kJ/mol, 13.4 to 14.6 kJ. The water, 417 J/K,
    // the acid, about 13, and the cup, 7.8: 30.6 to 33.3 K. Losses and rounding: 1.5 K.
    double rise[2];
    for (int i = 0; i < 2; ++i) {
        Bench bench;
        ActiveContainer &cup = bench.add("calorimeter");
        bench.give(cup, i == 0 ? "water" : "h2so4_conc", i == 0 ? 100.0 : 10.0);
        bench.give(cup, i == 0 ? "h2so4_conc" : "water", i == 0 ? 10.0 : 100.0);
        rise[i] = peak(bench, cup);
    }
    CHECK(std::abs(rise[0] - 32.0) < 3.0);
    CHECK(rise[1] == Approx(rise[0]).epsilon(0.02));
}

TEST_CASE("textbook C08: a careless student drops lye into strong acid") {
    // 20 g NaOH (0.50 mol) into 50 mL of 6 M HCl (0.30 mol). Dissolving gives 0.50 x 44.5 = 22.3 kJ
    // and neutralizing 0.30 x 55.8 = 16.7 kJ [Parker]: 39 kJ. Bringing about 60 g of water and
    // the salts (250 J/K) from 25 C to 105 C takes 20 kJ, so it must boil and must not get far
    // above 100 C: a solution of 3 to 4 mol of ions per 60 g water would boil below 125 C.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "hcl_6m", 50.0);
    bench.give(beaker, "naoh_solid", 20.0);
    beaker.set_stirring(1.0);
    double hottest = 0.0, boiling = 0.0;
    for (int i = 0; i < 600; ++i) {
        bench.processes.advance(0.5);
        hottest = std::max(hottest, lab::celsius(beaker));
        boiling = std::max(boiling, beaker.state().boiling_mol_per_s);
    }
    CHECK(hottest > 95.0);
    CHECK(hottest < 125.0);
    CHECK(boiling > 0.0);
    CHECK(beaker.state().unsolved == 0);
}

TEST_CASE("textbook C09: water boils at 100 C, on a mountain at 90 C, with salt higher") {
    // Vapour pressure of water: 101.32 kPa at 100 C, 70.10 kPa at 90 C ([OpenStax] appendix E).
    // 1 mol/kg NaCl: 2 x 0.512 x 0.93 (osmotic coefficient) = +0.95 C at the start.
    struct Problem { double kPa, salt_g, celsius, tolerance; };
    for (const Problem &problem : {Problem{101.325, 0.0, 100.0, 0.3}, {70.10, 0.0, 90.0, 0.3},
                                   {101.325, 5.827, 101.0, 0.4}}) {
        RoomConditions room;
        room.pressure_kPa = problem.kPa;
        Bench bench(room);
        HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 100.0);
        if (problem.salt_g > 0.0) {
            bench.give(beaker, "nacl", problem.salt_g);
        }
        beaker.set_stirring(0.5);
        beaker.place_on(&plate);
        plate.set(true, 1.0);
        int seconds = 0;
        while (beaker.state().boiling_mol_per_s < 1e-3 && seconds < 1800) {
            bench.processes.advance(5.0);
            seconds += 5;
        }
        bench.processes.advance(20.0);
        CAPTURE(problem.kPa);
        CAPTURE(problem.salt_g);
        CHECK(seconds < 1800);
        CHECK(std::abs(lab::celsius(beaker) - problem.celsius) < problem.tolerance);
    }
}

TEST_CASE("textbook C10: vapour above water in a closed flask") {
    // 3.173 kPa at 25 C and 12.33 kPa at 50 C ([OpenStax] appendix E), by p = n R T / V.
    for (const auto &[celsius, kPa] : {std::pair{25.0, 3.173}, {50.0, 12.33}}) {
        RoomConditions room;
        room.temperature_K = zero_celsius_K + celsius;
        Bench bench(room);
        ActiveContainer &flask = bench.add("flask_250");
        bench.give(flask, "water", 50.0, celsius);
        flask.set_stopper(true);
        flask.set_stirring(1.0);
        bench.processes.advance(3600.0);
        const double p = lab::mol(flask, "H2O(g)") * gas_constant_J_per_mol_K *
                         flask.container().contents.temperature_K() /
                         flask.container().headspace_mL() * 1000.0;
        CAPTURE(celsius);
        CHECK(p == Approx(kPa).epsilon(0.02));
    }
}

TEST_CASE("textbook C11: aluminum warms the lye that dissolves it") {
    // Al + 3 H2O -> Al(OH)3 + 3/2 H2: -1277 (Wikipedia, "Aluminium hydroxide") + 3 x 285.83 [OpenStax]
    // = -420 kJ/mol. The hydroxide goes into solution with some +5 to +25 kJ/mol. 0.1000 g is
    // 3.706 mmol: 1.46 to 1.54 kJ in 50 mL of 1 M NaOH, some 52 g x 3.9 J/(g K): 7.2 to 7.6 K. The cup
    // loses some of it in the 20 minutes the foil takes, so 4.5 to 7.6 K.
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "naoh_1m", 50.0);
    bench.give(cup, "al_foil", 0.1000);
    cup.set_stirring(1.0);
    double hottest = 0.0;
    for (int i = 0; i < 80; ++i) {
        bench.processes.advance(30.0);
        hottest = std::max(hottest, lab::celsius(cup));
    }
    CHECK(hottest - 25.0 > 4.5);
    CHECK(hottest - 25.0 < 7.6);
}

TEST_CASE("textbook C12: strong acid boils early, dilute acid like water") {
    // Boiling points of hydrochloric acid (Wikipedia, "Hydrochloric acid"): 61 C for 36 %, 108 C for
    // 20 %, 103 C for 10 %, so between 100 and 103 for 3.6 %. The bottles hold 36 %, 20 % and 3.6 %.
    struct Row { const char *reagent; double celsius; };
    for (const Row &row : {Row{"hcl_conc", 61.0}, {"hcl_6m", 108.0}, {"hcl_1m", 101.5}}) {
        CAPTURE(row.reagent);
        lab::Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
        beaker.set_position({}, true);
        bench.give(beaker, row.reagent, 100.0);
        beaker.place_on(&plate);
        plate.set(true, 1.0);
        for (int i = 0; i < 1500 && beaker.state().boiling_mol_per_s < 1e-4; ++i) {
            bench.processes.advance(1.0);
        }
        CHECK(beaker.state().boiling_mol_per_s >= 1e-4);
        CHECK(std::abs(lab::celsius(beaker) - row.celsius) < 3.0);
    }
}

TEST_CASE("textbook C13: boiled to half, dilute acid keeps its HCl and ammonia is gone") {
    // Acid weaker than the constant-boiling 20.2 % loses water first and grows stronger. Ammonia is
    // far more volatile than water: even if its vapour were only 5 times as rich as the liquid, 0.5^5 =
    // 3 % would stay.
    for (const bool acid : {true, false}) {
        CAPTURE(acid);
        lab::Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
        beaker.set_position({}, true);
        bench.give(beaker, acid ? "hcl_1m" : "nh3_1m", 100.0);
        const char *solute = acid ? "H+(aq)" : "NH3(aq)";
        const double water = lab::mol(beaker, "H2O(l)"), start = lab::mol(beaker, solute);
        beaker.place_on(&plate);
        plate.set(true, 1.0);
        for (int i = 0; i < 400 && lab::mol(beaker, "H2O(l)") > 0.5 * water; ++i) {
            bench.processes.advance(10.0);
        }
        CHECK(lab::mol(beaker, "H2O(l)") <= 0.5 * water);
        CHECK((acid ? lab::mol(beaker, solute) > 0.95 * start
                    : lab::mol(beaker, solute) < 0.05 * start));
    }
}

TEST_CASE("textbook C14: neutralized, boiled dry, only table salt is left") {
    // 50 mL of 1 M NaOH with 60 mL of 1 M HCl: 50 mmol NaCl. The 10 mmol HCl too many go off as gas.
    lab::Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    beaker.set_position({}, true);
    bench.give(beaker, "naoh_1m", 50.0);
    bench.give(beaker, "hcl_1m", 60.0);
    beaker.place_on(&plate);
    plate.set(true, 0.6);
    for (int i = 0; i < 90 && lab::mol(beaker, "H2O(l)") > 1e-6; ++i) {
        bench.processes.advance(60.0);
    }
    CHECK(lab::mol(beaker, "H2O(l)") <= 1e-6);
    CHECK(lab::mol(beaker, "NaCl(s)") == Approx(0.0500).epsilon(0.02));
    CHECK(bench.processes.room().released_mol(real::index_of("HCl(g)")) ==
          Approx(0.0100).epsilon(0.10));
    CHECK(beaker.state().unsolved == 0);
}

TEST_CASE("textbook C15: half as much concentrated sulfuric acid as water comes out near boiling") {
    // 50 mL of acid, 0.934 mol, into 100 mL of water, either way round. At most 67 kJ comes free (C07,
    // 71.8 kJ/mol; in so little water rather less). Water and acid (417 + 0.934 x 139 = 547 J/K) take 41
    // kJ to get to 100 C. So it gets to about 100 C, and a solution that boils cannot be colder than 100 C
    // under 1 atm. Nor can more than (67 - 41) kJ / 2.26 kJ/g = 12 g of water go off as steam. The glass
    // takes some of the heat; 95 C and 14 g are asked for, looking every 0.1 s.
    for (const bool acid_first : {false, true}) {
        CAPTURE(acid_first);
        lab::Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, acid_first ? "h2so4_conc" : "water", acid_first ? 50.0 : 100.0);
        bench.give(beaker, acid_first ? "water" : "h2so4_conc", acid_first ? 100.0 : 50.0);
        double hottest = 0.0;
        for (int i = 0; i < 50; ++i) {
            bench.processes.advance(0.1);
            hottest = std::max(hottest, lab::celsius(beaker));
        }
        CHECK(hottest > 95.0);
        CHECK(100.0 * 0.997 - lab::mol(beaker, "H2O(l)") * 18.015 < 14.0);
    }
}

// Sulfuric acid, round 4. More sources:
//   [ICT] International Critical Tables, volume 3 (1928), page 303: total pressure over sulfuric acid
//         and its boiling points. 30 % 108 C, 50 % 123, 70 % 165, 80 % 202.
//   Heats of formation [OpenStax], kJ/mol: H2SO4(l) -814.0, SO4-2 -909.3, Na+ -240.1, OH- -230.0,
//   NH3(aq) -80.3, NH4+ -132.5, H2O(l) -285.8.

namespace {

// Heats 100 mL of 1 M sulfuric acid until it has become so strong, and tells its temperature.
double boiled_down_to(double percent) {
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    beaker.set_position({}, true);
    bench.give(beaker, "h2so4_1m", 100.0);
    beaker.place_on(&plate);
    plate.set(true, 1.0);
    const double acid_g = 0.100 * 98.08; // it does not go off below 200 C
    for (int i = 0; i < 4000; ++i) {
        bench.processes.advance(1.0);
        if (100.0 * acid_g / (acid_g + lab::mol(beaker, "H2O(l)") * 18.015) >= percent) {
            return lab::celsius(beaker);
        }
    }
    return 0.0;
}

} // namespace

TEST_CASE("textbook C16: battery acid boiled down gets hotter, up to 70 %") {
    CHECK(std::abs(boiled_down_to(30.0) - 108.0) < 8.0);
    CHECK(std::abs(boiled_down_to(50.0) - 123.0) < 8.0);
    CHECK(std::abs(boiled_down_to(70.0) - 165.0) < 8.0);
}

TEST_CASE("textbook C17: 80 % sulfuric acid boils at 202 C") {
    CHECK(std::abs(boiled_down_to(80.0) - 202.0) < 15.0);
}

TEST_CASE("textbook C18: concentrated sulfuric acid neutralized with lye, either way round") {
    // H2SO4(l) + 2 OH- -> SO4-2 + 2 H2O: -909.3 - 571.6 + 814.0 + 460.0 = -206.9 kJ/mol. 2.67 mL is
    // 49.9 mmol (18.7 mol/L), the lye has 100 mmol: 10.3 kJ. 109 g of 0.5 M Na2SO4 at 3.85 J/(g K) and
    // the cup take 428 J/K: 24.1 K.
    for (const bool acid_first : {false, true}) {
        CAPTURE(acid_first);
        Bench bench;
        ActiveContainer &cup = bench.add("calorimeter");
        bench.give(cup, acid_first ? "h2so4_conc" : "naoh_1m", acid_first ? 2.67 : 100.0);
        bench.give(cup, acid_first ? "naoh_1m" : "h2so4_conc", acid_first ? 100.0 : 2.67);
        CHECK(peak(bench, cup) == Approx(24.1).epsilon(0.05));
    }
}

TEST_CASE("textbook C19: concentrated sulfuric acid in dilute ammonia") {
    // H2SO4(l) + 2 NH3 -> 2 NH4+ + SO4-2: -265.0 - 909.3 + 814.0 + 160.6 = -199.7 kJ/mol. 2.00 mL is
    // 37.4 mmol: 7.47 kJ. 103 g at 4.05 J/(g K) and the cup take 425 J/K: 17.6 K.
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "nh3_1m", 100.0);
    bench.give(cup, "h2so4_conc", 2.00);
    CHECK(peak(bench, cup) == Approx(17.6).epsilon(0.05));
}

TEST_CASE("textbook C20: acid in ten portions warms the water as much as all at once") {
    // 10 mL, 0.187 mol, with 5.53 mol of water: 72 kJ/mol (NBS TN 270-3, 30 mol of water: -885.98 less
    // -813.99), 13.5 kJ. 118 g at 3.66 J/(g K) (ICT V, page 115) and the cup take 440 J/K: 30.6 K.
    for (const int portions : {1, 10}) {
        CAPTURE(portions);
        Bench bench;
        ActiveContainer &cup = bench.add("calorimeter");
        cup.set_stirring(1.0);
        bench.give(cup, "water", 100.0);
        for (int i = 0; i < portions; ++i) {
            bench.give(cup, "h2so4_conc", 10.0 / portions);
            bench.processes.advance(2.0);
        }
        CHECK(lab::celsius(cup) - 25.0 == Approx(30.6).epsilon(0.05));
    }
}

TEST_CASE("textbook C21: diluting too much acid boils at the boiling point of the mixture") {
    // 50 mL of acid and 100 mL of water make 48 % acid. [ICT], between 45 and 50 %: 121 C under
    // 760 mm, 110 C under 525 mm (70 kPa). C15 leaves more than enough heat to get there.
    for (const auto &[kPa, celsius] : {std::pair{101.325, 121.0}, {70.0, 110.0}}) {
        CAPTURE(kPa);
        RoomConditions room;
        room.pressure_kPa = kPa;
        Bench bench(room);
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, "water", 100.0);
        bench.give(beaker, "h2so4_conc", 50.0);
        double hottest = 0.0;
        for (int i = 0; i < 50; ++i) {
            bench.processes.advance(0.1);
            hottest = std::max(hottest, lab::celsius(beaker));
        }
        CHECK(std::abs(hottest - celsius) < 5.0);
    }
}

TEST_CASE("textbook C22: concentrated ammonia in concentrated acid gets hot once and cools down") {
    // It gives off much heat (CAMEO Chemicals, NOAA, sulfuric acid: with 28 % ammonium hydroxide the
    // temperature rises). After that nothing is left to react, so it can only cool to the room. Drying
    // or damp air may cool it to the wet bulb temperature, 18 C at 50 % humidity, not below, and may
    // warm it by a few K. 15 K are allowed for salt that crystallizes.
    for (const double mL : {5.0, 10.0}) {
        CAPTURE(mL);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, "nh3_conc", mL);
        bench.give(beaker, "h2so4_conc", mL);
        bench.processes.advance(2.0);
        double coldest = lab::celsius(beaker), rise = 0.0;
        for (int i = 0; i < 1200; ++i) {
            bench.processes.advance(0.1);
            coldest = std::min(coldest, lab::celsius(beaker));
            rise = std::max(rise, lab::celsius(beaker) - coldest);
        }
        CHECK(coldest > 18.0);
        CHECK(rise < 15.0);
        CHECK(beaker.state().unsolved == 0);
    }
}

// Round 5. More sources:
//   [ICT5]    International Critical Tables, volume 5 (1929): page 115 (NaCl with 10 mol of water at 20 C,
//             3.39 J/(g K)) and page 122 (NH4Cl at 18 C, 4.189 - 0.04363 p + 0.0004299 p^2 for p %).
//   [Seidell] Solubilities (1919), page 218: calcium sulfate in sulfuric acid, Cameron and Breazeale.
//   [Wiki2]   Wikipedia, "Sodium sulfate": the decahydrate turns into Na2SO4 at 32.4 C.
//   [NBS]     Technical Note 270-3, page 49: H2SO4 in 50 mol of water, -886.77 kJ/mol.

TEST_CASE("textbook C23: sulfuric acid left open takes up water until it is 43 %") {
    // The room holds half the pressure of water at 25 C, 11.9 mm Hg. [ICT], log10 p = a - b / T: 40 % acid
    // has 13.6 mm Hg and 50 % has 8.44, so by log p the balance is at 43 %. 5 mL are 9.17 g.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "h2so4_conc", 5.0);
    bench.give(beaker, "water", 0.2);
    const double before = lab::mol(beaker, "H2O(l)");
    bench.processes.advance(3600.0);
    CHECK(lab::mol(beaker, "H2O(l)") > before);
    for (int day = 0; day < 12; ++day) {
        bench.processes.advance(86400.0);
    }
    const double percent = 100.0 * 9.17 / (9.17 + 18.015 * lab::mol(beaker, "H2O(l)"));
    CHECK(std::abs(percent - 43.0) < 2.0);
}

TEST_CASE("textbook C24: the acid from the bottle draws water from the air") {
    // Concentrated sulfuric acid is hygroscopic and used to dry gases (Wikipedia, "Sulfuric acid").
    // C23 with two drops of water in it gains grams in a day. Without them it must gain too: 0.1 g is asked.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "h2so4_conc", 5.0);
    const double before = beaker.weighable_mass_g();
    bench.processes.advance(86400.0);
    CHECK(beaker.weighable_mass_g() - before > 0.1);
}

TEST_CASE("textbook C25: too much sodium sulfate in water settles to one temperature") {
    // 10 g in 20 mL is about twice what dissolves at 25 C, so Glauber's salt forms, which only exists
    // below 32.4 C. Nothing outside heats or cools the beaker, so from one tenth of a second to the next
    // its temperature hardly changes: 25 mL lose less than 1 K in a minute to the room. 0.5 K is allowed.
    // The same for calcium chloride and lye, which a student adds without measuring.
    struct Mix { const char *solid; double g, water_mL; };
    for (const Mix &mix : {Mix{"na2so4", 10.0, 20.0}, {"na2so4", 20.0, 50.0}, {"cacl2", 8.0, 10.0},
                           {"naoh_solid", 12.0, 10.0}, {"nacl", 10.0, 20.0}, {"nh4cl", 10.0, 20.0}}) {
        CAPTURE(mix.solid);
        CAPTURE(mix.g);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", mix.water_mL);
        bench.give(beaker, mix.solid, mix.g);
        beaker.set_stirring(1.0);
        bench.processes.advance(60.0);
        double last = lab::celsius(beaker), jump = 0.0;
        for (int i = 0; i < 600; ++i) {
            bench.processes.advance(0.1);
            jump = std::max(jump, std::abs(lab::celsius(beaker) - last));
            last = lab::celsius(beaker);
        }
        CHECK(jump < 0.5);
    }
}

TEST_CASE("textbook C26: a cold pack of ammonium chloride") {
    // 20.0 g, 0.3739 mol, in 75 mL (74.8 g) of water: 5.00 mol/kg, which stays below what dissolves at 5 C.
    // 3533 + 62 cal/mol [Parker]: 5.62 kJ. The solution, 21.1 %, has 3.460 J/(g K) [ICT5]: 94.8 g take 328
    // J/K. [Parker], table of phi_C, 2.5 cal/(mol K): 74.8 x 4.18 + 0.374 x 10.5 = 317. With the cup 324 to
    // 336 J/K: -16.7 to -17.4 K. The slow end of the dissolving takes a little off.
    CHECK(dissolve("nh4cl", 20.0, 75.0) == Approx(-17.0).epsilon(0.05));
}

// The library adds up the heat capacities of the ions at infinite dilution, which ARCHITECTURE.md lists under
// "Accepted limits". should_fail reports when that changes.
TEST_CASE("textbook C27: strong brine and lye take up heat as measured" * doctest::should_fail()) {
    // One mol of salt with 10 mol of water at 20 C [ICT5]: NaCl 3.39 J/(g K), NaOH 3.498. 5 % allowed.
    struct Row { const char *cation, *anion; double grams, J_per_g_K; };
    for (const Row &row : {Row{"Na+(aq)", "Cl-(aq)", 58.44 + 180.15, 3.39},
                           {"Na+(aq)", "OH-(aq)", 40.00 + 180.15, 3.498}}) {
        CAPTURE(row.anion);
        Contents liquid(real::database(), 293.15);
        liquid.amounts()[water_index] = 10.0;
        liquid.amounts()[real::index_of(row.cation)] = 1.0;
        liquid.amounts()[real::index_of(row.anion)] = 1.0;
        CHECK(liquid.heat_capacity_J_per_K() / row.grams == Approx(row.J_per_g_K).epsilon(0.05));
    }
}

TEST_CASE("textbook C28: calcium chloride with strong sulfuric acid gives gypsum") {
    // Ca+2 + H2SO4 -> CaSO4 + 2 H+. 8 g of CaCl2, 72 mmol, in 20 mL of water and 20 mL of acid. Sulfuric
    // acid of 292 g/L holds 1.54 g/L CaSO4 at 25 C and 2.48 at 43 C, less than half as strong acid does,
    // and it still falls [Seidell]. Some 40 mL could keep 0.1 g, or at 100 C a few times that. So most of
    // the 72 mmol lies at the bottom; half is asked for, and no calcium chloride.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    beaker.set_stirring(1.0);
    bench.give(beaker, "water", 20.0);
    bench.give(beaker, "cacl2", 8.0);
    bench.give(beaker, "h2so4_conc", 20.0);
    bench.processes.advance(300.0);
    CHECK(lab::mol(beaker, "CaSO4:2H2O(s)") > 0.036);
    CHECK(lab::mol(beaker, "CaCl2(s)") < 0.001);
}

TEST_CASE("textbook C29: 1 M sulfuric acid with lye and with ammonia") {
    // The acid in 50 mol of water [NBS] -886.8 kJ/mol. With OH-: -909.3 - 571.6 + 886.8 + 460.0 = -134.1, less
    // 2 x 78 cal for the lye [Parker] = -134.8. With NH3: -265.0 - 909.3 + 886.8 + 160.6 = -126.9, less
    // 2 x (-833) cal = -119.9 (that is mostly NH3 + H2O -> NH4+ + OH-, which the -80.3 leaves out), so
    // between those two. 25 mL and 50 mL: 25.0 mmol, 3.37 kJ and 3.00 to 3.17 kJ. 78 g of 4.5 % Na2SO4 or
    // (NH4)2SO4 at 3.98 J/(g K) [ICT5] and the cup: 318 J/K: 10.6 K and 9.4 to 10.0 K.
    for (const bool lye : {true, false}) {
        CAPTURE(lye);
        Bench bench;
        ActiveContainer &cup = bench.add("calorimeter");
        bench.give(cup, "h2so4_1m", 25.0);
        bench.give(cup, lye ? "naoh_1m" : "nh3_1m", 50.0);
        CHECK(std::abs(peak(bench, cup) - (lye ? 10.6 : 9.7)) < (lye ? 0.53 : 0.8));
    }
}

TEST_CASE("textbook C30: 1 M sulfuric acid boils a little above water") {
    // 1.04 mol/kg. As H+ and HSO4-, ideal, 2 x 0.512 x 1.04 = 1.1 K; as three free ions 1.6 K. Ions hold each
    // other back by up to a third. So 100.7 to 101.6 C, with 0.3 K for the thermometer.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    beaker.set_position({}, true);
    bench.give(beaker, "h2so4_1m", 100.0);
    beaker.set_stirring(0.5);
    beaker.place_on(&plate);
    plate.set(true, 1.0);
    for (int i = 0; i < 1800 && beaker.state().boiling_mol_per_s < 1e-3; ++i) {
        bench.processes.advance(1.0);
    }
    CHECK(beaker.state().boiling_mol_per_s >= 1e-3);
    CHECK(lab::celsius(beaker) > 100.4);
    CHECK(lab::celsius(beaker) < 101.9);
}

TEST_CASE("textbook C31: the wrong bottle, strong acid in the calorimeter instead of 1 M") {
    // 50 mL of 6 M HCl on 50 mL of 1 M NaOH: only 50 mmol can react, 2.79 kJ [Parker]. Diluting HCl from 6 M
    // to 2.6 M gives off some 0.30 mol x 3 kJ/mol = 0.9 kJ more at most. 105 g at 3.6 to 3.9 J/(g K) and the
    // cup, 386 to 417 J/K: 6.7 to 9.6 K. It must not get as hot as six times the acid would, 40 K.
    Bench bench;
    ActiveContainer &cup = bench.add("calorimeter");
    bench.give(cup, "naoh_1m", 50.0);
    bench.give(cup, "hcl_6m", 50.0);
    const double rise = peak(bench, cup);
    CHECK(rise > 6.5);
    CHECK(rise < 9.6);
}

TEST_CASE("textbook C32: a wet salt dries in the oven and ends as warm as the oven") {
    // 3 g of NaCl with 2 mL of water at 110 C. All water goes, the salt stays, and as nothing in it gives
    // off heat it never gets hotter than the oven. A drying salt stays below the boiling point of brine.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    HeatSource &oven = bench.processes.add_heat_source(lab::apparatus("drying_oven"));
    bench.give(beaker, "nacl", 3.0);
    bench.give(beaker, "water", 2.0);
    oven.set_oven(zero_celsius_K + 110.0);
    oven.set(true, 1.0);
    beaker.place_on(&oven);
    double hottest = 0.0;
    for (int i = 0; i < 4 * 3600; ++i) {
        bench.processes.advance(1.0);
        hottest = std::max(hottest, lab::celsius(beaker));
    }
    CHECK(hottest < 110.5);
    CHECK(lab::celsius(beaker) > 108.0);
    CHECK(lab::mol(beaker, "H2O(l)") < 1e-5);
    CHECK(lab::mol(beaker, "NaCl(s)") * 58.44 == Approx(3.0).epsilon(0.001));
}

TEST_CASE("textbook C33: the Guided Experiment believes what the thermometer showed") {
    // 40 mL of acid in the cup, then 50 mL of base in five portions within some 5 s, as the hint of the step
    // says. The last 10 mL find no acid and cool the cup again, before the thermometer has caught up. The
    // student writes down the highest reading there was, which is the right answer to the question.
    // By hand: 40 mmol x 57.6 kJ/mol = 2.30 kJ (C01) in 90 mL, 383 J/K: 6.0 K.
    session::Student s("calorimetry", 1);
    Lab &lab = s.lab;
    s.dress();
    const int cup = s.take("calorimeter");
    const int acid = s.take("cylinder_100", "hcl_1m", 40.0);
    const int base = s.take("cylinder_100", "naoh_1m", 50.0);
    const int thermometer = s.take("thermometer");
    s.done(lab.pour(acid, cup, 100.0));
    s.done(lab.stir(cup, 0.6));
    s.done(lab.insert_probe(thermometer, cup));
    s.wait(20.0);
    const double before = s.write("before", s.read(thermometer), "°C");
    double highest = before;
    for (int i = 0; i < 950; ++i) {
        if (i % 10 == 0 && i < 50) {
            s.done(lab.pour(base, cup, 10.0));
        }
        s.wait(0.1);
        highest = std::max(highest, lab.read(thermometer).number("value"));
    }
    s.write("highest", highest, "°C");
    CHECK(highest - before == Approx(6.0).epsilon(0.05));
    s.done(lab.submit_answer("rise", highest - before));
    s.wait(1.0);
    s.grade();
    CHECK(s.score["Change of temperature"] > 0.99);
}

namespace {

// 50 mL of acid in the cup, then base in portions of 10 mL. The thermometer is out of the cup while
// pouring and goes back in after `away_s`. Without `away_s` it stays in all the time.
double guided_rise(session::Student &s, double acid_mL, double base_mL, double away_s) {
    Lab &lab = s.lab;
    s.dress();
    const int cup = s.take("calorimeter");
    const int acid = s.take("cylinder_100", "hcl_1m", acid_mL);
    const int base = s.take("cylinder_100", "naoh_1m", base_mL);
    const int thermometer = s.take("thermometer");
    s.done(lab.pour(acid, cup, 100.0));
    s.done(lab.stir(cup, 0.6));
    s.done(lab.insert_probe(thermometer, cup));
    s.wait(20.0);
    const double before = s.write("before", s.read(thermometer), "°C");
    if (away_s > 0.0) {
        s.done(lab.insert_probe(thermometer, 0));
    }
    double highest = before;
    for (int i = 0; i < 900; ++i) {
        if (i % 5 == 0 && i < 5 * base_mL / 10.0) {
            s.done(lab.pour(base, cup, 10.0));
        }
        s.wait(0.1);
        if (!(away_s > 0.0)) {
            highest = std::max(highest, lab.read(thermometer).number("value"));
        }
    }
    if (away_s > 0.0) {
        s.wait(away_s);
        s.done(lab.insert_probe(thermometer, cup));
        for (int i = 0; i < 60; ++i) {
            s.wait(1.0);
            highest = std::max(highest, lab.read(thermometer).number("value"));
        }
    }
    s.write("highest", highest, "°C");
    s.done(lab.submit_answer("rise", highest - before));
    s.wait(1.0);
    s.grade();
    return highest - before;
}

} // namespace

TEST_CASE("textbook C34: a thermometer that comes half an hour late does not earn full marks") {
    // 50 + 50 mL: 50 mmol x 57.6 kJ/mol = 2.88 kJ over 100 mL and the cup, 426 J/K: 6.8 K. The step says
    // "Watch the thermometer and write down the highest temperature." The cup loses 0.1 W/K, so after 1900 s
    // exp(-190 / 426) = 0.64 of the rise is left, 4.3 K. Whoever only then puts the thermometer
    // in has not measured the highest temperature, and -37 kJ/mol is not the enthalpy of neutralization.
    session::Student s("calorimetry", 5);
    const double rise = guided_rise(s, 50.0, 50.0, 1800.0);
    CHECK(rise == Approx(4.3).epsilon(0.06));
    CHECK(s.score["Change of temperature"] < 0.9);
}

TEST_CASE("textbook C35: a careful student with odd volumes gets full marks for the rise") {
    // 25 mmol x 57.6 kJ/mol = 1.44 kJ over 75 mL, 321 J/K: 4.5 K. 35 mmol, 2.02 kJ over 85 mL, 363 J/K:
    // 5.6 K. The thermometer resolves 0.1 K and lags.
    {
        session::Student s("calorimetry", 6);
        CHECK(guided_rise(s, 25.0, 50.0, 0.0) == Approx(4.5).epsilon(0.05));
        CHECK(s.score["Change of temperature"] > 0.99);
    }
    session::Student s("calorimetry", 7);
    CHECK(guided_rise(s, 50.0, 35.0, 0.0) == Approx(5.6).epsilon(0.05));
    CHECK(s.score["Change of temperature"] > 0.99);
}

TEST_CASE("textbook C36: too much potassium chloride cools its water to where it is saturated") {
    // 30 g in 35 mL, in the cup. It dissolves until the cold solution is full. At 10 C 31.2 g go into 100 g
    // of water (Wikipedia, "Solubility table"): 10.9 g, 0.146 mol x 17.2 kJ/mol [Parker] = 2.5 kJ. Water
    // 146, dissolved salt some 0, other salt 19 g x 0.69 = 13, cup 8: 168 J/K. That is 15 K, down
    // to 10 C, which agrees with the start. The heat is a tenth less in a strong solution, and the room gives
    // some back: 8.5 to 12.5 C.
    const double lowest = 25.0 + dissolve("kcl", 30.0, 35.0);
    CHECK(lowest > 8.5);
    CHECK(lowest < 12.5);
}
