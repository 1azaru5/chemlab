// Long random sequences of everything a student can do with matter. Whatever happens, no
// Substance, no charge and no heat may appear or vanish.
//
// The expected totals are kept here, from the numbers in the fixture and nothing else.

#include "doctest.h"
#include "fixtures.h"

#include "chemlab/transfer.h"
#include "chemlab/water.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace chemlab;
using fixtures::database;
using fixtures::index_of;

namespace {

// The heat capacities and molar volumes of the fixture, copied by hand.
const std::map<std::string, double, std::less<>> heat_capacity = {
    {"H2O(l)", 75},     {"H+(aq)", 0},    {"OH-(aq)", -150}, {"Na+(aq)", 45},
    {"Cl-(aq)", -135},  {"K+(aq)", 22},   {"MnO4-(aq)", -82}, {"C6H14(l)", 195},
    {"CH2Cl2(l)", 101}, {"BaSO4(s)", 102}, {"NaCl(s)", 50},   {"C2H5OH(l)", 112}};

struct Part {
    const char *substance;
    double mol;
};

// What one mL or one g of each Reagent contains, worked out from the fixture.
std::vector<Part> one_unit(const std::string &reagent, double temperature_K) {
    const double water_mol_per_mL = water_density_g_per_mL(temperature_K) / 18.015;
    if (reagent == "water") {
        return {{"H2O(l)", water_mol_per_mL}};
    }
    if (reagent == "hcl_1M") { // 0.018 mL of each mL is taken up by the ions
        return {{"H+(aq)", 1e-3}, {"Cl-(aq)", 1e-3}, {"H2O(l)", 0.982 * water_mol_per_mL}};
    }
    if (reagent == "naoh_0.1M") { // -1 and -4 mL/mol: room for 1.0005 mL of water
        return {{"Na+(aq)", 1e-4}, {"OH-(aq)", 1e-4}, {"H2O(l)", 1.0005 * water_mol_per_mL}};
    }
    if (reagent == "kmno4_0.01M") { // 9 and 43 mL/mol
        return {{"K+(aq)", 1e-5}, {"MnO4-(aq)", 1e-5}, {"H2O(l)", 0.99948 * water_mol_per_mL}};
    }
    if (reagent == "nacl") {
        return {{"NaCl(s)", 1 / 58.44}};
    }
    if (reagent == "baso4") {
        return {{"BaSO4(s)", 1 / 233.386}};
    }
    if (reagent == "hexane") {
        return {{"C6H14(l)", 0.66 / 86.178}};
    }
    if (reagent == "ethanol") {
        return {{"C2H5OH(l)", 0.80 / 46.069}};
    }
    REQUIRE(reagent == "dichloromethane");
    return {{"CH2Cl2(l)", 1.33 / 84.927}};
}

const std::vector<std::string> reagents = {"water",  "hcl_1M", "naoh_0.1M",       "kmno4_0.01M",
                                           "nacl",   "baso4",  "hexane",          "dichloromethane",
                                           "ethanol"};

struct World {
    explicit World(unsigned seed) : random(seed) {
        for (const char *id : {"beaker_100", "beaker_100", "test_tube", "test_tube", "burette_50",
                               "funnel", "beaker_100", "burette_50"}) {
            containers.emplace_back(database(), *database().find_apparatus(id), 298.15);
        }
        for (const std::string &id : reagents) {
            for (const double temperature : {278.15, 298.15, 358.15}) {
                bottles.emplace_back(database(), *database().find_reagent(id), temperature);
            }
        }
    }

    Container &any_container() { return containers[random() % containers.size()]; }
    // Between a nanolitre and a litre, every size equally likely.
    double any_amount() {
        return std::pow(10.0, std::uniform_real_distribution<double>(-6.0, 3.0)(random));
    }
    double any_fraction() { return std::uniform_real_distribution<double>(0.0, 1.0)(random); }

    template <typename Visit>
    void visit_all(Visit &&visit) const {
        for (const Container &container : containers) {
            visit(container.contents);
        }
        visit(waste);
        visit(spill);
    }

    // Heat above 25 C, added up in the order of the list and not of the slots.
    static long double heat_of(const Contents &contents) {
        long double sum = 0;
        for (const auto &[id, per_K] : heat_capacity) {
            sum += static_cast<long double>(contents.amount(index_of(id))) * per_K;
        }
        return sum * (contents.temperature_K() - 298.15);
    }

    void add_something() {
        const ReagentBottle &bottle = bottles[random() % bottles.size()];
        const double quantity = any_amount();
        const Move move = add_reagent(bottle, {any_container(), spill}, quantity);
        REQUIRE(move.ok());
        REQUIRE(move.moved == quantity);
        const double temperature = bottle.one_unit().temperature_K();
        for (const Part &part : one_unit(bottle.reagent().id, temperature)) {
            const long double mol = static_cast<long double>(part.mol) * quantity;
            expected_mol[part.substance] += mol;
            const long double heat = mol * heat_capacity.at(part.substance) * (temperature - 298.15);
            expected_heat_J += heat;
            gross_heat_J += std::abs(heat);
        }
    }

    void warm_something() {
        Container &container = any_container();
        Contents &contents = container.contents;
        const double temperature = std::uniform_real_distribution<double>(275.0, 370.0)(random);
        const long double before = heat_of(contents);
        contents.set_temperature_K(temperature);
        const long double change = heat_of(contents) - before;
        expected_heat_J += change;
        gross_heat_J += std::abs(change);
        run_over(container, spill); // it has expanded
    }

