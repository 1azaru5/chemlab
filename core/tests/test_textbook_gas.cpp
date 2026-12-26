// Independent checks of gas evolution, metals, displacement and burning.
//
// Every expected value was worked out before the library was run. Sources:
//   [OpenStax] Chemistry 2e, appendices E (vapour pressure), G (enthalpies), L (potentials).
//   [Wiki]     Wikipedia: "Henry's law" (CO2 3.4e-2 mol/(L atm) at 25 C), "Ethanol" (flash points
//              of mixtures with water), "Copper(I) iodide".
// Atomic weights: Mg 24.305, Zn 65.38, Fe 55.845, Al 26.982, Cu 63.546, Ag 107.868, Ca 40.078,
// C 12.011, O 15.999, H 1.008, Na 22.990. R = 8.31446 J/(mol K).

#include "doctest.h"
#include "lab_bench.h"

#include <cmath>
#include <string_view>
#include <vector>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::mol;

namespace {

double released(Bench &bench, std::string_view gas) {
    return bench.processes.room().released_mol(real::index_of(gas));
}
// Of a gas, wherever it is now: dissolved, above the liquids or in the room.
double everywhere(Bench &bench, std::string_view gas, std::string_view dissolved) {
    double sum = released(bench, gas);
    for (const ActiveContainer *active : bench.all) {
        sum += mol(*active, gas) + mol(*active, dissolved);
    }
    return sum;
}

} // namespace

TEST_CASE("textbook E01: molar volume of hydrogen from magnesium, collected over water") {
    // 0.0300 g Mg = 1.234 mmol H2. Dry it takes 24.465 L/mol: 30.2 mL. Over water at the pressure
    // of the room: 1.234e-3 x 8.314 x 298.15 / (101.325 - 3.173) = 31.17 mL. Up to 0.04 mmol
    // (1 mL) can stay dissolved in the acid, and warming the 90 mL of air by 1 C pushes 0.3 mL
    // over: 31.2 with 5 %, which is also what students get.
    Bench bench;
    ActiveContainer &flask = bench.add("flask_125");
    ActiveContainer &tube = bench.add("gas_tube_50");
    ActiveContainer &trough = bench.add("water_trough");
    bench.give(trough, "water", 3000.0);
    bench.give(tube, "water", tube.container().profile().brim_mL());
    bench.processes.invert(tube, &trough);
    bench.give(flask, "hcl_1m", 50.0);
    flask.set_stirring(1.0);
    bench.processes.advance(120.0);
    bench.give(flask, "mg_ribbon", 0.0300);
    bench.processes.connect_gas(flask, &tube);
    bench.processes.advance(1800.0);
    for (int i = 0; i < 5; ++i) { // make the levels equal
        const InnerProfile &profile = tube.container().profile();
        bench.processes.invert(tube, &trough,
                               profile.height_m() - profile.height_of_m(tube.gas_volume_mL()));
        bench.processes.advance(120.0);
    }
    CHECK(tube.gas_volume_mL() == Approx(31.17).epsilon(0.05));
    CHECK(everywhere(bench, "H2(g)", "H2(aq)") == Approx(1.234e-3).epsilon(0.002));
}

TEST_CASE("textbook E02: iron and aluminum in acid, by stoichiometry") {
    // Fe + 2 H+ -> Fe+2 + H2 (not Fe+3: E(Fe+3/Fe+2) = +0.77 V is above 0). 2 Al + 6 H+ ->
    // 2 Al+3 + 3 H2. [OpenStax] 0.2000 g Fe = 3.581 mmol; 0.1000 g Al = 3.706 mmol, 5.559 mmol H2.
    // Counted when some has reacted, whatever the rate.
    Bench bench;
    ActiveContainer &iron = bench.add("beaker_100");
    bench.give(iron, "hcl_6m", 50.0);
    bench.give(iron, "fe_filings", 0.2000);
    iron.set_stirring(1.0);
    bench.processes.advance(6.0 * 3600.0);
    const double iron_used = 3.581e-3 - mol(iron, "Fe(s)");
    CHECK(iron_used > 0.9 * 3.581e-3);
    CHECK(everywhere(bench, "H2(g)", "H2(aq)") == Approx(iron_used).epsilon(0.005));

    Bench second;
    ActiveContainer &foil = second.add("beaker_100");
    second.give(foil, "hcl_6m", 50.0);
    second.give(foil, "al_foil", 0.1000);
    foil.set_stirring(1.0);
    second.processes.advance(6.0 * 3600.0);
    CHECK(mol(foil, "Al(s)") < 1e-6);
    CHECK(everywhere(second, "H2(g)", "H2(aq)") == Approx(5.559e-3).epsilon(0.005));
}

