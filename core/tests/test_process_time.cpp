// The clock: the same result at every frame rate and time scale, Containers at rest, and the
// balances of matter and energy over long random runs.
//
// This file replaces the global operator new with one that counts, because time passes in steps
// that must not allocate.

#include "doctest.h"
#include "lab_bench.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <new>
#include <random>

namespace {

std::size_t allocations = 0;

void *counted(std::size_t size) noexcept {
    ++allocations;
    return std::malloc(size > 0 ? size : 1);
}

} // namespace

void *operator new(std::size_t size) {
    if (void *memory = counted(size)) {
        return memory;
    }
    throw std::bad_alloc();
}
void *operator new[](std::size_t size) { return operator new(size); }
void *operator new(std::size_t size, const std::nothrow_t &) noexcept { return counted(size); }
void *operator new[](std::size_t size, const std::nothrow_t &) noexcept { return counted(size); }
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete[](void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void *memory, std::size_t) noexcept { std::free(memory); }

using namespace chemlab;
using doctest::Approx;
using lab::Bench;
using lab::celsius;
using lab::mol;

namespace {

// A bench with a bit of everything going on.
struct Busy : Bench {
    ActiveContainer &cup = add("calorimeter");
    ActiveContainer &heated = add("beaker_250");
    ActiveContainer &fizzing = add("beaker_250");
    ActiveContainer &metal = add("flask_125");
    ActiveContainer &tube = add("gas_tube_50");
    ActiveContainer &trough = add("water_trough");
    ActiveContainer &paper = add("filter_paper");
    ActiveContainer &below = add("beaker_250");
    HeatSource &plate = processes.add_heat_source(lab::apparatus("hot_plate"));

    Busy() {
        give(cup, "water", 100.0);
        give(cup, "naoh_solid", 2.0);
        give(heated, "water", 100.0);
        give(heated, "nacl", 5.0);
        heated.place_on(&plate);
        plate.set(true, 0.6);
        give(fizzing, "hcl_1m", 50.0);
        give(fizzing, "caco3", 1.0);
        give(trough, "water", 3000.0);
        give(tube, "water", tube.container().profile().brim_mL());
        processes.invert(tube, &trough);
        give(metal, "hcl_1m", 50.0);
        give(metal, "mg_ribbon", 0.04);
        processes.connect_gas(metal, &tube);
        processes.filter_into(paper, &below);
        give(paper, "bacl2_0_1m", 10.0);
        give(paper, "na2so4_0_1m", 10.0);
    }
};

} // namespace

TEST_CASE("the result does not depend on the frame rate or the time scale") {
    // Ten minutes: at true speed with 60 frames a second, at 60 times that speed, and with
    // frames of uneven length.
    Busy slow;
    Busy fast;
    Busy uneven;
    for (int i = 0; i < 36000; ++i) {
        slow.processes.advance(1.0 / 60.0);
    }
    for (int i = 0; i < 600; ++i) {
        fast.processes.advance(60.0 / 60.0);
    }
    std::mt19937 random(7);
    std::uniform_real_distribution<double> frame(0.0, 0.3);
    double left = 600.0;
    while (left > 0.0) {
        const double seconds = std::min(frame(random), left);
        uneven.processes.advance(seconds);
        left -= seconds;
    }
    for (Bench *other : {static_cast<Bench *>(&fast), static_cast<Bench *>(&uneven)}) {
        CHECK(other->processes.clock_s() == Approx(slow.processes.clock_s()).epsilon(0.0002));
        for (std::size_t i = 0; i < slow.all.size(); ++i) {
            CAPTURE(slow.all[i]->container().apparatus().id);
            const Contents &a = slow.all[i]->container().contents;
            const Contents &b = other->all[i]->container().contents;
            CHECK(std::abs(a.temperature_K() - b.temperature_K()) < 0.05);
            for (std::size_t s = 0; s < a.amounts().size(); ++s) {
                CAPTURE(s);
                CHECK(std::abs(a.amounts()[s] - b.amounts()[s]) <=
                      0.001 * std::abs(a.amounts()[s]) + 1e-9);
            }
        }
    }
}

TEST_CASE("shorter steps of the solver of time would give the same answer") {
    // Steps get longer when little happens. Waking a Container every 0.1 s forces the short
    // ones, and nothing may come out differently.
    Bench lazy;
    Bench eager;
    for (Bench *bench : {&lazy, &eager}) {
        ActiveContainer &beaker = bench->add("beaker_250");
        bench->give(beaker, "water", 100.0, 60.0);
        bench->give(beaker, "nacl", 1.0);
    }
    lazy.processes.advance(3600.0);
    for (int i = 0; i < 36000; ++i) {
        eager.processes.advance(0.1);
        eager.all[0]->touch();
    }
    lazy.all[0]->touch();
    CHECK(lazy.processes.container_steps() < 6000);
    CHECK(std::abs(celsius(*lazy.all[0]) - celsius(*eager.all[0])) < 0.05);
    CHECK(mol(*lazy.all[0], "H2O(l)") ==
          Approx(mol(*eager.all[0], "H2O(l)")).epsilon(0.001));
    CHECK(mol(*lazy.all[0], "Na+(aq)") == Approx(mol(*eager.all[0], "Na+(aq)")).epsilon(1e-6));
}

