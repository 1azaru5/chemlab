// The titration a student does first: potassium hydrogen phthalate (KHP) with sodium hydroxide,
// drop by drop and with an indicator.

#include "doctest.h"
#include "equilibrium_check.h"
#include "molal.h"

#include <cmath>
#include <string_view>
#include <vector>

using namespace chemlab;
using doctest::Approx;

namespace {

constexpr double potassium_phthalate_mol = 2.5e-3; // 25 g of water with 0.1 mol/kg
constexpr double flask_kg = 0.025;
constexpr double naoh_molality = 0.1;
constexpr double drop_kg = 5e-5;

// The same worked out as in a textbook, without activities: all concentrations follow from h =
// [H+] and the free amounts of phthalate, potassium and sodium, and h is where the charges cancel.
// Constants from /data.
double pH_by_hand(double phthalate, double sodium) {
    const double water = std::pow(10.0, -13.997);
    const double one = std::pow(10.0, 5.408), two = std::pow(10.0, 8.358); // H+ taken up
    const double with_sodium = std::pow(10.0, 0.8), with_potassium = std::pow(10.0, 0.7);
    double least = 1.0, most = 13.5;
    for (int i = 0; i < 60; ++i) {
        const double pH = 0.5 * (least + most);
        const double h = std::pow(10.0, -pH);
        double free = 0.0, k = phthalate, na = sodium;
        for (int j = 0; j < 100; ++j) {
            free = phthalate / (1.0 + one * h + two * h * h + with_sodium * na + with_potassium * k);
            k = phthalate / (1.0 + with_potassium * free);
            na = sodium / (1.0 + with_sodium * free);
        }
        const double pairs = (with_sodium * na + with_potassium * k) * free;
        const double charge = h + k + na - water / h - one * h * free - 2.0 * free - pairs;
        (charge > 0.0 ? least : most) = pH;
    }
    return 0.5 * (least + most);
}

struct Flask {
    Contents contents;
    Speciation speciation;
};

Flask khp_in_flask(EquilibriumSolver &solver, std::string_view indicator = {}) {
    Flask flask{molal::contents({{"K+(aq)", 0.1}, {"C8H5O4-(aq)", 0.1}}), Speciation(solver)};
    for (double &amount : flask.contents.amounts()) {
        amount *= flask_kg;
    }
    if (!indicator.empty()) {
        flask.contents.amounts()[real::index_of(indicator)] = 1e-5 * flask_kg;
    }
    REQUIRE(solver.equilibrate_isothermal(flask.contents, flask.speciation) ==
            SolveResult::solved);
    return flask;
}

void add_naoh(Contents &contents, double water_kg) {
    contents.amounts()[real::index_of("Na+(aq)")] += naoh_molality * water_kg;
    contents.amounts()[real::index_of("OH-(aq)")] += naoh_molality * water_kg;
    contents.amounts()[water_index] +=
        water_kg * 1000.0 / real::database().substance(water_index).molar_mass_g;
}

} // namespace

TEST_CASE("the whole curve of KHP with NaOH, without activities") {
    EquilibriumSolver &solver = molal::solver(ActivityModel::ideal);
    Flask flask = khp_in_flask(solver);
    // From no NaOH to twice the end point, which is at 500 drops.
    double worst = 0.0;
    for (int drops = 0; drops <= 1000; ++drops) {
        if (drops > 0) {
            add_naoh(flask.contents, drop_kg);
            REQUIRE(solver.equilibrate_isothermal(flask.contents, flask.speciation) ==
                    SolveResult::solved);
        }
        if (drops % 25 == 0 || std::abs(drops - 500) < 5) {
            const double water_kg = flask_kg + drops * drop_kg;
            const double by_hand = pH_by_hand(potassium_phthalate_mol / water_kg,
                                              drops * drop_kg * naoh_molality / water_kg);
            CAPTURE(drops);
            // At most 0.3 mol/kg is dissolved, which lowers the activity of water by 0.5 %, or
            // 0.002 of a pH unit. The calculation by hand leaves that out.
            CHECK(std::abs(flask.speciation.pH() - by_hand) < 0.003);
            worst = std::max(worst, std::abs(flask.speciation.pH() - by_hand));
        }
    }
    CHECK(worst > 0.0); // or nothing was compared
    // At the end point [OH-]^2 = K c with K = 10^(5.408 - 13.997) and c = 0.05 (less the pairs):
    // about pH 9.
    CHECK(pH_by_hand(0.05, 0.05) == Approx(9.0).epsilon(0.02));
}

