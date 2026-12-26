// Solids, complexes and gases. Expected values are from the literature named beside them, or
// worked out by hand from the constants in /data.

#include "doctest.h"
#include "molal.h"

#include <cmath>

using namespace chemlab;
using doctest::Approx;
using molal::settle;

constexpr ActivityModel ideal = ActivityModel::ideal;
constexpr ActivityModel debye_huckel = ActivityModel::debye_huckel;

TEST_CASE("barium sulfate dissolves less where there is sulfate already") {
    // [Ba+2] [SO4-2] = 10^-9.97 = 1.07152e-10. In water both are its square root.
    const auto in_water = settle(ideal, {{"BaSO4(s)", 0.01}});
    CHECK(in_water.molality("Ba+2(aq)") == Approx(1.03514e-5).epsilon(1e-4));
    CHECK(in_water.mol("BaSO4(s)") == Approx(0.01 - 1.03514e-5).epsilon(1e-7));

    // In 0.01 mol/kg Na2SO4 some sulfate is paired with sodium, with K = 10^0.94 = 8.7096:
    // x = 8.7096 (0.02 - x) (0.01 - x) gives 1.39450e-3 of the pair, which leaves 8.60550e-3 of
    // sulfate, and [Ba+2] = 1.07152e-10 / 8.60550e-3.
    const auto in_sulfate =
        settle(ideal, {{"BaSO4(s)", 0.01}, {"Na+(aq)", 0.02}, {"SO4-2(aq)", 0.01}});
    CHECK(in_sulfate.molality("SO4-2(aq)") == Approx(8.60550e-3).epsilon(1e-4));
    CHECK(in_sulfate.molality("Ba+2(aq)") == Approx(1.24516e-8).epsilon(1e-4));

    // Salt that shares no ion helps it dissolve, because it shields the ions from each other.
    // With a coefficient g for each ion the solubility is 1.03514e-5 / g.
    const auto in_salt =
        settle(debye_huckel, {{"BaSO4(s)", 0.01}, {"Na+(aq)", 0.1}, {"Cl-(aq)", 0.1}});
    CHECK(in_salt.molality("Ba+2(aq)") > 2.0 * in_water.molality("Ba+2(aq)"));
}

TEST_CASE("all of a precipitate forms, but no more than there is") {
    const auto mixed = settle(ideal, {{"Ba+2(aq)", 0.01},
                                      {"Cl-(aq)", 0.02},
                                      {"Na+(aq)", 0.03},
                                      {"SO4-2(aq)", 0.015}});
    // 0.01 mol of each, but for the 1e-10 / 0.005 that stays dissolved.
    CHECK(mixed.mol("BaSO4(s)") == Approx(0.01).epsilon(1e-5));
    CHECK(mixed.speciation.log10_saturation(real::index_of("BaSO4(s)")) ==
          Approx(0.0).epsilon(1e-9));
    CHECK(mixed.mol("NaCl(s)") == 0.0);
    CHECK(mixed.speciation.log10_saturation(real::index_of("NaCl(s)")) < -3.0);
    // Nothing here holds any silver.
    CHECK(std::isinf(mixed.speciation.log10_saturation(real::index_of("AgCl(s)"))));
}

TEST_CASE("silver chloride dissolves in ammonia, and acid brings it back") {
    // AgCl + 2 NH3 = Ag(NH3)2+ + Cl-, log10 K = -9.75 - 11.268 + 2 * 9.244 = -2.53. With s for
    // what dissolves, s^2 = K (1 - 2 s)^2 gives 0.0490 mol/kg. A little ammonia is NH4+, which
    // takes that to 0.048812.
    const auto in_ammonia = settle(ideal, {{"AgCl(s)", 0.2}, {"NH3(aq)", 1.0}});
    CHECK(0.2 - in_ammonia.mol("AgCl(s)") == Approx(0.048812).epsilon(1e-3));
    CHECK(in_ammonia.mol("Ag(NH3)2+(aq)") == Approx(0.0487).epsilon(0.005));

    const auto in_water = settle(ideal, {{"AgCl(s)", 0.2}});
    CHECK(0.2 - in_water.mol("AgCl(s)") < 2e-5);

    // Enough ammonia for all of it, and then as much nitric acid.
    const auto all = settle(debye_huckel, {{"AgCl(s)", 0.02}, {"NH3(aq)", 1.0}});
    CHECK(all.mol("AgCl(s)") == 0.0);
    const auto back = settle(debye_huckel, {{"AgCl(s)", 0.02},
                                            {"NH3(aq)", 1.0},
                                            {"H+(aq)", 1.1},
                                            {"NO3-(aq)", 1.1}});
    CHECK(back.mol("AgCl(s)") == Approx(0.02).epsilon(0.01));
}

