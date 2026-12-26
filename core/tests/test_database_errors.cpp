#include "doctest.h"
#include "fixtures.h"

#include <algorithm>
#include <string>

using namespace chemlab;

namespace {

// Loads the fixture with one mistake in it and checks that the report names the file, the
// entry and the problem.
void expect_error(std::string_view file, std::string_view old_text, std::string_view new_text,
                  std::string_view entry, std::string_view problem) {
    CAPTURE(new_text);
    const LoadedData loaded = load_database(fixtures::files_with(file, old_text, new_text));
    CHECK(loaded.database == nullptr);
    const bool reported = std::ranges::any_of(loaded.errors, [&](const DataError &error) {
        return error.file == file && error.entry == entry &&
               error.message.find(problem) != std::string::npos;
    });
    CHECK_MESSAGE(reported, "no error for ", file, " / ", entry, " about '", problem,
                  "'. Got:\n", describe(loaded.errors));
}

std::vector<DataFile> files_without(std::string_view name) {
    std::vector<DataFile> files = fixtures::files();
    std::erase_if(files, [&](const DataFile &file) { return file.name == name; });
    return files;
}

} // namespace

TEST_CASE("text that is not JSON is refused with its line") {
    const LoadedData loaded = load_database(
        fixtures::files_with("equilibria.json", R"j("defines": "BaSO4(s)",)j", R"j("defines" "BaSO4(s)",)j"));
    CHECK(loaded.database == nullptr);
    REQUIRE(loaded.errors.size() == 1);
    CHECK(loaded.errors[0].file == "equilibria.json");
    // The barite entry starts on line 6 of the fixture.
    CHECK(loaded.errors[0].message.find("line 6") != std::string::npos);
}

TEST_CASE("missing and unknown files are refused") {
    for (const char *name : {"sources.json", "elements.json", "substances.json"}) {
        CAPTURE(name);
        const LoadedData loaded = load_database(files_without(name));
        CHECK(loaded.database == nullptr);
        CHECK(std::ranges::any_of(loaded.errors, [&](const DataError &error) {
            return error.file == name && error.message.find("missing") != std::string::npos;
        }));
    }
    std::vector<DataFile> misspelt = fixtures::files();
    misspelt.push_back({"substance.json", "{}"});
    const LoadedData loaded = load_database(misspelt);
    CHECK(loaded.database == nullptr);
    REQUIRE(loaded.errors.size() == 1);
    CHECK(loaded.errors[0].file == "substance.json");
}

TEST_CASE("nothing at all is refused") {
    CHECK(load_database({}).database == nullptr);
    const std::vector<DataFile> empty = {{"sources.json", ""}, {"elements.json", "[]"},
                                         {"substances.json", "{}"}};
    const LoadedData loaded = load_database(empty);
    CHECK(loaded.database == nullptr);
    CHECK(loaded.errors.size() >= 3);
}

TEST_CASE("unknown ids are refused") {
    expect_error("substances.json", R"j("Ba": 1, "S": 1)j", R"j("Bq": 1, "S": 1)j", "BaSO4(s)",
                 "\"Bq\" is not an Element");
    expect_error("equilibria.json", R"j("Ba+2(aq)": 1)j", R"j("Ba+3(aq)": 1)j", "barite",
                 "\"Ba+3(aq)\" is not a Substance");
    expect_error("equilibria.json", R"j("defines": "BaSO4(s)")j", R"j("defines": "BaSO3(s)")j", "barite",
                 "\"BaSO3(s)\" is not a Substance");
    expect_error("reagents.json", R"j("substance": "NaCl(s)")j", R"j("substance": "NaCL(s)")j", "nacl",
                 "\"NaCL(s)\" is not a Substance");
    expect_error("reagents.json", R"j("Cl-(aq)": 1.0)j", R"j("Cl(aq)": 1.0)j", "hcl_1M",
                 "\"Cl(aq)\" is not a Substance");
    expect_error("curated_reactions.json", R"j("orders": { "H2(g)": 1 })j", R"j("orders": { "H(g)": 1 })j",
                 "hydrogen_burns", "\"H(g)\" is not a Substance");
}

