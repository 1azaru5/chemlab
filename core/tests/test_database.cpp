#include "doctest.h"
#include "fixtures.h"

#include <array>
#include <cmath>
#include <numbers>
#include <string>

using namespace chemlab;
using doctest::Approx;
using fixtures::database;
using fixtures::index_of;

TEST_CASE("a complete set of data files loads without errors") {
    const LoadedData loaded = load_database(fixtures::files());
    CHECK(describe(loaded.errors) == "");
    REQUIRE(loaded.database != nullptr);
    CHECK(loaded.database->sources().size() == 1);
    CHECK(loaded.database->elements().size() == 11);
    CHECK(loaded.database->substances().size() == 18);
    CHECK(loaded.database->equilibria().size() == 2);
    CHECK(loaded.database->half_reactions().size() == 1);
    CHECK(loaded.database->curated_reactions().size() == 1);
    CHECK(loaded.database->reagents().size() == 9);
    CHECK(loaded.database->apparatus().size() == 5);
}

TEST_CASE("molar masses are added up from the Elements") {
    const auto molar_mass = [](std::string_view id) {
        return database().substance(index_of(id)).molar_mass_g;
    };
    CHECK(molar_mass("H2O(l)") == Approx(2 * 1.008 + 15.999));
    CHECK(molar_mass("BaSO4(s)") == Approx(137.33 + 32.06 + 4 * 15.999));
    CHECK(molar_mass("MnO4-(aq)") == Approx(54.938 + 4 * 15.999));
    CHECK(molar_mass("CuSO4:5H2O(s)") == Approx(63.546 + 32.06 + 9 * 15.999 + 10 * 1.008));
}

TEST_CASE("every Phase is one unbroken run of slots") {
    const Database &data = database();
    CHECK(data.substance(water_index).id == "H2O(l)");

    // Counted by hand from the fixture: water, ethanol and 8 ions; hexane and
    // dichloromethane; 2 gases; 4 solids, which have a second slot for when they are
    // suspended.
    const SlotRange aqueous = data.slots(Phase::aqueous);
    const SlotRange organic = data.slots(Phase::organic);
    const SlotRange gas = data.slots(Phase::gas);
    const SlotRange settled = data.slots(Phase::settled);
    const SlotRange suspended = data.slots(Phase::suspended);
    CHECK(aqueous.first == 0);
    CHECK(aqueous.count == 10);
    CHECK(organic.first == 10);
    CHECK(organic.count == 2);
    CHECK(gas.first == 12);
    CHECK(gas.count == 2);
    CHECK(settled.first == 14);
    CHECK(settled.count == 4);
    CHECK(suspended.first == 18);
    CHECK(suspended.count == 4);
    CHECK(data.slot_count() == 22);

    const auto in = [](SlotRange range, std::size_t slot) {
        return slot >= range.first && slot < range.first + range.count;
    };
    CHECK(in(aqueous, index_of("H2O(l)")));
    CHECK(in(aqueous, index_of("C2H5OH(l)")));
    CHECK(in(aqueous, index_of("SO4-2(aq)")));
    CHECK(in(organic, index_of("C6H14(l)")));
    CHECK(in(organic, index_of("CH2Cl2(l)")));
    CHECK(in(gas, index_of("O2(g)")));
    CHECK(in(settled, index_of("BaSO4(s)")));

    // The dissolved Substances are an unbroken run of their own inside the aqueous Phase.
    const SlotRange solutes = data.solutes();
    CHECK(solutes.count == 8);
    for (std::size_t slot = 0; slot < solutes.count; ++slot) {
        CHECK(data.substance(static_cast<SubstanceIndex>(solutes.first + slot)).form ==
              SubstanceForm::aqueous);
    }
}

TEST_CASE("an id finds its Substance and an unknown id finds nothing") {
    const Database &data = database();
    for (std::size_t i = 0; i < data.substances().size(); ++i) {
        CHECK(data.find_substance(data.substances()[i].id) == static_cast<SubstanceIndex>(i));
    }
    CHECK_FALSE(data.find_substance("Unobtainium(s)").has_value());
    CHECK(data.find_reagent("no_such_reagent") == nullptr);
    CHECK(data.find_apparatus("no_such_apparatus") == nullptr);
}

