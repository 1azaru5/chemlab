// Independent checks of what a curious or careless student does in the Sandbox.
//
// Every expected value was worked out before the library was run. Sources:
//   [OpenStax] Chemistry 2e, appendix E (density of water 0.99705 g/mL at 25 C).
//   [Wiki]     Wikipedia, "Ethanol": equal volumes of ethanol and water give 1.92 volumes.

#include "doctest.h"
#include "lab_bench.h"
#include "lab_session.h"
#include "molal.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::mol;

TEST_CASE("textbook S01: nothing in the beaker") {
    // Heated, stirred, set on fire and poured out: no matter appears and nothing breaks down.
    Bench bench;
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    ActiveContainer &beaker = bench.add("beaker_100");
    ActiveContainer &other = bench.add("beaker_100");
    const double tare = beaker.weighable_mass_g();
    CHECK(tare == Approx(25.1)); // the glass alone
    beaker.set_stirring(1.0);
    beaker.place_on(&plate);
    plate.set(true, 1.0);
    bench.processes.advance(600.0);
    CHECK(beaker.apply_flame() == Ignition::nothing);
    CHECK_FALSE(beaker.speciation().known());
    CHECK(bench.pour(beaker, other, 10.0) == 0.0);
    CHECK(beaker.weighable_mass_g() == Approx(tare).epsilon(1e-6));
    CHECK(beaker.container().contents.liquid_volume_mL() == 0.0);
    CHECK(beaker.state().unsolved == 0);
    CHECK(std::isfinite(lab::celsius(beaker)));
}

TEST_CASE("textbook S02: hexane floats on water, whichever goes in first") {
    // Hexane (0.655 g/mL) does not mix with water: two layers, 50 mL each.
    for (const bool water_first : {true, false}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, water_first ? "water" : "hexane", 50.0);
        bench.give(beaker, water_first ? "hexane" : "water", 50.0);
        beaker.set_stopper(true);
        bench.processes.advance(10.0);
        const Contents &contents = beaker.container().contents;
        const LiquidLayers layers = contents.liquid_layers();
        REQUIRE(layers.size() == 2);
        CHECK(layers[0] == Phase::aqueous);
        CHECK(layers[1] == Phase::organic);
        CHECK(contents.volume_mL(Phase::aqueous) == Approx(50.0).epsilon(0.005));
        CHECK(contents.volume_mL(Phase::organic) == Approx(50.0).epsilon(0.02));
        CHECK(contents.mass_g(Phase::aqueous) == Approx(49.85).epsilon(0.002));
    }
}

// Volumes add up in the library, which ARCHITECTURE.md lists under "Accepted limits". should_fail
// reports when that changes.
TEST_CASE("textbook S03: 50 mL of ethanol and 50 mL of water do not make 100 mL" *
          doctest::should_fail()) {
    // 96 mL [Wiki]. Half of the shrinkage is asked for, since the library adds up molar volumes.
    Bench bench;
    ActiveContainer &cylinder = bench.add("cylinder_100");
    bench.give(cylinder, "water", 50.0);
    bench.give(cylinder, "ethanol", 50.0);
    CHECK(cylinder.container().contents.liquid_volume_mL() < 98.0);
    CHECK(cylinder.container().contents.liquid_volume_mL() > 94.0);
}

TEST_CASE("textbook S04: a beaker that is too small") {
    // 400 mL into the 250 mL beaker. Such a beaker holds some 300 to 350 mL to the brim. The rest is
    // on the bench: 398.8 g in all.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 400.0);
    const double inside = beaker.container().contents.mass_g(Phase::aqueous);
    const double outside = bench.processes.bench().mass_g(Phase::aqueous);
    CHECK(inside + outside == Approx(400.0 * 0.99705).epsilon(1e-3));
    CHECK(beaker.container().level_mL() ==
          Approx(beaker.container().profile().brim_mL()).epsilon(1e-3));
    CHECK(outside > 0.0);
}

TEST_CASE("textbook S05: the order of mixing does not matter for the end point") {
    // Copper, base, acid and ammonia in two orders. The result has 1 mmol Cu, 10 mmol NH3/NH4+,
    // 5 mmol HCl and 2 mmol NaOH in 50 mL. Of the ammonia, 5 - 2 + (0.02) = 3 mmol is protonated and
    // up to 4 mmol binds copper, so at least 3 is free: pH = 9.255 + 0.1 + log10(3/3) = 9.36,
    // a little more (0.1) as complexes hold fewer than 4.
    const std::vector<std::pair<const char *, double>> steps = {
        {"cuso4_0_1m", 10.0}, {"naoh_1m", 2.0}, {"hcl_1m", 5.0}, {"nh3_1m", 10.0}, {"water", 23.0}};
    double pH[2], copper_blue[2];
    for (int order = 0; order < 2; ++order) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        beaker.set_stopper(true);
        beaker.set_stirring(1.0);
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const auto &[reagent, mL] = steps[order == 0 ? i : steps.size() - 1 - i];
            beaker.set_stopper(false);
            bench.give(beaker, reagent, mL);
            beaker.set_stopper(true);
            bench.processes.advance(60.0);
        }
        bench.processes.advance(7200.0);
        pH[order] = beaker.speciation().pH();
        copper_blue[order] = mol(beaker, "Cu(NH3)4+2(aq)");
    }
    CHECK(pH[0] == Approx(pH[1]).epsilon(0.002));
    CHECK(copper_blue[0] == Approx(copper_blue[1]).epsilon(0.02));
    CHECK(pH[0] > 9.25);
    CHECK(pH[0] < 9.6);
}