TEST_CASE("Elements must be real ones, not names for groups of atoms") {
    expect_error("substances.json", R"j("composition": { "C": 2, "H": 6, "O": 1 })j",
                 R"j("composition": { "Ethyl": 1, "O": 1, "H": 1 })j", "C2H5OH(l)",
                 "\"Ethyl\" is not an Element");
}

TEST_CASE("a reaction must balance in atoms") {
    expect_error("equilibria.json", R"j("Ba+2(aq)": 1, "SO4-2(aq)": 1)j", R"j("Ba+2(aq)": 1, "SO4-2(aq)": 2)j",
                 "barite", "does not balance");
    // One oxygen short: BaSO4 with 4 O against a sulfate with 3.
    expect_error("substances.json", R"j("composition": { "S": 1, "O": 4 })j",
                 R"j("composition": { "S": 1, "O": 3 })j", "SO4-2(aq)",
                 "does not match the formula SO4");
}

TEST_CASE("a reaction must balance in charge") {
    // Atoms still balance, but the charges are +1 and -2.
    const auto files = fixtures::files_with(
        "substances.json", R"j("form": "aqueous", "charge": 2, "composition": { "Ba": 1 })j",
        R"j("form": "aqueous", "charge": 1, "composition": { "Ba": 1 })j");
    const LoadedData loaded = load_database(files);
    CHECK(loaded.database == nullptr);
    CHECK(std::ranges::any_of(loaded.errors, [](const DataError &error) {
        return error.file == "equilibria.json" && error.entry == "barite" &&
               error.message.find("charge") != std::string::npos;
    }));
}

TEST_CASE("electrons belong in half-reactions only") {
    expect_error("half_reactions.json", R"j("e-": -3)j", R"j("e-": -2)j", "permanganate", "charge");
    expect_error("half_reactions.json", R"j("H+(aq)": -4, "e-": -3)j", R"j("H+(aq)": -4)j", "permanganate",
                 "e-");
    expect_error("equilibria.json", R"j("H+(aq)": 1, "OH-(aq)": 1)j",
                 R"j("H+(aq)": 1, "OH-(aq)": 1, "e-": 1)j", "water", "\"e-\"");
}

TEST_CASE("an equilibrium defines one Substance in terms of master species") {
    expect_error("equilibria.json", R"j("defines": "BaSO4(s)")j", R"j("defines": "NaCl(s)")j", "barite",
                 "does not take part");
    // A second definition of the same Substance.
    expect_error("equilibria.json", R"j("defines": "BaSO4(s)")j", R"j("defines": "OH-(aq)")j", "barite",
                 "already defined");
}

TEST_CASE("wrong and missing units are refused") {
    expect_error("substances.json", R"j("value": -1473, "unit": "kJ/mol")j",
                 R"j("value": -1473, "unit": "kcal/mol")j", "BaSO4(s)", "\"kcal/mol\"");
    expect_error("substances.json", R"j("value": 4.5, "unit": "g/cm3",)j", R"j("value": 4.5,)j", "BaSO4(s)",
                 "density has no unit");
    expect_error("equilibria.json", R"j("log10_k": { "value": -14,)j",
                 R"j("log10_k": { "value": -14, "unit": "mol/L",)j", "water", "no unit");
    expect_error("reagents.json", R"j("unit": "g",
    "shelf": "salts", "hazards": [], "safety_note": "None.", "substance": "NaCl(s)")j",
                 R"j("unit": "mL",
    "shelf": "salts", "hazards": [], "safety_note": "None.", "substance": "NaCl(s)")j",
                 "nacl", "\"g\"");
    expect_error("curated_reactions.json", R"j("value": 10, "unit": "1/s")j", R"j("value": 10)j",
                 "hydrogen_burns", "no unit");
}

