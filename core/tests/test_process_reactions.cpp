// Slow steps: solids that form and dissolve, metals in acids and salts, burning.

#include "doctest.h"
#include "lab_bench.h"

#include <cmath>
#include <string>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::celsius;
using lab::mol;

namespace {

// Seconds until less than this much of a Substance is left; 1e9 when it never is.
double seconds_until_below(Bench &bench, ActiveContainer &active, const char *substance,
                           double limit_mol, double longest_s) {
    for (double t = 0.0; t < longest_s; t += 0.5) {
        if (mol(active, substance) < limit_mol) {
            return t;
        }
        bench.processes.advance(0.5);
    }
    return 1e9;
}

double hydrogen_mol(Bench &bench, ActiveContainer &active) {
    return mol(active, "H2(g)") + mol(active, "H2(aq)") +
           bench.processes.room().released_mol(real::index_of("H2(g)"));
}

} // namespace

TEST_CASE("a precipitate takes seconds to form and ends exactly at the solver's answer") {
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    beaker.set_stopper(true); // no evaporation, no carbon dioxide
    beaker.set_stopper(false);
    bench.give(beaker, "bacl2_0_1m", 25.0);
    bench.give(beaker, "na2so4_0_1m", 20.0);
    bench.processes.advance(1.0);
    const double early = mol(beaker, "BaSO4(s)");
    CHECK(early > 0.0002);
    CHECK(early < 0.0015);
    bench.processes.advance(60.0);

    // The solver starts over from what is there now. Nothing may change.
    Contents check = beaker.container().contents;
    Speciation speciation(bench.processes.solver());
    REQUIRE(bench.processes.solver().equilibrate_isothermal(check, speciation) ==
            SolveResult::solved);
    CHECK(mol(beaker, "BaSO4(s)") ==
          Approx(check.amount(real::index_of("BaSO4(s)"))).epsilon(1e-8));
    CHECK(beaker.speciation().log10_saturation(real::index_of("BaSO4(s)")) ==
          Approx(0.0).epsilon(1e-3));
    // 0.00200 mol of sulfate, and hardly any stays dissolved beside 0.5 mmol of barium.
    CHECK(mol(beaker, "BaSO4(s)") == Approx(0.00200).epsilon(1e-3));
}

TEST_CASE("stirring, warmth and fine grains speed up dissolving") {
    const auto time_for = [](const char *reagent, const char *solid, double grams, double stirring,
                             double temperature_C) {
        Bench bench({.temperature_K = zero_celsius_K + temperature_C});
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "water", 200.0, temperature_C);
        bench.give(beaker, reagent, grams, temperature_C);
        beaker.set_stirring(stirring);
        return seconds_until_below(bench, beaker, solid, 1e-6, 7200.0);
    };
    const double still = time_for("nacl", "NaCl(s)", 5.0, 0.0, 25.0);
    const double stirred = time_for("nacl", "NaCl(s)", 5.0, 1.0, 25.0);
    const double warm = time_for("nacl", "NaCl(s)", 5.0, 0.0, 60.0);
    CAPTURE(still);
    CHECK(stirred < 0.5 * still);
    CHECK(warm < 0.8 * still);
    // Pellets of 5 mm take much longer than crystals of 0.4 mm of a solid less soluble.
    CHECK(time_for("naoh_solid", "NaOH(s)", 2.0, 1.0, 25.0) > 2.0 * stirred);

    // Fine grains: the same sodium chloride with a fifth of the grain size.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "water", 200.0);
    bench.give(beaker, "nacl", 5.0);
    const SubstanceIndex salt = real::index_of("NaCl(s)");
    beaker.touch().contents.surfaces_m2()[salt - real::database().slots(Phase::settled).first] *= 5;
    CHECK(seconds_until_below(bench, beaker, "NaCl(s)", 1e-6, 7200.0) < 0.5 * still);
}

