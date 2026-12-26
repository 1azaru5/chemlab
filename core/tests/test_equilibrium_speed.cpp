// A small change must cost little, because every Container is solved again and again. Time
// depends on the machine and on what else it does, so the checks are on the number of Newton
// steps. The times are printed. To measure them undisturbed:
//     tools/alone.sh build/core/core/test_equilibrium_speed

#include "doctest.h"
#include "molal.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <vector>

using namespace chemlab;

namespace {

struct Cost {
    double median_us, worst_us, steps;
    int most_steps;
};

// Solves again after each of many small changes.
Cost measure(const char *name, Contents contents,
             const std::function<void(Contents &, int)> &change) {
    EquilibriumSolver &solver = molal::solver(ActivityModel::debye_huckel);
    Speciation speciation(solver);
    REQUIRE(solver.equilibrate_isothermal(contents, speciation) == SolveResult::solved);
    constexpr int solves = 2000;
    std::vector<double> times;
    long long steps = 0;
    int most_steps = 0;
    for (int i = 0; i < solves; ++i) {
        change(contents, i);
        const auto start = std::chrono::steady_clock::now();
        const SolveResult result = solver.equilibrate_isothermal(contents, speciation);
        const auto end = std::chrono::steady_clock::now();
        REQUIRE(result == SolveResult::solved);
        times.push_back(std::chrono::duration<double, std::micro>(end - start).count());
        steps += solver.steps();
        most_steps = std::max(most_steps, solver.steps());
    }
    std::ranges::sort(times);
    const Cost cost{times[solves / 2], times[solves * 99 / 100],
                    static_cast<double>(steps) / solves, most_steps};
    std::printf("%-58s %6.1f us, 1 in 100 above %6.1f us, %4.1f steps, at most %d\n", name,
                cost.median_us, cost.worst_us, cost.steps, cost.most_steps);
    return cost;
}

void add(Contents &contents, std::string_view substance, double mol) {
    contents.amounts()[real::index_of(substance)] += mol;
}

} // namespace

TEST_CASE("small changes take few steps") {
    // 25 mL of 0.1 mol/kg KHP with indicator, titrated with 0.05 mL drops of 0.1 mol/kg NaOH.
    // 2000 drops are 100 mL, so the curve is run through to far beyond the end point.
    const SubstanceIndex sodium = real::index_of("Na+(aq)"), hydroxide = real::index_of("OH-(aq)");
    Contents flask = molal::contents({{"K+(aq)", 0.1}, {"C8H5O4-(aq)", 0.1}, {"C20H14O4(aq)", 1e-5}});
    for (double &amount : flask.amounts()) {
        amount *= 0.025;
    }
    const Cost drops = measure("a drop of NaOH into KHP", flask, [&](Contents &contents, int) {
        contents.amounts()[sodium] += 5e-6;
        contents.amounts()[hydroxide] += 5e-6;
        contents.amounts()[water_index] += 5e-5 * 55.5;
    });
    CHECK(drops.steps < 4.0);

    const Cost nothing = measure("nothing changed", flask, [](Contents &, int) {});
    CHECK(nothing.most_steps <= 1);

    const Cost warmer = measure("0.01 K warmer, AgCl in ammonia",
                                molal::contents({{"NH3(aq)", 1.0}, {"AgCl(s)", 0.2}}),
                                [](Contents &contents, int) {
                                    contents.set_temperature_K(contents.temperature_K() + 0.01);
                                });
    CHECK(warmer.steps < 4.0);

    // Something of nearly everything, as in a waste beaker. The charges of the ions add up to 0:
    // 0.61 mol of positive ones, 0.61 mol of negative ones.
    Contents waste = molal::contents({{"Na+(aq)", 0.2},      {"K+(aq)", 0.1},   {"Ca+2(aq)", 0.01},
                                      {"Mg+2(aq)", 0.01},    {"Ba+2(aq)", 0.01}, {"Cu+2(aq)", 0.02},
                                      {"Fe+3(aq)", 0.01},    {"Al+3(aq)", 0.01}, {"Zn+2(aq)", 0.01},
                                      {"Pb+2(aq)", 0.01},    {"Ag+(aq)", 0.01},  {"NH4+(aq)", 0.1},
                                      {"Cl-(aq)", 0.3},      {"NO3-(aq)", 0.14}, {"SO4-2(aq)", 0.05},
                                      {"CO3-2(aq)", 0.03},   {"I-(aq)", 0.01},
                                      {"CH3COOH(aq)", 0.05}});
    const Cost everything = measure("a drop of HCl into a bit of everything", waste,
                                    [](Contents &contents, int) {
                                        add(contents, "H+(aq)", 5e-6);
                                        add(contents, "Cl-(aq)", 5e-6);
                                    });
    CHECK(everything.steps < 6.0);
}