TEST_CASE("missing and unknown sources are refused") {
    expect_error("substances.json", R"j("value": 4.5, "unit": "g/cm3", "source": "test")j",
                 R"j("value": 4.5, "unit": "g/cm3")j", "BaSO4(s)", "density has no source");
    expect_error("substances.json", R"j("value": 4.5, "unit": "g/cm3", "source": "test")j",
                 R"j("value": 4.5, "unit": "g/cm3", "source": "crc")j", "BaSO4(s)", "\"crc\"");
    expect_error("elements.json", R"j({ "source": "test", "elements")j", R"j({ "elements")j", "",
                 "no source");
    expect_error("substances.json", R"j("activity": { "a": 9, "b": 0, "source": "test" })j",
                 R"j("activity": { "a": 9, "b": 0 })j", "H+(aq)", "activity has no source");
    // Files this library only passes on are checked for sources too.
    expect_error("hazards.json", R"j("value": 20, "source": "test")j", R"j("value": 20)j", "fire",
                 "no source");
}

TEST_CASE("missing and impossible values are refused") {
    expect_error("substances.json", R"j("density": { "value": 4.5, "unit": "g/cm3", "source": "test" },)j",
                 "", "BaSO4(s)", "density");
    expect_error("substances.json", R"j("value": 4.5, "unit": "g/cm3")j", R"j("value": -4.5, "unit": "g/cm3")j",
                 "BaSO4(s)", "density");
    expect_error("substances.json", R"j("value": 4.5, "unit": "g/cm3")j",
                 R"j("value": "4.5", "unit": "g/cm3")j", "BaSO4(s)", "number");
    expect_error("substances.json", R"j("id": "BaSO4(s)", "name": "barium sulfate",)j",
                 R"j("id": "BaSO4(s)",)j", "BaSO4(s)", "name");
    expect_error("substances.json", R"j("form": "aqueous", "charge": 1, "composition": { "H": 1 })j",
                 R"j("form": "aqueous", "composition": { "H": 1 })j", "H+(aq)", "charge");
    expect_error("elements.json", R"j("name": "Barium",    "atomic_mass": 137.33)j",
                 R"j("name": "Barium",    "atomic_mass": 0)j", "Ba", "atomic_mass");
    expect_error("substances.json", R"j("color": [0.96, 0.96, 0.95])j", R"j("color": [0.96, 0.96])j",
                 "BaSO4(s)", "color");
}

TEST_CASE("the composition must match the formula") {
    expect_error("substances.json", R"j("composition": { "Ba": 1, "S": 1, "O": 4 })j",
                 R"j("composition": { "Ba": 1, "S": 1, "O": 3 })j", "BaSO4(s)", "composition");
    // Half a water in the formula, but five in the composition.
    expect_error("substances.json", R"j("formula": "CuSO4:5H2O")j", R"j("formula": "CuSO4:0.5H2O")j",
                 "CuSO4:5H2O(s)", "composition");
}

TEST_CASE("only what is dissolved may have a negative heat capacity") {
    expect_error("substances.json", R"j("value": 102, "unit": "J/(mol K)")j",
                 R"j("value": -102, "unit": "J/(mol K)")j", "BaSO4(s)", "heat_capacity");
}

TEST_CASE("ranges must run upwards") {
    expect_error("substances.json", R"j("lower": 4, "upper": 75)j", R"j("lower": 75, "upper": 4)j",
                 "H2(g)", "flammable_range");
    expect_error("substances.json", R"j("min_K": 270, "max_K": 370)j",
                 R"j("min_K": 370, "max_K": 270)j", "C2H5OH(l)", "vapor_pressure");
}

