#include "doctest.h"
#include "fixtures.h"

#include "chemlab/transfer.h"

#include <cmath>
#include <limits>
#include <string>

using namespace chemlab;
using doctest::Approx;
using fixtures::database;
using fixtures::index_of;

namespace {

constexpr double celsius_25 = 298.15;

// The Containers, bottles and sinks that one test needs.
struct Bench {
    Contents spill{database(), celsius_25};
    Contents waste{database(), celsius_25};

    static Container container(std::string_view id, double temperature_K = celsius_25) {
        const Apparatus *apparatus = database().find_apparatus(id);
        REQUIRE(apparatus != nullptr);
        return Container(database(), *apparatus, temperature_K);
    }

    static ReagentBottle bottle(std::string_view id, double temperature_K = celsius_25,
                                double strength = 1.0) {
        const Reagent *reagent = database().find_reagent(id);
        REQUIRE(reagent != nullptr);
        return ReagentBottle(database(), *reagent, temperature_K, strength);
    }

    Move add(Container &to, std::string_view reagent, double quantity,
             double temperature_K = celsius_25) {
        return add_reagent(bottle(reagent, temperature_K), {to, spill}, quantity);
    }
};

double mol(const Contents &contents, std::string_view id) {
    return contents.amount(index_of(id));
}

double volume_mL(const Container &container) { return container.contents.liquid_volume_mL(); }

} // namespace

TEST_CASE("one mL of a solution holds what its label says") {
    const ReagentBottle acid = Bench::bottle("hcl_1M");
    const Contents &one_mL = acid.one_unit();
    CHECK(mol(one_mL, "H+(aq)") == Approx(0.001));
    CHECK(mol(one_mL, "Cl-(aq)") == Approx(0.001));
    CHECK(one_mL.liquid_volume_mL() == Approx(1.0).epsilon(1e-12));
    // 0.001 mol at 18 mL/mol leaves 0.982 mL for water: 0.982 * 0.997043 / 18.015 mol.
    CHECK(mol(one_mL, "H2O(l)") == Approx(0.054349).epsilon(1e-5));
    // 0.97910 g of water and 0.036458 g of HCl. The label says 1.016 g/mL.
    CHECK(one_mL.mass_g(Phase::aqueous) == Approx(1.01555).epsilon(1e-5));
}

TEST_CASE("the true concentration may differ from the label") {
    const ReagentBottle base = Bench::bottle("naoh_0.1M", celsius_25, 1.03);
    CHECK(mol(base.one_unit(), "Na+(aq)") == Approx(0.000103));
    CHECK(base.one_unit().liquid_volume_mL() == Approx(1.0).epsilon(1e-12));
    CHECK(base.strength() == 1.03);
}

TEST_CASE("one g of a solid and one mL of a pure liquid") {
    CHECK(mol(Bench::bottle("nacl").one_unit(), "NaCl(s)") == Approx(1.0 / 58.44));
    CHECK(mol(Bench::bottle("hexane").one_unit(), "C6H14(l)") == Approx(0.66 / 86.178));
    // NIST table: 0.998202 g/mL at 20 C.
    CHECK(mol(Bench::bottle("water", 293.15).one_unit(), "H2O(l)") ==
          Approx(0.998202 / 18.015).epsilon(5e-6));
}

TEST_CASE("adding a Reagent puts in the amount on its label") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    const Move move = bench.add(beaker, "hcl_1M", 25.0);
    CHECK(move.ok());
    CHECK(move.moved == 25.0);
    CHECK(move.overflow_mL == 0.0);
    CHECK(mol(beaker.contents, "Cl-(aq)") == Approx(0.025));
    CHECK(volume_mL(beaker) == Approx(25.0));

    CHECK(bench.add(beaker, "nacl", 5.844).moved == 5.844);
    CHECK(mol(beaker.contents, "NaCl(s)") == Approx(0.1));
    CHECK(beaker.contents.amounts(Phase::settled)[1] == Approx(0.1));
    CHECK(bench.spill.is_empty());
}