TEST_CASE("a Container at rest costs nothing until something touches it") {
    Bench bench;
    ActiveContainer &salt = bench.add("beaker_100");
    bench.give(salt, "nacl", 5.0);
    ActiveContainer &closed = bench.add("reagent_bottle");
    bench.give(closed, "hcl_1m", 300.0);
    closed.set_stopper(true);
    bench.processes.advance(14400.0);
    CHECK(salt.at_rest());
    CHECK(closed.at_rest());
    const std::uint64_t steps = bench.processes.container_steps();
    bench.processes.advance(36000.0);
    CHECK(bench.processes.container_steps() == steps);

    // An open beaker of water rests too. It is only looked at when a thousandth has evaporated.
    ActiveContainer &water = bench.add("beaker_250");
    bench.give(water, "water", 200.0);
    bench.processes.advance(36000.0);
    CHECK(water.at_rest());
    const std::uint64_t before = bench.processes.container_steps();
    const double full = water.container().contents.mass_g(Phase::aqueous);
    bench.processes.advance(36000.0);
    CHECK(bench.processes.container_steps() - before < 100);
    CHECK(water.touch().contents.mass_g(Phase::aqueous) < full - 0.5);
    bench.give(water, "naoh_1m", 10.0);
    CHECK_FALSE(water.at_rest());
    bench.processes.advance(1.0);
    CHECK(water.speciation().pH() > 12.0);
}

TEST_CASE("steps of time do not allocate") {
    Busy busy;
    busy.processes.advance(1.0);
    const std::size_t before = allocations;
    busy.processes.advance(300.0);
    CHECK(allocations == before);
}

// CHEMLAB_RANDOM_SEED=5 CHEMLAB_RANDOM_RUNS=20 build/core/core/test_process_time -tc="*random*"
// tries others.
TEST_CASE("matter and energy are conserved over long random runs") {
    const auto setting = [](const char *name, unsigned usual) {
        const char *text = std::getenv(name);
        return text != nullptr ? static_cast<unsigned>(std::atoi(text)) : usual;
    };
    const unsigned first = setting("CHEMLAB_RANDOM_SEED", 1);
    const Database &database = real::database();
    const char *const containers[] = {"beaker_100", "beaker_250", "flask_125",    "test_tube",
                                      "calorimeter", "filter_paper", "beaker_600"};
    for (unsigned seed = first; seed < first + setting("CHEMLAB_RANDOM_RUNS", 3); ++seed) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        const auto pick = [&](std::size_t count) {
            return std::uniform_int_distribution<std::size_t>(0, count - 1)(random);
        };
        const auto share = [&] { return std::uniform_real_distribution<double>(0.0, 1.0)(random); };
        Bench bench;
        HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
        HeatSource &burner = bench.processes.add_heat_source(lab::apparatus("bunsen_burner"));
        HeatSource &oven = bench.processes.add_heat_source(lab::apparatus("drying_oven"));
        for (const char *id : containers) {
            bench.add(id);
        }
        std::vector<double> matter = bench.elements();
        double energy = bench.energy_J();
        double turnover_J = 1000.0;
        for (int action = 0; action < 150; ++action) {
            ActiveContainer &one = *bench.all[pick(bench.all.size())];
            ActiveContainer &two = *bench.all[pick(bench.all.size())];
            switch (pick(9)) {
            case 0:
            case 1: { // What a Reagent brings in counts as new.
                const Reagent &reagent = database.reagents()[pick(database.reagents().size())];
                const ReagentBottle bottle(database, reagent, 298.15);
                const double quantity = (reagent.measured_by_mass() ? 2.0 : 20.0) * share() + 0.01;
                if (add_reagent(bottle, {one.touch(), bench.processes.bench()}, quantity).ok()) {
                    Contents added(database, 298.15);
                    add_reagent(bottle, Destination(added), quantity);
                    added.add_elements_to(matter);
                    energy += added.enthalpy_J();
                    turnover_J += std::abs(added.enthalpy_J());
                }
                break;
            }
            case 2: bench.pour(one, two, 30.0 * share()); break;
            case 3: one.set_stirring(share()); break;
            case 4: {
                HeatSource *const supports[] = {&plate, &burner, &oven, nullptr, nullptr};
                one.place_on(supports[pick(5)]);
                break;
            }
            case 5:
                plate.set(share() < 0.5, share());
                burner.set(share() < 0.3, share());
                oven.set(share() < 0.7, 1.0);
                break;
            case 6: one.apply_flame(); break;
            case 7: one.set_stopper(share() < 0.3); break;
            case 8: bench.processes.filter_into(one, share() < 0.5 ? &two : nullptr); break;
            }
            bench.processes.advance(std::pow(10.0, 1.7 * share()));
            for (const ActiveContainer *active : bench.all) {
                const Contents &contents = active->container().contents;
                REQUIRE(std::isfinite(contents.temperature_K()));
                REQUIRE(contents.temperature_K() > 200.0);
                REQUIRE(std::abs(contents.charge_mol()) < 1e-9);
                for (const double amount : contents.amounts()) {
                    REQUIRE(amount > -1e-12); // rounding of what was driven to nothing
                }
            }
        }
        const std::vector<double> after = bench.elements();
        for (std::size_t i = 0; i < matter.size(); ++i) {
            CAPTURE(database.elements()[i].symbol);
            CHECK(std::abs(after[i] - matter[i]) < 1e-9 * std::max(std::abs(matter[i]), 1.0));
        }
        CHECK(std::abs(bench.energy_J() - energy) < 1e-7 * turnover_J);
        std::uint32_t unsolved = 0;
        for (const ActiveContainer *active : bench.all) {
            unsolved += active->state().unsolved;
        }
        CHECK(unsolved == 0);
    }
}