TEST_CASE("carbonate fizzes in acid until one of them is used up") {
    // CaCO3 + 2 H+ -> Ca+2 + H2O + CO2. 1.0009 g is 0.01000 mol; 50 mL of 1 M acid could take
    // 0.025 mol. Released as gas: 0.01000 mol less what stays dissolved. At 25 C and 1 atm of
    // CO2 water holds 0.034 mol/kg, so at most 0.0017 mol stays, and in time it escapes.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "hcl_1m", 50.0);
    bench.give(beaker, "caco3", 1.0009);
    beaker.set_stirring(0.5);
    bench.processes.advance(2.0);
    CHECK(beaker.state().bubbling_mol_per_s > 1e-4);
    bench.processes.advance(118.0);
    CHECK(mol(beaker, "CaCO3(s)") == 0.0);
    const double released = bench.processes.room().released_mol(real::index_of("CO2(g)"));
    CHECK(released + mol(beaker, "CO2(g)") > 0.0100 - 0.0017 - 1e-4);
    CHECK(released < 0.0100 + 1e-5);
    // Too little acid: 0.005 mol of H+ takes 0.0025 mol of carbonate.
    ActiveContainer &second = bench.add("beaker_250");
    bench.give(second, "hcl_1m", 5.0);
    bench.give(second, "water", 45.0);
    bench.give(second, "caco3", 1.0009);
    second.set_stirring(0.5);
    bench.processes.advance(600.0);
    CHECK(mol(second, "CaCO3(s)") == Approx(0.0075).epsilon(0.05));
    CHECK(second.speciation().pH() > 5.5);
}

TEST_CASE("zinc displaces copper from copper sulfate") {
    // Zn + Cu+2 -> Zn+2 + Cu. 100 mL of 0.1 M: 0.0100 mol of Cu+2, and 2 g of zinc is
    // 0.0306 mol.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    bench.give(beaker, "cuso4_0_1m", 100.0);
    bench.give(beaker, "zn_granules", 2.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(60.0);
    // Granules of 3 mm have 6 / 0.3 cm * 2 g / 7.136 g/cm3 = 5.6 cm2. Copper reaches them at
    // D / film = 1e-9 / 3e-5 = 3.3e-5 m/s, so 100 mL lose 1.87e-4 of it each second. In a
    // minute that is 0.0100 * (1 - exp(-0.0112)) = 1.12e-4 mol.
    CHECK(mol(beaker, "Cu(s)") == Approx(1.12e-4).epsilon(0.02));
    beaker.set_stopper(true); // it would dry up otherwise
    bench.processes.advance(24.0 * 3600.0);
    CHECK(mol(beaker, "Cu(s)") == Approx(0.0100).epsilon(1e-4));
    // The acid in the stock, 0.2 mmol, takes a little zinc as well.
    CHECK(mol(beaker, "Zn(s)") == Approx(2.0 / 65.38 - 0.0100).epsilon(0.02));
    CHECK(mol(beaker, "Cu+2(aq)") < 1e-7);

    // As dust it reacts at once. Heat: -153.89 - 64.77 = -218.66 kJ/mol (NBS), 2187 J, over
    // 415 J/K of solution and 49 J/K of glass: 4.7 K less what is lost.
    ActiveContainer &hot = bench.add("beaker_250");
    bench.give(hot, "cuso4_0_1m", 100.0);
    bench.give(hot, "zn_granules", 2.0);
    const SubstanceIndex zinc = real::index_of("Zn(s)");
    hot.touch().contents.surfaces_m2()[zinc - real::database().slots(Phase::settled).first] *= 300;
    hot.set_stirring(1.0);
    bench.processes.advance(120.0);
    CHECK(celsius(hot) - 25.0 == Approx(4.6).epsilon(0.05));
}

TEST_CASE("the potentials decide which metal reacts") {
    const auto left_after = [](const char *solution, const char *reagent, const char *metal) {
        Bench bench;
        ActiveContainer &tube = bench.add("beaker_100");
        bench.give(tube, solution, 50.0);
        bench.give(tube, reagent, 0.5);
        tube.set_stirring(0.5);
        const double before = mol(tube, metal);
        bench.processes.advance(1200.0);
        return mol(tube, metal) / before;
    };
    CHECK(left_after("hcl_1m", "cu_wire", "Cu(s)") == 1.0);
    CHECK(left_after("hcl_conc", "cu_wire", "Cu(s)") == 1.0);
    CHECK(left_after("na2so4_0_1m", "zn_granules", "Zn(s)") > 0.9999);
    CHECK(left_after("agno3_0_1m", "cu_wire", "Cu(s)") < 0.99); // 2 Ag+ + Cu -> 2 Ag + Cu+2
    CHECK(left_after("hcl_1m", "fe_filings", "Fe(s)") < 0.9);
    CHECK(left_after("cuso4_0_1m", "fe_filings", "Fe(s)") < 0.9);
    CHECK(left_after("water", "mg_ribbon", "Mg(s)") > 0.99);
    CHECK(left_after("pbno3_0_1m", "cu_wire", "Cu(s)") == 1.0); // Pb is less noble than Cu
}

TEST_CASE("aluminum waits until acid has removed its oxide skin") {
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "hcl_1m", 50.0);
    bench.give(beaker, "al_foil", 0.1);
    const double all = mol(beaker, "Al(s)");
    bench.processes.advance(100.0); // 120 s in 1 M acid, says the data
    CHECK(mol(beaker, "Al(s)") == all);
    bench.processes.advance(120.0);
    const double some = mol(beaker, "Al(s)");
    CHECK(some < all);
    bench.processes.advance(3000.0);
    // 2 Al + 6 H+ -> 3 H2
    CHECK(mol(beaker, "Al(s)") == 0.0);
    CHECK(hydrogen_mol(bench, beaker) == Approx(1.5 * all).epsilon(0.001));

    // Without acid, not even copper ions get through.
    ActiveContainer &second = bench.add("beaker_100");
    bench.give(second, "cuso4_0_1m", 50.0);
    bench.give(second, "al_foil", 0.1);
    bench.processes.advance(600.0);
    CHECK(mol(second, "Al(s)") == Approx(all).epsilon(1e-9));
}

