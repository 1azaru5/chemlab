// Independent checks of pH against certified buffers and textbook acid-base problems.
//
// Every expected value was worked out before the library was run. Sources:
//   [SP260-53] NBS Special Publication 260-53 (1977), certified pH(S), +-0.005.
//   [OpenStax] Chemistry 2e, appendices E (water), H and I (Ka, Kb at 25 C).
//   [Wiki]     Wikipedia: "Phthalic acid" (pKa 2.89, 5.51), "Davies equation", "PH indicator".
// The hand calculations use log10 g = -0.509 z^2 (sqrt I / (1 + sqrt I) - 0.3 I) (Davies) and a
// charge balance solved for H+. pH is -log10 of the activity of H+.
//
// Tolerances: Ka and Kb have two figures, so pKa is good to about 0.02, and Davies is good to
// about 0.02 up to 0.1 mol/L. Published pKa2 of phthalic acid differ by 0.1.

#include "doctest.h"
#include "lab_bench.h"

#include "chemlab/appearance.h"

#include <cmath>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;

namespace {

RoomConditions room_at(double celsius) {
    RoomConditions room;
    room.temperature_K = zero_celsius_K + celsius;
    return room;
}
double pH_soon(Bench &bench, ActiveContainer &beaker) {
    beaker.set_stirring(1.0);
    bench.processes.advance(1.0);
    REQUIRE(beaker.speciation().known());
    return beaker.speciation().pH();
}
double bottle_pH(const char *reagent, double celsius) {
    Bench bench(room_at(celsius));
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, reagent, 50.0, celsius);
    return pH_soon(bench, beaker);
}

} // namespace

TEST_CASE("textbook T01: phthalate buffer has its certified pH from 5 to 50 C") {
    // 0.05 mol/kg KHP [SP260-53]. A lab pH meter is good to 0.02, so 0.03 is what a student who
    // calibrates would notice.
    CHECK(std::abs(bottle_pH("buffer_4", 25.0) - 4.004) < 0.03);
    CHECK(std::abs(bottle_pH("buffer_4", 5.0) - 3.998) < 0.04);
    CHECK(std::abs(bottle_pH("buffer_4", 50.0) - 4.055) < 0.04);
}

TEST_CASE("textbook T02: carbonate buffer has its certified pH from 10 to 45 C") {
    // 0.025 mol/kg NaHCO3 + 0.025 mol/kg Na2CO3 [SP260-53].
    CHECK(std::abs(bottle_pH("buffer_10", 25.0) - 10.014) < 0.03);
    CHECK(std::abs(bottle_pH("buffer_10", 10.0) - 10.181) < 0.04);
    CHECK(std::abs(bottle_pH("buffer_10", 45.0) - 9.859) < 0.04);
}

TEST_CASE("textbook T03: a student makes the equimolal phosphate buffer from acid and base") {
    // 10 mL of 1 M H3PO4 + 15 mL of 1 M NaOH in 200 mL: 0.025 M H2PO4- and 0.025 M HPO4-2.
    // Certified 6.863 with K+ for half of the cations [SP260-53].
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 175.0);
    bench.give(beaker, "h3po4_1m", 10.0);
    bench.give(beaker, "naoh_1m", 15.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 6.863) < 0.04);
}

