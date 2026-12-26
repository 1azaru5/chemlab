// Independent checks of solubility, precipitation and weighing.
//
// Every expected value was worked out before the library was run. Sources:
//   [Table]    Wikipedia, "Solubility table", g per 100 g of water.
//   [Hicks]    W. B. Hicks (1915) in A. Seidell, Solubilities (2nd ed. 1919), p. 517: solutions
//              saturated with both NaCl and KCl in hydrochloric acid at 25 C.
//   [Seidell]  The same book, on the pages of the substance named.
//   [OpenStax] Chemistry 2e, appendices E, J (Ksp) and K (complexes).
//   [Wiki]     Wikipedia: "Barium sulfate" (Ksp 1.0842e-10), "Davies equation".
// Molar masses from standard atomic weights: Ba 137.327, S 32.06, O 15.999, Ag 107.868,
// Cl 35.45, Pb 207.2, I 126.904, Na 22.990, K 39.098, Ca 40.078, C 12.011, H 1.008, N 14.007.

#include "doctest.h"
#include "lab_bench.h"
#include "molal.h"

#include <algorithm>
#include <cmath>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::mol;

namespace {

RoomConditions room_at(double celsius) {
    RoomConditions room;
    room.temperature_K = zero_celsius_K + celsius;
    return room;
}
// Grams of a solid that go into 100 g of water at that temperature when there is too much of it.
// Potassium chloride cools its water by some 18 C, so it gets twelve hours to return to the room.
double dissolved_g(const char *reagent, const char *solid, double molar_mass, double grams,
                   double celsius) {
    Bench bench(room_at(celsius));
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 100.0, celsius);
    bench.give(beaker, reagent, grams, celsius);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(12.0 * 3600.0);
    CHECK(std::abs(lab::celsius(beaker) - celsius) < 0.5);
    const double water_g = mol(beaker, "H2O(l)") * 18.015;
    return (grams - mol(beaker, solid) * molar_mass) * 100.0 / water_g;
}

} // namespace

TEST_CASE("textbook G01: barium sulfate from start to balance") {
    // 25.00 mL of 0.1 M Na2SO4 and 30 mL of 0.1 M BaCl2, so barium is in excess. BaSO4 is 233.38
    // g/mol: 2.500 mmol weigh 0.5835 g. With 0.5 mmol of Ba+2 left over, less than 0.01 mg stays
    // dissolved. Three washings of 20 mL dissolve at most 60 x 0.0025 = 0.15 mg. A balance shows 1 mg.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    ActiveContainer &paper = bench.add("filter_paper");
    ActiveContainer &receiver = bench.add("beaker_600");
    HeatSource &oven = bench.processes.add_heat_source(lab::apparatus("drying_oven"));
    const double tare_g = paper.weighable_mass_g();
    bench.processes.filter_into(paper, &receiver);
    bench.give(beaker, "na2so4_0_1m", 25.0);
    bench.give(beaker, "bacl2_0_1m", 30.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(120.0);
    CHECK(mol(beaker, "BaSO4(s)") == Approx(2.500e-3).epsilon(0.001));
    for (int wash = 0; wash < 8; ++wash) {
        for (int i = 0; i < 300; ++i) {
            const double space = 22.0 - paper.container().level_mL();
            if (space > 1.0) {
                bench.pour(beaker, paper, space);
            }
            bench.processes.advance(20.0);
            if (paper.state().flow_mL_per_s == 0.0 && i > 3) {
                break;
            }
        }
        bench.give(beaker, "water", 15.0);
    }
    bench.processes.filter_into(paper, nullptr);
    oven.set(true, 1.0);
    oven.set_oven(zero_celsius_K + 110.0);
    paper.place_on(&oven);
    bench.processes.advance(4.0 * 3600.0);
    // Some stays in the beaker with the film, some water is still in it: count the solid there.
    const double left_g = mol(beaker, "BaSO4(s)") * 233.38;
    CHECK(paper.weighable_mass_g() - tare_g + left_g == Approx(0.5835).epsilon(0.004));
    CHECK(left_g < 0.03 * 0.5835);
}

TEST_CASE("textbook G02: how much barium sulfate stays in solution") {
    // 50 mL each of 0.1 M: BaSO4 with 0.1 M NaCl left over. Ksp = 1.08e-10 [Wiki] (0.245 mg per
    // 100 g in [Table] gives 1.10e-10; the 2.3e-8 of [OpenStax] is far from both and not used).
    // log10 g(2+) = -0.43 at I = 0.1, so Ba+2 = sqrt(1.08e-10) / 0.372 = 2.8e-5 M, 2.8 umol in
    // 100 mL. NaSO4- pairs add up to 10 %. Davies for double charges: 20 %.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "bacl2_0_1m", 50.0);
    bench.give(beaker, "na2so4_0_1m", 50.0);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    const double dissolved = 5.0e-3 - mol(beaker, "BaSO4(s)");
    CHECK(dissolved > 2.2e-6);
    CHECK(dissolved < 3.9e-6);
}

TEST_CASE("textbook G03: silver chloride, and what is in excess does not matter") {
    // 50 mL of 0.1 M AgNO3, 5.000 mmol, and 1.000 g NaCl, 17.11 mmol. AgCl is 143.32 g/mol:
    // 0.7166 g. As AgCl2-, Ksp Kf [Cl-] = 1.6e-10 x 1.8e5 x 0.24 = 7e-6 M: 0.05 mg is lost.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "agno3_0_1m", 50.0);
    bench.give(beaker, "nacl", 1.000);
    beaker.set_stirring(1.0);
    bench.processes.advance(600.0);
    CHECK(mol(beaker, "AgCl(s)") * 143.32 == Approx(0.7166).epsilon(0.003));
    // The other way round, salt first and too little of it: 0.1000 g is 1.711 mmol, 0.2452 g.
    ActiveContainer &other = bench.add("beaker_100");
    bench.give(other, "nacl", 0.1000);
    bench.give(other, "water", 20.0);
    bench.give(other, "agno3_0_1m", 50.0);
    other.set_stirring(1.0);
    bench.processes.advance(600.0);
    CHECK(mol(other, "AgCl(s)") * 143.32 == Approx(0.2452).epsilon(0.003));
}

TEST_CASE("textbook G04: golden rain, lead iodide dissolves hot and comes back cold") {
    // 10 mL of 0.1 M Pb(NO3)2 and 20 mL of 0.1 M KI in 200 mL: 1 mmol PbI2, 0.461 g. [Table]:
    // 0.076 g per 100 g at 20 C and 0.294 at 80 C, so 200 mL hold 0.15 g cold and 0.59 g hot.
    // Potassium nitrate (0.01 M) and ion pairs raise the cold value by up to 40 %: 0.25 to 0.32 g
    // of crystals at 20 C, none at 80 C.
    for (const double celsius : {20.0, 80.0}) {
        Bench bench(room_at(celsius));
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 170.0, celsius);
        bench.give(beaker, "pbno3_0_1m", 10.0, celsius);
        bench.give(beaker, "ki_0_1m", 20.0, celsius);
        beaker.set_stopper(true);
        beaker.set_stirring(1.0);
        bench.processes.advance(1800.0);
        const double solid_g = mol(beaker, "PbI2(s)") * 461.0;
        CAPTURE(celsius);
        if (celsius < 50.0) {
            CHECK(solid_g > 0.23);
            CHECK(solid_g < 0.33);
        } else {
            CHECK(solid_g < 0.005);
        }
    }
}