TEST_CASE("textbook S06: everything into one beaker") {
    // Ten Reagents. Element totals by hand: Na 4 + 2 = 6.0 mmol; Cl 5 + 2 = 7.0 mmol; Ba 1.0; Ag 1.0;
    // S 2.0 (sulfate); Cu 1.0; Pb 1.0; I 1.0. Barium sulfate and silver iodide are the least
    // soluble pairs: nearly all Ba is BaSO4 and nearly all Ag is AgI or AgCl. The rest of the
    // sulfate, 1.0 mmol, meets 1.0 mmol of lead: PbSO4 (Ksp 1.3e-8) and lead iodide or chloride.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "hcl_1m", 5.0);
    bench.give(beaker, "naoh_1m", 4.0);
    bench.give(beaker, "na2so4_0_1m", 10.0);
    bench.give(beaker, "bacl2_0_1m", 10.0);
    bench.give(beaker, "agno3_0_1m", 10.0);
    bench.give(beaker, "cuso4_0_1m", 10.0);
    bench.give(beaker, "pbno3_0_1m", 10.0);
    bench.give(beaker, "ki_0_1m", 10.0);
    bench.give(beaker, "ethanol", 5.0);
    bench.give(beaker, "phenolphthalein", 0.1);
    beaker.set_stopper(true);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    CHECK(beaker.state().unsolved == 0);
    CHECK(mol(beaker, "BaSO4(s)") == Approx(1.0e-3).epsilon(0.02));
    CHECK(mol(beaker, "AgI(s)") + mol(beaker, "AgCl(s)") == Approx(1.0e-3).epsilon(0.02));
    // 1 mmol of H+ is left over, and 0.02 comes with the copper, in 74 mL: 0.0138 M. Free sulfate
    // takes up a little. I = 0.08, log10 g = -0.10: pH 1.96 to 2.1.
    CHECK(beaker.speciation().pH() > 1.9);
    CHECK(beaker.speciation().pH() < 2.2);
    const std::vector<double> totals = bench.elements();
    const auto total = [&](std::string_view symbol) {
        const auto &elements = real::database().elements();
        for (std::size_t i = 0; i < elements.size(); ++i) {
            if (elements[i].symbol == symbol) {
                return totals[i];
            }
        }
        return -1.0;
    };
    CHECK(total("Na") == Approx(6.0e-3).epsilon(1e-6));
    CHECK(total("Cl") == Approx(7.0e-3).epsilon(1e-6));
    CHECK(total("Ba") == Approx(1.0e-3).epsilon(1e-6));
    CHECK(total("Ag") == Approx(1.0e-3).epsilon(1e-6));
    CHECK(total("Pb") == Approx(1.0e-3).epsilon(1e-6));
    CHECK(total("I") == Approx(1.0e-3).epsilon(1e-6));
}

TEST_CASE("textbook S07: a spoonful of everything solid, with hardly any water") {
    // 5 g each of seven salts on 1 mL of water, then a flood. Nothing may fail, and with 200 mL of
    // water all the chloride salts dissolve: 5 g NaCl, KCl and NH4Cl are far below 36, 36 and 39 g
    // per 100 g.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_600");
    bench.give(beaker, "water", 1.0);
    for (const char *salt : {"nacl", "kcl", "nh4cl", "khp", "nahco3", "cacl2", "mgso4_7h2o"}) {
        bench.give(beaker, salt, 5.0);
    }
    bench.processes.advance(600.0);
    CHECK(beaker.state().unsolved == 0);
    bench.give(beaker, "water", 200.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    CHECK(beaker.state().unsolved == 0);
    CHECK(mol(beaker, "NaCl(s)") == 0.0);
    CHECK(mol(beaker, "KCl(s)") == 0.0);
    CHECK(mol(beaker, "NH4Cl(s)") == 0.0);
    // Na: 5/58.44 + 5/84.01 = 0.1451 mol, all from the two sodium salts.
    CHECK(std::isfinite(beaker.speciation().pH()));
}

TEST_CASE("textbook S08: ammonia escapes from ammonium salt when lye is added, not before") {
    // 0.535 g NH4Cl (10 mmol) in 20 mL. NH4+ alone: pH 5, one part in 10^4 is NH3. With 20 mL of 1 M
    // NaOH nearly all is NH3, and its vapour is about 10^4 times stronger.
    const auto ammonia = [](bool lye) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        bench.give(beaker, "water", 20.0);
        bench.give(beaker, "nh4cl", 0.535);
        if (lye) {
            bench.give(beaker, "naoh_1m", 20.0);
        }
        beaker.set_stirring(0.5);
        bench.processes.advance(1800.0);
        return bench.processes.room().released_mol(real::index_of("NH3(g)"));
    };
    const double before = ammonia(false), after = ammonia(true);
    CHECK(after > 1e-5);
    CHECK(before < 0.001 * after);
}

TEST_CASE("textbook S09: fumes of concentrated hydrochloric acid") {
    // The vapour over 36 % acid, 11.64 mol/L, has 14.5 kPa at 20 C in all (Wikipedia, "Hydrochloric
    // acid", from the International Critical Tables). Pure water has 2.3 kPa, so at least 12 kPa is HCl,
    // and more at 25 C. Half of that is asked for.
    Bench bench;
    ActiveContainer &flask = bench.add("flask_250");
    bench.give(flask, "hcl_conc", 50.0);
    flask.set_stopper(true);
    flask.set_stirring(1.0);
    bench.processes.advance(1800.0);
    const double kPa = mol(flask, "HCl(g)") * gas_constant_J_per_mol_K * 298.15 /
                       flask.container().headspace_mL() * 1000.0;
    CHECK(kPa > 6.0);
}

