#pragma once

// A small, complete set of data files for the tests. The atomic masses are the real ones.
// Every other number is rounded so that a test can be worked out by hand: these are not
// measurements, and nothing outside the tests may use them.

#include "chemlab/database.h"

#include "doctest.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace fixtures {

inline std::vector<chemlab::DataFile> files() {
    return {
        {"sources.json", R"json({ "sources": {
  "test": { "title": "Rounded numbers for tests", "url": "", "licence": "MIT",
            "retrieved": "2026-12-24", "note": "Not measurements" }
} })json"},

        {"elements.json", R"json({ "source": "test", "elements": [
  { "number": 1,  "symbol": "H",  "name": "Hydrogen",  "atomic_mass": 1.008,  "group": 1,  "period": 1,
    "category": "Nonmetal", "block": "s", "electron_configuration": "1s1", "electronegativity": 2.2,
    "atomic_radius_pm": 120, "ionization_energy_eV": 13.598, "electron_affinity_eV": 0.754,
    "oxidation_states": [1, -1], "standard_state": "gas", "melting_point_K": 13.81,
    "boiling_point_K": 20.28, "density_g_cm3": 0.00008988, "year_discovered": 1766 },
  { "number": 6,  "symbol": "C",  "name": "Carbon",    "atomic_mass": 12.011 },
  { "number": 7,  "symbol": "N",  "name": "Nitrogen",  "atomic_mass": 14.007 },
  { "number": 8,  "symbol": "O",  "name": "Oxygen",    "atomic_mass": 15.999 },
  { "number": 11, "symbol": "Na", "name": "Sodium",    "atomic_mass": 22.990 },
  { "number": 16, "symbol": "S",  "name": "Sulfur",    "atomic_mass": 32.06 },
  { "number": 17, "symbol": "Cl", "name": "Chlorine",  "atomic_mass": 35.45 },
  { "number": 19, "symbol": "K",  "name": "Potassium", "atomic_mass": 39.098 },
  { "number": 25, "symbol": "Mn", "name": "Manganese", "atomic_mass": 54.938 },
  { "number": 29, "symbol": "Cu", "name": "Copper",    "atomic_mass": 63.546, "electronegativity": null },
  { "number": 56, "symbol": "Ba", "name": "Barium",    "atomic_mass": 137.33 }
] })json"},

        {"substances.json", R"json({ "substances": [
  { "id": "BaSO4(s)", "name": "barium sulfate", "formula": "BaSO4", "display": "BaSO₄(s)",
    "form": "solid", "charge": 0, "composition": { "Ba": 1, "S": 1, "O": 4 },
    "enthalpy_of_formation": { "value": -1473, "unit": "kJ/mol", "source": "test" },
    "entropy": { "value": 132, "unit": "J/(mol K)", "source": "test" },
    "heat_capacity": { "value": 102, "unit": "J/(mol K)", "source": "test" },
    "density": { "value": 4.5, "unit": "g/cm3", "source": "test" },
    "color": [0.96, 0.96, 0.95] },
  { "id": "H+(aq)", "name": "hydrogen ion", "formula": "H", "display": "H⁺(aq)",
    "form": "aqueous", "charge": 1, "composition": { "H": 1 },
    "enthalpy_of_formation": { "value": 0, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 0, "unit": "J/(mol K)", "source": "test" },
    "molar_volume": { "value": 0, "unit": "cm3/mol", "source": "test" },
    "activity": { "a": 9, "b": 0, "source": "test" } },
  { "id": "OH-(aq)", "name": "hydroxide ion", "formula": "OH", "display": "OH⁻(aq)",
    "form": "aqueous", "charge": -1, "composition": { "O": 1, "H": 1 },
    "enthalpy_of_formation": { "value": -230, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": -150, "unit": "J/(mol K)", "source": "test" },
    "molar_volume": { "value": -4, "unit": "cm3/mol", "source": "test" } },
  { "id": "Na+(aq)", "name": "sodium ion", "formula": "Na", "display": "Na⁺(aq)",
    "form": "aqueous", "charge": 1, "composition": { "Na": 1 },
    "enthalpy_of_formation": { "value": -240, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 45, "unit": "J/(mol K)", "source": "test" },
    "molar_volume": { "value": -1, "unit": "cm3/mol", "source": "test" },
    "activity": { "a": 4.0, "b": 0.075, "source": "test" } },
  { "id": "Cl-(aq)", "name": "chloride ion", "formula": "Cl", "display": "Cl⁻(aq)",
    "form": "aqueous", "charge": -1, "composition": { "Cl": 1 },
    "enthalpy_of_formation": { "value": -167, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": -135, "unit": "J/(mol K)", "source": "test" },
    "molar_volume": { "value": 18, "unit": "cm3/mol", "source": "test" } },
  { "id": "K+(aq)", "name": "potassium ion", "formula": "K", "display": "K⁺(aq)",
    "form": "aqueous", "charge": 1, "composition": { "K": 1 },
    "enthalpy_of_formation": { "value": -252, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 22, "unit": "J/(mol K)", "source": "test" },
    "molar_volume": { "value": 9, "unit": "cm3/mol", "source": "test" } },
  { "id": "MnO4-(aq)", "name": "permanganate ion", "formula": "MnO4", "display": "MnO₄⁻(aq)",
    "form": "aqueous", "charge": -1, "composition": { "Mn": 1, "O": 4 },
    "enthalpy_of_formation": { "value": -541, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": -82, "unit": "J/(mol K)", "source": "test" },
    "molar_volume": { "value": 43, "unit": "cm3/mol", "source": "test" },
    "absorptivity": { "rgb": [200, 2000, 100], "unit": "L/(mol cm)", "source": "test" } },
  { "id": "Ba+2(aq)", "name": "barium ion", "formula": "Ba", "display": "Ba²⁺(aq)",
    "form": "aqueous", "charge": 2, "composition": { "Ba": 1 },
    "enthalpy_of_formation": { "value": -538, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": -50, "unit": "J/(mol K)", "source": "test" },
    "molar_volume": { "value": -12, "unit": "cm3/mol", "source": "test" } },
  { "id": "SO4-2(aq)", "name": "sulfate ion", "formula": "SO4", "display": "SO₄²⁻(aq)",
    "form": "aqueous", "charge": -2, "composition": { "S": 1, "O": 4 },
    "enthalpy_of_formation": { "value": -909, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": -290, "unit": "J/(mol K)", "source": "test" },
    "molar_volume": { "value": 14, "unit": "cm3/mol", "source": "test" } },
  { "id": "C2H5OH(l)", "name": "ethanol", "formula": "C2H5OH", "display": "C₂H₅OH(l)",
    "form": "liquid", "charge": 0, "composition": { "C": 2, "H": 6, "O": 1 },
    "enthalpy_of_formation": { "value": -278, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 112, "unit": "J/(mol K)", "source": "test" },
    "density": { "value": 0.80, "unit": "g/cm3", "source": "test" },
    "miscible_with_water": true,
    "flash_point": { "value": 290, "unit": "K", "source": "test" },
    "vapor_pressure": { "A": 5.0, "B": 1600, "C": -40, "min_K": 270, "max_K": 370,
                        "unit": "bar", "source": "test" } },
  { "id": "H2O(l)", "name": "water", "formula": "H2O", "display": "H₂O(l)",
    "form": "liquid", "charge": 0, "composition": { "H": 2, "O": 1 },
    "enthalpy_of_formation": { "value": -286, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 75, "unit": "J/(mol K)", "source": "test" },
    "density": { "value": 0.997, "unit": "g/cm3", "source": "test" } },
  { "id": "C6H14(l)", "name": "hexane", "formula": "C6H14", "display": "C₆H₁₄(l)",
    "form": "liquid", "charge": 0, "composition": { "C": 6, "H": 14 },
    "enthalpy_of_formation": { "value": -199, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 195, "unit": "J/(mol K)", "source": "test" },
    "density": { "value": 0.66, "unit": "g/cm3", "source": "test" },
    "miscible_with_water": false },
  { "id": "CH2Cl2(l)", "name": "dichloromethane", "formula": "CH2Cl2", "display": "CH₂Cl₂(l)",
    "form": "liquid", "charge": 0, "composition": { "C": 1, "H": 2, "Cl": 2 },
    "enthalpy_of_formation": { "value": -124, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 101, "unit": "J/(mol K)", "source": "test" },
    "density": { "value": 1.33, "unit": "g/cm3", "source": "test" },
    "miscible_with_water": false },
  { "id": "H2(g)", "name": "hydrogen", "formula": "H2", "display": "H₂(g)",
    "form": "gas", "charge": 0, "composition": { "H": 2 },
    "enthalpy_of_formation": { "value": 0, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 29, "unit": "J/(mol K)", "source": "test" },
    "flammable_range": { "lower": 4, "upper": 75, "unit": "%", "source": "test" } },
  { "id": "O2(g)", "name": "oxygen", "formula": "O2", "display": "O₂(g)",
    "form": "gas", "charge": 0, "composition": { "O": 2 },
    "enthalpy_of_formation": { "value": 0, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 29, "unit": "J/(mol K)", "source": "test" } },
  { "id": "NaCl(s)", "name": "sodium chloride", "formula": "NaCl", "display": "NaCl(s)",
    "form": "solid", "charge": 0, "composition": { "Na": 1, "Cl": 1 },
    "enthalpy_of_formation": { "value": -411, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 50, "unit": "J/(mol K)", "source": "test" },
    "density": { "value": 2.0, "unit": "g/cm3", "source": "test" },
    "grain_size": { "value": 300, "unit": "um", "source": "test" },
    "color": [1.0, 1.0, 1.0] },
  { "id": "MnO2(s)", "name": "manganese dioxide", "formula": "MnO2", "display": "MnO₂(s)",
    "form": "solid", "charge": 0, "composition": { "Mn": 1, "O": 2 },
    "enthalpy_of_formation": { "value": -520, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 54, "unit": "J/(mol K)", "source": "test" },
    "density": { "value": 5.0, "unit": "g/cm3", "source": "test" },
    "color": [0.0, 0.0, 0.0] },
  { "id": "CuSO4:5H2O(s)", "name": "copper sulfate pentahydrate", "formula": "CuSO4:5H2O",
    "display": "CuSO₄·5H₂O(s)", "form": "solid", "charge": 0,
    "composition": { "Cu": 1, "S": 1, "O": 9, "H": 10 },
    "enthalpy_of_formation": { "value": -2280, "unit": "kJ/mol", "source": "test" },
    "heat_capacity": { "value": 280, "unit": "J/(mol K)", "source": "test" },
    "density": { "value": 2.3, "unit": "g/cm3", "source": "test" },
    "color": [0.1, 0.3, 0.8] }
] })json"},

        {"equilibria.json", R"json({ "equilibria": [
  { "id": "water", "defines": "OH-(aq)",
    "reaction": { "H2O(l)": -1, "H+(aq)": 1, "OH-(aq)": 1 },
    "log10_k": { "value": -14, "source": "test" },
    "enthalpy": { "value": 56, "unit": "kJ/mol", "source": "test" } },
  { "id": "barite", "defines": "BaSO4(s)",
    "reaction": { "BaSO4(s)": -1, "Ba+2(aq)": 1, "SO4-2(aq)": 1 },
    "log10_k": { "value": -9.97, "source": "test" },
    "enthalpy": { "value": 26, "unit": "kJ/mol", "source": "test" },
    "relaxation_time": { "value": 2, "unit": "s", "source": "test" } }
] })json"},

        {"half_reactions.json", R"json({ "half_reactions": [
  { "id": "permanganate", "reaction": { "MnO4-(aq)": -1, "H+(aq)": -4, "e-": -3,
                                        "MnO2(s)": 1, "H2O(l)": 2 },
    "standard_potential": { "value": 1.7, "unit": "V", "source": "test" } }
] })json"},

        {"curated_reactions.json", R"json({ "curated_reactions": [
  { "id": "hydrogen_burns", "reaction": { "H2(g)": -2, "O2(g)": -1, "H2O(l)": 2 },
    "rate": { "law": "mass_action",
              "rate_constant": { "value": 10, "unit": "1/s", "source": "test" },
              "orders": { "H2(g)": 1 },
              "activation_energy": { "value": 50, "unit": "kJ/mol", "source": "test" } },
    "requires": ["flame"] }
] })json"},

        {"reagents.json", R"json({ "reagents": [
  { "id": "water", "name": "Distilled water", "label": "H₂O", "form": "liquid", "unit": "mL",
    "shelf": "solutions", "hazards": [], "safety_note": "None.", "substance": "H2O(l)",
    "density": { "value": 0.997, "unit": "g/mL", "source": "test" } },
  { "id": "hcl_1M", "name": "Hydrochloric acid", "label": "1 M HCl", "form": "solution",
    "unit": "mL", "shelf": "acids", "hazards": ["corrosive"], "safety_note": "Wear goggles.",
    "dissolved": { "H+(aq)": 1.0, "Cl-(aq)": 1.0 },
    "density": { "value": 1.016, "unit": "g/mL", "source": "test" } },
  { "id": "naoh_0.1M", "name": "Sodium hydroxide", "label": "about 0.1 M NaOH",
    "form": "solution", "unit": "mL", "shelf": "bases", "hazards": ["corrosive"],
    "safety_note": "Wear goggles.", "dissolved": { "Na+(aq)": 0.1, "OH-(aq)": 0.1 },
    "concentration_spread": 0.05 },
  { "id": "kmno4_0.01M", "name": "Potassium permanganate", "label": "0.01 M KMnO₄",
    "form": "solution", "unit": "mL", "shelf": "solutions", "hazards": ["oxidizer"],
    "safety_note": "Stains skin.", "dissolved": { "K+(aq)": 0.01, "MnO4-(aq)": 0.01 } },
  { "id": "nacl", "name": "Sodium chloride", "label": "NaCl", "form": "solid", "unit": "g",
    "shelf": "salts", "hazards": [], "safety_note": "None.", "substance": "NaCl(s)" },
  { "id": "baso4", "name": "Barium sulfate", "label": "BaSO₄", "form": "solid", "unit": "g",
    "shelf": "salts", "hazards": [], "safety_note": "None.", "substance": "BaSO4(s)" },
  { "id": "hexane", "name": "Hexane", "label": "hexane", "form": "liquid", "unit": "mL",
    "shelf": "solvents", "hazards": ["flammable"], "safety_note": "Keep away from flames.",
    "substance": "C6H14(l)" },
  { "id": "dichloromethane", "name": "Dichloromethane", "label": "CH₂Cl₂", "form": "liquid",
    "unit": "mL", "shelf": "solvents", "hazards": ["toxic"], "safety_note": "Use the fume hood.",
    "substance": "CH2Cl2(l)" },
  { "id": "ethanol", "name": "Ethanol", "label": "C₂H₅OH", "form": "liquid", "unit": "mL",
    "shelf": "solvents", "hazards": ["flammable"], "safety_note": "Keep away from flames.",
    "substance": "C2H5OH(l)" }
] })json"},

        {"apparatus.json", R"json({ "source": "test", "apparatus": [
  { "id": "beaker_100", "name": "100 mL beaker", "class": "container", "shape": "beaker",
    "mass_g": 50, "capacity_mL": 100, "inner_profile_mm": [[0, 25], [80, 25]], "wall_mm": 2,
    "graduations": { "from_mL": 20, "to_mL": 80, "step_mL": 20, "tolerance_mL": 5,
                     "reads_from": "bottom" },
    "wall_heat_capacity_J_per_K": 40, "loss_W_per_K": 0.2, "max_thermal_shock_K": 160,
    "breaks_above_m_per_s": 3 },
  { "id": "test_tube", "name": "Test tube", "class": "container", "shape": "test_tube",
    "mass_g": 10, "capacity_mL": 15, "inner_profile_mm": [[0, 0], [2, 5], [7, 7], [140, 7]],
    "wall_mm": 1, "wall_heat_capacity_J_per_K": 8, "loss_W_per_K": 0.05 },
  { "id": "burette_50", "name": "50 mL burette", "class": "container", "shape": "burette",
    "mass_g": 100, "capacity_mL": 50, "inner_profile_mm": [[0, 0], [5, 5.5], [600, 5.5]],
    "wall_mm": 1.5,
    "graduations": { "from_mL": 0, "to_mL": 50, "step_mL": 0.1, "tolerance_mL": 0.05,
                     "reads_from": "top" },
    "wall_heat_capacity_J_per_K": 80, "loss_W_per_K": 0.3 },
  { "id": "funnel", "name": "Filter funnel", "class": "container", "shape": "funnel",
    "mass_g": 40, "capacity_mL": 50, "inner_profile_mm": [[0, 0], [60, 35]], "wall_mm": 2,
    "wall_heat_capacity_J_per_K": 30, "loss_W_per_K": 0.2 },
  { "id": "hot_plate", "name": "Hot plate", "class": "heat_source", "shape": "hot_plate",
    "mass_g": 1500 }
] })json"},

        {"hazards.json", R"json({ "hazards": [
  { "id": "fire", "penalty": { "value": 20, "source": "test" } }
] })json"},

        {"experiments/titration.json", R"json({ "id": "titration", "title": "Titration" })json"},
    };
}

