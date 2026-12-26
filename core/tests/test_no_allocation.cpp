// Everything the simulation does over and over must run without allocating memory. At 60x there
// are thousands of steps a second, and an allocation can take longer than the step itself.
//
// This file replaces the global operator new with one that counts.

#include "doctest.h"
#include "fixtures.h"
#include "molal.h"
#include "random_contents.h"

#include "chemlab/appearance.h"
#include "chemlab/transfer.h"

#include <cstddef>
#include <cstdlib>
#include <memory>
#include <new>
#include <vector>

namespace {

std::size_t allocations = 0;

void *counted(std::size_t size) noexcept {
    ++allocations;
    return std::malloc(size > 0 ? size : 1);
}

void *counted_or_throw(std::size_t size) {
    if (void *memory = counted(size)) {
        return memory;
    }
    throw std::bad_alloc();
}

} // namespace

// Every form of it: a sanitizer brings its own for any that is left out, and would not count.
void *operator new(std::size_t size) { return counted_or_throw(size); }
void *operator new[](std::size_t size) { return counted_or_throw(size); }
void *operator new(std::size_t size, const std::nothrow_t &) noexcept { return counted(size); }
void *operator new[](std::size_t size, const std::nothrow_t &) noexcept { return counted(size); }
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete[](void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void *memory, std::size_t) noexcept { std::free(memory); }

using namespace chemlab;
using fixtures::database;

namespace {

ReagentBottle bottle(std::string_view id) {
    return ReagentBottle(database(), *database().find_reagent(id), 298.15);
}

Container container(std::string_view id) {
    return Container(database(), *database().find_apparatus(id), 298.15);
}

} // namespace

TEST_CASE("the counter counts") {
    const std::size_t before = allocations;
    const auto memory = std::make_unique<std::vector<double>>(100);
    const std::size_t after_vector = allocations;
    const std::unique_ptr<double[]> array(new double[100]);
    const std::size_t after_array = allocations;
    const std::unique_ptr<double> quiet(new (std::nothrow) double);
    const std::size_t after_nothrow = allocations;
    CHECK(memory->size() == 100);
    CHECK(array != nullptr);
    CHECK(quiet != nullptr);
    CHECK(after_vector == before + 2);
    CHECK(after_array == after_vector + 1);
    CHECK(after_nothrow == after_array + 1);
}

TEST_CASE("moving matter does not allocate") {
    const ReagentBottle acid = bottle("hcl_1M");
    const ReagentBottle salt = bottle("baso4");
    const ReagentBottle hexane = bottle("hexane");
    Container beaker = container("beaker_100");
    Container funnel = container("funnel");
    Container burette = container("burette_50");
    Container tube = container("test_tube");
    Contents spill(database());
    Contents waste(database());
    bool all_moved = true;
    double overflow_mL = 0.0;
    const auto note = [&](const Move &move) {
        all_moved = all_moved && move.ok();
        overflow_mL += move.overflow_mL;
    };

    const std::size_t before = allocations;
    for (int round = 0; round < 100; ++round) {
        note(add_reagent(acid, {burette, spill}, 20.0));
        note(add_reagent(acid, {beaker, spill}, 60.0));
        note(add_reagent(salt, {beaker, spill}, 2.0));
        note(add_reagent(hexane, {beaker, spill}, 5.0));
        beaker.contents.suspend(0.5);
        note(drain(burette, {beaker, spill}, drop_mL));
        note(drain(burette, {beaker, spill}, 5.0));
        note(pour(beaker, {funnel, spill}, 50.0));
        note(filter(funnel, {tube, spill}, 30.0)); // more than the test tube holds
        beaker.contents.settle(1.0);
        note(transfer_solid(beaker, {tube, spill}, 0.5));
        beaker.contents.set_temperature_K(350.0);
        run_over(beaker, spill);
        note(pour(tube, waste, 1000.0));
        note(pour(beaker, waste, 1000.0));
    }
    const std::size_t after = allocations;
    CHECK(after == before);
    CHECK(all_moved);
    CHECK(overflow_mL > 0.0);
}

TEST_CASE("looking at a Container does not allocate") {
    const ReagentBottle purple = bottle("kmno4_0.01M");
    const ReagentBottle salt = bottle("nacl");
    const ReagentBottle hexane = bottle("hexane");
    Container beaker = container("beaker_100");
    Contents spill(database());
    REQUIRE(add_reagent(purple, {beaker, spill}, 40.0).ok());
    REQUIRE(add_reagent(salt, {beaker, spill}, 5.0).ok());
    REQUIRE(add_reagent(hexane, {beaker, spill}, 10.0).ok());
    beaker.contents.suspend(0.5);
    std::vector<double> elements(database().elements().size(), 0.0);
    double sum = 0.0;

    const std::size_t before = allocations;
    for (int round = 0; round < 100; ++round) {
        const Appearance look = appearance_of(beaker);
        sum += look.liquids[0].color.a + look.solid.color.r;
        sum += beaker.level_mL() + beaker.surface_height_m() + beaker.headspace_pressure_kPa();
        sum += beaker.film_mL() + beaker.held_by_solid_mL();
        sum += beaker.contents.enthalpy_J() + beaker.contents.charge_mol();
        beaker.contents.add_elements_to(elements);
    }
    const std::size_t after = allocations;
    CHECK(after == before);
    CHECK(sum != 0.0);
}

TEST_CASE("a reaction step and a saved copy do not allocate") {
    // How a solver works: copy the Contents into a spare one, change the amounts, and set the
    // temperature from the enthalpy.
    const ReagentBottle acid = bottle("hcl_1M");
    Container beaker = container("beaker_100");
    Contents spill(database());
    Contents saved(database());
    REQUIRE(add_reagent(acid, {beaker, spill}, 40.0).ok());

    const std::size_t before = allocations;
    for (int round = 0; round < 100; ++round) {
        saved = beaker.contents;
        const double enthalpy = beaker.contents.enthalpy_J();
        for (double &mol : beaker.contents.amounts(Phase::aqueous)) {
            mol *= 0.999;
        }
        beaker.contents.set_enthalpy_J(enthalpy);
        beaker.contents = saved;
    }
    const std::size_t after = allocations;
    CHECK(after == before);
}

TEST_CASE("finding an equilibrium does not allocate") {
    // From the first solve on: only constructing a solver and a Speciation does.
    for (const ActivityModel model : {ActivityModel::ideal, ActivityModel::debye_huckel}) {
        EquilibriumSolver solver(real::database(), model);
        RandomContents random(7);
        constexpr std::size_t count = 200;
        std::vector<Contents> starts, others;
        for (std::size_t i = 0; i < count; ++i) {
            starts.push_back(random.any_contents());
            others.push_back(random.any_contents());
        }
        const Speciation unknown(solver);
        Speciation speciation(solver);
        Contents contents(real::database());
        int solved = 0;

        const std::size_t before = allocations;
        for (std::size_t i = 0; i < count; ++i) {
            contents = starts[i];
            speciation = unknown;
            for (int change = 0; change < 5; ++change) {
                const SolveResult result = solver.equilibrate_isothermal(contents, speciation);
                solved += result == SolveResult::solved;
                random.disturb(contents, others[i]);
            }
        }
        const std::size_t after = allocations;
        CHECK(after == before);
        CHECK(solved == 5 * static_cast<int>(count));
    }
}