TEST_CASE("mixing hot and cold gives the temperature in between") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    // The same mass of water at 25 C and 45 C meets at 35 C.
    const double cold_mL = 30.0 / 0.997043;
    const double hot_mL = 30.0 / Bench::bottle("water", 318.15).one_unit().mass_g(Phase::aqueous);
    bench.add(beaker, "water", cold_mL, 298.15);
    CHECK(beaker.contents.temperature_K() == Approx(298.15));
    bench.add(beaker, "water", hot_mL, 318.15);
    CHECK(beaker.contents.temperature_K() == Approx(308.15).epsilon(1e-7));

    // 23.3386 g of BaSO4 (0.1 mol, 10.2 J/K) at 308.15 K into 60 g of water (249.79 J/K) that
    // has cooled to 298.15 K: (10.2 * 308.15 + 249.79 * 298.15) / 259.99 = 298.5423 K.
    beaker.contents.set_temperature_K(298.15);
    bench.add(beaker, "baso4", 23.3386, 308.15);
    CHECK(beaker.contents.temperature_K() == Approx(298.5423).epsilon(1e-6));
    CHECK(beaker.wall_temperature_K == celsius_25);
}

TEST_CASE("heat is conserved where the limit on the heat capacity of strong solutions holds") {
    // 2 mol of water with 1 mol of HCl: 150 - 135 = 15 J/K, which the limit raises to 75.
    Bench bench;
    Container strong = Bench::container("beaker_100");
    Container weak = Bench::container("beaker_100");
    for (const auto &[id, amount] :
         {std::pair("H2O(l)", 2.0), std::pair("H+(aq)", 1.0), std::pair("Cl-(aq)", 1.0)}) {
        strong.contents.amounts()[index_of(id)] = amount;
    }
    strong.contents.set_temperature_K(330.0);
    REQUIRE(strong.contents.heat_capacity_J_per_K() == Approx(75.0));
    bench.add(weak, "water", 50.0, 290.0);

    const auto total_J = [&] { return strong.contents.enthalpy_J() + weak.contents.enthalpy_J(); };
    const double before = total_J();
    CHECK(pour(strong, {weak, bench.spill}, 20.0).ok());
    CHECK(total_J() == Approx(before).epsilon(1e-13));
    CHECK(strong.contents.temperature_K() == Approx(330.0));
    CHECK(weak.contents.temperature_K() > 290.0);
    CHECK(weak.contents.temperature_K() < 330.0);
}

TEST_CASE("pouring moves the same share of everything dissolved") {
    Bench bench;
    Container from = Bench::container("beaker_100", 320.0);
    Container to = Bench::container("beaker_100");
    bench.add(from, "hcl_1M", 80.0, 320.0);
    const double water = mol(from.contents, "H2O(l)");

    const Move move = pour(from, {to, bench.spill}, 20.0);
    CHECK(move.ok());
    CHECK(move.moved == Approx(20.0));
    CHECK(mol(to.contents, "Cl-(aq)") == Approx(0.020));
    CHECK(mol(to.contents, "H2O(l)") == Approx(water / 4));
    CHECK(mol(from.contents, "Cl-(aq)") == Approx(0.060));
    CHECK(volume_mL(from) == Approx(60.0));
    CHECK(to.contents.temperature_K() == Approx(320.0));
    CHECK(from.contents.temperature_K() == Approx(320.0));
    CHECK(to.wall_temperature_K == celsius_25);
}