// The files above with one piece of text changed, to see how a mistake is reported.
inline std::vector<chemlab::DataFile> files_with(std::string_view file, std::string_view old_text,
                                                 std::string_view new_text) {
    std::vector<chemlab::DataFile> changed = files();
    bool found = false;
    for (chemlab::DataFile &candidate : changed) {
        if (candidate.name == file) {
            const std::size_t at = candidate.text.find(old_text);
            REQUIRE_MESSAGE(at != std::string::npos, "the fixture has no such text: ", old_text);
            candidate.text.replace(at, old_text.size(), new_text);
            found = true;
        }
    }
    REQUIRE(found);
    return changed;
}

inline std::unique_ptr<const chemlab::Database> load(const std::vector<chemlab::DataFile> &files) {
    chemlab::LoadedData loaded = chemlab::load_database(files);
    REQUIRE_MESSAGE(loaded.database != nullptr, chemlab::describe(loaded.errors));
    return std::move(loaded.database);
}

inline const chemlab::Database &database() {
    static const std::unique_ptr<const chemlab::Database> loaded = load(files());
    return *loaded;
}

inline chemlab::SubstanceIndex index_of(std::string_view id) {
    const auto found = database().find_substance(id);
    REQUIRE_MESSAGE(found.has_value(), "no such Substance: ", id);
    return *found;
}

} // namespace fixtures