TEST_CASE("water in equilibrium with the carbon dioxide of the air") {
    // The global mean of 2025 is 425.63 ppm of dry air (NOAA Global Monitoring Laboratory,
    // gml.noaa.gov/ccgg/trends/global.html), here at 1 atm. By hand:
    //     [CO2] = 10^(16.681 - 18.149) * 4.2563e-4                = 1.44888e-5
    //     [H+] [HCO3-] = 10^(10.329 - 16.681) * [CO2], both equal, so 2.5402e-6 and pH 5.5951
    //     all carbon: 1.70250e-5
    const SubstanceIndex carbon_dioxide = real::index_of("CO2(g)");
    const auto rain = settle(ideal, {{"CO2(aq)", 1.70250e-5}});
    CHECK(rain.pH() == Approx(5.59514).epsilon(1e-5));
    CHECK(rain.speciation.gas_pressure_kPa(carbon_dioxide) ==
          Approx(4.2563e-4 * 101.325).epsilon(1e-4));
    // So little is dissolved that activities change next to nothing.
    CHECK(settle(debye_huckel, {{"CO2(aq)", 1.70250e-5}}).pH() == Approx(5.595).epsilon(5e-4));

    // Washing soda has next to none over it. x of the carbonate becomes HCO3-, of which a share
    // of 0.2 * 10^(9.896 - 10.329) = 0.0738 is paired with sodium, and as much OH-:
    //     x^2 / 1.0738 = 10^(10.329 - 13.997) * (0.1 - x) gives x = 4.689e-3,
    // so [HCO3-] = 4.367e-3, [H+] = 2.147e-12, [CO2] = 2.109e-8 and 6.28e-5 kPa.
    const auto soda = settle(ideal, {{"Na+(aq)", 0.2}, {"CO3-2(aq)", 0.1}});
    CHECK(soda.speciation.gas_pressure_kPa(carbon_dioxide) == Approx(6.28e-5).epsilon(0.01));
    // Acid sets it free.
    const auto fizz = settle(ideal, {{"Na+(aq)", 0.2}, {"CO3-2(aq)", 0.1}, {"H+(aq)", 0.2},
                                     {"Cl-(aq)", 0.2}});
    // 0.1 mol/kg, nearly all of it CO2, over 10^-1.468 mol/(kg atm).
    CHECK(fizz.speciation.gas_pressure_kPa(carbon_dioxide) ==
          Approx(0.1 / 0.034041 * 101.325).epsilon(0.005));
}

TEST_CASE("ammonia over its solution") {
    // log10 of NH3(g) = NH3(aq) is 11.0406 - 9.244 = 1.7966, so 62.604 mol/(kg atm). Of 1 mol/kg
    // 0.004194 is NH4+: 0.995806 / 62.604 atm = 1.61172 kPa.
    const auto ammonia = settle(ideal, {{"NH3(aq)", 1.0}});
    CHECK(ammonia.speciation.gas_pressure_kPa(real::index_of("NH3(g)")) ==
          Approx(1.61172).epsilon(1e-3));
}

TEST_CASE("saturated calcium hydroxide, a standard for pH meters") {
    // R. G. Bates, J. Res. NBS 66A, 179 (1962): 0.0203 mol/kg dissolves at 25 C, and the pH is
    // 12.454. The constants of /data have errors of their own: 5 % for the solubility is 0.02 in
    // the logarithm of the solubility product for each ion.
    const auto lime = settle(debye_huckel, {{"Ca(OH)2(s)", 1.0}});
    CHECK(1.0 - lime.mol("Ca(OH)2(s)") == Approx(0.0203).epsilon(0.05));
    CHECK(std::abs(lime.pH() - 12.454) < 0.02);
    // Unlike most solids it dissolves less in hot water.
    const auto hot = settle(debye_huckel, {{"Ca(OH)2(s)", 1.0}}, 80.0);
    CHECK(hot.mol("Ca(OH)2(s)") > lime.mol("Ca(OH)2(s)"));
}

TEST_CASE("the ion product decides which of two solids forms") {
    // Silver goes to iodide first, and there is no more of it than that takes. The solubility
    // product of AgCl is 10^-9.75, that of AgI is far smaller.
    const auto silver = settle(ideal, {{"Ag+(aq)", 0.01},
                                       {"NO3-(aq)", 0.01},
                                       {"K+(aq)", 0.02},
                                       {"I-(aq)", 0.01},
                                       {"Cl-(aq)", 0.01}});
    CHECK(silver.mol("AgI(s)") == Approx(0.01).epsilon(1e-4));
    CHECK(silver.mol("AgCl(s)") == 0.0);
}