TEST_CASE("textbook E03: large excess of magnesium, the acid runs out") {
    // 20 mL of 1 M HCl hold 20 mmol H+, enough for 10 mmol of the 41.1 mmol in 1.000 g Mg. Mg does
    // go on with water, but slowly, and its hydroxide holds the pH near 10. So a little over
    // 10 mmol of H2 after 20 minutes, and no acid left.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "hcl_1m", 20.0);
    bench.give(beaker, "mg_ribbon", 1.000);
    beaker.set_stirring(1.0);
    bench.processes.advance(1200.0);
    const double hydrogen = everywhere(bench, "H2(g)", "H2(aq)");
    CHECK(hydrogen > 9.9e-3);
    CHECK(hydrogen < 11.0e-3);
    CHECK(beaker.speciation().pH() > 4.0);
}

TEST_CASE("textbook E04: pairs that must do nothing") {
    // Copper in hydrochloric acid (E = +0.34 V), copper in zinc-free salt water, magnesium in cold
    // water within minutes, sodium chloride with potassium iodide, and copper in copper sulfate.
    // [OpenStax] appendix L.
    struct Pair { const char *liquid, *solid, *metal; double grams, molar_mass; };
    for (const Pair &pair : {Pair{"hcl_6m", "cu_wire", "Cu(s)", 1.0, 63.546},
                             {"h2so4_1m", "cu_wire", "Cu(s)", 1.0, 63.546},
                             {"na2so4_0_1m", "zn_granules", "Zn(s)", 1.0, 65.38},
                             {"cuso4_0_1m", "cu_wire", "Cu(s)", 1.0, 63.546}}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        bench.give(beaker, pair.liquid, 50.0);
        bench.give(beaker, pair.solid, pair.grams);
        beaker.set_stirring(1.0);
        bench.processes.advance(3600.0);
        CAPTURE(pair.liquid);
        CAPTURE(pair.solid);
        CHECK(mol(beaker, pair.metal) * pair.molar_mass == Approx(pair.grams).epsilon(0.001));
        CHECK(everywhere(bench, "H2(g)", "H2(aq)") < 2e-6);
        CHECK(std::abs(lab::celsius(beaker) - 25.0) < 1.5); // evaporation cools by about 1 C
    }
    Bench bench;
    ActiveContainer &salts = bench.add("beaker_100");
    bench.give(salts, "ki_0_1m", 40.0);
    bench.give(salts, "nacl", 1.0);
    bench.give(salts, "na2so4_0_1m", 10.0);
    salts.set_stirring(1.0);
    bench.processes.advance(600.0);
    for (const char *solid : {"NaCl(s)", "KCl(s)", "KI(s)", "Na2SO4(s)", "K2SO4(s)", "I2(s)"}) {
        CHECK(mol(salts, solid) == 0.0);
    }
    // Neutral salts, but stirred in air: CO2 at 420 ppm x 3.4e-2 mol/(L atm) [Wiki] = 1.4e-5 M, and
    // with Ka = 4.3e-7 [OpenStax] H+ = sqrt(4.3e-7 x 1.4e-5) = 2.5e-6: between 5.6 and 7.0.
    CHECK(salts.speciation().pH() > 5.55);
    CHECK(salts.speciation().pH() < 7.05);
}

TEST_CASE("textbook E05: chalk fizzes and the balance shows what has gone") {
    // CaCO3 + 2 H+ -> Ca+2 + CO2 + H2O. 2.502 g (25.0 mmol) in 100 mL of 1 M HCl: 25.0 mmol CO2 =
    // 1.100 g. After a long stir most of it has left; what stays dissolved is at most 3.4 mmol
    // (saturated with pure CO2, [Wiki]). Water evaporates too, so only the gas is compared.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "hcl_1m", 100.0);
    const double before = beaker.weighable_mass_g();
    bench.give(beaker, "caco3", 2.502);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    CHECK(mol(beaker, "CaCO3(s)") < 1e-5);
    CHECK(everywhere(bench, "CO2(g)", "CO2(aq)") == Approx(25.0e-3).epsilon(0.005));
    CHECK(released(bench, "CO2(g)") > 20.0e-3);
    const double lost = before + 2.502 - beaker.weighable_mass_g();
    // Evaporation in an hour: below 2 g from a 250 mL beaker (a room dries about 0.1 to 0.2 g per
    // hour and cm2 at most from still water; 38 cm2 lose well below 4 g).
    CHECK(lost > 0.88);
    CHECK(lost < 5.0);
}