TEST_CASE("pouring takes the top liquid layer first") {
    Bench bench;
    Container from = Bench::container("beaker_100");
    Container to = Bench::container("beaker_100");
    bench.add(from, "water", 40.0);
    bench.add(from, "hexane", 10.0);
    CHECK(pour(from, {to, bench.spill}, 6.0).moved == Approx(6.0));
    CHECK(to.contents.volume_mL(Phase::organic) == Approx(6.0));
    CHECK(to.contents.volume_mL(Phase::aqueous) == 0.0);

    // The last 4 mL of hexane, then 5 mL of water. None of the hexane is left behind.
    CHECK(pour(from, {to, bench.spill}, 9.0).moved == Approx(9.0));
    CHECK(to.contents.volume_mL(Phase::organic) == Approx(10.0));
    CHECK(to.contents.volume_mL(Phase::aqueous) == Approx(5.0));
    CHECK(mol(from.contents, "C6H14(l)") == 0.0);

    // Dichloromethane lies below water, so the water goes first.
    Container denser = Bench::container("beaker_100");
    Container receiver = Bench::container("beaker_100");
    bench.add(denser, "dichloromethane", 10.0);
    bench.add(denser, "water", 40.0);
    pour(denser, {receiver, bench.spill}, 15.0);
    CHECK(receiver.contents.volume_mL(Phase::aqueous) == Approx(15.0));
    CHECK(receiver.contents.volume_mL(Phase::organic) == 0.0);
}

TEST_CASE("settled solid stays behind and suspended solid travels") {
    Bench bench;
    Container from = Bench::container("beaker_100");
    Container to = Bench::container("beaker_100");
    bench.add(from, "water", 80.0);
    bench.add(from, "baso4", 2.33386); // 0.01 mol
    from.contents.suspend(0.6);        // 0.006 mol floating, 0.004 mol on the bottom

    // What is poured is water with solid in it: 80 mL and 0.006 * 233.386 / 4.5 = 0.311181 mL.
    // A quarter of that:
    CHECK(pour(from, {to, bench.spill}, 20.077795).moved == Approx(20.077795));
    CHECK(to.level_mL() == Approx(20.077795));
    CHECK(to.contents.liquid_volume_mL() == Approx(20.0));
    CHECK(to.contents.amounts(Phase::suspended)[0] == Approx(0.0015));
    CHECK(to.contents.amounts(Phase::settled)[0] == 0.0);
    CHECK(from.contents.amounts(Phase::suspended)[0] == Approx(0.0045));
    CHECK(from.contents.amounts(Phase::settled)[0] == Approx(0.004));
}

TEST_CASE("a precipitate stays in the water when the hexane above it is poured off") {
    Bench bench;
    Container from = Bench::container("beaker_100");
    Container to = Bench::container("beaker_100");
    bench.add(from, "water", 40.0);
    bench.add(from, "baso4", 1.0);
    from.contents.suspend(1.0);
    bench.add(from, "hexane", 10.0);
    pour(from, {to, bench.spill}, 10.0);
    CHECK(mol(to.contents, "BaSO4(s)") == 0.0);
}

TEST_CASE("an emptied Container keeps a film") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "hcl_1M", 100.0);
    // 100 mL touches 6.25 pi = 19.635 cm2 of bottom and 2 V / r = 80 cm2 of wall. On a wall
    // 8 cm high the mean thickness is 2/3 sqrt(8.924e-7 * 0.08 / (9.80665 * 10)) m = 17.988 um.
    // 99.635 cm2 * 17.988e-4 cm = 0.17922 mL.
    CHECK(beaker.film_mL() == Approx(0.17922).epsilon(1e-4));
    const Move move = pour(beaker, bench.waste, 1000.0);
    CHECK(move.ok());
    CHECK(move.moved == Approx(100.0 - 0.17922).epsilon(1e-6));
    CHECK(volume_mL(beaker) == Approx(0.17922).epsilon(1e-4));
    // The film is the same 1 M acid.
    CHECK(mol(beaker.contents, "Cl-(aq)") == Approx(0.17922e-3).epsilon(1e-4));

    const Move again = pour(beaker, bench.waste, 10.0);
    CHECK_FALSE(again.ok());
    CHECK(again.refusal == Refusal::only_film);
    CHECK(again.moved == 0.0);
}

TEST_CASE("many small pours leave the same film as one large one") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "hcl_1M", 100.0);
    int pours = 0;
    while (pour(beaker, bench.waste, 0.37).ok()) {
        REQUIRE(++pours < 1000);
    }
    // 99.82078 / 0.37 = 269.8, so the 270th takes the rest.
    CHECK(pours == 270);
    CHECK(volume_mL(beaker) == Approx(0.17922).epsilon(1e-4));
}