TEST_CASE("textbook G05: more salt than the water can hold") {
    // [Table], g per 100 g of water. Values from different tables differ by 1 to 2 %; 4 % allowed
    // at 25 C, 6 % away from it, where the library has only one enthalpy to go by.
    //   NaCl 20 C 35.89, 30 C 36.09: 36.0 at 25 C.   60 C: 37.04.   10 C: 35.72
    //   KCl  20 C 34.2, 30 C 37.2: 35.7 at 25 C.     60 C: 45.8.    10 C: 31.2
    //   NH4Cl 20 C 37.2, 30 C 41.4: 39.3 at 25 C.    60 C: 55.3
    //   NaHCO3 20 C 9.6, 30 C 11.1: 10.35 at 25 C
    CHECK(dissolved_g("nacl", "NaCl(s)", 58.44, 50.0, 25.0) == Approx(36.0).epsilon(0.04));
    CHECK(dissolved_g("kcl", "KCl(s)", 74.55, 50.0, 25.0) == Approx(35.7).epsilon(0.04));
    CHECK(dissolved_g("nh4cl", "NH4Cl(s)", 53.49, 55.0, 25.0) == Approx(39.3).epsilon(0.04));
    CHECK(dissolved_g("nahco3", "NaHCO3(s)", 84.01, 20.0, 25.0) == Approx(10.35).epsilon(0.04));
}

TEST_CASE("textbook G06: solubility of salts in hot and cold water") {
    // [Table], as above.
    CHECK(dissolved_g("nacl", "NaCl(s)", 58.44, 50.0, 60.0) == Approx(37.04).epsilon(0.06));
    CHECK(dissolved_g("nacl", "NaCl(s)", 58.44, 50.0, 10.0) == Approx(35.72).epsilon(0.06));
    CHECK(dissolved_g("kcl", "KCl(s)", 74.55, 60.0, 60.0) == Approx(45.8).epsilon(0.06));
    CHECK(dissolved_g("kcl", "KCl(s)", 74.55, 50.0, 10.0) == Approx(31.2).epsilon(0.06));
    CHECK(dissolved_g("nh4cl", "NH4Cl(s)", 53.49, 70.0, 60.0) == Approx(55.3).epsilon(0.06));
}

TEST_CASE("textbook G07: two salts at once share the chloride") {
    // Saturated with both at 25 C: 19.95 % NaCl and 10.90 % KCl [Hicks], so 69.15 g of water hold
    // them: 28.85 g NaCl and 15.76 g KCl per 100 g. Alone they reach 36.0 and 35.7. The solution
    // is far above the ionic strength ADR-0007 vouches for, so 15 % is allowed.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 100.0);
    bench.give(beaker, "nacl", 50.0);
    bench.give(beaker, "kcl", 50.0);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(12.0 * 3600.0);
    const double water_g = mol(beaker, "H2O(l)") * 18.015;
    CHECK((50.0 - mol(beaker, "NaCl(s)") * 58.44) * 100.0 / water_g == Approx(28.85).epsilon(0.15));
    CHECK((50.0 - mol(beaker, "KCl(s)") * 74.55) * 100.0 / water_g == Approx(15.76).epsilon(0.15));
}

TEST_CASE("textbook G08: hydrochloric acid drives salt out of a saturated solution") {
    // 7.00 g NaCl in 20 mL of water, then 20 mL of concentrated HCl (11.64 M, 0.233 mol, 8.49 g).
    // The bottle holds about 15 g of water, so 35 g in all, and the acid is 20 % by weight or a
    // little less. Even with 17.2 % HCl a solution holds only 3.56 g NaCl beside 3.80 g KCl per
    // 75.5 g of water [Hicks]; without KCl at most the sum by moles, 6.5 g, which is 3.0 g in
    // 35 g of water. So at least 4 g must fall out; 3 g is asked for.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_position({}, true);
    bench.give(beaker, "water", 20.0);
    bench.give(beaker, "nacl", 7.00);
    beaker.set_stirring(1.0);
    bench.processes.advance(1800.0);
    CHECK(mol(beaker, "NaCl(s)") * 58.44 < 0.1);
    bench.give(beaker, "hcl_conc", 20.0);
    beaker.set_stopper(true);
    bench.processes.advance(4.0 * 3600.0);
    CHECK(mol(beaker, "NaCl(s)") * 58.44 > 3.0);
}

TEST_CASE("textbook G09: ammonia dissolves silver chloride but not silver iodide") {
    // Ksp x Kf(Ag(NH3)2+, 1.7e7) [OpenStax]: AgCl 2.7e-3, AgI 2.6e-9. 1 mmol in 60 mL with 50 mL
    // of 14.8 M ammonia (12 M): AgCl could reach sqrt(2.7e-3) x 12 = 0.6 M, so all 0.017 M goes.
    // AgI reaches 6e-4 M, 0.04 mmol: at least 90 % stays.
    for (const bool iodide : {false, true}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        beaker.set_position({}, true);
        bench.give(beaker, "agno3_0_1m", 10.0);
        if (iodide) {
            bench.give(beaker, "ki_0_1m", 10.0);
        } else {
            bench.give(beaker, "nacl", 0.05844);
        }
        beaker.set_stirring(1.0);
        bench.processes.advance(120.0);
        const char *solid = iodide ? "AgI(s)" : "AgCl(s)";
        CAPTURE(solid);
        CHECK(mol(beaker, solid) == Approx(1.0e-3).epsilon(0.01));
        bench.give(beaker, "nh3_conc", 50.0);
        bench.processes.advance(1800.0);
        if (iodide) {
            CHECK(mol(beaker, solid) > 0.9e-3);
        } else {
            CHECK(mol(beaker, solid) < 1e-6);
        }
    }
}