TEST_CASE("solids that dissolve but do not form while a student waits") {
    // Copper oxide is the stable form, yet what falls out of a copper solution is the hydroxide.
    const SubstanceIndex oxide = real::index_of("CuO(s)");
    const auto blue = settle(debye_huckel, {{"Cu+2(aq)", 0.01},
                                            {"NO3-(aq)", 0.02},
                                            {"Na+(aq)", 0.03},
                                            {"OH-(aq)", 0.03}});
    CHECK(blue.mol("Cu(OH)2(s)") == Approx(0.01).epsilon(0.01));
    CHECK(blue.contents.amount(oxide) == 0.0);
    CHECK(blue.speciation.log10_saturation(oxide) > 0.5);

    // It does dissolve in acid, and all of it.
    const auto dissolved =
        settle(debye_huckel, {{"CuO(s)", 0.01}, {"H+(aq)", 0.1}, {"Cl-(aq)", 0.1}});
    CHECK(dissolved.contents.amount(oxide) == 0.0);
    CHECK(dissolved.mol("Cu+2(aq)") + dissolved.mol("CuCl+(aq)") + dissolved.mol("CuCl2(aq)") ==
          Approx(0.01).epsilon(1e-3));

    // In the blue mixture above it neither dissolves nor grows.
    const auto both = settle(debye_huckel, {{"Cu+2(aq)", 0.01},
                                            {"NO3-(aq)", 0.02},
                                            {"Na+(aq)", 0.03},
                                            {"OH-(aq)", 0.03},
                                            {"CuO(s)", 0.005}});
    CHECK(both.mol("CuO(s)") == Approx(0.005).epsilon(1e-12));
}

TEST_CASE("pure water is saturated at the measured solubility") {
    // The expected value is the measurement itself. Tables give it without the water of
    // crystallization, per kg of all the water in the solution.
    const Database &database = real::database();
    int count = 0;
    for (const ActivityModel model : {ideal, debye_huckel}) {
        for (const Equilibrium &equilibrium : database.equilibria()) {
            const Substance &solid = database.substance(equilibrium.defines);
            if (!solid.solubility_mol_per_kg) {
                continue;
            }
            ++count;
            CAPTURE(solid.id);
            const std::size_t colon = solid.id.find(':');
            const double crystal_water =
                colon == std::string::npos ? 0.0 : std::stod(solid.id.substr(colon + 1));
            const auto saturation = [&](double share) {
                const double mol = share * *solid.solubility_mol_per_kg;
                Contents contents = molal::contents({});
                contents.amounts()[water_index] -= crystal_water * mol;
                for (const ReactionTerm &term : equilibrium.reaction) {
                    if (term.substance != equilibrium.defines) {
                        contents.amounts()[term.substance] += mol * term.coefficient;
                    }
                }
                Speciation speciation(molal::solver(model));
                REQUIRE(molal::solver(model).equilibrate_isothermal(
                            contents, speciation, Solids::none) == SolveResult::solved);
                return speciation.log10_saturation(equilibrium.defines);
            };
            CHECK(std::abs(saturation(1.0)) < 1e-8);
            CHECK(saturation(0.98) < 0.0);
            CHECK(saturation(1.02) > 0.0);
        }
    }
    CHECK(count > 0);
}

TEST_CASE("salts dissolve as far as was measured") {
    for (const ActivityModel model : {ideal, debye_huckel}) {
        // A. Seidell, Solubilities of Inorganic and Organic Compounds (1919): 35.92 g NaCl per
        // 100 g of water at 25 C, which is 359.2 / 58.44 = 6.146 mol/kg.
        const auto brine = settle(model, {{"NaCl(s)", 10.0}});
        CHECK(10.0 - brine.mol("NaCl(s)") == Approx(6.146).epsilon(1e-3));
        // 22.7 g CuSO4 per 100 g of water: 1.422 mol/kg. The crystals bring 5 of water each, so
        // 1 kg of water takes up n = 1.422 (1 + 5 * 0.0180153 n) mol, which is 1.6309. A little
        // copper goes into basic salts.
        const auto vitriol = settle(model, {{"CuSO4:5H2O(s)", 3.0}});
        CHECK(3.0 - vitriol.mol("CuSO4:5H2O(s)") == Approx(1.6309).epsilon(5e-3));
        // An ordinary stock solution stays clear, with 2.67 mol/kg as the limit.
        const auto soda = settle(model, {{"Na+(aq)", 2.0}, {"CO3-2(aq)", 1.0}});
        CHECK(soda.contents.volume_mL(Phase::suspended) == 0.0);
        CHECK(soda.contents.volume_mL(Phase::settled) == 0.0);
    }
}