TEST_CASE("little liquid wets little wall") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "water", 2.0);
    // 19.635 cm2 of bottom + 2 * 2 / 2.5 = 1.6 cm2 of wall, times 17.988e-4 cm.
    pour(beaker, bench.waste, 1000.0);
    CHECK(volume_mL(beaker) == Approx(0.038197).epsilon(1e-4));
}

TEST_CASE("rinsing dilutes the film") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "hcl_1M", 100.0);
    pour(beaker, bench.waste, 1000.0);
    double left = mol(beaker.contents, "Cl-(aq)");
    for (int rinse = 0; rinse < 3; ++rinse) {
        bench.add(beaker, "water", 20.0);
        pour(beaker, bench.waste, 1000.0);
        // Of 20.17922 mL, 0.17922 mL stays: 1 part in 112.6.
        CHECK(mol(beaker.contents, "Cl-(aq)") == Approx(left / 112.595).epsilon(1e-4));
        left = mol(beaker.contents, "Cl-(aq)");
    }
}

TEST_CASE("the liquid between the grains of a settled solid cannot be poured off") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "water", 50.0);
    bench.add(beaker, "baso4", 45.0); // 10 mL of solid, 8.5185 mL of gaps
    const double film = beaker.film_mL();
    pour(beaker, bench.waste, 1000.0);
    CHECK(volume_mL(beaker) == Approx(8.5185 + film).epsilon(1e-5));
    CHECK(mol(beaker.contents, "BaSO4(s)") == Approx(45.0 / 233.386));
}

TEST_CASE("a burette drains from the bottom and leaves nothing") {
    Bench bench;
    Container burette = Bench::container("burette_50");
    Container flask = Bench::container("beaker_100");
    bench.add(burette, "naoh_0.1M", 50.0);
    CHECK(drain(burette, {flask, bench.spill}, 21.35).moved == Approx(21.35));
    CHECK(mol(flask.contents, "OH-(aq)") == Approx(0.002135));
    for (int drop = 0; drop < 20; ++drop) {
        CHECK(drain(burette, {flask, bench.spill}, drop_mL).moved == Approx(0.05));
    }
    CHECK(volume_mL(flask) == Approx(22.35));
    CHECK(volume_mL(burette) == Approx(27.65));

    CHECK(drain(burette, {flask, bench.spill}, 100.0).moved == Approx(27.65));
    CHECK(burette.contents.is_empty()); // exactly, not nearly
    CHECK(drain(burette, {flask, bench.spill}, drop_mL).refusal == Refusal::no_liquid);
}

TEST_CASE("a remainder too small to see goes along") {
    Bench bench;
    Container burette = Bench::container("burette_50");
    bench.add(burette, "naoh_0.1M", 10.0);
    CHECK(drain(burette, bench.waste, 10.0 - 1e-9).ok());
    CHECK(burette.contents.is_empty());
}

TEST_CASE("draining takes the bottom liquid layer first") {
    Bench bench;
    Container burette = Bench::container("burette_50");
    Container flask = Bench::container("beaker_100");
    bench.add(burette, "hexane", 10.0);
    bench.add(burette, "water", 20.0);
    drain(burette, {flask, bench.spill}, 15.0);
    CHECK(flask.contents.volume_mL(Phase::aqueous) == Approx(15.0));
    CHECK(flask.contents.volume_mL(Phase::organic) == 0.0);
    drain(burette, {flask, bench.spill}, 7.0);
    CHECK(flask.contents.volume_mL(Phase::aqueous) == Approx(20.0));
    CHECK(flask.contents.volume_mL(Phase::organic) == Approx(2.0));
}