TEST_CASE("textbook G10: copper hydroxide, then deep blue with ammonia") {
    // 20 mL of 0.1 M CuSO4 and 4.5 mL of 1 M NaOH: 2 mmol Cu against 4.5 mmol base, so all copper is
    // a solid (hydroxide, basic sulfate or oxide). Then 20 mL of 14.8 M ammonia: Ksp Kf = 2.2e-20 x
    // 1.7e13 = 3.7e-7 [OpenStax]; with 6.5 M NH3, Cu x OH^2 may reach 6.7e-4 while 0.045 x 0.09^2
    // = 3.6e-4 is needed, so everything dissolves.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_position({}, true);
    const auto copper_in_solids = [&] {
        return mol(beaker, "Cu(OH)2(s)") + mol(beaker, "CuO(s)") +
               4.0 * mol(beaker, "Cu4(OH)6SO4(s)");
    };
    bench.give(beaker, "cuso4_0_1m", 20.0);
    bench.give(beaker, "naoh_1m", 4.5);
    beaker.set_stirring(1.0);
    bench.processes.advance(300.0);
    CHECK(copper_in_solids() == Approx(2.0e-3).epsilon(0.01));
    bench.give(beaker, "nh3_conc", 20.0);
    bench.processes.advance(3600.0);
    CHECK(copper_in_solids() < 0.05e-3);
    CHECK(mol(beaker, "Cu(NH3)4+2(aq)") > 1.5e-3);
}

TEST_CASE("textbook G11: milk of magnesia") {
    // 2.465 g MgSO4.7H2O (246.47 g/mol, 10.0 mmol) in 100 mL and 10 mL of 1 M NaOH: 5.0 mmol
    // Mg(OH)2 (58.32 g/mol, 0.292 g) and 5 mmol Mg+2 left, 0.0455 M. At I = 0.32 Davies gives
    // g(2+) = 0.29; sulfate pairs hold back up to half: activity of Mg+2 0.006 to 0.013.
    // Ksp = 8.9e-12 [OpenStax]: OH- 2.6e-5 to 3.9e-5, pH 9.4 to 9.6. Other tables have 5.6e-12
    // for Ksp, 0.1 lower in pH, and fresh precipitates are more soluble, 0.2 higher.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 100.0);
    bench.give(beaker, "mgso4_7h2o", 2.465);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(300.0);
    beaker.set_stopper(false);
    bench.give(beaker, "naoh_1m", 10.0);
    beaker.set_stopper(true);
    bench.processes.advance(1800.0);
    CHECK(mol(beaker, "Mg(OH)2(s)") == Approx(5.0e-3).epsilon(0.02));
    CHECK(beaker.speciation().pH() > 9.3);
    CHECK(beaker.speciation().pH() < 9.8);
}

TEST_CASE("textbook G12: calcium carbonate from two solutions, and in pure water") {
    // 1.110 g CaCl2 (110.98 g/mol) and 1.060 g Na2CO3 (105.99): 10.0 mmol each, 1.0009 g CaCO3
    // (100.09). In pure water it would lose 1 mg; in this salt solution with ion pairs a few mg.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 100.0);
    bench.give(beaker, "cacl2", 1.110);
    bench.give(beaker, "na2co3", 1.060);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    CHECK(mol(beaker, "CaCO3(s)") * 100.09 == Approx(1.0009).epsilon(0.01));
    // Chalk in pure water, closed: Ca = CO3 + HCO3 and HCO3 = OH, with Ksp between 3.3e-9 [Wiki,
    // Calcium carbonate] and 8.7e-9 [OpenStax] and Kb = 1e-14 / 4.7e-11 = 2.1e-4. With Ksp = 5e-9:
    // OH = 8.7e-5 to 1.0e-4, pH 9.94 to 10.0. All values lie between 9.85 and 10.05.
    ActiveContainer &chalk = bench.add("beaker_250");
    bench.give(chalk, "water", 200.0);
    bench.give(chalk, "caco3", 1.0);
    chalk.set_stopper(true);
    chalk.set_stirring(1.0);
    bench.processes.advance(4.0 * 3600.0);
    CHECK(chalk.speciation().pH() > 9.8);
    CHECK(chalk.speciation().pH() < 10.1);
    // 0.013 to 0.015 g/L [Wiki] in 0.2 L: 3 mg at the most dissolve.
    CHECK((1.0 - mol(chalk, "CaCO3(s)") * 100.09) < 0.004);
}

TEST_CASE("textbook G13: chalk in sulfuric acid turns into gypsum") {
    // 1.001 g CaCO3 (10.0 mmol) with 10 mL of 1 M H2SO4 (10.0 mmol) in 100 mL. Gypsum dissolves to
    // 0.26 g per 100 g at 25 C [Table]; read as CaSO4.2H2O (172.17 g/mol) that is 15 mmol/L, so
    // about 8.5 mmol of solid. Leftover acid and salts change it a little: 8.0 to 9.0 mmol.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 90.0);
    bench.give(beaker, "h2so4_1m", 10.0);
    bench.give(beaker, "caco3", 1.001);
    beaker.set_stirring(1.0);
    bench.processes.advance(2.0 * 3600.0);
    CHECK(mol(beaker, "CaSO4:2H2O(s)") + mol(beaker, "CaCO3(s)") > 8.0e-3);
    CHECK(mol(beaker, "CaSO4:2H2O(s)") + mol(beaker, "CaCO3(s)") < 9.0e-3);
    CHECK(mol(beaker, "CaCO3(s)") < 0.5e-3);
}

TEST_CASE("textbook G14: silver chloride hardly dissolves in hydrochloric acid") {
    // [Seidell], silver chloride, Forbes 1911 at 25 C: 0.000814 mol/L in 2.975 N HCl and 0.005126 in
    // 5.508 N. With densities 1.050 and 1.090 [Wiki, Hydrochloric acid] the water weighs 0.9415 and
    // 0.889 kg/L: 3.16 and 6.195 mol/kg HCl, 0.00086 and 0.00577 mol/kg AgCl. A factor of 2 is allowed.
    const auto dissolved = [](double acid) {
        return 1.0 - molal::settle(ActivityModel::debye_huckel,
                                   {{"H+(aq)", acid}, {"Cl-(aq)", acid}, {"AgCl(s)", 1.0}})
                         .mol("AgCl(s)");
    };
    CHECK(dissolved(3.16) < 2.0 * 0.00086);
    CHECK(dissolved(3.16) > 0.5 * 0.00086);
    CHECK(dissolved(6.195) < 2.0 * 0.00577);
    CHECK(dissolved(6.195) > 0.5 * 0.00577);
    // Pierre 1847, same page: concentrated HCl takes up 5 g/L. 5.00 mmol of AgCl, 0.717 g, under
    // 50 mL of it: at most 0.25 g dissolves and 3.25 mmol stay. 2.5 mmol is asked for.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    ActiveContainer &waste = bench.add("beaker_250");
    beaker.set_position({}, true);
    bench.give(beaker, "agno3_0_1m", 50.0);
    bench.give(beaker, "nacl", 0.350);
    beaker.set_stirring(1.0);
    bench.processes.advance(300.0);
    beaker.set_stirring(0.0);
    bench.processes.advance(36000.0);
    bench.pour(beaker, waste, 48.0);
    CHECK(mol(beaker, "AgCl(s)") == Approx(5.00e-3).epsilon(0.02));
    bench.give(beaker, "hcl_conc", 50.0);
    beaker.set_stirring(1.0);
    beaker.set_stopper(true);
    bench.processes.advance(7200.0);
    CHECK(mol(beaker, "AgCl(s)") > 2.5e-3);
}