TEST_CASE("textbook T04: KHP against 0.1 M NaOH") {
    // 0.5106 g / 204.22 g/mol = 2.500 mmol in 50 mL of water, so 25.00 mL of 0.1000 M NaOH.
    // Charge balance with pKa 2.89 and 5.51 [Wiki], in brackets with the other common pair, 2.95 and
    // 5.41, and in square brackets with that pair and Na+ and K+ bound to phthalate (log K 0.8, 0.7):
    //   12.50 mL: I = 0.080, pH 5.215 (5.115) [5.06].   24.90 mL: 7.58 (7.47) [7.42].
    //   25.00 mL: 8.80 (8.66) [8.62].   25.10 mL: 10.01.   30.00 mL: 11.68.
    // The flask is open and stirred. Water in balance with air holds 1.4e-5 mol/L of CO2 (Henry's
    // law, 3.4e-2 mol/(L atm) x 420 ppm), up to 0.7 umol here before the base takes up more. At the
    // equivalence point, where all the OH- is 0.4 umol, that lowers 8.62 to 8.36 for 0.7 umol and
    // 8.15 for 1.5, at 24.90 and 25.10 mL by less than 0.1. Tolerances span these answers + 0.03.
    Bench bench;
    ActiveContainer &flask = bench.add("flask_250");
    bench.give(flask, "water", 50.0);
    bench.give(flask, "khp", 0.5106);
    flask.set_stirring(1.0);
    bench.processes.advance(300.0);
    CHECK(lab::mol(flask, "KC8H5O4(s)") == Approx(0.0).epsilon(1e-6));
    bench.give(flask, "naoh_0_1m", 12.50);
    CHECK(std::abs(pH_soon(bench, flask) - 5.14) < 0.11);
    bench.give(flask, "naoh_0_1m", 12.40);
    CHECK(std::abs(pH_soon(bench, flask) - 7.47) < 0.14);
    bench.give(flask, "naoh_0_1m", 0.10);
    const double end_point = pH_soon(bench, flask);
    CHECK(end_point > 8.12);
    CHECK(end_point < 8.83);
    bench.give(flask, "naoh_0_1m", 0.10); // two drops too many
    CHECK(std::abs(pH_soon(bench, flask) - 9.96) < 0.10);
    bench.give(flask, "naoh_0_1m", 4.90);
    CHECK(std::abs(pH_soon(bench, flask) - 11.68) < 0.03);
}

TEST_CASE("textbook T05: phenolphthalein turns at the end point and not before") {
    // Colourless below pH 8.3, purple-pink at 10 [Wiki]. In the titration above, 24.9 mL gives
    // pH 7.5 and 25.5 mL gives 10.7. Green light is what pink takes out.
    Bench bench;
    ActiveContainer &flask = bench.add("flask_250");
    bench.give(flask, "water", 50.0);
    bench.give(flask, "khp", 0.5106);
    bench.give(flask, "phenolphthalein", 0.10);
    flask.set_stirring(1.0);
    bench.processes.advance(300.0);
    bench.give(flask, "naoh_0_1m", 24.90);
    pH_soon(bench, flask);
    const double before = appearance_of(flask.container()).liquids[0].absorbance_per_cm[1];
    bench.give(flask, "naoh_0_1m", 0.60);
    pH_soon(bench, flask);
    const double after = appearance_of(flask.container()).liquids[0].absorbance_per_cm[1];
    // 0.1 mL of 0.00314 M in 76 mL is 4.1e-6 M. The pink form absorbs strongly, so a depth of
    // 5 cm must take out a visible share, 10 % (absorbance 0.046) or more.
    CHECK(after * 5.0 > 0.046);
    CHECK(before < 0.15 * after);
}

TEST_CASE("textbook T06: strong acid and strong base, one drop either side") {
    // 25.00 mL of 1 M each. Equal amounts: pH 7.0. One drop, 0.05 mL, too much is 0.05 mmol in
    // 50 mL = 1.0e-3 M; at I = 0.5 Davies gives log10 g = -0.134.
    // Base: 13.995 - 3.00 - 0.134 = 10.86. Acid: 3.00 + 0.134 = 3.13. Davies is worth about 0.05
    // here, and warming by 6 C lowers the base side by up to 0.2 through Kw, so the acid side is
    // the sharp one. The base side is left to cool first.
    for (const bool base : {false, true}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        bench.give(beaker, "hcl_1m", base ? 25.0 : 25.05);
        bench.give(beaker, "naoh_1m", base ? 25.05 : 25.0);
        beaker.set_stopper(true);
        bench.processes.advance(7200.0);
        const double pH = pH_soon(bench, beaker);
        CAPTURE(base);
        CHECK(std::abs(pH - (base ? 10.86 : 3.13)) < 0.08);
    }
}

TEST_CASE("textbook T07: weak acids and bases at 0.1 M") {
    // Charge balance with Ka(CH3COOH) = 1.8e-5, Kb(NH3) = 1.8e-5, Ka1(H3PO4) = 7.5e-3
    // [OpenStax]: 2.875, 11.12, 1.63. Ideal textbook answers: 2.87, 11.13, 1.62.
    struct Problem { const char *reagent; double pH; };
    for (const Problem &problem : {Problem{"acetic_1m", 2.875}, {"nh3_1m", 11.12},
                                   {"h3po4_1m", 1.63}}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 90.0);
        bench.give(beaker, problem.reagent, 10.0);
        CAPTURE(problem.reagent);
        CHECK(std::abs(pH_soon(bench, beaker) - problem.pH) < 0.05);
    }
}