TEST_CASE("values are converted to the units of the library") {
    const Substance &barite = database().substance(index_of("BaSO4(s)"));
    CHECK(barite.name == "barium sulfate");
    CHECK(barite.display == "BaSO₄(s)");
    CHECK(barite.enthalpy_of_formation_J.value() == Approx(-1473000.0));
    CHECK(barite.entropy_J_per_K.value() == Approx(132.0));
    CHECK(barite.heat_capacity_J_per_K.value() == Approx(102.0));
    CHECK(barite.density_g_per_mL.value() == Approx(4.5));
    CHECK_FALSE(barite.absorptivity.has_value());

    const Substance &permanganate = database().substance(index_of("MnO4-(aq)"));
    CHECK(permanganate.charge == -1);
    CHECK(permanganate.molar_volume_mL.value() == Approx(43.0));
    REQUIRE(permanganate.absorptivity.has_value());
    CHECK(permanganate.absorptivity->at(1) == Approx(2000.0));

    const Substance &sodium = database().substance(index_of("Na+(aq)"));
    REQUIRE(sodium.activity.has_value());
    CHECK(sodium.activity->a == Approx(4.0));
    CHECK(sodium.activity->b == Approx(0.075));
}

TEST_CASE("the flat arrays hold the same values as the records") {
    const Database &data = database();
    const SlotProperties &by_slot = data.by_slot();
    const std::size_t barite = index_of("BaSO4(s)");
    // Molar volume of a solid: 233.386 g/mol / 4.5 g/mL = 51.8636 mL/mol.
    CHECK(by_slot.molar_volume_mL[barite] == Approx(51.8636).epsilon(1e-5));
    CHECK(by_slot.molar_mass_g[barite] == Approx(233.386));
    CHECK(by_slot.heat_capacity_J_per_K[barite] == Approx(102.0));
    CHECK(by_slot.enthalpy_J[barite] == Approx(-1473000.0));

    // A suspended solid has the same properties as a settled one.
    const std::size_t also_barite = data.suspended_slot(index_of("BaSO4(s)"));
    CHECK(also_barite == barite + data.slots(Phase::settled).count);
    CHECK(by_slot.molar_volume_mL[also_barite] == by_slot.molar_volume_mL[barite]);
    CHECK(by_slot.molar_mass_g[also_barite] == by_slot.molar_mass_g[barite]);

    const std::size_t sulfate = index_of("SO4-2(aq)");
    CHECK(by_slot.charge[sulfate] == -2.0);
    CHECK(by_slot.molar_volume_mL[sulfate] == Approx(14.0));
    // The volume of water depends on temperature, so it is never read from this array.
    CHECK(by_slot.molar_volume_mL[water_index] == 0.0);
}

TEST_CASE("reactions keep their Substances and coefficients") {
    const Database &data = database();
    const Equilibrium &barite = data.equilibria()[1];
    CHECK(barite.id == "barite");
    CHECK(barite.defines == index_of("BaSO4(s)"));
    CHECK(barite.log10_k == Approx(-9.97));
    CHECK(barite.enthalpy_J.value() == Approx(26000.0));
    CHECK(barite.relaxation_time_s.value() == Approx(2.0));
    REQUIRE(barite.reaction.size() == 3);
    CHECK(barite.reaction[0].substance == index_of("BaSO4(s)"));
    CHECK(barite.reaction[0].coefficient == -1.0);
    CHECK(barite.reaction[1].substance == index_of("Ba+2(aq)"));
    CHECK(barite.reaction[1].coefficient == 1.0);

    CHECK_FALSE(data.equilibria()[0].relaxation_time_s.has_value());

    const HalfReaction &permanganate = data.half_reactions()[0];
    CHECK(permanganate.electrons == 3.0);
    CHECK(permanganate.reaction.size() == 4);
    CHECK(permanganate.standard_potential_V == Approx(1.7));

    const CuratedReaction &burning = data.curated_reactions()[0];
    CHECK(burning.rate.law == "mass_action");
    CHECK(burning.rate.rate_constant == Approx(10.0));
    CHECK(burning.rate.rate_constant_unit == "1/s");
    CHECK(burning.rate.activation_energy_J.value() == Approx(50000.0));
    REQUIRE(burning.rate.orders.size() == 1);
    CHECK(burning.rate.orders[0].substance == index_of("H2(g)"));
    REQUIRE(burning.requirements.size() == 1);
    CHECK(burning.requirements[0] == "flame");
}

TEST_CASE("a solid may dissolve without ever forming again") {
    CHECK(database().equilibria()[1].precipitates);
    const auto data = fixtures::load(fixtures::files_with(
        "equilibria.json", R"j("value": 2, "unit": "s", "source": "test" })j",
        R"j("value": 2, "unit": "s", "source": "test" }, "precipitates": false)j"));
    CHECK_FALSE(data->equilibria()[1].precipitates);
}