TEST_CASE("textbook E06: too little acid for the chalk") {
    // 10 mL of 1 M HCl dissolve 5.00 mmol, 0.500 g, of 2.000 g. The CO2 that stays dissolved takes
    // a little more into solution as bicarbonate, 0.1 to 0.5 mmol in 60 mL.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 50.0);
    bench.give(beaker, "caco3", 2.000);
    bench.give(beaker, "hcl_1m", 10.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    const double used = 2.000 - mol(beaker, "CaCO3(s)") * 100.09;
    CHECK(used > 0.495);
    CHECK(used < 0.56);
    CHECK(beaker.speciation().pH() > 5.5);
}

TEST_CASE("textbook E07: baking soda and vinegar in a stoppered flask") {
    // 0.500 g NaHCO3 = 5.95 mmol CO2 with 50 mL of 1 M acetic acid (excess). The gas shares
    // itself out by Henry's law: n = p (V / RT + k V_aq), k = 3.4e-2 mol/(L atm) [Wiki]:
    // p(CO2) = 5.95e-3 / (V / 24.465 + 0.034 x 0.050) atm. For a headspace of 90 mL: 1.11 atm.
    // Added to 1 atm of air. Values of k scatter by 5 %, and it carries a third of the gas.
    Bench bench;
    ActiveContainer &flask = bench.add("flask_125");
    bench.give(flask, "acetic_1m", 50.0);
    bench.give(flask, "nahco3", 0.500);
    flask.set_stopper(true);
    flask.set_stirring(1.0);
    bench.processes.advance(3600.0);
    const double litres = flask.container().headspace_mL() / 1000.0;
    const double co2_atm = 5.95e-3 / (litres / 24.465 + 0.034 * 0.050);
    // The air in it was shut in at room pressure and is damp: 1 atm.
    CHECK(flask.state().pressure_kPa / 101.325 == Approx(1.0 + co2_atm).epsilon(0.04));
}

TEST_CASE("textbook E08: copper wire grows silver") {
    // Cu + 2 Ag+ -> Cu+2 + 2 Ag (E = 0.80 - 0.34 V, [OpenStax]). 50 mL of 0.1 M: 5.00 mmol Ag, 0.5393 g,
    // for 2.50 mmol Cu, 0.1589 g: the solid gets 0.3805 g heavier. Counted against what has reacted.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "agno3_0_1m", 50.0);
    bench.give(beaker, "cu_wire", 5.000);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(12.0 * 3600.0);
    const double silver = mol(beaker, "Ag(s)");
    const double copper_used = 5.000 / 63.546 - mol(beaker, "Cu(s)");
    CHECK(silver > 0.98 * 5.00e-3);
    CHECK(silver == Approx(2.0 * copper_used).epsilon(0.005));
    CHECK(silver * 107.868 - copper_used * 63.546 == Approx(0.3805).epsilon(0.03));
}

TEST_CASE("textbook E09: iron takes copper out of copper sulfate") {
    // Fe + Cu+2 -> Fe+2 + Cu (0.34 against -0.45 V, [OpenStax]). 50 mL of 0.1 M: 5.00 mmol, 0.3177 g Cu
    // from 1.000 g Fe (17.9 mmol, plenty); 0.2792 g Fe go. The blue goes with the copper. The
    // acid in the stock (0.1 mmol H+) can take 0.05 mmol more iron.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "cuso4_0_1m", 50.0);
    bench.give(beaker, "fe_filings", 1.000);
    beaker.set_stirring(1.0);
    beaker.set_stopper(true);
    bench.processes.advance(6.0 * 3600.0);
    CHECK(mol(beaker, "Cu(s)") * 63.546 == Approx(0.3177).epsilon(0.02));
    CHECK(1.000 - mol(beaker, "Fe(s)") * 55.845 == Approx(0.2792).epsilon(0.03));
}

TEST_CASE("textbook E10: what burns and what does not") {
    // Flash point: ethanol 12.5 C; with 3 mol % of it in water 51.5 C [Wiki]. 5 mL of ethanol
    // (0.0857 mol) in 50 mL of water (2.77 mol) is 3.0 mol %.
    Bench bench;
    ActiveContainer &spirit = bench.add("beaker_100");
    ActiveContainer &weak = bench.add("beaker_100");
    ActiveContainer &water = bench.add("beaker_100");
    ActiveContainer &empty = bench.add("beaker_100");
    bench.give(spirit, "ethanol", 2.0);
    bench.give(weak, "ethanol", 5.0);
    bench.give(weak, "water", 50.0);
    bench.give(water, "water", 50.0);
    bench.processes.advance(10.0);
    CHECK(weak.apply_flame() == Ignition::nothing);
    CHECK(water.apply_flame() == Ignition::nothing);
    CHECK(empty.apply_flame() == Ignition::nothing);
    const double start = mol(spirit, "C2H5OH(l)");
    // 2.0 mL x 0.785 g/mL / 46.07 = 0.0341 mol.
    CHECK(start == Approx(0.0341).epsilon(0.02));
    REQUIRE(spirit.apply_flame() == Ignition::burning);
    bench.processes.advance(1800.0);
    // C2H5OH + 3 O2 -> 2 CO2 + 3 H2O: at most 0.068 mol CO2, less what evaporated unburnt.
    const double co2 = everywhere(bench, "CO2(g)", "CO2(aq)");
    const double vapour = released(bench, "C2H5OH(g)") + mol(spirit, "C2H5OH(g)");
    const double burnt = start - vapour - mol(spirit, "C2H5OH(l)");
    CHECK(burnt > 0.5 * start);
    CHECK(co2 == Approx(2.0 * burnt).epsilon(0.02));
}

TEST_CASE("textbook E11: magnesium ribbon burns to its oxide") {
    // 2 Mg + O2 -> 2 MgO: 0.2431 g (10.0 mmol) becomes 0.4030 g (40.304 g/mol). In open air most of
    // it goes up as white smoke: "about 18 percent of the original magnesium remained in the ash as
    // the oxide" (K. P. Coffin, NACA TN 3332, 1954), 0.0725 g. "About": 15 % allowed.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "mg_ribbon", 0.2431);
    REQUIRE(beaker.apply_flame() == Ignition::burning);
    bench.processes.advance(600.0);
    CHECK(mol(beaker, "Mg(s)") < 1e-6);
    CHECK(mol(beaker, "MgO(s)") * 40.304 == Approx(0.0725).epsilon(0.15));
    const std::vector<double> totals = bench.elements(); // Elements in order: Mg is number 12
    CHECK(totals[11] == Approx(0.2431 / 24.305).epsilon(1e-4));
}

TEST_CASE("textbook E12: aluminum foil dissolves in sodium hydroxide") {
    // 2 Al + 2 OH- + 6 H2O -> 2 Al(OH)4- + 3 H2, a standard demonstration of an amphoteric metal.
    // Al(OH)4- + 3 e- -> Al + 4 OH- lies near -2.3 V: Al+3 -1.662 V [OpenStax] lowered by the
    // strong hydroxide complex, against -0.83 V for water in base. 0.1000 g gives 5.56 mmol H2.
    // Foil is gone in minutes to an hour in 1 M; any clear start within an hour is accepted.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "naoh_1m", 50.0);
    bench.give(beaker, "al_foil", 0.1000);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    CHECK(everywhere(bench, "H2(g)", "H2(aq)") > 0.5e-3);
}

TEST_CASE("textbook E13: copper sulfate and potassium iodide give iodine") {
    // 2 Cu+2 + 4 I- -> 2 CuI + I2, the basis of iodometric copper analysis. With Ksp(CuI) =
    // 1.27e-12, E(Cu+2, I-/CuI) = 0.153 + 0.0592 x 11.9 = +0.86 V against +0.5355 V for I2/I-
    // [OpenStax]: complete, and at once. 20 mL of 0.1 M CuSO4 and 1.660 g KI (10 mmol): 2 mmol CuI,
    // 0.381 g, and 1 mmol of iodine, nearly all as I3-.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "cuso4_0_1m", 20.0);
    bench.give(beaker, "ki", 1.660);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(600.0);
    CHECK(mol(beaker, "CuI(s)") == Approx(2.0e-3).epsilon(0.05));
    CHECK(mol(beaker, "I2(aq)") + mol(beaker, "I2(s)") + mol(beaker, "I3-(aq)") ==
          Approx(1.0e-3).epsilon(0.05));
}

TEST_CASE("textbook E14: zinc in acid") {
    // Zn + 2 H+ -> Zn+2 + H2. 0.1000 g / 65.38 = 1.530 mmol, and as much hydrogen.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "hcl_6m", 50.0);
    bench.give(beaker, "zn_granules", 0.1000);
    beaker.set_stirring(1.0);
    bench.processes.advance(12.0 * 3600.0);
    const double used = 1.530e-3 - mol(beaker, "Zn(s)");
    CHECK(used > 0.5 * 1.530e-3);
    CHECK(everywhere(bench, "H2(g)", "H2(aq)") == Approx(used).epsilon(0.005));
}

TEST_CASE("textbook E15: the pop test needs enough hydrogen") {
    // Hydrogen burns in air between 4 and 75 % by volume (Wikipedia, "Hydrogen"). The space above
    // 50 mL in the 125 mL flask is about 100 mL, 4.1 mmol of gas.
    //   0.0300 g Mg: 1.23 mmol H2, about 23 %, and there is oxygen for all of it (16 % for 12 %).
    //   0.0020 g Mg: 0.082 mmol, about 2 %: nothing.
    for (const bool plenty : {true, false}) {
        Bench bench;
        ActiveContainer &flask = bench.add("flask_125");
        bench.give(flask, "hcl_1m", 50.0);
        bench.give(flask, "mg_ribbon", plenty ? 0.0300 : 0.0020);
        flask.set_stopper(true);
        flask.set_stirring(1.0);
        bench.processes.advance(600.0);
        flask.set_stopper(false);
        CAPTURE(plenty);
        CAPTURE(mol(flask, "H2(g)"));
        CHECK(flask.apply_flame() == (plenty ? Ignition::flash : Ignition::nothing));
        if (plenty) {
            CHECK(mol(flask, "H2(g)") < 0.1e-3);
        }
    }
}

TEST_CASE("textbook E16: aluminum hydroxide dissolves in acid and in base, not in between") {
    // 0.1000 g of foil in 50 mL of 1 M NaOH, 3.706 mmol. The solution keeps 46.3 mmol OH- and 3.706
    // Al(OH)4-, so 50 mL of 1 M HCl takes both back to Al(OH)3: 0.289 g of white solid. 11.1 mmol
    // more dissolves it: 15 mL. Ksp = 2e-32 [OpenStax] leaves next to nothing at pH 5 to 7.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "naoh_1m", 50.0);
    bench.give(beaker, "al_foil", 0.1000);
    beaker.set_stirring(1.0);
    bench.processes.advance(2.0 * 3600.0);
    CHECK(mol(beaker, "Al(s)") < 1e-6);
    CHECK(mol(beaker, "Al(OH)3(s)") < 1e-6);
    CHECK(everywhere(bench, "H2(g)", "H2(aq)") == Approx(5.559e-3).epsilon(0.01));
    bench.give(beaker, "hcl_1m", 50.0);
    bench.processes.advance(600.0);
    CHECK(mol(beaker, "Al(OH)3(s)") == Approx(3.706e-3).epsilon(0.02));
    bench.give(beaker, "hcl_1m", 15.0);
    bench.processes.advance(7200.0);
    CHECK(mol(beaker, "Al(OH)3(s)") < 0.05e-3);
}

TEST_CASE("textbook E17: aluminum keeps in neutral water, dilute lye takes hours") {
    // The oxide skin holds between pH 4 and 9. 0.1 M NaOH, 5 mmol for 3.706 mmol of metal, eats the
    // foil in an hour or so by the square root of the base; three hours are allowed.
    for (const char *neutral : {"water", "buffer_7"}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        bench.give(beaker, neutral, 50.0);
        bench.give(beaker, "al_foil", 0.1000);
        beaker.set_stirring(1.0);
        beaker.set_stopper(true);
        bench.processes.advance(24.0 * 3600.0);
        CAPTURE(neutral);
        CHECK(mol(beaker, "Al(s)") == Approx(3.706e-3).epsilon(0.01));
    }
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "naoh_0_1m", 50.0);
    bench.give(beaker, "al_foil", 0.1000);
    beaker.set_stirring(1.0);
    bench.processes.advance(300.0);
    CHECK(mol(beaker, "Al(s)") > 3.0e-3);
    bench.processes.advance(3.0 * 3600.0);
    CHECK(mol(beaker, "Al(s)") < 0.05e-3);
}