TEST_CASE("textbook S10: concentrated sulfuric acid on table salt gives off hydrogen chloride") {
    // NaCl + H2SO4 -> NaHSO4 + HCl, the old way to make the gas. 5.00 g NaCl is 85.6 mmol, and 10 mL of
    // acid hold twice as much H2SO4. It fizzes and fumes at once in the cold; 5 mmol, 6 % of it, in an
    // hour is asked for.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_position({}, true);
    bench.give(beaker, "nacl", 5.00);
    bench.give(beaker, "h2so4_conc", 10.0);
    beaker.set_stirring(0.5);
    bench.processes.advance(3600.0);
    CHECK(bench.processes.room().released_mol(real::index_of("HCl(g)")) > 5.0e-3);
}

TEST_CASE("textbook S11: vapour over strong hydrochloric acid at 20 C") {
    // Total pressure over 34 and 36 % acid: 7.24 and 14.5 kPa (Wikipedia, "Hydrochloric acid"). The
    // water in it is at most 2.34 kPa. Within 30 %.
    struct Row { double percent, kPa; };
    for (const Row &row : {Row{34.0, 7.24}, {36.0, 14.5}}) {
        const double acid = row.percent / 36.461 / (100.0 - row.percent) * 1000.0;
        const auto settled = molal::settle(ActivityModel::debye_huckel,
                                           {{"H+(aq)", acid}, {"Cl-(aq)", acid}}, 20.0);
        CAPTURE(row.percent);
        CHECK(settled.speciation.gas_pressure_kPa(real::index_of("HCl(g)")) +
                  2.339 * settled.speciation.water_activity() ==
              Approx(row.kPa).epsilon(0.30));
    }
}

TEST_CASE("textbook S12: hydrochloric acid boils down to 20 % from both sides") {
    // Whatever it starts as, boiling acid ends at the constant-boiling mixture: 20.2 % HCl at 108.6 C
    // (Wikipedia, "Hydrochloric acid"). It was used to standardize acids. 2.5 % and 3 C are allowed.
    struct Row { const char *reagent; double stop_g; };
    for (const Row &row : {Row{"hcl_conc", 100.0}, {"hcl_1m", 25.0}}) {
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
        beaker.set_position({}, true);
        bench.give(beaker, row.reagent, 200.0);
        beaker.place_on(&plate);
        plate.set(true, 1.0);
        double acid_g = 0.0, water_g = 0.0;
        for (int i = 0; i < 600; ++i) {
            bench.processes.advance(10.0);
            acid_g = mol(beaker, "H+(aq)") * 36.461;
            water_g = mol(beaker, "H2O(l)") * 18.015;
            if (acid_g + water_g < row.stop_g) {
                break;
            }
        }
        CAPTURE(row.reagent);
        CHECK(acid_g + water_g < row.stop_g);
        CHECK(std::abs(100.0 * acid_g / (acid_g + water_g) - 20.2) < 2.5);
        CHECK(std::abs(lab::celsius(beaker) - 108.6) < 3.0);
    }
}

namespace {

double released(Bench &bench, const char *gas) {
    return bench.processes.room().released_mol(real::index_of(gas));
}

} // namespace

TEST_CASE("textbook S13: concentrated sulfuric acid on other dry salts, by stoichiometry") {
    // Each gives one gas molecule and HSO4-. 5.00 g KCl (74.55 g/mol) 67.1 mmol, NH4Cl (53.49) 93.5,
    // NaHCO3 (84.01) 59.5. 10 mL of 98 % acid hold 0.18 mol, enough. 1 mL holds 1.83 g, 18.7 mmol, and
    // gives only its first H+ in the cold: 5.00 g NaCl then gives 18.7 mmol.
    struct Row { const char *salt; double acid_mL; const char *gas; double mmol; };
    for (const Row &row : {Row{"kcl", 10.0, "HCl(g)", 67.1}, {"nh4cl", 10.0, "HCl(g)", 93.5},
                           {"nahco3", 10.0, "CO2(g)", 59.5}, {"nacl", 1.0, "HCl(g)", 18.7}}) {
        CAPTURE(row.salt);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        bench.give(beaker, row.salt, 5.00);
        bench.give(beaker, "h2so4_conc", row.acid_mL);
        beaker.set_stirring(1.0);
        bench.processes.advance(3600.0);
        CHECK(1000.0 * released(bench, row.gas) == Approx(row.mmol).epsilon(0.03));
        CHECK(beaker.state().unsolved == 0);
    }
}