TEST_CASE("text nested without end is refused and does not crash") {
    std::vector<DataFile> files = files_without("hazards.json");
    files.push_back({"hazards.json", std::string(200000, '[') + std::string(200000, ']')});
    const LoadedData loaded = load_database(files);
    CHECK(loaded.database == nullptr);
    REQUIRE(loaded.errors.size() == 1);
    CHECK(loaded.errors[0].file == "hazards.json");
    CHECK(loaded.errors[0].message.find("nested") != std::string::npos);
}

TEST_CASE("an id is used once and ends in its form") {
    expect_error("substances.json", R"j("id": "OH-(aq)")j", R"j("id": "H+(aq)")j", "H+(aq)", "twice");
    expect_error("reagents.json", R"j("id": "baso4")j", R"j("id": "nacl")j", "nacl", "twice");
    expect_error("substances.json", R"j("id": "BaSO4(s)")j", R"j("id": "BaSO4")j", "BaSO4", "(s)");
    expect_error("substances.json", R"j("form": "liquid", "charge": 0, "composition": { "H": 2, "O": 1 })j",
                 R"j("form": "gas", "charge": 0, "composition": { "H": 2, "O": 1 })j", "H2O(l)", "(g)");
}

TEST_CASE("the dissolved ions of a Reagent must balance in charge") {
    expect_error("reagents.json", R"j("H+(aq)": 1.0, "Cl-(aq)": 1.0)j", R"j("H+(aq)": 1.0, "Cl-(aq)": 0.9)j",
                 "hcl_1M", "charge");
}

TEST_CASE("a Reagent must be something that can be poured or weighed") {
    // 60 mol/L of a solute at 18 mL/mol leaves no room for water in 1 L.
    expect_error("reagents.json", R"j("H+(aq)": 1.0, "Cl-(aq)": 1.0)j", R"j("H+(aq)": 60.0, "Cl-(aq)": 60.0)j",
                 "hcl_1M", "no room for water");
    // The label says 1.016 g/mL. By hand: (1000 - 18) mL * 0.99704 g/mL = 979.1 g of water
    // plus 36.458 g of HCl is 1.0156 g/mL, so 1.6 is a slip of the decimal point.
    expect_error("reagents.json", R"j("value": 1.016)j", R"j("value": 1.6)j", "hcl_1M", "density");
    expect_error("reagents.json", R"j("form": "solid", "unit": "g",
    "shelf": "salts", "hazards": [], "safety_note": "None.", "substance": "NaCl(s)")j",
                 R"j("form": "solid", "unit": "g",
    "shelf": "salts", "hazards": [], "safety_note": "None.", "substance": "H2O(l)")j",
                 "nacl", "solid");
}

TEST_CASE("a Container must hold what its label says") {
    // The profile holds 157 mL to the rim.
    expect_error("apparatus.json", R"j("capacity_mL": 100)j", R"j("capacity_mL": 200)j", "beaker_100",
                 "157");
    expect_error("apparatus.json", R"j([[0, 25], [80, 25]])j", R"j([[0, 25]])j", "beaker_100", "two points");
    expect_error("apparatus.json", R"j("inner_profile_mm": [[0, 25], [80, 25]],)j", "", "beaker_100",
                 "inner_profile_mm");
}

TEST_CASE("every mistake is reported, not only the first") {
    std::vector<DataFile> files = fixtures::files_with(
        "substances.json", R"j("value": -1473, "unit": "kJ/mol")j", R"j("value": -1473, "unit": "kcal/mol")j");
    for (DataFile &file : files) {
        if (file.name == "reagents.json") {
            file.text.replace(file.text.find(R"j("Cl-(aq)": 1.0)j"), 14, R"j("Cl-(aq)": 0.5)j");
        }
    }
    const LoadedData loaded = load_database(files);
    CHECK(loaded.database == nullptr);
    CHECK(loaded.errors.size() == 2);
    const std::string report = describe(loaded.errors);
    CHECK(report.find("substances.json: BaSO4(s): ") != std::string::npos);
    CHECK(report.find("reagents.json: hcl_1M: ") != std::string::npos);
}