TEST_CASE("textbook E18: more aluminum than lye") {
    // 1.000 g, 37.06 mmol, in 20 mL of 1 M NaOH, 20 mmol. One OH- goes with each metal ion, so at
    // least 20 mmol dissolve for 30 mmol H2. When the aluminate then drops Al(OH)3 the base comes
    // back, so up to all of it, 55.6 mmol, may form, and not more.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "naoh_1m", 20.0);
    bench.give(beaker, "al_foil", 1.000);
    beaker.set_stirring(1.0);
    bench.processes.advance(4.0 * 3600.0);
    const double hydrogen = everywhere(bench, "H2(g)", "H2(aq)");
    CHECK(hydrogen > 29.5e-3);
    CHECK(hydrogen < 55.7e-3);
    CHECK(hydrogen == Approx(1.5 * (37.06e-3 - mol(beaker, "Al(s)"))).epsilon(0.01));
    CHECK(beaker.state().unsolved == 0);
}

// Round 5. [ICT] International Critical Tables, volume 3 (1928), page 303: pressure of water over sulfuric
// acid at 25 C in mm Hg: 50 % 8.45, 70 % 1.03. 1 mm Hg = 0.13332 kPa.

TEST_CASE("textbook E19: magnesium in sulfuric acid gives as much hydrogen as in hydrochloric") {
    // Mg + 2 H+ -> Mg+2 + H2. 0.0300 g is 1.234 mmol, 31.17 mL over water as in E01. The tube stays 3 cm deep
    // here (accepted: 2 % more), so 31.8 with 5 %.
    Bench bench;
    ActiveContainer &flask = bench.add("flask_125");
    ActiveContainer &tube = bench.add("gas_tube_50");
    ActiveContainer &trough = bench.add("water_trough");
    bench.give(trough, "water", 3000.0);
    bench.give(tube, "water", tube.container().profile().brim_mL());
    bench.processes.invert(tube, &trough);
    bench.give(flask, "h2so4_1m", 50.0);
    flask.set_stirring(1.0);
    bench.processes.advance(60.0);
    bench.give(flask, "mg_ribbon", 0.0300);
    bench.processes.connect_gas(flask, &tube);
    bench.processes.advance(1800.0);
    CHECK(tube.gas_volume_mL() == Approx(31.8).epsilon(0.05));
    CHECK(everywhere(bench, "H2(g)", "H2(aq)") == Approx(1.234e-3).epsilon(0.002));
}