    // One random action. Counts the ones that moved something and every kind of refusal.
    void act() {
        const unsigned kind = random() % 16;
        if (kind < 3) {
            add_something();
            ++done["add"];
            return;
        }
        if (kind == 3) {
            warm_something();
            ++done["warm"];
            return;
        }
        Container &from = any_container();
        if (kind == 4) {
            from.contents.suspend(any_fraction());
            ++done["suspend"];
            return;
        }
        if (kind == 5) {
            from.contents.settle(random() % 2 == 0 ? 1.0 : any_fraction());
            run_over(from, spill); // settled solid takes up more room than suspended solid
            ++done["settle"];
            return;
        }
        Container &to = any_container();
        const Destination destination =
            random() % 5 == 0 ? Destination(waste) : Destination(to, spill);
        const double amount = any_amount();
        Move move;
        std::string name;
        if (kind < 9) {
            name = "pour";
            move = pour(from, destination, amount);
        } else if (kind < 11) {
            name = "drain";
            move = drain(from, destination, amount);
        } else if (kind == 11) {
            name = "drop";
            move = drain(from, destination, drop_mL);
        } else if (kind == 12) {
            name = "filter";
            move = filter(from, destination, amount);
        } else {
            name = "transfer_solid";
            move = transfer_solid(from, destination, amount);
        }
        REQUIRE(move.moved >= 0.0);
        if (move.ok()) {
            REQUIRE(move.moved > 0.0);
            ++done[name];
            if (move.overflow_mL > 0.0) {
                ++done["overflow"];
            }
        } else {
            REQUIRE(move.moved == 0.0);
            ++done[explain(move.refusal)];
        }
    }

    // True for every single step.
    void check_sound() const {
        visit_all([](const Contents &contents) {
            for (const double mol : contents.amounts()) {
                REQUIRE(mol >= 0.0); // also fails for NaN
            }
            // Mixing never leaves the range of what was mixed.
            REQUIRE(contents.temperature_K() > 275.0 - 1e-9);
            REQUIRE(contents.temperature_K() < 370.0 + 1e-9);
        });
        for (const Container &container : containers) {
            REQUIRE(container.level_mL() <= container.profile().brim_mL() + 2e-6);
        }
    }

    void check_conserved() const {
        for (const Substance &substance : database().substances()) {
            CAPTURE(substance.id);
            long double total = 0;
            visit_all([&](const Contents &contents) {
                total += contents.amount(index_of(substance.id));
            });
            const auto expected = expected_mol.find(substance.id);
            if (expected == expected_mol.end()) {
                CHECK(total == 0.0L);
            } else {
                CHECK(static_cast<double>(std::abs(total - expected->second) / expected->second) <
                      1e-12);
            }
        }
        long double heat = 0;
        visit_all([&](const Contents &contents) {
            heat += heat_of(contents);
            // Every Reagent is neutral, so everything ever made from them is too.
            double ions = 0.0;
            for (std::size_t i = 0; i < contents.amounts().size(); ++i) {
                ions += contents.amounts()[i] * std::abs(database().by_slot().charge[i]);
            }
            CHECK(std::abs(contents.charge_mol()) <= 1e-12 * ions);
        });
        CHECK(static_cast<double>(std::abs(heat - expected_heat_J) / gross_heat_J) < 1e-12);
    }

    std::mt19937 random;
    std::vector<Container> containers;
    std::vector<ReagentBottle> bottles;
    Contents waste{database(), 298.15};
    Contents spill{database(), 298.15};
    std::map<std::string, long double, std::less<>> expected_mol;
    long double expected_heat_J = 0;
    long double gross_heat_J = 0; // without regard to sign: the scale for rounding errors
    std::map<std::string, int> done;
};

} // namespace

TEST_CASE("nothing appears or vanishes in thousands of random actions") {
    for (const unsigned seed : {1u, 2u, 3u, 4u}) {
        CAPTURE(seed);
        World world(seed);
        for (int step = 1; step <= 10000; ++step) {
            world.act();
            world.check_sound();
            if (step % 500 == 0) {
                CAPTURE(step);
                world.check_conserved();
            }
        }
        // The sequence is only a test of what it reached.
        for (const char *action : {"add", "warm", "suspend", "settle", "pour", "drain", "drop",
                                   "filter", "transfer_solid", "overflow"}) {
            CAPTURE(action);
            CHECK(world.done[action] > 50);
        }
        for (const Refusal refusal : {Refusal::same_container, Refusal::no_liquid,
                                      Refusal::only_film, Refusal::no_solid}) {
            CAPTURE(explain(refusal));
            CHECK(world.done[explain(refusal)] > 5);
        }
    }
}

TEST_CASE("after any history, emptying a Container leaves only a film") {
    for (const unsigned seed : {11u, 12u, 13u}) {
        CAPTURE(seed);
        World world(seed);
        for (int step = 0; step < 2000; ++step) {
            world.act();
        }
        for (Container &container : world.containers) {
            CAPTURE(container.apparatus().id);
            container.contents.settle(1.0);
            pour(container, world.waste, 1e6);
            transfer_solid(container, world.waste, 1e6);
            pour(container, world.waste, 1e6);
            CHECK(container.contents.amounts(Phase::settled)[0] == 0.0);
            CHECK(container.contents.liquid_volume_mL() <= container.film_mL() + 1e-6);
            // Most of all in a burette, which is 60 cm tall and 1.1 cm wide.
            CHECK(container.film_mL() < 0.02 * container.profile().brim_mL());
        }
        world.check_conserved();
    }
}