TEST_CASE("textbook T08: the second proton of sulfuric acid is only partly given off") {
    // 0.0100 M H2SO4, Ka2 = 1.2e-2 [OpenStax]. Ideal: (0.01 + x) x / (0.01 - x) = 0.012 gives
    // x = 0.0045 and pH 1.84; with Davies 1.865. Both protons free would be 1.70, one 2.00.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 99.0);
    bench.give(beaker, "h2so4_1m", 1.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 1.865) < 0.04);
}

TEST_CASE("textbook T09: half neutralized acetic acid, and its equivalence point") {
    // 10 mL of 1 M in 100 mL. Half: pKa 4.745 with log10 g(acetate) = -0.085 at I = 0.05 gives
    // 4.66. Equivalence: 0.1 M sodium acetate in 100 mL, Kb = 1e-14 / 1.8e-5 = 5.6e-10.
    // aOH = sqrt(Kb x 0.1) x g = 7.45e-6 x 0.782 = 5.8e-6 at I = 0.1: 13.995 - 5.234 = 8.76.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 80.0);
    bench.give(beaker, "acetic_1m", 10.0);
    bench.give(beaker, "naoh_1m", 5.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 4.66) < 0.04);
    bench.give(beaker, "naoh_1m", 5.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 8.76) < 0.05);
}

TEST_CASE("textbook T10: acid diluted until water matters") {
    // One drop (0.05 mL) of 1 M HCl in 500 mL: 1.0e-4 M, pH 4.00. One drop of that in 500 mL of
    // fresh water: 1.0e-8 M. The naive answer is 8; H+ = 1e-8 + OH- gives 6.98.
    Bench bench;
    ActiveContainer &first = bench.add("beaker_600");
    ActiveContainer &second = bench.add("beaker_600");
    bench.give(first, "water", 500.0);
    bench.give(first, "hcl_1m", 0.05);
    CHECK(std::abs(pH_soon(bench, first) - 4.005) < 0.01);
    bench.give(second, "water", 500.0);
    REQUIRE(drain(first.touch(), {second.touch(), bench.processes.bench()}, 0.05).ok());
    CHECK(std::abs(pH_soon(bench, second) - 6.976) < 0.02);
}

TEST_CASE("textbook T11: neutral water is not at pH 7 when it is hot or cold") {
    // pKw/2 with Kw from [OpenStax] appendix E: 5 C 0.182e-14, 25 C 0.991e-14, 50 C 5.297e-14,
    // 75 C 19.95e-14.
    CHECK(std::abs(bottle_pH("water", 5.0) - 7.37) < 0.02);
    CHECK(std::abs(bottle_pH("water", 25.0) - 7.00) < 0.01);
    CHECK(std::abs(bottle_pH("water", 50.0) - 6.638) < 0.02);
    CHECK(std::abs(bottle_pH("water", 75.0) - 6.350) < 0.03);
}

TEST_CASE("textbook T12: a buffer holds until it is overwhelmed") {
    // 20 mL of 1 M NH3 and 10 mL of 1 M HCl in 100 mL: 0.1 M NH3 and 0.1 M NH4+. pKa = 14 - 4.745
    // = 9.255, plus 0.107 for g(NH4+) at I = 0.1: 9.36.
    // 20 mL more of the acid: 10 mmol too much in 120 mL = 0.0833 M; I = 0.25, Davies gives
    // log10 g = -0.131, so 1.079 + 0.131 = 1.21.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 70.0);
    bench.give(beaker, "nh3_1m", 20.0);
    bench.give(beaker, "hcl_1m", 10.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 9.36) < 0.05);
    bench.give(beaker, "hcl_1m", 20.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 1.21) < 0.05);
}