TEST_CASE("textbook E20: strong sulfuric acid dries the air in a closed flask") {
    // 50 % acid: 25 g and 25 g of water; 70 %: 35 g and 15 g. 13.6 and 19.1 mL of the liquid. The air starts
    // at half the pressure of water, 1.58 kPa, and ends at 1.127 and 0.137 kPa.
    struct Row { double acid_mL, water_mL, kPa; };
    for (const Row &row : {Row{13.63, 25.07, 1.127}, {19.08, 15.05, 0.137}}) {
        CAPTURE(row.kPa);
        Bench bench;
        ActiveContainer &flask = bench.add("flask_250");
        bench.give(flask, "water", row.water_mL);
        bench.give(flask, "h2so4_conc", row.acid_mL);
        flask.set_stirring(1.0);
        bench.processes.advance(6.0 * 3600.0); // cools down
        flask.set_stopper(true);
        bench.processes.advance(12.0 * 3600.0);
        const double p = mol(flask, "H2O(g)") * gas_constant_J_per_mol_K *
                         flask.container().contents.temperature_K() /
                         flask.container().headspace_mL() * 1000.0;
        // While it cools, it takes up or gives off some water: at most 2 % of the acid either way.
        CHECK(p == Approx(row.kPa).epsilon(0.10));
    }
}

TEST_CASE("textbook E21: soda in too little sulfuric acid") {
    // Na2CO3 + 2 H+ -> CO2. 10 mL of 1 M H2SO4 give 20 mmol H+. With 0.530 g (5.00 mmol) of soda all 5.00
    // mmol of CO2 go; with 5.30 g (50 mmol) the acid only makes bicarbonate, and hardly any gas: the 30
    // mmol of carbonate left keep the pH near 10, where CO2 has less than 0.1 % of the carbon.
    for (const bool little : {true, false}) {
        CAPTURE(little);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 90.0);
        bench.give(beaker, "na2co3", little ? 0.530 : 5.30);
        beaker.set_stirring(1.0);
        bench.processes.advance(120.0);
        bench.give(beaker, "h2so4_1m", 10.0);
        bench.processes.advance(3600.0);
        const double gone = released(bench, "CO2(g)");
        CHECK((little ? gone > 4.5e-3 : gone < 0.6e-3));
        CHECK(gone < 5.01e-3);
    }
}