TEST_CASE("Reagents say what they are made of") {
    const Reagent *acid = database().find_reagent("hcl_1M");
    REQUIRE(acid != nullptr);
    CHECK(acid->form == ReagentForm::solution);
    CHECK_FALSE(acid->measured_by_mass());
    REQUIRE(acid->dissolved.size() == 2);
    CHECK(acid->dissolved[0].substance == index_of("H+(aq)"));
    CHECK(acid->dissolved[0].mol_per_L == Approx(1.0));
    CHECK(acid->hazards.at(0) == "corrosive");
    CHECK(acid->concentration_spread == 0.0);
    CHECK(database().find_reagent("naoh_0.1M")->concentration_spread == Approx(0.05));

    const Reagent *salt = database().find_reagent("nacl");
    REQUIRE(salt != nullptr);
    CHECK(salt->form == ReagentForm::solid);
    CHECK(salt->measured_by_mass());
    CHECK(salt->substance == index_of("NaCl(s)"));
}

TEST_CASE("Apparatus that can hold Contents has an inner profile") {
    const Apparatus *beaker = database().find_apparatus("beaker_100");
    REQUIRE(beaker != nullptr);
    CHECK(beaker->apparatus_class == ApparatusClass::container);
    CHECK(beaker->capacity_mL == Approx(100.0));
    REQUIRE(beaker->inner_profile.has_value());
    // r = 2.5 cm, h = 8 cm: pi * 6.25 * 8 = 50 pi mL.
    CHECK(beaker->inner_profile->brim_mL() == Approx(50 * std::numbers::pi));
    REQUIRE(beaker->graduations.has_value());
    CHECK(beaker->graduations->step_mL == Approx(20.0));
    CHECK_FALSE(beaker->graduations->reads_from_top);
    CHECK(beaker->wall_heat_capacity_J_per_K == Approx(40.0));
    CHECK(beaker->max_thermal_shock_K.value() == Approx(160.0));

    CHECK(database().find_apparatus("burette_50")->graduations->reads_from_top);
    CHECK_FALSE(database().find_apparatus("test_tube")->max_thermal_shock_K.has_value());

    const Apparatus *plate = database().find_apparatus("hot_plate");
    REQUIRE(plate != nullptr);
    CHECK(plate->apparatus_class == ApparatusClass::heat_source);
    CHECK_FALSE(plate->inner_profile.has_value());
}

TEST_CASE("whatever has an inner profile can hold Contents") {
    // A pipette may be listed as an instrument, and filter paper as a support.
    const auto data = fixtures::load(
        fixtures::files_with("apparatus.json", R"j("name": "Filter funnel", "class": "container")j",
                             R"j("name": "Filter funnel", "class": "support")j"));
    const Apparatus *funnel = data->find_apparatus("funnel");
    REQUIRE(funnel != nullptr);
    CHECK(funnel->apparatus_class == ApparatusClass::support);
    CHECK(funnel->inner_profile.has_value());
    CHECK(funnel->capacity_mL == Approx(50.0));
    CHECK(funnel->wall_heat_capacity_J_per_K == Approx(30.0));
}

TEST_CASE("Elements keep what is unknown apart from zero") {
    const Database &data = database();
    const Element &hydrogen = data.elements()[0];
    CHECK(hydrogen.symbol == "H");
    CHECK(hydrogen.group.value() == 1);
    CHECK(hydrogen.melting_point_K.value() == Approx(13.81));
    CHECK(hydrogen.oxidation_states == std::vector<int>{1, -1});
    const Element &copper = data.elements()[9];
    CHECK(copper.symbol == "Cu");
    CHECK_FALSE(copper.electronegativity.has_value());
    CHECK_FALSE(copper.melting_point_K.has_value());
}

TEST_CASE("numbers may be written with or without decimals") {
    // yyjson keeps 2 and 2.0 as different types. Both must arrive as 2.
    const auto decimals = fixtures::load(
        fixtures::files_with("equilibria.json", R"j("value": 2, "unit": "s")j",
                             R"j("value": 2.0, "unit": "s")j"));
    CHECK(decimals->equilibria()[1].relaxation_time_s.value() == 2.0);
    CHECK(database().equilibria()[1].relaxation_time_s.value() == 2.0);
}

TEST_CASE("a field that nothing reads is pointed out") {
    // Most likely a misspelling, which would otherwise look as if it counted.
    const LoadedData loaded = load_database(fixtures::files_with(
        "reagents.json", R"j("concentration_spread": 0.05)j", R"j("concentration_spred": 0.05)j"));
    CHECK(loaded.database != nullptr);
    REQUIRE(loaded.warnings.size() == 1);
    CHECK(loaded.warnings[0].file == "reagents.json");
    CHECK(loaded.warnings[0].entry == "naoh_0.1M");
    CHECK(loaded.warnings[0].message.find("\"concentration_spred\"") != std::string::npos);
}