TEST_CASE("filter paper keeps every solid, still wet") {
    Bench bench;
    Container funnel = Bench::container("funnel");
    Container flask = Bench::container("beaker_100");
    bench.add(funnel, "hcl_1M", 40.0);
    bench.add(funnel, "baso4", 4.5); // 1 mL of solid, 0.46 / 0.54 = 0.85185 mL of gaps
    funnel.contents.suspend(1.0);
    const double film = funnel.film_mL();

    filter(funnel, {flask, bench.spill}, 10.0);
    CHECK(mol(flask.contents, "BaSO4(s)") == 0.0);
    CHECK(mol(flask.contents, "Cl-(aq)") == Approx(0.010));

    // Nobody has to wait for the solid to settle: it lands on the paper as the liquid passes.
    CHECK(filter(funnel, {flask, bench.spill}, 1000.0).ok());
    CHECK(funnel.contents.amounts(Phase::settled)[0] == Approx(4.5 / 233.386));
    CHECK(funnel.contents.amounts(Phase::suspended)[0] == 0.0);
    CHECK(mol(flask.contents, "BaSO4(s)") == 0.0);
    CHECK(volume_mL(funnel) == Approx(0.85185 + film).epsilon(1e-5));
    CHECK(filter(funnel, {flask, bench.spill}, 1.0).refusal == Refusal::only_film);
}

TEST_CASE("solid lands on the filter paper as fast as the liquid passes") {
    Bench bench;
    Container funnel = Bench::container("funnel");
    bench.add(funnel, "water", 40.0);
    bench.add(funnel, "baso4", 4.5);
    funnel.contents.suspend(1.0);
    // In the end 0.85185 mL stays between the grains, besides the film.
    const double passes = 40.0 - 0.8518519 - funnel.film_mL();
    CHECK(filter(funnel, bench.waste, passes / 4).ok());
    CHECK(funnel.contents.amounts(Phase::settled)[0] == Approx(4.5 / 233.386 / 4));
    CHECK(filter(funnel, bench.waste, passes / 4).ok());
    CHECK(funnel.contents.amounts(Phase::settled)[0] == Approx(4.5 / 233.386 / 2));

    // Many small steps end where a single large one does.
    int steps = 0;
    while (filter(funnel, bench.waste, 0.1).ok()) {
        REQUIRE(++steps < 1000);
    }
    CHECK(funnel.contents.amounts(Phase::suspended)[0] == 0.0);
    CHECK(volume_mL(funnel) == Approx(0.8518519 + funnel.film_mL()).epsilon(1e-6));
}

TEST_CASE("dry solid is moved by mass") {
    Bench bench;
    Container from = Bench::container("beaker_100");
    Container to = Bench::container("beaker_100");
    bench.add(from, "nacl", 3.0);
    bench.add(from, "baso4", 1.0);
    CHECK(transfer_solid(from, {to, bench.spill}, 1.0).moved == Approx(1.0));
    // A quarter of each.
    CHECK(mol(to.contents, "NaCl(s)") == Approx(0.75 / 58.44));
    CHECK(mol(to.contents, "BaSO4(s)") == Approx(0.25 / 233.386));
    // More than there is: all of it, with nothing left over.
    CHECK(transfer_solid(from, {to, bench.spill}, 10.0).moved == Approx(3.0));
    CHECK(from.contents.is_empty());
    CHECK(transfer_solid(from, {to, bench.spill}, 1.0).refusal == Refusal::no_solid);
}

TEST_CASE("wet solid takes along the liquid between its grains") {
    Bench bench;
    Container from = Bench::container("beaker_100");
    Container to = Bench::container("beaker_100");
    bench.add(from, "water", 50.0);
    bench.add(from, "baso4", 45.0); // 10 mL of solid, 8.5185 mL of gaps
    CHECK(transfer_solid(from, {to, bench.spill}, 9.0).moved == Approx(9.0)); // a fifth
    CHECK(mol(to.contents, "BaSO4(s)") == Approx(9.0 / 233.386));
    CHECK(volume_mL(to) == Approx(8.5185 / 5).epsilon(1e-5));

    // After pouring off, scraping out all the solid leaves only the film.
    pour(from, bench.waste, 1000.0);
    const double film = from.film_mL();
    CHECK(transfer_solid(from, {to, bench.spill}, 1000.0).moved == Approx(36.0));
    CHECK(volume_mL(from) == Approx(film));
    CHECK(mol(from.contents, "BaSO4(s)") == 0.0);
}