TEST_CASE("magnesium dissolves within about a minute in 1 M acid, slower in weaker acid") {
    const auto time_for = [](double acid_mL, double temperature_C) {
        Bench bench({.temperature_K = zero_celsius_K + temperature_C});
        ActiveContainer &beaker = bench.add("beaker_250");
        bench.give(beaker, "hcl_1m", acid_mL, temperature_C);
        if (acid_mL < 100.0) {
            bench.give(beaker, "water", 100.0 - acid_mL, temperature_C);
        }
        bench.give(beaker, "mg_ribbon", 0.04, temperature_C);
        return seconds_until_below(bench, beaker, "Mg(s)", 1e-9, 3600.0);
    };
    // Each face recedes at k c Vm = 9.3e-5 m/s * 1000 mol/m3 * 24.305 / 1.737e6 m3/mol =
    // 1.30e-6 m/s, so 75 um last 58 s. The acid gets weaker by 3 % meanwhile, and the heat,
    // 0.77 kJ, makes it 1.6 K warmer, which is worth +4 %.
    const double strong = time_for(100.0, 25.0);
    CHECK(strong == Approx(58.0).epsilon(0.05));
    CHECK(time_for(50.0, 25.0) > 1.8 * strong);
    CHECK(time_for(100.0, 50.0) < 0.7 * strong);
}

TEST_CASE("magnesium ribbon burns in air") {
    Bench bench;
    ActiveContainer &boat = bench.add("beaker_100");
    bench.give(boat, "mg_ribbon", 0.0740); // 10 cm at 7.4 mg per cm, and 1 cm burns in a second
    CHECK(boat.state().burning == nullptr);
    CHECK(boat.apply_flame() == Ignition::burning);
    bench.processes.advance(5.0);
    REQUIRE(boat.state().burning != nullptr);
    // 0.0074 g/s / 24.305 g/mol * 601.7 kJ/mol = 183 W
    CHECK(boat.state().burning_W == Approx(183.0).epsilon(0.01));
    bench.processes.advance(6.0);
    CHECK(boat.state().burning == nullptr);
    CHECK(mol(boat, "Mg(s)") == 0.0);
    // 18 % stays as oxide in the ash.
    CHECK(mol(boat, "MgO(s)") == Approx(0.18 * 0.0740 / 24.305).epsilon(0.001));
    // Copper does not burn, and nothing burns under water.
    ActiveContainer &second = bench.add("beaker_100");
    bench.give(second, "cu_wire", 1.0);
    CHECK(second.apply_flame() == Ignition::nothing);
    bench.give(second, "mg_ribbon", 0.1);
    bench.give(second, "water", 50.0);
    CHECK(second.apply_flame() == Ignition::nothing);
}