TEST_CASE("a density that the molar volumes cannot give is pointed out") {
    // By hand, 1 mL of 1 M HCl weighs 1.0156 g here. 1.03 is 1.4 % more: too little for a slip,
    // but the balance will not show what the label says.
    const LoadedData loaded = load_database(
        fixtures::files_with("reagents.json", R"j("value": 1.016)j", R"j("value": 1.03)j"));
    CHECK(loaded.database != nullptr);
    REQUIRE(loaded.warnings.size() == 1);
    CHECK(loaded.warnings[0].entry == "hcl_1M");
    CHECK(loaded.warnings[0].message.find("1.0155") != std::string::npos);
    CHECK(loaded.warnings[0].message.find("1.03") != std::string::npos);
}

TEST_CASE("a value may be left out, and the file says what was left out") {
    const LoadedData loaded = load_database(fixtures::files_with(
        "substances.json", R"j("molar_volume": { "value": 43, "unit": "cm3/mol", "source": "test" },)j",
        ""));
    REQUIRE_MESSAGE(loaded.database != nullptr, describe(loaded.errors));
    const SubstanceIndex permanganate = *loaded.database->find_substance("MnO4-(aq)");
    CHECK_FALSE(loaded.database->substance(permanganate).molar_volume_mL.has_value());
    CHECK(loaded.database->by_slot().molar_volume_mL[permanganate] == 0.0);
    CHECK(describe(loaded.warnings).find("MnO4-(aq)") != std::string::npos);
    CHECK(describe(loaded.warnings).find("molar_volume") != std::string::npos);
}

TEST_CASE("a missing molar volume comes from the reaction that defines the Substance") {
    const LoadedData loaded = load_database(fixtures::files_with(
        "substances.json", R"j("molar_volume": { "value": -4, "unit": "cm3/mol", "source": "test" })j",
        R"j("molar_volume": null)j"));
    REQUIRE_MESSAGE(loaded.database != nullptr, describe(loaded.errors));
    const SubstanceIndex hydroxide = *loaded.database->find_substance("OH-(aq)");
    CHECK_FALSE(loaded.database->substance(hydroxide).molar_volume_mL.has_value());
    // H2O = H+ + OH-, with 0 for H+ and 18.015 g / 0.99705 g/mL = 18.068 mL for water.
    CHECK(loaded.database->by_slot().molar_volume_mL[hydroxide] == Approx(18.068).epsilon(1e-4));
    CHECK(describe(loaded.warnings).find("worked out from the volumes in water") !=
          std::string::npos);
}

TEST_CASE("solubility, appearance and transition range are read") {
    const auto with = [](const char *id, const std::string &fields) {
        const std::string start = std::string("\"id\": \"") + id + "\",";
        return fixtures::files_with("substances.json", start, start + " " + fields);
    };
    const LoadedData solid = load_database(with(
        "BaSO4(s)",
        R"j("solubility": { "value": 1.05e-5, "unit": "mol/kg", "source": "test", "note": "n" },
            "appearance": { "text": "white powder", "source": "test", "note": "n" },)j"));
    REQUIRE_MESSAGE(solid.database != nullptr, describe(solid.errors));
    CHECK_MESSAGE(solid.warnings.empty(), describe(solid.warnings));
    const Substance &barite = solid.database->substance(*solid.database->find_substance("BaSO4(s)"));
    CHECK(barite.solubility_mol_per_kg.value() == 1.05e-5);
    CHECK(barite.appearance == "white powder");
    CHECK_FALSE(barite.transition_range.has_value());

    const LoadedData indicator = load_database(with(
        "SO4-2(aq)", R"j("transition_range": { "lower": 8.3, "upper": 10, "source": "test" },)j"));
    REQUIRE_MESSAGE(indicator.database != nullptr, describe(indicator.errors));
    CHECK_MESSAGE(indicator.warnings.empty(), describe(indicator.warnings));
    const Substance &base =
        indicator.database->substance(*indicator.database->find_substance("SO4-2(aq)"));
    CHECK(base.transition_range.value().lower_pH == 8.3);
    CHECK(base.transition_range.value().upper_pH == 10.0);

    // Mistakes are refused.
    for (const auto &[id, fields, complaint] :
         {std::array<const char *, 3>{
              "BaSO4(s)", R"j("solubility": { "value": 0, "unit": "mol/kg", "source": "test" },)j",
              "solubility"},
          {"SO4-2(aq)", R"j("solubility": { "value": 1, "unit": "mol/kg", "source": "test" },)j",
           "only for solids"},
          {"BaSO4(s)", R"j("appearance": { "text": "white powder" },)j", "appearance"},
          {"SO4-2(aq)", R"j("transition_range": { "lower": 9, "upper": 8, "source": "test" },)j",
           "lower must be below upper"}}) {
        CAPTURE(complaint);
        const LoadedData refused = load_database(with(id, fields));
        CHECK(refused.database == nullptr);
        CHECK(describe(refused.errors).find(complaint) != std::string::npos);
    }
}