TEST_CASE("solid that is still floating cannot be picked up") {
    Bench bench;
    Container from = Bench::container("beaker_100");
    bench.add(from, "water", 50.0);
    bench.add(from, "baso4", 1.0);
    from.contents.suspend(1.0);
    CHECK(transfer_solid(from, bench.waste, 1.0).refusal == Refusal::no_solid);
}

TEST_CASE("what does not fit runs over the rim") {
    Bench bench;
    Container beaker = Bench::container("beaker_100"); // 157.0796 mL to the rim
    const Move move = bench.add(beaker, "hcl_1M", 200.0);
    CHECK(move.moved == 200.0);
    CHECK(move.overflow_mL == Approx(42.9204).epsilon(1e-6));
    CHECK(volume_mL(beaker) == Approx(157.0796).epsilon(1e-6));
    CHECK(bench.spill.liquid_volume_mL() == Approx(42.9204).epsilon(1e-6));
    CHECK(mol(beaker.contents, "Cl-(aq)") + mol(bench.spill, "Cl-(aq)") == Approx(0.2));

    // Pouring into a full Container spills just as much.
    Container from = Bench::container("beaker_100");
    bench.add(from, "water", 30.0);
    const Move second = pour(from, {beaker, bench.spill}, 10.0);
    CHECK(second.moved == Approx(10.0));
    CHECK(second.overflow_mL == Approx(10.0));
    CHECK(volume_mL(beaker) == Approx(157.0796).epsilon(1e-6));
}

TEST_CASE("a solid dropped into a full Container pushes liquid out") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "water", 157.0796);
    const Move move = bench.add(beaker, "baso4", 45.0); // 10 mL
    CHECK(move.overflow_mL == Approx(10.0).epsilon(1e-5));
    CHECK(mol(beaker.contents, "BaSO4(s)") == Approx(45.0 / 233.386));
    CHECK(mol(bench.spill, "BaSO4(s)") == 0.0);
}

TEST_CASE("a suspension runs over until the Container is just full") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "water", 150.0);
    bench.add(beaker, "baso4", 9.0); // 2 mL
    beaker.contents.suspend(1.0);
    // 162 mL in all, of which 162 - 157.0796 = 4.9204 mL has to go, solid included.
    const Move move = bench.add(beaker, "water", 10.0);
    CHECK(move.overflow_mL == Approx(4.9204).epsilon(1e-5));
    CHECK(beaker.level_mL() == Approx(157.0796).epsilon(1e-6));
    CHECK(mol(bench.spill, "BaSO4(s)") == Approx(9.0 / 233.386 * 4.9204 / 162.0).epsilon(1e-5));
}

TEST_CASE("solid heaped above the rim falls off") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    // 1000 g of NaCl is 500 mL of salt and 500 / 0.54 = 925.9 mL with its gaps.
    bench.add(beaker, "nacl", 1000.0);
    CHECK(beaker.level_mL() == Approx(157.0796).epsilon(1e-6));
    CHECK(mol(beaker.contents, "NaCl(s)") == Approx(157.0796 * 0.54 * 2.0 / 58.44).epsilon(1e-6));
    CHECK(mol(beaker.contents, "NaCl(s)") + mol(bench.spill, "NaCl(s)") == Approx(1000.0 / 58.44));
}

TEST_CASE("a heap keeps the water that fits between its grains") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "water", 100.0);
    // Far more salt than fits. Up to the rim there is room for 0.54 * 157.0796 mL of grains and
    // 0.46 * 157.0796 = 72.2566 mL of water between them. The other 27.7434 mL runs over.
    const Move move = bench.add(beaker, "nacl", 1000.0);
    CHECK(move.overflow_mL == Approx(27.7434).epsilon(1e-5));
    CHECK(volume_mL(beaker) == Approx(72.2566).epsilon(1e-5));
    CHECK(mol(beaker.contents, "NaCl(s)") == Approx(157.0796 * 0.54 * 2.0 / 58.44).epsilon(1e-6));
    CHECK(beaker.level_mL() == Approx(157.0796).epsilon(1e-6));
}