TEST_CASE("the whole curve of KHP with NaOH, with activities") {
    EquilibriumSolver &solver = molal::solver(ActivityModel::debye_huckel);
    EquilibriumCheck check(real::database(), ActivityModel::debye_huckel);
    Flask flask = khp_in_flask(solver, "C20H14O4(aq)");
    const double start = flask.speciation.pH();
    CHECK(start == Approx(3.95).epsilon(0.01)); // 0.1 mol/kg; certified: 4.004 for 0.05 mol/kg

    double before = start, steepest = 0.0;
    int steepest_drop = 0;
    std::vector<double> curve{start};
    for (int drops = 1; drops <= 1000; ++drops) {
        add_naoh(flask.contents, drop_kg);
        check.before(flask.contents);
        REQUIRE(solver.equilibrate_isothermal(flask.contents, flask.speciation) ==
                SolveResult::solved);
        const EquilibriumErrors errors = check.after(flask.contents, flask.speciation);
        CAPTURE(drops);
        CHECK(errors.elements < 1e-9);
        CHECK(errors.charge < 1e-9);
        CHECK(errors.mass_action < 1e-6);
        CHECK(errors.pH < 1e-6);
        const double pH = flask.speciation.pH();
        CHECK(pH > before);
        if (pH - before > steepest) {
            steepest = pH - before;
            steepest_drop = drops;
        }
        before = pH;
        curve.push_back(pH);
    }
    // The steepest place is the end point, to the drop: 25 g of 0.1 mol/kg takes 500 drops.
    CHECK(steepest_drop >= 500);
    CHECK(steepest_drop <= 501);
    CHECK(steepest > 0.5);
    // Half way there is as much of both forms. The ionic strength is 0.1 mol/kg, for which the
    // Davies equation gives 0.51 z^2 (0.3162 / 1.3162 - 0.03) = 0.107 z^2, and 3 * 0.107 = 0.32
    // comes off the pK of 5.408. Pairs with potassium and sodium hold about a sixth of the
    // phthalate ions, which takes off another 0.07.
    CHECK(std::abs(curve[250] - 5.02) < 0.03);
    // Twice as much base as needed leaves 0.1 / 3 mol/kg of it. With an ionic strength of
    // 0.133 mol/kg, 0.51 * 0.365 / (1 + 0.3285 * 3.5 * 0.365) = 0.131 for OH-, so
    // 13.997 - 1.477 - 0.131.
    CHECK(std::abs(curve[1000] - 12.389) < 0.01);

    // The same amounts at once, without a previous answer to start from.
    Flask at_once = khp_in_flask(solver, "C20H14O4(aq)");
    add_naoh(at_once.contents, 1000 * drop_kg);
    at_once.speciation = Speciation(solver);
    REQUIRE(solver.equilibrate_isothermal(at_once.contents, at_once.speciation) ==
            SolveResult::solved);
    CHECK(at_once.speciation.pH() == Approx(curve[1000]).epsilon(1e-9));
}

TEST_CASE("phenolphthalein turns within a drop of the end point") {
    EquilibriumSolver &solver = molal::solver(ActivityModel::debye_huckel);
    Flask flask = khp_in_flask(solver, "C20H14O4(aq)");
    const SubstanceIndex pink = real::index_of("C20H12O4-2(aq)");
    const double indicator = 1e-5 * flask_kg;
    add_naoh(flask.contents, 498 * drop_kg);
    REQUIRE(solver.equilibrate_isothermal(flask.contents, flask.speciation) ==
            SolveResult::solved);
    CHECK(flask.contents.amount(pink) < 0.02 * indicator);
    add_naoh(flask.contents, 4 * drop_kg);
    REQUIRE(solver.equilibrate_isothermal(flask.contents, flask.speciation) ==
            SolveResult::solved);
    CHECK(flask.contents.amount(pink) > 0.3 * indicator);
}

TEST_CASE("indicators change color where the eye sees them change") {
    // The range of each is `transition_range` in substances.json, the pH from the first to the
    // last change that the eye sees. Half of the indicator has changed at a pH in between, at
    // the pK for the two with one step. Phenolphthalein loses two H+:
    // h^2 10^19.1324 + h 10^9.8918 = 1 gives h = 1.07996e-10.
    struct Indicator {
        std::string_view base_form;
        double lower, upper, half;
    };
    constexpr Indicator indicators[] = {{"C14H14N3O3S-(aq)", 3.1, 4.4, 3.37},
                                        {"C27H26Br2O5S-2(aq)", 6.0, 7.6, 7.4412},
                                        {"C20H12O4-2(aq)", 8.3, 10.0, 9.9666}};
    EquilibriumSolver &solver = molal::solver(ActivityModel::ideal);
    for (const Indicator &indicator : indicators) {
        CAPTURE(indicator.base_form);
        const SubstanceIndex base_form = real::index_of(indicator.base_form);
        const int charge = real::database().substance(base_form).charge;
        // The share of the base form at a pH that enough strong acid or base sets.
        const auto share_at = [&](double pH) {
            const double wanted = std::pow(10.0, -pH) - std::pow(10.0, pH - 13.997);
            constexpr double indicator_mol = 1e-9; // too little to matter
            Flask flask{molal::contents({{"H+(aq)", std::max(wanted, 0.0)},
                                         {"Cl-(aq)", std::max(wanted, 0.0)},
                                         {"OH-(aq)", std::max(-wanted, 0.0)},
                                         {"Na+(aq)", std::max(-wanted, 0.0) - charge * indicator_mol},
                                         {indicator.base_form, indicator_mol}}),
                        Speciation(solver)};
            REQUIRE(solver.equilibrate_isothermal(flask.contents, flask.speciation) ==
                    SolveResult::solved);
            CHECK(flask.speciation.pH() == Approx(pH).epsilon(0.005));
            return flask.contents.amount(base_form) / indicator_mol;
        };
        CHECK(share_at(indicator.half) == Approx(0.5).epsilon(0.02));
        CHECK(indicator.half > indicator.lower);
        CHECK(indicator.half < indicator.upper);
        // With the pK of 3.37 measured by Tizard, methyl orange is at 1 / (1 + 10^0.27) = 0.35.
        CHECK(share_at(indicator.lower) < 0.36);
        CHECK(share_at(indicator.upper) > 0.5);
        double before = 0.0;
        for (double pH = indicator.lower - 1.0; pH < indicator.upper + 1.0; pH += 0.1) {
            const double share = share_at(pH);
            CHECK(share > before);
            before = share;
        }
    }
}