TEST_CASE("textbook S14: water on what is left of salt and sulfuric acid") {
    // 5.00 g NaCl and 10 mL of acid (0.187 mol) leave 0.0856 mol Na+, 0.187 mol sulfate and 0.288 mol H+
    // once 0.0856 mol HCl is gone. In 150 mL of water: H+ is (0.101 + x) mol, SO4-2 x. With K2 0.0102
    // (MINTEQ), some 0.08 at an ionic strength near 1.2 (Davies), x is 0.019 mol: 0.77 mol/kg
    // H+, with a coefficient of 0.75 pH 0.24, +-0.2.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    bench.give(beaker, "nacl", 5.00);
    bench.give(beaker, "h2so4_conc", 10.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    CHECK(1000.0 * released(bench, "HCl(g)") == Approx(85.6).epsilon(0.02));
    const auto before = bench.elements();
    bench.give(beaker, "water", 150.0);
    bench.processes.advance(600.0);
    CHECK(std::abs(beaker.speciation().pH() - 0.24) < 0.2);
    CHECK(bench.elements()[10] == Approx(before[10]).epsilon(1e-9)); // sodium, Element 11
    CHECK(beaker.state().unsolved == 0);
}

TEST_CASE("textbook S15: concentrated sulfuric acid drives HCl out of concentrated hydrochloric acid") {
    // The other usual way to make the gas (Wikipedia, "Hydrogen chloride"). 10 mL hold 0.116 mol HCl and
    // 7.5 g of water. With 36.6 g H2SO4 that is 83 % acid, which holds 0.03 % HCl under 1 atm (Coppadoro
    // 1909 in Seidell 1919, page 316): 0.4 mmol. Three quarters of it is asked for.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    bench.give(beaker, "hcl_conc", 10.0);
    bench.give(beaker, "h2so4_conc", 20.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(3600.0);
    CHECK(released(bench, "HCl(g)") > 0.75 * 0.116);
}

TEST_CASE("textbook S16: a little water does not stop sulfuric acid from driving HCl out of salt") {
    // 5.00 g NaCl, 85.6 mmol, wet with 0.5 mL and 5 mL of water, then 10 mL of acid with 18.3 g H2SO4:
    // 97 and 78.5 % acid. Under 1 atm of HCl, 77.5 % acid holds 0.11 % HCl at 17 C (Coppadoro 1909 in
    // Seidell 1919), 0.7 mmol here, so what dissolves must bubble off. That is 0.13 mol/kg of water.
    // With a(H+) a(Cl-) = 2.0e6 for 1 atm (from the vapour pressure of the acid) and a(Na+) a(Cl-) = 38
    // for solid NaCl, HCl over the solid stays above 1 atm until a(Na+) is in the hundreds. So it goes on
    // to the end. Half of it in an hour of stirring is asked for.
    for (const double water : {0.5, 5.0}) {
        CAPTURE(water);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        bench.give(beaker, "water", water);
        bench.give(beaker, "nacl", 5.00);
        bench.give(beaker, "h2so4_conc", 10.0);
        beaker.set_stirring(1.0);
        bench.processes.advance(3600.0);
        CHECK(1000.0 * released(bench, "HCl(g)") > 0.5 * 85.6);
    }
}

TEST_CASE("textbook S17: salt and concentrated sulfuric acid on the open bench is a Hazard") {
    // 5 g of salt can give 86 mmol HCl, 2.1 L. In the 2 m3 of air around the student that is 1000 ppm;
    // 50 ppm is immediately dangerous (NIOSH). 1 M acid on the same salt gives nothing to smell.
    for (const bool strong : {true, false}) {
        CAPTURE(strong);
        session::Bench bench;
        for (const char *item : {"goggles", "gloves", "lab_coat"}) {
            session::Bench::done(bench.lab.wear(item, true));
        }
        const int beaker = bench.with("beaker_250", {{"nacl", 5.0}});
        session::Bench::done(
            bench.lab.add_reagent(beaker, strong ? "h2so4_conc" : "h2so4_1m", strong ? 10.0 : 50.0));
        session::Bench::done(bench.lab.stir(beaker, 1.0));
        for (int i = 0; i < 600 && bench.lab.is_running(); ++i) {
            bench.wait(1.0);
        }
        CHECK(bench.lab.is_running() != strong);
        if (strong) {
            CHECK(bench.lab.incident_report().text("kind") == "toxic_gas");
        } else {
            CHECK(session::count(bench.lab.take_events(), "hazard_raised") == 0);
        }
    }
}

TEST_CASE("textbook S18: concentrated sulfuric acid attacks potassium iodide") {
    // It turns iodides into iodine at once, in the cold (Wikipedia, "Hydrogen iodide": the acid is unsuited
    // for acidifying iodides, as it oxidizes the iodide to elemental iodine). 5.00 g KI, 30.1 mmol; one
    // twentieth of it in ten minutes is asked for.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    bench.give(beaker, "ki", 5.00);
    bench.give(beaker, "h2so4_conc", 10.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(600.0);
    CHECK(1000.0 * (mol(beaker, "KI(s)") + mol(beaker, "I-(aq)")) < 0.95 * 30.1);
}

TEST_CASE("textbook S19: concentrated sulfuric acid on more dry salts, by stoichiometry") {
    // 5.00 g BaCl2.2H2O (244.26 g/mol) hold 40.9 mmol Cl, CaCl2 (110.98) 90.1, Na2CO3 (105.99) 47.2
    // mmol carbonate. Barium ends as 20.5 mmol of sulfate.
    struct Row { const char *salt; const char *gas; double mmol; };
    for (const Row &row : {Row{"bacl2_2h2o", "HCl(g)", 40.9}, {"cacl2", "HCl(g)", 90.1},
                           {"na2co3", "CO2(g)", 47.2}}) {
        CAPTURE(row.salt);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_250");
        beaker.set_position({}, true);
        bench.give(beaker, row.salt, 5.00);
        bench.give(beaker, "h2so4_conc", 10.0);
        beaker.set_stirring(1.0);
        bench.processes.advance(3600.0);
        CHECK(1000.0 * released(bench, row.gas) == Approx(row.mmol).epsilon(0.03));
        if (row.salt == std::string_view("bacl2_2h2o")) {
            CHECK(1000.0 * mol(beaker, "BaSO4(s)") == Approx(20.5).epsilon(0.02));
        }
        CHECK(beaker.state().unsolved == 0);
    }
}

TEST_CASE("textbook S20: diluted sulfuric acid keeps the HCl of salt in solution") {
    // 50 mL of water, 5.00 g NaCl, 10 mL of acid: 27 % acid with 4 % HCl. Even 44.6 % acid holds 15 %
    // HCl under 1 atm at 17 C (Coppadoro 1909 in Seidell 1919), so nothing bubbles off. In 10 minutes
    // less than 1 % of the 85.6 mmol may evaporate.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    bench.give(beaker, "water", 50.0);
    bench.give(beaker, "nacl", 5.00);
    bench.give(beaker, "h2so4_conc", 10.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(600.0);
    CHECK(1000.0 * released(bench, "HCl(g)") < 0.856);
}

TEST_CASE("textbook S21: the right way to dilute acid raises nothing") {
    // 5 x 5 mL into 500 mL with stirring: 0.467 mol with 59 mol of water each, 73 kJ/mol (NBS TN
    // 270-3), 34 kJ. 545 g at 3.9 J/(g K) take 2130 J/K, the glass some more: 14 to 16 K in all.
    session::Bench bench;
    for (const char *item : {"goggles", "gloves", "lab_coat"}) {
        session::Bench::done(bench.lab.wear(item, true));
    }
    const int beaker = bench.with("beaker_600", {{"water", 500.0}});
    session::Bench::done(bench.lab.stir(beaker, 1.0));
    for (int i = 0; i < 5; ++i) {
        session::Bench::done(bench.lab.add_reagent(beaker, "h2so4_conc", 5.0));
        bench.wait(10.0);
    }
    CHECK(bench.lab.is_running());
    CHECK(session::count(bench.lab.take_events(), "hazard_raised") == 0);
    CHECK(bench.celsius(beaker) > 38.0);
    CHECK(bench.celsius(beaker) < 41.5);
}

namespace {

// The student is fully dressed and puts water into 40 mL of concentrated acid, one way or another.
enum class Way { beaker, pipette, burette, dilute_acid };

Record water_into_acid(Way way, List &events) {
    session::Bench bench;
    for (const char *item : {"goggles", "gloves", "lab_coat"}) {
        session::Bench::done(bench.lab.wear(item, true));
    }
    const int acid = bench.with("beaker_250", {{"h2so4_conc", 40.0}});
    session::Bench::done(bench.lab.stir(acid, 1.0));
    if (way == Way::burette) {
        const int burette = bench.with("burette_50", {{"water", 45.0}});
        session::Bench::done(bench.lab.set_flow(burette, acid, 2.0));
    } else {
        const int water = bench.with("beaker_250", {{"water", 100.0}});
        if (way == Way::dilute_acid) {
            session::Bench::done(bench.lab.add_reagent(water, "h2so4_conc", 2.0));
            bench.wait(5.0);
        }
        if (way == Way::pipette) {
            const int pipette = bench.place("pipette_25");
            session::Bench::done(bench.lab.draw_up(pipette, water, 25.0));
            session::Bench::done(bench.lab.dispense(pipette, acid, 25.0));
        } else {
            session::Bench::done(bench.lab.pour(water, acid, 30.0));
        }
    }
    for (int i = 0; i < 120 && bench.lab.is_running(); ++i) {
        bench.wait(0.5);
    }
    CHECK_FALSE(bench.lab.is_running());
    events = bench.lab.take_events();
    return bench.lab.incident_report();
}

} // namespace

TEST_CASE("textbook S22: however the water gets into the acid, the Incident Report says so") {
    // The rule every student has to learn is acid into water, never water into acid (Wikipedia,
    // "Sulfuric acid"). "Add one Reagent slowly with stirring" is no answer to someone who ran water
    // into the acid from a burette while stirring.
    for (const Way way : {Way::beaker, Way::pipette, Way::burette, Way::dilute_acid}) {
        CAPTURE(static_cast<int>(way));
        List events;
        CHECK(water_into_acid(way, events).text("title") == "Water was added to concentrated acid");
    }
}

TEST_CASE("textbook S23: no text for the student has a gap in it") {
    List events;
    const Record report = water_into_acid(Way::beaker, events);
    for (const Value &event : events) {
        const std::string text = std::get<Record>(event.is).text("text");
        CAPTURE(text);
        CHECK(text.find('?') == std::string::npos);
        CHECK(text.find('{') == std::string::npos);
    }
    for (const char *field : {"title", "what_happened", "why", "correct_practice"}) {
        CHECK(report.text(field).find('?') == std::string::npos);
        CHECK(report.text(field).find('{') == std::string::npos);
    }
}

TEST_CASE("textbook S24: a stopper on a flask that makes gas or steam") {
    // 10 g NaCl give 171 mmol HCl, 4.2 L in a 250 mL flask: more than 10 atm. And 40 mL of water with
    // 40 mL of acid boil by themselves (20 mL and 10 mL do, C15).
    for (const bool salt : {true, false}) {
        CAPTURE(salt);
        session::Bench bench;
        for (const char *item : {"goggles", "gloves", "lab_coat"}) {
            session::Bench::done(bench.lab.wear(item, true));
        }
        const int flask = salt ? bench.with("flask_250", {{"nacl", 10.0}, {"h2so4_conc", 10.0}})
                               : bench.with("flask_250", {{"water", 40.0}, {"h2so4_conc", 40.0}});
        session::Bench::done(bench.lab.set_stopper(flask, true));
        session::Bench::done(bench.lab.stir(flask, 1.0));
        for (int i = 0; i < 900 && bench.lab.is_running(); ++i) {
            bench.wait(1.0);
        }
        CHECK_FALSE(bench.lab.is_running());
        CHECK(bench.lab.incident_report().text("kind") == "thermal_runaway");
    }
}

TEST_CASE("textbook S25: dry lye and concentrated acid, in the proportion of the first proton") {
    // 5.00 g NaOH, 125 mmol, and 5 mL of acid, 93.5 mmol: 187 mmol H+, so 62 mmol are left over. Every
    // step has to be solved, and no sodium may be lost.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    bench.give(beaker, "naoh_solid", 5.00);
    bench.give(beaker, "h2so4_conc", 5.0);
    beaker.set_stirring(1.0);
    const auto before = bench.elements();
    int unsolved = 0;
    for (int i = 0; i < 600; ++i) {
        bench.processes.advance(0.1);
        unsolved = std::max(unsolved, static_cast<int>(beaker.state().unsolved));
    }
    CHECK(unsolved == 0);
    CHECK(bench.elements()[10] == Approx(before[10]).epsilon(1e-9));
}

TEST_CASE("textbook S26: a slow computer gets the same chemistry") {
    // Time given in frames with hardly any time for the work must lead to the same temperature.
    double celsius[2];
    for (const bool slow : {false, true}) {
        session::Bench bench;
        const int beaker = bench.with("beaker_250", {{"water", 100.0}, {"h2so4_conc", 5.0}});
        for (int i = 0; i < 100000 && bench.lab.clock() < 59.95; ++i) {
            if (slow) {
                bench.lab.advance(0.1, 0.0);
            } else {
                bench.lab.advance(0.1);
            }
        }
        CHECK(bench.lab.clock() == Approx(60.0).epsilon(0.002));
        celsius[slow] = bench.celsius(beaker);
    }
    CHECK(celsius[1] == Approx(celsius[0]).epsilon(1e-4));
}

TEST_CASE("textbook S27: only water in the acid is called water in the acid") {
    // 40 mL of concentrated acid and a student without gloves, who then adds something that is not water
    // and does not get warm in the library: hexane, and ethanol (an accepted limit). And 100 mL of water
    // on 0.8 mL of acid left in the beaker: 0.8 x 1.84 x 0.96 / 98.1 = 14 mmol x 74 kJ/mol = 1.1 kJ
    // warm 420 J/K by 3 K. A splash may be reported, but nobody may read that water was added when it
    // was not, or that it boiled at once at 25 to 28 C.
    struct Row { const char *reagent; double added_mL, acid_mL; };
    for (const Row &row : {Row{"hexane", 15.0, 40.0}, {"ethanol", 15.0, 40.0}, {"water", 100.0, 0.8}}) {
        CAPTURE(std::string(row.reagent));
        session::Bench bench;
        session::Bench::done(bench.lab.wear("goggles", true));
        session::Bench::done(bench.lab.wear("lab_coat", true));
        const int acid = bench.place("beaker_250");
        session::Bench::done(bench.lab.set_position(acid, {}, true));
        session::Bench::done(bench.lab.add_reagent(acid, "h2so4_conc", row.acid_mL));
        session::Bench::done(bench.lab.add_reagent(acid, row.reagent, row.added_mL));
        double hottest = 0.0;
        for (int i = 0; i < 20; ++i) {
            bench.wait(0.5);
            hottest = std::max(hottest, bench.celsius(acid));
        }
        CHECK(hottest < 35.0);
        if (!bench.lab.is_running()) {
            const Record report = bench.lab.incident_report();
            if (std::string(row.reagent) != "water") {
                CHECK(report.text("title") != "Water was added to concentrated acid");
            }
            CHECK(report.text("what_happened").find("boiled") == std::string::npos);
        }
    }
}

TEST_CASE("textbook S28: the Incident Report gives the temperature it started from") {
    // Too little water for the acid. Everything was at 25 C.
    for (const double acid_mL : {15.0, 20.0, 30.0}) {
        CAPTURE(acid_mL);
        session::Bench bench;
        for (const char *item : {"goggles", "gloves", "lab_coat"}) {
            session::Bench::done(bench.lab.wear(item, true));
        }
        const int beaker = bench.with("beaker_250", {{"water", 20.0}});
        session::Bench::done(bench.lab.stir(beaker, 1.0));
        session::Bench::done(bench.lab.add_reagent(beaker, "h2so4_conc", acid_mL));
        for (int i = 0; i < 60 && bench.lab.is_running(); ++i) {
            bench.wait(0.5);
        }
        REQUIRE_FALSE(bench.lab.is_running());
        const std::string text = bench.lab.incident_report().text("what_happened");
        CAPTURE(text);
        const std::size_t from = text.find("from ");
        REQUIRE(from != std::string::npos);
        CHECK(std::abs(std::stod(text.substr(from + 5)) - 25.0) < 3.0);
    }
}

namespace {

// How often a value turns round after going more than `least` one way.
struct Turns {
    double least;
    double low = 1e9, high = -1e9;
    int way = 0, number = 0;

    void add(double value) {
        low = std::min(low, value);
        high = std::max(high, value);
        if (way <= 0 && value - low > least) {
            number += way < 0;
            way = 1;
            high = value;
        } else if (way >= 0 && high - value > least) {
            number += way > 0;
            way = -1;
            low = value;
        }
        if (way > 0) {
            low = high;
        } else if (way < 0) {
            high = low;
        }
    }
};

} // namespace

TEST_CASE("textbook S29: a salt in too little water does not heat and cool by turns") {
    // Nothing is added or heated, so each Reaction goes one way (second law): the salt warms the water
    // or cools it, the hydrate forms, and then the beaker goes back to 25 C. Three turns of more than
    // 2 K after the first 5 s are more than that needs.
    struct Row { const char *salt; double grams, water_mL; };
    for (const Row &row : {Row{"na2so4", 10.0, 20.0}, {"na2so4", 8.4, 3.3}, {"na2co3", 5.0, 2.5},
                           {"cacl2", 5.0, 3.0}, {"kcl", 10.0, 10.0}, {"mgso4_7h2o", 5.0, 2.0}}) {
        CAPTURE(std::string(row.salt));
        CAPTURE(row.water_mL);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        beaker.set_stirring(1.0);
        bench.give(beaker, "water", row.water_mL);
        bench.give(beaker, row.salt, row.grams);
        bench.processes.advance(5.0);
        Turns turns{2.0};
        double step = 0.0, before = lab::celsius(beaker);
        for (int i = 0; i < 3000; ++i) {
            bench.processes.advance(0.1);
            const double now = lab::celsius(beaker);
            turns.add(now);
            step = std::max(step, std::abs(now - before));
            before = now;
        }
        CAPTURE(step);
        CHECK(turns.number <= 3);
    }
}

TEST_CASE("textbook S30: chalk in a salt solution has one pH at a time") {
    // Chalk dissolves slowly and the pH goes to its end. It may overshoot, but not turn round again and
    // again by more than 0.5 while nobody touches the beaker.
    for (const char *salt : {"agno3_0_1m", "bacl2_0_1m", "pbno3_0_1m", "na2so4_0_1m"}) {
        CAPTURE(std::string(salt));
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        beaker.set_stirring(1.0);
        bench.give(beaker, salt, 20.0);
        bench.give(beaker, "caco3", 1.0);
        bench.processes.advance(5.0);
        Turns turns{0.5};
        for (int i = 0; i < 3000; ++i) {
            bench.processes.advance(0.1);
            turns.add(beaker.speciation().pH());
        }
        CHECK(turns.number <= 3);
    }
}

TEST_CASE("textbook S31: work done the right way with sulfuric acid raises no Hazard") {
    session::Bench bench;
    Lab &lab = bench.lab;
    for (const char *item : {"goggles", "gloves", "lab_coat"}) {
        session::Bench::done(lab.wear(item, true));
    }
    SUBCASE("glass that held the acid is emptied and rinsed twice") {
        for (const char *glass : {"beaker_100", "flask_250", "cylinder_100"}) {
            const int id = bench.with(glass, {{"h2so4_conc", 30.0}});
            session::Bench::done(lab.pour(id, 0, 40.0));
            for (int i = 0; i < 2; ++i) {
                bench.wait(2.0);
                session::Bench::done(lab.add_reagent(id, "water", 30.0));
                bench.wait(2.0);
                session::Bench::done(lab.pour(id, 0, 40.0));
            }
        }
    }
    SUBCASE("lye is titrated with 1 M acid from a burette") {
        const int flask = bench.with("flask_250", {{"naoh_1m", 25.0}, {"methyl_orange", 0.2}});
        const int burette = bench.with("burette_50", {{"h2so4_1m", 40.0}});
        session::Bench::done(lab.stir(flask, 1.0));
        session::Bench::done(lab.set_flow(burette, flask, 0.5));
        bench.wait(24.0);
        session::Bench::done(lab.set_flow(burette, 0, 0.0));
        for (int i = 0; i < 10; ++i) {
            session::Bench::done(lab.release_drop(burette, flask));
            bench.wait(1.0);
        }
        // 12.5 mL neutralize the lye; 12.5 with the drops: near the end point, not corrosive.
        CHECK(bench.celsius(flask) < 40.0);
    }
    SUBCASE("acid in five portions into ten times as much water, then more water") {
        const int beaker = bench.with("beaker_600", {{"water", 300.0}});
        const int acid = bench.with("beaker_100", {{"h2so4_conc", 35.0}});
        session::Bench::done(lab.stir(beaker, 1.0));
        for (int i = 0; i < 5; ++i) {
            session::Bench::done(lab.pour(acid, beaker, 6.0));
            bench.wait(10.0);
        }
        session::Bench::done(lab.add_reagent(beaker, "water", 100.0));
        bench.wait(5.0);
        // 30 mL x 1.84 x 0.96 / 98.1 = 0.54 mol x 71 kJ/mol = 38 kJ over some 1.4 kJ/K: 27 K.
        CHECK(bench.celsius(beaker) < 60.0);
    }
    bench.wait(5.0);
    CHECK(lab.is_running());
    CHECK(session::count(lab.take_events(), "hazard_raised") == 0);
}

TEST_CASE("textbook S32: water that reaches the acid by a detour is still named") {
    // 40 mL of acid. Through a funnel with a paper, and as 1 M lye, which is mostly water.
    for (const bool funnel : {true, false}) {
        CAPTURE(funnel);
        session::Bench bench;
        Lab &lab = bench.lab;
        for (const char *item : {"goggles", "gloves", "lab_coat"}) {
            session::Bench::done(lab.wear(item, true));
        }
        const int acid = bench.with("flask_250", {{"h2so4_conc", 40.0}});
        session::Bench::done(lab.stir(acid, 1.0));
        if (funnel) {
            const int above = bench.place("filter_funnel");
            session::Bench::done(lab.fit_filter_paper(bench.place("filter_paper"), above));
            session::Bench::done(lab.set_drain(above, acid));
            const int water = bench.with("beaker_100", {{"water", 60.0}});
            session::Bench::done(lab.pour(water, above, 20.0));
        } else {
            session::Bench::done(lab.add_reagent(acid, "naoh_1m", 15.0));
        }
        for (int i = 0; i < 400 && lab.is_running(); ++i) {
            bench.wait(0.5);
        }
        CHECK_FALSE(lab.is_running());
        CHECK(lab.incident_report().text("title") == "Water was added to concentrated acid");
    }
}

namespace {

// Dried on the hot plate in the fume hood, from 100 C on.
void check_dries_evenly(const char *solution, double mL, const char *solid, double grams) {
    CAPTURE(std::string(solution));
    CAPTURE(std::string(solid));
    CAPTURE(mL);
    Bench bench;
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_position({}, true);
    beaker.set_stirring(0.3);
    bench.give(beaker, solution, mL);
    bench.give(beaker, solid, grams);
    beaker.place_on(&plate);
    plate.set(true, 0.6);
    double last = lab::celsius(beaker), jump = 0.0;
    Turns turns{5.0};
    for (int i = 0; i < 18000; ++i) {
        bench.processes.advance(0.1);
        const double now = lab::celsius(beaker);
        if (last > 100.0) {
            jump = std::max(jump, std::abs(now - last));
            turns.add(now);
        }
        last = now;
    }
    CHECK(last > 150.0); // it did get dry
    CHECK(jump < 5.0);
    CHECK(turns.number == 0);
    CHECK(beaker.state().unsolved == 0);
}

} // namespace

TEST_CASE("textbook S33: copper sulfate in hydrochloric acid dries without heating and cooling by turns") {
    // The plate heats evenly and vapour leaves evenly, so once the water boils the temperature can only
    // climb, or dip once while the last HCl goes. Nothing is added that could take or give heat of a
    // sudden: 4 g of residue with some 4 J/K would have to gain or lose 400 J in 0.1 s to change by
    // 100 K, 4 kW, more than any laboratory hot plate gives. 5 K is allowed.
    check_dries_evenly("hcl_1m", 15.0, "cuso4_5h2o", 3.0);
    check_dries_evenly("hcl_1m", 40.0, "cuso4_5h2o", 4.0);
}

TEST_CASE("textbook S34: Epsom salt from magnesium and sulfuric acid, boiled down") {
    // The usual school preparation: 15 or 40 mL of 1 M acid with a little too little magnesium,
    // 8.2 and 21 mmol, then the water is boiled off. As S33: no turns, and every step has an answer.
    check_dries_evenly("h2so4_1m", 15.0, "mg_ribbon", 0.20);
    check_dries_evenly("h2so4_1m", 40.0, "mg_ribbon", 0.52);
}

TEST_CASE("textbook S35: plenty of water into concentrated acid is still water into acid") {
    // The mistake every safety text names first. Somebody without gloves tips 60, 150 or 200 mL of water into
    // 10 or 20 mL of concentrated acid. The first water meets undiluted acid whatever follows:
    // 20 mL x 1.84 x 0.96 / 98.1 = 0.36 mol x 74 kJ/mol = 27 kJ, enough to bring the first 80 mL to
    // the boil. The student must read what the mistake was, not only that hot liquid splashed.
    struct Row { double acid_mL, water_mL; };
    for (const Row &row : {Row{10.0, 60.0}, {20.0, 150.0}, {20.0, 200.0}}) {
        CAPTURE(row.acid_mL);
        CAPTURE(row.water_mL);
        session::Bench bench;
        session::Bench::done(bench.lab.wear("goggles", true));
        session::Bench::done(bench.lab.wear("lab_coat", true));
        const int acid = bench.with("beaker_250", {{"h2so4_conc", row.acid_mL}});
        session::Bench::done(bench.lab.add_reagent(acid, "water", row.water_mL));
        bench.wait(5.0);
        CHECK_FALSE(bench.lab.is_running());
        if (!bench.lab.is_running()) {
            CHECK(bench.lab.incident_report().text("title") ==
                  "Water was added to concentrated acid");
        }
    }
}

TEST_CASE("textbook S36: acid that was boiled down is concentrated acid, and water in it is named") {
    // 60 mL of 1 M acid hold 60 mmol, 5.9 g. Sulfuric acid that boils at 185 C is 77 % [ICT vol. 3
    // p. 303: 80 % boils at 202 C, 70 % at 165 C], so 1.8 g of water is left: less than the acid by volume.
    session::Bench bench;
    Lab &lab = bench.lab;
    session::Bench::done(lab.wear("goggles", true));
    session::Bench::done(lab.wear("lab_coat", true));
    const int beaker = bench.with("beaker_100", {{"h2so4_1m", 60.0}});
    session::Bench::done(lab.set_position(beaker, {}, true));
    const int plate = bench.place("hot_plate");
    session::Bench::done(lab.place_on(beaker, plate));
    session::Bench::done(lab.set_heat(plate, true, 1.0));
    for (int i = 0; i < 4000 && bench.celsius(beaker) < 185.0; ++i) {
        bench.wait(1.0);
    }
    CHECK(bench.mol(beaker, "H2O(l)") * 18.015 == Approx(1.8).epsilon(0.25));
    session::Bench::done(lab.set_heat(plate, false, 0.0));
    for (int i = 0; i < 2500 && bench.celsius(beaker) > 35.0; ++i) {
        bench.wait(1.0);
    }
    REQUIRE(lab.is_running());
    session::Bench::done(lab.add_reagent(beaker, "water", 4.0));
    bench.wait(5.0);
    REQUIRE_FALSE(lab.is_running());
    const Record report = lab.incident_report();
    CHECK(report.text("title") == "Water was added to concentrated acid");
    CHECK(report.text("what_happened").find("boiled") == std::string::npos); // it stays below 100 C
}