TEST_CASE("textbook T13: the pH 7 buffer swamped by acid and by base") {
    // 50 mL of it hold 2.50 mmol phosphate and 1.455 mmol of that as HPO4-2, so 5 mL of 1 M is
    // over three times too much. In 55 mL, pKa 2.12 [OpenStax], 7.20, 12.35:
    //   HCl: pH 1.61.   NaOH: 0.0291*50 + 5 mmol against 2 per phosphate: pH 12.39.
    // Third constants of phosphoric acid scatter by 0.05, and Na+ and K+ pair with PO4-3, which
    // sets free OH-, so the base side gets 0.1.
    struct Problem { const char *reagent; double pH, tolerance; };
    for (const Problem &problem : {Problem{"hcl_1m", 1.61, 0.05}, {"naoh_1m", 12.39, 0.10}}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        bench.give(beaker, "buffer_7", 50.0);
        CHECK(std::abs(pH_soon(bench, beaker) - 7.00) < 0.03); // its label
        bench.give(beaker, problem.reagent, 5.0);
        CAPTURE(problem.reagent);
        CHECK(std::abs(pH_soon(bench, beaker) - problem.pH) < problem.tolerance);
    }
}

TEST_CASE("textbook T14: salts of weak acids and bases") {
    // Dissolved solids, 0.1 mol/L in 100 mL. With [OpenStax] constants and Davies:
    //   NH4Cl  0.5349 g: Ka = 5.6e-10, pH 5.24 (ideal 5.13).
    //   NaHCO3 0.8401 g: Ka 4.3e-7 and 4.7e-11, (6.37 + 10.33)/2 = 8.35 ideal, 8.13 with
    //          log10 g(CO3-2) = -0.43. NaHCO3 pairs lift it by up to 0.1.
    //   Na2CO3 1.0599 g: 11.39. Pairing with Na+ lowers it by about 0.05.
    struct Problem { const char *reagent; double g, pH, tolerance; };
    for (const Problem &problem : {Problem{"nh4cl", 0.5349, 5.24, 0.06},
                                   {"nahco3", 0.8401, 8.18, 0.10}, {"na2co3", 1.0599, 11.36, 0.10}}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 100.0);
        bench.give(beaker, problem.reagent, problem.g);
        beaker.set_stopper(true); // keeps the CO2 in
        beaker.set_stirring(1.0);
        bench.processes.advance(300.0);
        CAPTURE(problem.reagent);
        CHECK(std::abs(pH_soon(bench, beaker) - problem.pH) < problem.tolerance);
    }
}

TEST_CASE("textbook T15: one milligram of KHP") {
    // 1.000 mg / 204.22 = 4.897 umol in 100 mL = 4.9e-5 M. Charge balance: 4.97 with pKa2 5.51
    // and 4.93 with 5.41.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 100.0);
    bench.give(beaker, "khp", 0.001);
    beaker.set_stirring(1.0);
    bench.processes.advance(120.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 4.95) < 0.05);
}

TEST_CASE("textbook T16: methyl orange and bromothymol blue show acid and base") {
    // Methyl orange is red below pH 3.1 and yellow above 4.4. Bromothymol blue is yellow below 6.0
    // and blue above 7.6 [Wiki]. Red liquid takes out green, yellow takes out blue light most, blue
    // takes out red light most. 0.05 M HCl has pH 1.4, 0.05 M NaOH 12.6.
    double absorbed[2][2][3];
    for (const int indicator : {0, 1}) {
        for (const int base : {0, 1}) {
            Bench bench;
            ActiveContainer &beaker = bench.add("beaker_100");
            bench.give(beaker, "water", 47.5);
            bench.give(beaker, base ? "naoh_1m" : "hcl_1m", 2.5);
            bench.give(beaker, indicator ? "bromothymol_blue" : "methyl_orange", 0.5);
            CHECK(std::abs(pH_soon(bench, beaker) - (base ? 12.6 : 1.4)) < 0.1);
            for (const int channel : {0, 1, 2}) {
                absorbed[indicator][base][channel] =
                    appearance_of(beaker.container()).liquids[0].absorbance_per_cm[channel];
            }
        }
    }
    const auto &orange = absorbed[0], &blue = absorbed[1];
    CHECK(orange[0][1] > 2.0 * orange[0][0]); // red in acid
    CHECK(orange[0][1] > 1.5 * orange[1][1]);
    CHECK(orange[1][2] > 2.0 * orange[1][1]); // yellow in base
    CHECK(blue[0][2] > 2.0 * blue[0][0]);     // yellow in acid
    CHECK(blue[1][0] > 2.0 * blue[1][2]);     // blue in base
}

TEST_CASE("textbook T17: lye in hot water has a lower pH") {
    // 0.1 M NaOH at 50 C. pKw = 13.276 [OpenStax, table E2]. log10 g = -0.112 at I = 0.1 with the
    // Debye-Hueckel constant 0.534 of 50 C. pH = 13.276 - 1.00 - 0.112 = 12.16, against 12.89 at 25 C.
    CHECK(std::abs(bottle_pH("naoh_0_1m", 50.0) - 12.16) < 0.05);
}