TEST_CASE("textbook G15: lead chloride in strong hydrochloric acid") {
    // [Seidell], lead chloride, von Ende 1901 at 25.2 C: 65.86 mmol/L in 7.5 N HCl and 164.3 in
    // 12.05 N. Densities 1.121 and 1.187: 0.8475 and 0.7476 kg/L of water, so 8.85 and 16.1 mol/kg HCl
    // with 0.078 and 0.22 mol/kg PbCl2. A factor of 2 is allowed.
    const auto dissolved = [](double acid) {
        return 5.0 - molal::settle(ActivityModel::debye_huckel,
                                   {{"H+(aq)", acid}, {"Cl-(aq)", acid}, {"PbCl2(s)", 5.0}})
                         .mol("PbCl2(s)");
    };
    CHECK(dissolved(8.85) < 2.0 * 0.078);
    CHECK(dissolved(8.85) > 0.5 * 0.078);
    CHECK(dissolved(16.1) < 2.0 * 0.22);
    CHECK(dissolved(16.1) > 0.5 * 0.22);
}

TEST_CASE("textbook G16: barium sulfate falls out of concentrated hydrochloric acid too") {
    // 10.0 mmol each of BaCl2.2H2O (244.26 g/mol) and Na2SO4 (142.04) in 50 mL of concentrated HCl.
    // [Seidell], Banthisch 1884: acid with 1.8 to 18 g HCl per 100 mL dissolves 0.007 to 0.010 g BaSO4
    // per 100 mL, and no more in the strongest. Even ten times as much would be 0.05 g here, 0.2 mmol.
    // Four hours of stirring for the solids to react; three quarters is asked for.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_position({}, true);
    bench.give(beaker, "hcl_conc", 50.0);
    bench.give(beaker, "bacl2_2h2o", 2.443);
    bench.give(beaker, "na2so4", 1.420);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(4.0 * 3600.0);
    CHECK(mol(beaker, "BaSO4(s)") > 7.5e-3);
}

TEST_CASE("textbook G17: hydrochloric acid drives potassium chloride out") {
    // As G08 with 5.00 g KCl in 20 mL of water, where 7 g would dissolve. With 17.2 % HCl a solution
    // holds 0.807 mol NaCl and 0.675 mol KCl per kg of water [Hicks]. Alone, KCl reaches at most the
    // sum: 1.48 mol/kg x 0.035 kg = 0.052 mol = 3.9 g. So at least 1.1 g falls out; 1 g is asked for.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_position({}, true);
    bench.give(beaker, "water", 20.0);
    bench.give(beaker, "kcl", 5.00);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    CHECK(mol(beaker, "KCl(s)") * 74.55 < 0.05);
    bench.give(beaker, "hcl_conc", 20.0);
    beaker.set_stopper(true);
    bench.processes.advance(4.0 * 3600.0);
    CHECK(mol(beaker, "KCl(s)") * 74.55 > 1.0);
}

TEST_CASE("textbook G18: potassium chloride crystallizes from a hot solution") {
    // 40 g in 100 g of water at 80 C, which cools to some 60 C by dissolving it. There 45.8 g would
    // dissolve [Table], at 25 C only 35.7 g: 4.3 g comes back, +-1.4 (4 % of the solubility).
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 100.0 / 0.9718, 80.0); // g/mL at 80 C [OpenStax]
    bench.give(beaker, "kcl", 40.0, 80.0);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    double least_g = 40.0;
    for (int minute = 0; minute < 20; ++minute) {
        bench.processes.advance(60.0);
        least_g = std::min(least_g, mol(beaker, "KCl(s)") * 74.55);
    }
    CHECK(least_g < 0.1);
    bench.processes.advance(12.0 * 3600.0);
    CHECK(std::abs(mol(beaker, "KCl(s)") * 74.55 - 4.3) < 1.4);
}

TEST_CASE("textbook G19: slaked lime dissolves less in hot water") {
    // [Seidell], calcium hydroxide, g per 100 g of water: 0.165 at 20 C, 0.141 at 40, 0.094 at 80.
    // 74.09 g/mol.
    struct Row { double celsius, grams; };
    for (const Row &row : {Row{20.0, 0.165}, {40.0, 0.141}, {80.0, 0.094}}) {
        CAPTURE(row.celsius);
        const double left = molal::settle(ActivityModel::debye_huckel, {{"Ca(OH)2(s)", 1.0}},
                                          row.celsius).mol("Ca(OH)2(s)");
        CHECK((1.0 - left) * 7.409 == Approx(row.grams).epsilon(0.10));
    }
}

TEST_CASE("textbook G20: salt beside ammonium chloride and beside lye") {
    // [Seidell], sodium chloride. Fedotieff 1904 at 15 C: 2.22 mol NH4Cl and 5.13 NaCl per kg of
    // water. Schreinemakers at 30 C: 12.22 % Na2O (15.77 % NaOH) and 13.62 % NaCl, so 70.6 % water:
    // 5.58 mol/kg NaOH and 3.30 NaCl.
    const auto ammonium = molal::settle(
        ActivityModel::debye_huckel,
        {{"NH4+(aq)", 2.22}, {"Cl-(aq)", 2.22}, {"NaCl(s)", 10.0}}, 15.0);
    CHECK(ammonium.molality("Na+(aq)") == Approx(5.13).epsilon(0.06));
    const auto lye = molal::settle(ActivityModel::debye_huckel,
                                   {{"Na+(aq)", 5.58}, {"OH-(aq)", 5.58}, {"NaCl(s)", 10.0}}, 30.0);
    CHECK(lye.molality("Cl-(aq)") == Approx(3.30).epsilon(0.15));
}

TEST_CASE("textbook G21: concentrated acid and concentrated ammonia make a slush of salt") {
    // 25 mL of 11.64 M HCl (36 %, 1.179 g/mL, 18.9 g of water) and 20 mL of 14.8 M NH3 (28 %, 0.90
    // g/mL, 13.0 g of water): 0.291 mol NH4Cl, 15.6 g, in 31.9 g of water that hold 39.3 g per
    // 100 g [Table], 12.5 g. So 3 g of solid, +-1 g for 4 % in the solubility and 2 % in the bottles.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_position({}, true);
    bench.give(beaker, "hcl_conc", 25.0);
    bench.give(beaker, "nh3_conc", 20.0);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(4.0 * 3600.0);
    CHECK(std::abs(mol(beaker, "NH4Cl(s)") * 53.49 - 3.0) < 1.0);
    CHECK(beaker.state().unsolved == 0);
}