TEST_CASE("ethanol burns when it is warm enough, and a stopper puts it out") {
    Bench cold({.temperature_K = zero_celsius_K + 5.0}); // flash point 12.8 C
    ActiveContainer &chilled = cold.add("beaker_100");
    cold.give(chilled, "ethanol", 20.0, 5.0);
    CHECK(chilled.apply_flame() == Ignition::nothing);

    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_100");
    bench.give(beaker, "ethanol", 20.0);
    REQUIRE(beaker.apply_flame() == Ignition::burning);
    const double before = beaker.container().contents.volume_mL(Phase::aqueous);
    const double height = beaker.container().surface_height_m();
    bench.processes.advance(60.0);
    // The level falls by 0.2 cm in a minute.
    CHECK(height - beaker.container().surface_height_m() == Approx(0.002).epsilon(0.05));
    CHECK(beaker.container().contents.volume_mL(Phase::aqueous) < before);
    CHECK(bench.processes.room().released_mol(real::index_of("CO2(g)")) > 0.05);
    beaker.set_stopper(true);
    CHECK(beaker.state().burning == nullptr);
    beaker.set_stopper(false);
    bench.processes.advance(5.0);
    CHECK(beaker.state().burning == nullptr);
}

TEST_CASE("salts in little water come to one temperature and stay with it") {
    // Nothing is heated or added, so what forms goes on forming and what dissolves goes on dissolving:
    // the temperature may rise and fall once each, not by turns. And what lies there in the end is what
    // the solver finds at the temperature that it led to.
    struct Row { const char *salt; double g, water_mL; };
    for (const Row &row : {Row{"na2so4", 10.0, 20.0}, {"na2so4", 20.0, 50.0}, {"na2so4", 5.0, 2.0},
                           {"na2co3", 10.0, 15.0}, {"na2co3", 5.0, 2.5}, {"cacl2", 8.0, 10.0},
                           {"naoh_solid", 12.0, 10.0}, {"mgso4_7h2o", 20.0, 10.0}}) {
        CAPTURE(std::string(row.salt));
        CAPTURE(row.g);
        Bench bench;
        ActiveContainer &beaker = bench.add("beaker_100");
        beaker.set_stirring(1.0);
        bench.give(beaker, "water", row.water_mL);
        bench.give(beaker, row.salt, row.g);
        const auto before = bench.elements();
        double low = celsius(beaker), high = low, last = low, jump = 0.0;
        int way = 0, turns = 0;
        for (int i = 0; i < 9000; ++i) {
            bench.processes.advance(0.1);
            const double now = celsius(beaker);
            jump = i > 100 ? std::max(jump, std::abs(now - last)) : 0.0;
            last = now;
            low = std::min(low, now);
            high = std::max(high, now);
            if (way != 1 && now - low > 0.3) {
                turns += way != 0;
                way = 1;
                high = now;
            } else if (way != -1 && high - now > 0.3) {
                turns += way != 0;
                way = -1;
                low = now;
            }
            if (way == 1) {
                low = high;
            } else if (way == -1) {
                high = low;
            }
        }
        CHECK(turns <= 2);
        CHECK(jump < 0.3);
        CHECK(beaker.state().unsolved == 0);
        CHECK(bench.elements()[10] == Approx(before[10]).epsilon(1e-9)); // sodium
        // Two hydrates lie side by side as long as the heat that one gives the other holds the
        // temperature between them. When it has cooled down only one is left.
        beaker.set_stopper(true);
        bench.processes.advance(4.0 * 3600.0);
        Contents settled = beaker.container().contents;
        Speciation speciation(bench.processes.solver());
        REQUIRE(bench.processes.solver().equilibrate_isothermal(settled, speciation) ==
                SolveResult::solved);
        // All the salt is some 0.03 to 0.3 mol. While the beaker still cools it is a little behind,
        // by less than 5 mmol of the up to 3 mol of water.
        const auto now = beaker.container().contents.amounts();
        for (std::size_t i = 0; i < now.size(); ++i) {
            CAPTURE(real::database().substance(static_cast<SubstanceIndex>(i)).id);
            CHECK(std::abs(settled.amounts()[i] - now[i]) < 0.005);
        }
    }
}