// Round 5: sulfuric acid away from the easy points. log10 K2 = 56.889 - 19.8858 log10 T - 2307.9 / T -
// 0.006473 T (W. L. Marshall and E. V. Jones, J. Phys. Chem. 70 (1966) 4028, as given in US patent
// 7503981): -1.99 at 25 C, -2.25 at 50, -2.54 at 75. [OpenStax] has K2 = 0.012 at 25 C.

TEST_CASE("textbook T18: hot dilute sulfuric acid keeps more of its second proton") {
    // x (c + x) g(SO4) / (c - x) = K2, with Davies and its constant 0.534 at 50 C and 0.562 at 75 C:
    //   0.0100 M: 1.911 at 50 C and 1.952 at 75 C, against 1.865 at 25 C.
    //   0.100 M:  1.066 and 1.091, against 1.030.
    struct Row { double celsius, acid_mL, pH; };
    for (const Row &row : {Row{50.0, 1.0, 1.911}, {75.0, 1.0, 1.952}, {50.0, 10.0, 1.066},
                           {75.0, 10.0, 1.091}}) {
        CAPTURE(row.celsius);
        CAPTURE(row.acid_mL);
        Bench bench(room_at(row.celsius));
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 100.0 - row.acid_mL, row.celsius);
        bench.give(beaker, "h2so4_1m", row.acid_mL, row.celsius);
        CHECK(std::abs(pH_soon(bench, beaker) - row.pH) < 0.05);
    }
}

TEST_CASE("textbook T19: sulfuric acid takes twice as much base") {
    // 10 mL of 1 M in 70 mL of water. After 10 mL of 1 M NaOH: 0.111 M NaHSO4, a rather strong acid, pH 1.43
    // (0.100 M: 1.47). After 19 mL: 1.0 mmol H+ is left with 10 mmol sulfate in 99 mL, 0.7 of it as HSO4-:
    // 2.65 (2.69 with K2 = 0.0103). After 21 mL: 1.0 mmol OH- in 101 mL, log10 g = -0.14 at I = 0.3: 11.85.
    // A student who forgets the second proton stops at 10 mL, and the pH shows that this is wrong.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 70.0);
    bench.give(beaker, "h2so4_1m", 10.0);
    bench.give(beaker, "naoh_1m", 10.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 1.45) < 0.08);
    bench.give(beaker, "naoh_1m", 9.0);
    CHECK(std::abs(pH_soon(bench, beaker) - 2.67) < 0.12);
    bench.give(beaker, "naoh_1m", 2.0);
    beaker.set_stopper(true);
    bench.processes.advance(7200.0); // back to 25 C
    CHECK(std::abs(pH_soon(bench, beaker) - 11.85) < 0.08);
}

TEST_CASE("textbook T20: baking soda in barium chloride never turns acidic like a strong acid") {
    // Ba+2 + 2 HCO3- -> BaCO3 + CO2 + H2O. 0.2 g NaHCO3, 2.4 mmol, in 25 mL of 0.1 M BaCl2. The only acid is
    // CO2. At most 1 atm of it dissolves, 0.034 mol/L, beside solid BaCO3 (Ksp 5.1e-9 [OpenStax]) and some 0.05
    // mol/L Ba+2. [CO3-2] = 5.1e-9 / 0.05 / 0.2 (activities) = 5e-7, and [CO3-2] [H+]^2 = 0.034 x
    // 4.3e-7 x 4.7e-11 = 6.9e-19, so [H+] = 1.2e-6: pH 5.9. With less CO2 it is higher. NaHCO3 alone has
    // 8.3. At every moment it lies between, 0.4 allowed for the hand calculation.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_stirring(0.6);
    bench.give(beaker, "bacl2_0_1m", 25.0);
    bench.give(beaker, "nahco3", 0.2);
    double lowest = 14.0, highest = 0.0;
    for (int i = 0; i < 4000; ++i) {
        bench.processes.advance(0.1);
        if (i >= 20) {
            lowest = std::min(lowest, beaker.speciation().pH());
            highest = std::max(highest, beaker.speciation().pH());
        }
    }
    CHECK(lowest > 5.5);
    CHECK(highest < 8.7);
}
