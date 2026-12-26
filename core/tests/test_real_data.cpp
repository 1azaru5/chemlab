// Loads the real files in /data. A mistake in them fails here, with the file and the entry in
// the message.
//
// Files that nobody has written yet are named in the output, not counted as failures.

#include "doctest.h"
#include "real_data.h"

#include "chemlab/appearance.h"
#include "chemlab/transfer.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace chemlab;
using doctest::Approx;

namespace {

bool has(const std::vector<DataFile> &files, std::string_view name) {
    return std::ranges::find(files, name, &DataFile::name) != files.end();
}

// Null, with a message, as long as the files it needs are not there.
const LoadedData *real_data() {
    static const std::vector<DataFile> files = real::files();
    for (const std::string needed : {"sources.json", "elements.json", "substances.json"}) {
        if (!has(files, needed)) {
            MESSAGE("not tested, because /data has no " << needed << " yet");
            return nullptr;
        }
    }
    static const LoadedData loaded = load_database(files);
    return &loaded;
}

const Database *real_database() {
    const LoadedData *loaded = real_data();
    return loaded == nullptr ? nullptr : loaded->database.get();
}

} // namespace

TEST_CASE("the real Elements load") {
    std::vector<DataFile> files = real::files();
    if (!has(files, "sources.json") || !has(files, "elements.json")) {
        MESSAGE("not tested, because /data has no Elements yet");
        return;
    }
    std::erase_if(files, [](const DataFile &file) {
        return file.name != "sources.json" && file.name != "elements.json";
    });
    files.push_back({"substances.json", R"j({ "substances": [
      { "id": "H2O(l)", "name": "water", "formula": "H2O", "display": "H₂O(l)", "form": "liquid",
        "charge": 0, "composition": { "H": 2, "O": 1 } } ] })j"});
    const LoadedData loaded = load_database(files);
    REQUIRE_MESSAGE(loaded.database != nullptr, describe(loaded.errors));

    const auto elements = loaded.database->elements();
    REQUIRE(elements.size() == 118);
    for (std::size_t i = 0; i < elements.size(); ++i) {
        CAPTURE(elements[i].symbol);
        CHECK(elements[i].number == static_cast<int>(i) + 1);
        // From 1.0 for hydrogen to about 2.6 times the number for the heaviest.
        CHECK(elements[i].atomic_mass >= 1.0 * elements[i].number);
        CHECK(elements[i].atomic_mass <= 3.1 * elements[i].number);
    }
    // Abridged standard atomic weights 2021 (IUPAC): H 1.0080, O 15.999.
    CHECK(loaded.database->substance(water_index).molar_mass_g ==
          Approx(2 * 1.0080 + 15.999).epsilon(1e-4));
}

TEST_CASE("the real data loads without errors") {
    const LoadedData *loaded = real_data();
    if (loaded == nullptr) {
        return;
    }
    if (!loaded->warnings.empty()) {
        MESSAGE("values left out of the data:\n" << describe(loaded->warnings));
    }
    CHECK_MESSAGE(loaded->errors.empty(), describe(loaded->errors));
    REQUIRE(loaded->database != nullptr);
    const Database &data = *loaded->database;
    MESSAGE(data.substances().size()
            << " Substances, " << data.equilibria().size() << " equilibria, "
            << data.half_reactions().size() << " half-reactions, "
            << data.curated_reactions().size() << " Curated Reactions, " << data.reagents().size()
            << " Reagents, " << data.apparatus().size() << " kinds of Apparatus");
}

TEST_CASE("every real Reagent can be poured out") {
    const Database *data = real_database();
    if (data == nullptr) {
        return;
    }
    for (const Reagent &reagent : data->reagents()) {
        CAPTURE(reagent.id);
        const ReagentBottle bottle(*data, reagent, 298.15);
        Contents sink(*data, 298.15);
        CHECK(add_reagent(bottle, sink, 10.0).ok());
        double mass_g = 0.0;
        for (const Phase phase : {Phase::aqueous, Phase::organic, Phase::settled}) {
            mass_g += sink.mass_g(phase);
        }
        CHECK(sink.temperature_K() == Approx(298.15));
        CHECK(std::abs(sink.charge_mol()) < 1e-9);
        if (reagent.measured_by_mass()) {
            CHECK(mass_g == Approx(10.0));
        } else {
            CHECK(sink.liquid_volume_mL() == Approx(10.0));
            CHECK(mass_g > 5.0);
            CHECK(mass_g < 25.0);
        }
        // Heating anything must take heat.
        CHECK(sink.heat_capacity_J_per_K() > 0.0);
    }
}

TEST_CASE("every real Container can be filled, read and emptied") {
    const Database *data = real_database();
    if (data == nullptr) {
        return;
    }
    const auto water = std::ranges::find_if(data->reagents(), [](const Reagent &reagent) {
        return reagent.form == ReagentForm::liquid && reagent.substance == water_index;
    });
    if (water == data->reagents().end()) {
        MESSAGE("not tested, because no Reagent is pure water yet");
        return;
    }
    const ReagentBottle bottle(*data, *water, 298.15);
    for (const Apparatus &apparatus : data->apparatus()) {
        if (!apparatus.inner_profile) {
            continue;
        }
        CAPTURE(apparatus.id);
        Contents spill(*data, 298.15);
        Contents waste(*data, 298.15);
        Container container(*data, apparatus, 298.15);
        CHECK(add_reagent(bottle, {container, spill}, apparatus.capacity_mL).overflow_mL == 0.0);
        const double height_m = container.surface_height_m();
        CHECK(height_m > 0.0);
        CHECK(height_m <= container.profile().height_m());
        CHECK(container.profile().volume_below_mL(height_m) == Approx(apparatus.capacity_mL));
        CHECK(appearance_of(container).liquids[0].top_m == Approx(height_m));
        CHECK(pour(container, waste, 1e6).ok());
        CHECK(container.contents.liquid_volume_mL() < 0.1 * apparatus.capacity_mL);
    }
}