TEST_CASE("textbook G22: silver chloride in brine, cold and hot") {
    // [Seidell], silver chloride. Forbes 1911 at 25 C, mol/L in 0.933, 2.272, 3.747 and 5.039 N NaCl:
    // 0.086, 0.570, 2.462 and 6.039 x 10^-3. With the densities of brine on the page of calcium
    // sulfate (1.039, 1.091, 1.143, 1.188) that is per kg of water:
    struct Row { double salt, silver; };
    for (const Row &row : {Row{0.948, 0.0874e-3}, {2.372, 0.595e-3}, {4.055, 2.664e-3},
                           {5.640, 6.76e-3}}) {
        CAPTURE(row.salt);
        const double dissolved =
            1.0 - molal::settle(ActivityModel::debye_huckel,
                                {{"Na+(aq)", row.salt}, {"Cl-(aq)", row.salt}, {"AgCl(s)", 1.0}})
                      .mol("AgCl(s)");
        CHECK(dissolved > 0.5 * row.silver);
        CHECK(dissolved < 2.0 * row.silver);
    }
    // Schierholz, Vogel and Hahn: g AgCl per 100 g of solution in brine of 14 % and 26.3 %.
    struct Hot { double celsius, weak, strong; };
    for (const Hot &row : {Hot{15.0, 0.007, 0.128}, {50.0, 0.023, 0.184}, {90.0, 0.069, 0.368}}) {
        for (const bool strong : {false, true}) {
            const double percent = strong ? 26.3 : 14.0;
            const double salt = percent / 58.44 / (100.0 - percent) * 1000.0;
            const double left = molal::settle(ActivityModel::debye_huckel,
                                              {{"Na+(aq)", salt}, {"Cl-(aq)", salt},
                                               {"AgCl(s)", 1.0}}, row.celsius).mol("AgCl(s)");
            const double grams = (1.0 - left) * 143.32 * (100.0 - percent) / 1000.0;
            CAPTURE(row.celsius);
            CAPTURE(percent);
            CHECK(grams > 0.5 * (strong ? row.strong : row.weak));
            CHECK(grams < 2.0 * (strong ? row.strong : row.weak));
        }
    }
}

TEST_CASE("textbook G23: lead chloride in potassium chloride has a least solubility") {
    // [Seidell], von Ende 1901 at 25.2 C, gram equivalents (half moles) per litre: 0.0148 in 0.5006 N
    // KCl, 0.00980 in 0.9991, 0.01112 in 2.0024 and 0.01948 in 3.0036. KCl takes up some 0.029 L/mol,
    // so a litre holds 0.982, 0.968, 0.939 and 0.910 kg of water. A factor of 1.6 is allowed.
    struct Row { double normal, half_mol, water_kg; };
    for (const Row &row : {Row{0.5006, 0.0148, 0.982}, {0.9991, 0.00980, 0.968},
                           {2.0024, 0.01112, 0.939}, {3.0036, 0.01948, 0.910}}) {
        CAPTURE(row.normal);
        const double salt = row.normal / row.water_kg;
        const double left = molal::settle(ActivityModel::debye_huckel,
                                          {{"K+(aq)", salt}, {"Cl-(aq)", salt}, {"PbCl2(s)", 1.0}},
                                          25.2).mol("PbCl2(s)");
        const double ratio = (1.0 - left) / (row.half_mol / 2.0 / row.water_kg);
        CHECK(ratio > 1.0 / 1.6);
        CHECK(ratio < 1.6);
    }
}

TEST_CASE("textbook G24: gypsum in dilute hydrochloric acid") {
    // [Seidell], Banthisch and Lunge 1884 at 25 C: 1.02, 1.42 and 1.74 g CaSO4 (136.14 g/mol) per
    // 100 mL in acid of 2, 4 and 8 g HCl per 100 mL. A litre of N molar acid holds 1 - 0.0202 N kg of
    // water: 0.555, 1.122 and 2.295 mol/kg HCl with 0.0757, 0.1067 and 0.1337 mol/kg CaSO4.
    struct Row { double acid, sulfate; };
    for (const Row &row : {Row{0.555, 0.0757}, {1.122, 0.1067}, {2.295, 0.1337}}) {
        CAPTURE(row.acid);
        const double left = molal::settle(ActivityModel::debye_huckel,
                                          {{"H+(aq)", row.acid}, {"Cl-(aq)", row.acid},
                                           {"CaSO4:2H2O(s)", 1.0}}).mol("CaSO4:2H2O(s)");
        CHECK((1.0 - left) / row.sulfate > 1.0 / 1.5);
        CHECK((1.0 - left) / row.sulfate < 1.5);
    }
}