TEST_CASE("water that sinks into a heap wets the wall only as high as it stands") {
    Bench bench;
    Container beaker = Bench::container("beaker_100");
    bench.add(beaker, "nacl", 50.0); // 46.3 mL with its gaps
    bench.add(beaker, "water", 5.0);
    // 5 mL fills the gaps of 5 / 0.46 = 10.8696 mL of the heap. That touches 19.635 cm2 of
    // bottom and 2 * 10.8696 / 2.5 = 8.6957 cm2 of wall, times 17.988e-4 cm.
    CHECK(beaker.film_mL() == Approx(0.050960).epsilon(1e-4));
}

TEST_CASE("a full flask runs over when it is warmed") {
    Bench bench;
    Container beaker = Bench::container("beaker_100", 277.15);
    bench.add(beaker, "water", 157.0796, 277.15);
    CHECK(run_over(beaker, bench.spill) == Approx(0.0));
    beaker.contents.set_temperature_K(303.15);
    // NIST table: 0.999972 g/mL at 4 C, 0.995645 g/mL at 30 C.
    CHECK(run_over(beaker, bench.spill) ==
          Approx(157.0796 * (0.999972 / 0.995645 - 1.0)).epsilon(1e-3));
    CHECK(bench.spill.temperature_K() == Approx(303.15));
}

TEST_CASE("gas stays in its Container") {
    Bench bench;
    Container from = Bench::container("beaker_100");
    Container to = Bench::container("beaker_100");
    bench.add(from, "water", 50.0);
    from.contents.amounts()[index_of("O2(g)")] = 0.004;
    pour(from, {to, bench.spill}, 1000.0);
    CHECK(mol(from.contents, "O2(g)") == 0.004);
    CHECK(mol(to.contents, "O2(g)") == 0.0);
}

TEST_CASE("impossible requests are refused with a reason and change nothing") {
    Bench bench;
    Container from = Bench::container("beaker_100");
    Container to = Bench::container("beaker_100");
    CHECK(pour(from, {to, bench.spill}, 10.0).refusal == Refusal::no_liquid);
    bench.add(from, "water", 50.0);
    bench.add(from, "nacl", 1.0);
    const double water = mol(from.contents, "H2O(l)");

    for (const double amount : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN(),
                                std::numeric_limits<double>::infinity()}) {
        CAPTURE(amount);
        CHECK(pour(from, {to, bench.spill}, amount).refusal == Refusal::bad_amount);
        CHECK(drain(from, {to, bench.spill}, amount).refusal == Refusal::bad_amount);
        CHECK(filter(from, {to, bench.spill}, amount).refusal == Refusal::bad_amount);
        CHECK(transfer_solid(from, {to, bench.spill}, amount).refusal == Refusal::bad_amount);
        CHECK(bench.add(from, "water", amount).refusal == Refusal::bad_amount);
    }
    CHECK(pour(from, {from, bench.spill}, 10.0).refusal == Refusal::same_container);

    to.stoppered = true;
    CHECK(pour(from, {to, bench.spill}, 10.0).refusal == Refusal::stoppered);
    CHECK(bench.add(to, "water", 10.0).refusal == Refusal::stoppered);
    to.stoppered = false;
    from.stoppered = true;
    CHECK(pour(from, {to, bench.spill}, 10.0).refusal == Refusal::stoppered);
    CHECK(transfer_solid(from, {to, bench.spill}, 1.0).refusal == Refusal::stoppered);

    CHECK(mol(from.contents, "H2O(l)") == water);
    CHECK(to.contents.is_empty());
    CHECK(bench.spill.is_empty());
}

TEST_CASE("every refusal has words for the student") {
    CHECK(std::string(explain(Refusal::none)) == "");
    for (const Refusal refusal :
         {Refusal::bad_amount, Refusal::same_container, Refusal::stoppered, Refusal::no_liquid,
          Refusal::only_film, Refusal::no_solid}) {
        CHECK(std::string(explain(refusal)).size() > 10);
    }
}