TEST_CASE("Glauber's salt forms in the cold and melts at one temperature") {
    // Na2SO4:10H2O melts into the dry salt and its solution at 32.38 C, a fixed point of thermometry
    // (Richards and Wells 1903). In Seidell 1919, page 667, the curves of the two solids meet there too.
    // 20 g are 140.8 mmol, and 30 mL of water 1.665 mol. At 20 C, 19.4 g dissolve in 100 g of water. With x
    // mol of hydrate (20.0 - 142.04 x) = 0.194 (30.0 - 180.15 x): x = 0.133 mol.
    Bench bench({.temperature_K = zero_celsius_K + 20.0});
    ActiveContainer &beaker = bench.add("beaker_100");
    beaker.set_stirring(1.0);
    bench.give(beaker, "water", 30.0, 20.0);
    bench.give(beaker, "na2so4", 20.0, 20.0);
    bench.processes.advance(4.0 * 3600.0);
    CHECK(mol(beaker, "Na2SO4(s)") == 0.0);
    CHECK(mol(beaker, "Na2SO4:10H2O(s)") == Approx(0.133).epsilon(0.05));
    // In an oven at 45 C it stays at that temperature until the last of it has melted.
    HeatSource &oven = bench.processes.add_heat_source(lab::apparatus("drying_oven"));
    oven.set_oven(zero_celsius_K + 45.0);
    oven.set(true, 1.0);
    beaker.place_on(&oven);
    double hottest = celsius(beaker);
    bool has_cooled = false;
    for (int i = 0; i < 2 * 3600; ++i) {
        bench.processes.advance(1.0);
        has_cooled = has_cooled || celsius(beaker) < hottest - 0.3;
        hottest = std::max(hottest, celsius(beaker));
        const double left = mol(beaker, "Na2SO4:10H2O(s)");
        if (left > 0.02 && left < 0.08) {
            CHECK(std::abs(celsius(beaker) - 32.4) < 1.5);
        }
        if (celsius(beaker) > 34.0) {
            CHECK(left == 0.0);
        }
    }
    CHECK_FALSE(has_cooled);
    CHECK(hottest > 40.0);
}

TEST_CASE("an acid boiled down with its salt does not jump between two temperatures") {
    // 40 mmol of H2SO4 with 51 mmol of NaCl end as some 6 g of nearly dry NaHSO4 and Na2SO4. Nothing
    // is added, and HCl and water leave bit by bit. HCl takes up -92.31 + 167.16 = 74.9 kJ/mol as it
    // leaves [NBS]. If all 51 mmol of it went within 20 seconds, that is 19 J in a tenth of a second,
    // or 3 K for 6 g at 1 J/(g K). A jump to another answer is far more.
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    bench.give(beaker, "h2so4_1m", 40.0);
    bench.give(beaker, "nacl", 3.0);
    beaker.place_on(&plate);
    plate.set(true, 0.5);
    double before = celsius(beaker), most = 0.0;
    for (int i = 0; i < 12000; ++i) {
        bench.processes.advance(0.1);
        most = std::max(most, std::abs(celsius(beaker) - before));
        before = celsius(beaker);
    }
    CHECK(most < 5.0);
    CHECK(before > 150.0);
    CHECK(beaker.state().unsolved == 0);
}