TEST_CASE("textbook G25: silver chloride dissolved in strong acid falls out with water") {
    // 0.500 mmol AgCl in 55 mL of 10.6 M HCl. By G14 that acid holds far more than Forbes's 0.0051
    // mol/L at 5.5 N, his series goes with the power 3.2 of the acid, so some 0.04 mol/L: all of it
    // dissolves. With 150 mL of water it is 2.84 N, where Forbes's series gives 0.00073 mol/L, 0.15 mmol
    // in 205 mL. 0.35 mmol comes back; a factor of 1.5 in what stays is allowed.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    bench.give(beaker, "hcl_conc", 50.0);
    bench.give(beaker, "agno3_0_1m", 5.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(1800.0);
    CHECK(mol(beaker, "AgCl(s)") < 0.02e-3);
    bench.give(beaker, "water", 150.0);
    bench.processes.advance(1800.0);
    CHECK(mol(beaker, "AgCl(s)") > (0.500 - 1.5 * 0.15) * 1e-3);
    CHECK(mol(beaker, "AgCl(s)") < (0.500 - 0.15 / 1.5) * 1e-3);
}

namespace {

// Silver chloride that dissolves in a chloride solution, per kg of water, divided by the measured
// amount. Forbes 1911 at 25 C in [Seidell], pages 606 to 608, gives equivalents per litre. The water in
// a litre is what the salt leaves of 1000 mL, with its volume (mL per equivalent) from the usual molar
// volumes in solution: NH4Cl 38, KCl 29, 1/2 CaCl2 11, 1/2 BaCl2 14.
double silver_ratio(const char *cation, int charge, double salt, double silver, double volume) {
    const double water_kg = (1000.0 - volume * salt) * 0.997 / 1000.0;
    const double chloride = salt / water_kg;
    const double left = molal::settle(ActivityModel::debye_huckel,
                                      {{cation, chloride / charge}, {"Cl-(aq)", chloride},
                                       {"AgCl(s)", 1.0}}).mol("AgCl(s)");
    return (1.0 - left) / (silver / water_kg);
}

} // namespace

TEST_CASE("textbook G26: silver chloride in ammonium chloride") {
    // Within a factor of 2, as in G14 and G22.
    struct Row { double salt, silver; };
    for (const Row &row : {Row{0.513, 4.2e-5}, {1.141, 1.72e-4}, {2.143, 8.42e-4}, {2.918, 2.16e-3},
                           {4.363, 9.353e-3}, {5.503, 2.404e-2}}) {
        CAPTURE(row.salt);
        const double ratio = silver_ratio("NH4+(aq)", 1, row.salt, row.silver, 38.0);
        CHECK(ratio > 0.5);
        CHECK(ratio < 2.0);
    }
}

TEST_CASE("textbook G27: silver chloride in potassium, calcium and barium chloride") {
    struct Row { const char *cation; int charge; double salt, silver, volume; };
    for (const Row &row : {Row{"K+(aq)", 1, 1.111, 1.41e-4, 29.0}, {"K+(aq)", 1, 2.850, 1.845e-3, 29.0},
                           {"K+(aq)", 1, 3.424, 3.602e-3, 29.0}, {"Ca+2(aq)", 2, 3.264, 1.463e-3, 11.0},
                           {"Ba+2(aq)", 2, 1.610, 3.39e-4, 14.0}}) {
        CAPTURE(row.cation);
        CAPTURE(row.salt);
        const double ratio = silver_ratio(row.cation, row.charge, row.salt, row.silver, row.volume);
        CHECK(ratio > 0.5);
        CHECK(ratio < 2.0);
    }
}

TEST_CASE("textbook G28: silver chloride in brine at 50 and 90 C, another series") {
    // [Seidell], page 610, Barlow 1906: g NaCl and g AgCl per 100 cc of solution. 58.44 and 143.32
    // g/mol; a litre of N molar brine holds 0.998 - 0.019 N kg of water (volume of NaCl 19 mL/mol).
    // His values at 20 C are left out: at 1 N they are 2.5 times below those of Forbes at 25 C (G22).
    struct Row { double salt, at_50, at_90; };
    for (const Row &row : {Row{3.43, 0.0016, 0.0067}, {5.75, 0.0034, 0.0135}, {7.67, 0.0058, 0.0236},
                           {11.5, 0.0124, 0.0436}, {15.3, 0.0191, 0.0732}, {23.0, 0.0889, 0.1706}}) {
        for (const bool hot : {false, true}) {
            CAPTURE(row.salt);
            CAPTURE(hot);
            const double normal = row.salt * 10.0 / 58.44;
            const double water_kg = 0.998 - 0.019 * normal;
            const double salt = normal / water_kg;
            const double left = molal::settle(ActivityModel::debye_huckel,
                                              {{"Na+(aq)", salt}, {"Cl-(aq)", salt}, {"AgCl(s)", 1.0}},
                                              hot ? 90.0 : 50.0).mol("AgCl(s)");
            const double ratio =
                (1.0 - left) / ((hot ? row.at_90 : row.at_50) * 10.0 / 143.32 / water_kg);
            CHECK(ratio > 0.5);
            CHECK(ratio < 2.0);
        }
    }
}

TEST_CASE("textbook G29: silver chloride in ammonium and potassium chloride, 15 to 100 C") {
    // [Seidell], pages 607 and 609, Schierholz 1890: g of salt and of AgCl per 100 g of solution.
    // The repair was fitted to Forbes at 25 C only.
    struct Row { const char *cation; double molar_mass, percent, celsius, grams; };
    for (const Row &row :
         {Row{"NH4+(aq)", 53.49, 10.0, 15.0, 0.0050}, {"NH4+(aq)", 53.49, 17.70, 15.0, 0.0354},
          {"NH4+(aq)", 53.49, 21.91, 15.0, 0.110}, {"NH4+(aq)", 53.49, 26.31, 15.0, 0.276},
          {"NH4+(aq)", 53.49, 26.31, 40.0, 0.329}, {"NH4+(aq)", 53.49, 26.31, 60.0, 0.421},
          {"NH4+(aq)", 53.49, 26.31, 80.0, 0.592}, {"NH4+(aq)", 53.49, 26.31, 100.0, 0.856},
          {"K+(aq)", 74.55, 14.29, 15.0, 0.004}, {"K+(aq)", 74.55, 20.0, 15.0, 0.020},
          {"K+(aq)", 74.55, 24.0, 15.0, 0.072}}) {
        CAPTURE(std::string(row.cation));
        CAPTURE(row.percent);
        CAPTURE(row.celsius);
        const double water_kg = (100.0 - row.percent) / 1000.0;
        const double salt = row.percent / row.molar_mass / water_kg;
        const double left = molal::settle(ActivityModel::debye_huckel,
                                          {{row.cation, salt}, {"Cl-(aq)", salt}, {"AgCl(s)", 1.0}},
                                          row.celsius).mol("AgCl(s)");
        const double ratio = (1.0 - left) / (row.grams / 143.32 / water_kg);
        CHECK(ratio > 0.5);
        CHECK(ratio < 2.0);
    }
}

TEST_CASE("textbook G30: silver chloride in hydrochloric acid stays within the accepted limit") {
    // [Seidell], page 608, Forbes 1911 at 25 C, equivalents per litre; HCl takes up 20 mL/mol.
    // ARCHITECTURE.md accepts 1.4 to 1.7 times the measured amount in 0.65 to 3 N acid.
    struct Row { double acid, silver; };
    for (const Row &row : {Row{0.649, 3.2e-5}, {1.300, 1.26e-4}, {2.149, 3.74e-4}, {3.576, 1.358e-3},
                           {4.735, 3.168e-3}}) {
        CAPTURE(row.acid);
        const double ratio = silver_ratio("H+(aq)", 1, row.acid, row.silver, 20.2);
        CHECK(ratio > 0.8);
        CHECK(ratio < 1.75);
    }
}

TEST_CASE("textbook G31: silver chloride in ammonia of several strengths") {
    // [Seidell], page 606, Whitney and Melcher 1903 at 25 C, mol per litre. NH3 takes up 24 mL/mol.
    struct Row { double ammonia, silver; };
    for (const Row &row : {Row{0.0590, 0.00304}, {0.253, 0.0140}, {0.818, 0.0514}, {1.991, 0.147}}) {
        CAPTURE(row.ammonia);
        const double water_kg = 0.997 * (1.0 - 0.024 * row.ammonia);
        const double left = molal::settle(ActivityModel::debye_huckel,
                                          {{"NH3(aq)", row.ammonia / water_kg}, {"AgCl(s)", 1.0}})
                                .mol("AgCl(s)");
        CHECK((1.0 - left) / (row.silver / water_kg) == Approx(1.0).epsilon(0.15));
    }
}

TEST_CASE("textbook G32: lead chloride in dilute hydrochloric acid") {
    // [Seidell], page 353, von Ende 1901 at 25.2 C, mmol per litre: common ion first, complexes later.
    struct Row { double acid, lead; };
    for (const Row &row : {Row{0.0, 38.8}, {0.0452, 25.46}, {0.1850, 10.25}, {0.5142, 5.37},
                           {1.026, 4.41}, {2.051, 5.18}}) {
        CAPTURE(row.acid);
        const double water_kg = 0.997 * (1.0 - 0.0202 * row.acid);
        const double acid = row.acid / water_kg;
        const double left = molal::settle(ActivityModel::debye_huckel,
                                          {{"H+(aq)", acid}, {"Cl-(aq)", acid}, {"PbCl2(s)", 1.0}},
                                          25.2).mol("PbCl2(s)");
        const double ratio = (1.0 - left) / (row.lead / 1000.0 / water_kg);
        CHECK(ratio > 1.0 / 1.4);
        CHECK(ratio < 1.4);
    }
}

TEST_CASE("textbook G33: gypsum with a foreign salt and with a common ion") {
    // [Seidell], pages 217 and 218, Seidell and Smith, Cameron and Breazeale 1904 at 25 C, g per litre:
    // CaSO4 (136.14 g/mol) 2.08 in water; 3.28, 4.08 and 5.26 with 12.5, 25 and 50 g KNO3 (101.10);
    // 1.60 and 1.45 with 4.88 and 9.85 g K2SO4 (174.26). Dilute, so mol/L is mol/kg within 3 %.
    struct Row { const char *anion; double charge, molar_mass, salt, gypsum; };
    for (const Row &row : {Row{"NO3-(aq)", 1.0, 101.10, 0.0, 2.08}, {"NO3-(aq)", 1.0, 101.10, 12.5, 3.28},
                           {"NO3-(aq)", 1.0, 101.10, 25.0, 4.08}, {"NO3-(aq)", 1.0, 101.10, 50.0, 5.26},
                           {"SO4-2(aq)", 2.0, 174.26, 4.88, 1.60},
                           {"SO4-2(aq)", 2.0, 174.26, 9.85, 1.45}}) {
        CAPTURE(std::string(row.anion));
        CAPTURE(row.salt);
        const double salt = row.salt / row.molar_mass;
        const double left = molal::settle(ActivityModel::debye_huckel,
                                          {{"K+(aq)", row.charge * salt}, {row.anion, salt},
                                           {"CaSO4:2H2O(s)", 1.0}}).mol("CaSO4:2H2O(s)");
        CHECK((1.0 - left) * 136.14 / row.gypsum == Approx(1.0).epsilon(0.20));
    }
}

TEST_CASE("textbook G34: hydrochloric acid drives ammonium chloride out") {
    // [Seidell], ammonium chloride in hydrochloric acid at 25 C, Armstrong and Eyre 1910: with 3.65 and
    // 18.25 g HCl per 100 g of water (1.001 and 5.006 mol/kg) the solution holds 24.6 and 11.3 % NH4Cl.
    // Water in 100 g: 75.4 / 1.0365 = 72.74 g and 88.7 / 1.1825 = 75.01 g, so 6.32 and 2.82 mol/kg.
    struct Row { double acid, salt; };
    for (const Row &row : {Row{1.001, 6.32}, {5.006, 2.82}}) {
        CAPTURE(row.acid);
        const auto full = molal::settle(ActivityModel::debye_huckel,
                                        {{"H+(aq)", row.acid}, {"Cl-(aq)", row.acid},
                                         {"NH4Cl(s)", 12.0}});
        CHECK(12.0 - full.mol("NH4Cl(s)") == Approx(row.salt).epsilon(0.15));
    }
}

TEST_CASE("textbook G35: the pH of ordinary mixtures of acid, ammonium and salt") {
    // Davies at 25 C: -log10 g(1+) = 0.509 (sqrt(I)/(1 + sqrt(I)) - 0.3 I).
    // 0.01 HCl + 0.09 KCl: I = 0.1, 0.107: pH = 2 + 0.107 = 2.11.
    // 0.1 NH4Cl: the acid has the charge of H+, so Ka = 10^-9.245 is that of concentrations:
    //   H = sqrt(5.69e-10 x 0.1) = 7.54e-6, 5.12, + 0.107 = 5.23 as an activity.
    // 0.1 NH3 + 0.1 NH4Cl: pH = 9.245 + log10(NH3 / NH4+) - log10 g(NH4+) = 9.245 + 0.107 = 9.35.
    const auto pH = [](std::initializer_list<molal::Amount> amounts) {
        return molal::settle(ActivityModel::debye_huckel, amounts).pH();
    };
    CHECK(std::abs(pH({{"H+(aq)", 0.01}, {"K+(aq)", 0.09}, {"Cl-(aq)", 0.10}}) - 2.11) < 0.05);
    CHECK(std::abs(pH({{"NH4+(aq)", 0.1}, {"Cl-(aq)", 0.1}}) - 5.23) < 0.10);
    CHECK(std::abs(pH({{"NH3(aq)", 0.1}, {"NH4+(aq)", 0.1}, {"Cl-(aq)", 0.1}}) - 9.35) < 0.05);
}

TEST_CASE("textbook G36: silver and lead told apart with acid, hot water and ammonia") {
    // 5 mL each of 0.1 M AgNO3 and Pb(NO3)2, 0.500 mmol of each, and 0.5 mL of 6 M HCl, 3.00 mmol. All
    // silver falls out: at most 1e-5 M stays. If s mmol of lead stays in 10.5 mL, chloride is
    // (3.00 - 0.50 - 2 (0.50 - s)) / 10.5 = 0.16 M, where von Ende (G32) leaves some 0.011 M: s = 0.12,
    // and 0.38 mmol is solid, +-0.06 for a third in the solubility.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    beaker.set_stirring(1.0);
    bench.give(beaker, "agno3_0_1m", 5.0);
    bench.give(beaker, "pbno3_0_1m", 5.0);
    bench.give(beaker, "hcl_6m", 0.5);
    bench.processes.advance(600.0);
    CHECK(mol(beaker, "AgCl(s)") > 0.499e-3);
    CHECK(mol(beaker, "PbCl2(s)") == Approx(0.38e-3).epsilon(0.16));
    // 100 mL of water at 90 C: cold already it holds 1 g of PbCl2, so the 0.11 g goes. AgCl dissolves
    // to 0.022 g/L at 100 C [Seidell], and lead chloride holds it back: over 0.48 mmol stays.
    bench.give(beaker, "water", 100.0, 90.0);
    bench.processes.advance(300.0);
    CHECK(mol(beaker, "PbCl2(s)") < 1e-6);
    CHECK(mol(beaker, "AgCl(s)") > 0.48e-3);
    // 20 mL of 14.8 M ammonia, 2.3 M in all: that holds some 0.17 mol/L of AgCl (G31), 0.004 is there.
    bench.give(beaker, "nh3_conc", 20.0);
    bench.processes.advance(1800.0);
    CHECK(mol(beaker, "AgCl(s)") < 1e-6);
}

TEST_CASE("textbook G37: a careless test for silver, with far too much strong acid") {
    // 1 mL of 0.1 M AgNO3 (0.100 mmol) in 20 mL of 11.6 M HCl: 11.1 M holds some 0.035 mol/L (Pierre,
    // 5 g/L, G14), 0.7 mmol, so it stays clear. The student who uses 10 mL of 1 M acid sees the solid: in
    // 0.91 N at most 1.7 x 8e-5 mol/L (Forbes), 1.5 umol, stays dissolved.
    for (const bool strong : {true, false}) {
        CAPTURE(strong);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        beaker.set_position({}, true);
        beaker.set_stirring(1.0);
        bench.give(beaker, strong ? "hcl_conc" : "hcl_1m", strong ? 20.0 : 10.0);
        bench.give(beaker, "agno3_0_1m", 1.0);
        bench.processes.advance(1200.0);
        if (strong) {
            CHECK(mol(beaker, "AgCl(s)") < 1e-7);
        } else {
            CHECK(mol(beaker, "AgCl(s)") > 0.0985e-3);
        }
    }
}

TEST_CASE("textbook G38: potassium and ammonium chloride crystallize as the hot solution cools") {
    // [Table]. 18 g KCl in 40 g of water at 80 C, where 51.3 g go into 100 g. At 30 C 37.2, at 40 C
    // 40.1: near 30 C 14.9 g stay dissolved in 40 g and 3.1 g crystallize, a little more for the water that
    // evaporated. 22 g NH4Cl: 65.6 at 80 C, 41.4 at 30 C, 45.8 at 40 C: 16.6 g and 5.4 g.
    // The line between the two rows gives the value at the temperature reached. 7 % of what is dissolved.
    struct Salt { const char *reagent, *solid; double molar_mass, grams, at_30, at_40; };
    for (const Salt &salt : {Salt{"kcl", "KCl(s)", 74.55, 18.0, 37.2, 40.1},
                             {"nh4cl", "NH4Cl(s)", 53.49, 22.0, 41.4, 45.8}}) {
        CAPTURE(salt.reagent);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        beaker.set_stirring(0.4);
        bench.give(beaker, "water", 40.0, 85.0);
        bench.give(beaker, salt.reagent, salt.grams);
        bench.processes.advance(2400.0);
        const double celsius = lab::celsius(beaker);
        REQUIRE(celsius > 27.0);
        REQUIRE(celsius < 40.0);
        const double can = salt.at_30 + (celsius - 30.0) / 10.0 * (salt.at_40 - salt.at_30);
        const double water_g = mol(beaker, "H2O(l)") * 18.015;
        const double dissolved_g = salt.grams - mol(beaker, salt.solid) * salt.molar_mass;
        CHECK(dissolved_g * 100.0 / water_g == Approx(can).epsilon(0.07));
    }
}

TEST_CASE("textbook G39: a little concentrated acid takes as much gypsum out as it has sulfate") {
    // 5 g CaCl2, 45 mmol, in 15 mL of water, then 2 mL of acid: 2 x 1.84 x 0.96 / 98.1 = 36 mmol of
    // sulfate, less than there is calcium. Ca+2 + H2SO4 -> CaSO4 + 2 H+. In 4.8 mol/kg HCl without other calcium
    // about 0.14 mol/kg would stay dissolved, 2 mmol; the calcium in excess holds it below that. So 34 to
    // 37 mmol, and no calcium chloride.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    beaker.set_stirring(0.6);
    bench.give(beaker, "water", 15.0);
    bench.give(beaker, "cacl2", 5.0);
    bench.processes.advance(30.0);
    bench.give(beaker, "h2so4_conc", 2.0);
    bench.processes.advance(600.0);
    CHECK(mol(beaker, "CaSO4:2H2O(s)") > 0.0335);
    CHECK(mol(beaker, "CaSO4:2H2O(s)") < 0.0378);
    CHECK(mol(beaker, "CaCl2(s)") < 1e-6);
}

// An accepted limit in docs/ARCHITECTURE.md: the hydrates that decide this are not in the data.
TEST_CASE("textbook G40: calcium chloride and soda dissolve well in warm water" *
          doctest::should_fail()) {
    // [Table], g per 100 g of water at 60 C: CaCl2 137, Na2CO3 46. At 40 C 128 and 49. The library has one
    // enthalpy for each, so 20 % is allowed.
    CHECK(dissolved_g("cacl2", "CaCl2(s)", 110.98, 160.0, 60.0) == Approx(137.0).epsilon(0.20));
    CHECK(dissolved_g("na2co3", "Na2CO3(s)", 105.99, 60.0, 60.0) == Approx(46.0).epsilon(0.20));
}

TEST_CASE("textbook G41: lead chloride in calcium chloride solution") {
    // Hagemann (1999), measured at 25 C, read from the plot on page 15 of SAND2020-5208C (Sandia, osti.gov/
    // servlets/purl/1783662), all lead against all chloride in mol/kg: 4.0: 0.016, 5.2: 0.029, 6.1: 0.047.
    // Read to about 0.002. Seidell p. 353 has 0.019 mol/L in 5 N and 0.066 in 7.5 N HCl, the same size.
    // A factor of 2 is allowed.
    struct Point { double chloride, lead; };
    for (const Point &point : {Point{4.0, 0.016}, {5.2, 0.029}, {6.1, 0.047}}) {
        CAPTURE(point.chloride);
        const double calcium = point.chloride / 2.0 - point.lead;
        const molal::Settled settled =
            molal::settle(ActivityModel::debye_huckel,
                          {{"Ca+2(aq)", calcium}, {"Cl-(aq)", 2.0 * calcium}, {"PbCl2(s)", 2.0}});
        const double lead = 2.0 - settled.mol("PbCl2(s)");
        CHECK(lead < 2.0 * point.lead);
        CHECK(lead > point.lead / 2.0);
    }
    // So the precipitate of 25 mL of 0.1 M lead nitrate, 2.5 mmol, does not vanish when a student adds 8.3 g of
    // calcium chloride, 75 mmol in 25 g of water, 6 mol/kg chloride: some 1.1 mmol dissolve, twice that at most
    // by the factor above, and at least 0.3 mmol stay.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_stirring(1.0);
    bench.give(beaker, "pbno3_0_1m", 25.0);
    bench.give(beaker, "cacl2", 8.3);
    beaker.set_stopper(true);
    bench.processes.advance(6.0 * 3600.0); // back at room temperature
    CHECK(std::abs(lab::celsius(beaker) - 25.0) < 1.0);
    CHECK(mol(beaker, "PbCl2(s)") > 0.0003);
}
