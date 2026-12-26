// Gravimetric analysis: precipitate, filter, wash, dry and weigh.

#include "doctest.h"
#include "lab_bench.h"

#include <cmath>

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::mol;

namespace {

struct Outcome {
    double wet_g;
    double dry_g;
    double later_g;
    double chloride_mol;
    double filtering_s;
};

// 25 mL of 0.1 M BaCl2 and 20 mL of 0.1 M Na2SO4, stirred, onto the paper, the beaker rinsed
// onto it with `washings` portions of 20 mL, then dried at 110 C.
Outcome barium_sulfate(int washings) {
    Bench bench;
    ActiveContainer &beaker = bench.add("beaker_250");
    ActiveContainer &paper = bench.add("filter_paper");
    ActiveContainer &receiver = bench.add("beaker_600");
    HeatSource &oven = bench.processes.add_heat_source(lab::apparatus("drying_oven"));
    bench.processes.filter_into(paper, &receiver);
    bench.give(beaker, "bacl2_0_1m", 25.0);
    bench.give(beaker, "na2so4_0_1m", 20.0);
    beaker.set_stirring(1.0);
    bench.processes.advance(60.0);
    Outcome outcome{};
    const auto empty = [&] {
        for (int i = 0; i < 400 && (beaker.container().contents.liquid_volume_mL() >
                                        beaker.container().film_mL() + 0.01 ||
                                    paper.state().flow_mL_per_s > 0.0);
             ++i) {
            const double room = 25.0 - paper.container().level_mL();
            if (room > 1.0) {
                pour(beaker.touch(), {paper.touch(), bench.processes.bench()}, room);
            }
            bench.processes.advance(20.0);
        }
    };
    empty();
    outcome.filtering_s = bench.processes.clock_s();
    CHECK(paper.state().flow_mL_per_s == 0.0);
    for (int i = 0; i < washings; ++i) {
        bench.give(beaker, "water", 20.0);
        bench.processes.advance(5.0);
        empty();
    }
    outcome.chloride_mol = mol(paper, "Cl-(aq)") + mol(paper, "NaCl(s)");
    const double tare = lab::apparatus("filter_paper").mass_g;
    outcome.wet_g = paper.weighable_mass_g() - tare;
    bench.processes.filter_into(paper, nullptr);
    oven.set(true, 1.0);
    bench.processes.advance(1800.0);
    paper.place_on(&oven);
    bench.processes.advance(5400.0);
    outcome.dry_g = paper.weighable_mass_g() - tare;
    bench.processes.advance(3600.0);
    outcome.later_g = paper.weighable_mass_g() - tare;
    CHECK(bench.processes.bench().is_empty());
    CHECK(receiver.container().contents.amount(real::index_of("BaSO4(s)")) < 1e-6);
    return outcome;
}

} // namespace

TEST_CASE("barium sulfate, washed and dried, weighs what the stoichiometry says") {
    // 2.000 mmol of sulfate make 2.000e-3 * 233.39 = 0.4668 g. Water dissolves 1e-5 mol/L of
    // it, 0.2 mg in 100 mL, and the last film in the beaker keeps a little.
    const Outcome washed = barium_sulfate(4);
    CHECK(washed.dry_g == Approx(0.4668).epsilon(0.005));
    CHECK(washed.later_g == Approx(washed.dry_g).epsilon(1e-4)); // constant
    CHECK(washed.wet_g > washed.dry_g + 0.1);
    // 45 mL through paper of grade 42 takes minutes, not seconds and not hours.
    CHECK(washed.filtering_s > 120.0);
    CHECK(washed.filtering_s < 3600.0);

    // Unwashed, the solution in the film and between the grains leaves its salt: 0.089 mol/L of
    // NaCl and 0.011 of BaCl2 in what stays wet.
    const Outcome unwashed = barium_sulfate(0);
    CHECK(unwashed.chloride_mol > 20.0 * washed.chloride_mol);
    const double held_L = (unwashed.wet_g - unwashed.dry_g) / 1000.0;
    // Per litre: 4.0 mmol NaCl (58.44) and 0.5 mmol BaCl2 (208.23, or 244.26 with its water)
    // in 45 mL.
    const double salt_low = held_L * (0.0889 * 58.44 + 0.0111 * 208.23);
    const double lost_in_beaker = unwashed.dry_g - salt_low;
    CHECK(salt_low > 0.0005);
    // The solid itself is the same, less what clings to a beaker that was not rinsed.
    CHECK(lost_in_beaker < 0.4680);
    CHECK(lost_in_beaker > 0.45);
}
