// Builds a Database from the data files. Each read_ function turns one file into records and
// reports what is wrong with it; reading always goes on to the end, so one load finds every
// mistake.

#include "data_entry.h"
#include "formula.h"

#include "chemlab/constants.h"
#include "chemlab/water.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <functional>

namespace chemlab::detail {

namespace {

constexpr Units no_unit = {};
constexpr Units molar_energy = {{"kJ/mol", 1000.0}, {"J/mol", 1.0}};
constexpr Units molar_heat = {{"J/(mol K)", 1.0}};
constexpr Units density = {{"g/cm3", 1.0}, {"g/mL", 1.0}};
constexpr Units molar_volume = {{"cm3/mol", 1.0}, {"mL/mol", 1.0}};
constexpr Units absorptivity = {{"L/(mol cm)", 1.0}};
constexpr Units temperature = {{"K", 1.0}, {"°C", 1.0, zero_celsius_K}};
constexpr Units percent = {{"%", 1.0}};
constexpr Units pressure_in_kPa = {
    {"kPa", 1.0}, {"bar", 100.0}, {"mmHg", standard_atmosphere_kPa / 760.0}};
constexpr Units seconds = {{"s", 1.0}};
constexpr Units log_flux = {{"log10 mol/(m2 s)", 1.0}};
constexpr Units molality = {{"mol/kg", 1.0}};
constexpr Units grain_size = {{"um", 1e-3}, {"mm", 1.0}};
constexpr Units volts = {{"V", 1.0}};
constexpr Units molarity = {{"mol/L", 1.0}};

// What comes after the formula and charge in the id of a Substance.
std::string_view suffix_of(SubstanceForm form) {
    switch (form) {
    case SubstanceForm::solid: return "(s)";
    case SubstanceForm::liquid: return "(l)";
    case SubstanceForm::gas: return "(g)";
    case SubstanceForm::aqueous: return "(aq)";
    }
    return "";
}

// Colours in the files are sRGB, as seen on screen. Light adds up linearly, so that is how
// they are kept for mixing. The curve is the sRGB standard, IEC 61966-2-1.
double linear_light(double srgb) {
    return srgb <= 0.04045 ? srgb / 12.92 : std::pow((srgb + 0.055) / 1.055, 2.4);
}

template <typename Value>
struct Choice {
    std::string_view name;
    Value value;
};

// Diameter of the grains of a solid that has no grain_size, such as a fresh precipitate. Chosen
// by eye so that 1 g/L of barium sulfate looks like milk. It only decides how cloudy a liquid is
// drawn.
constexpr double fine_grain_mm = 0.005;

// The value whose name the file uses, or the first one when it uses none of them.
template <typename Value>
Value choice(const Entry &entry, const char *key, std::initializer_list<Choice<Value>> choices) {
    const std::string name = entry.required_text(key);
    const auto *match = std::ranges::find(choices, name, &Choice<Value>::name);
    if (match != choices.end()) {
        return match->value;
    }
    if (!name.empty()) {
        std::string names;
        for (const auto &possible : choices) {
            names += (names.empty() ? "" : ", ") + std::string(possible.name);
        }
        entry.complain(std::string(key) + " is " + quoted(name) + "; it should be one of " + names);
    }
    return choices.begin()->value;
}

} // namespace

class DatabaseReader {
public:
    explicit DatabaseReader(std::span<const DataFile> files) : files_(files) {}

    LoadedData read();

private:
    using ReadEntry = std::function<void(const Entry &)>;

    OpenFile open(const std::string &name) { return {name, &source_keys_, &loaded_.errors}; }
    const DataFile *file_named(std::string_view name) const;
    void check_file_names();
    void check_files_passed_on();
    // Calls `read` for every entry of the list `key` in a file. Does nothing when an optional
    // file is not there. `whole_file` sees the top of the file first.
    void for_each_entry(const char *file_name, const char *key, const char *id_key,
                        const ReadEntry &read, const ReadEntry &whole_file = {});

    void read_sources();
    void read_elements();
    void read_substances();
    void read_equilibria();
    void work_out_volumes();
    void read_half_reactions();
    void read_curated_reactions();
    void read_rates();
    void read_strong_solutions();
    void read_reagents();
    void read_apparatus();

    Substance read_substance(const Entry &entry);
    void read_composition(const Entry &entry, Substance &substance);
    void order_substances(std::vector<Substance> substances);
    std::vector<ReactionTerm> read_terms(const Entry &entry, const char *key, double *electrons);
    // Reactants negative, products positive. `electrons` is null where e- is not allowed.
    std::vector<ReactionTerm> read_reaction(const Entry &entry, double *electrons);
    void read_solution(const Entry &entry, Reagent &reagent);
    void complete_enthalpies();
    void fill_slot_properties();
    void work_out_heats_of_dilution();

    std::optional<SubstanceIndex> substance_named(const Entry &entry, std::string_view id);
    void warn(std::string_view file, std::string_view entry, std::string message) {
        loaded_.warnings.push_back({std::string(file), std::string(entry), std::move(message)});
    }

    std::span<const DataFile> files_;
    LoadedData loaded_;
    // Private constructor, so make_unique cannot be used.
    std::unique_ptr<Database> data_{new Database};
    SourceKeys source_keys_;
    std::map<std::string, ElementIndex, std::less<>> element_by_symbol_;
    std::vector<std::optional<double>> enthalpies_; // of formation, by SubstanceIndex
    std::vector<double> dissolved_volumes_mL_;      // per mol, by SubstanceIndex
    // As measured, for all of a solution with one mol of the acid; less the ions and the water
    // when everything else has been read.
    struct MeasuredDilution {
        SubstanceIndex acid;
        MeasuredCurve kJ_per_mol, J_per_g_K; // by mol of water per mol of acid
    };
    std::vector<MeasuredDilution> measured_dilutions_;
    std::vector<double> atomic_heats_; // J/(mol K), by element; empty when not given
};

LoadedData DatabaseReader::read() {
    check_file_names();
    read_sources();
    read_elements();
    read_substances();
    if (data_->substances_.empty()) {
        return std::move(loaded_); // Everything else refers to Substances.
    }
    read_equilibria();
    work_out_volumes();
    read_half_reactions();
    read_curated_reactions();
    read_strong_solutions();
    complete_enthalpies();
    read_reagents();
    read_rates();
    read_apparatus();
    check_files_passed_on();
    fill_slot_properties();
    work_out_heats_of_dilution();
    if (loaded_.errors.empty()) {
        loaded_.database = std::move(data_);
    }
    return std::move(loaded_);
}

const DataFile *DatabaseReader::file_named(std::string_view name) const {
    const auto match = std::ranges::find(files_, name, &DataFile::name);
    return match == files_.end() ? nullptr : &*match;
}

void DatabaseReader::check_file_names() {
    constexpr std::string_view known[] = {
        "sources.json",        "elements.json",          "substances.json",
        "equilibria.json",     "half_reactions.json",    "curated_reactions.json",
        "reagents.json",       "apparatus.json",         "hazards.json"};
    for (const DataFile &file : files_) {
        if (std::ranges::find(known, file.name) == std::end(known) &&
            !file.name.starts_with("experiments/")) {
            open(file.name).complain("", "this is not one of ChemLab's data files");
        }
    }
    for (const char *needed : {"sources.json", "elements.json", "substances.json"}) {
        if (file_named(needed) == nullptr) {
            open(needed).complain("", "the file is missing");
        }
    }
}

void DatabaseReader::check_files_passed_on() {
    for (const DataFile &data_file : files_) {
        if (data_file.name == "hazards.json" || data_file.name.starts_with("experiments/")) {
            const OpenFile file = open(data_file.name);
            if (const Document document = file.parse(data_file.text)) {
                file.check_sources(yyjson_doc_get_root(document.get()));
            }
        }
    }
}

void DatabaseReader::for_each_entry(const char *file_name, const char *key, const char *id_key,
                                    const ReadEntry &read, const ReadEntry &whole_file) {
    const DataFile *data_file = file_named(file_name);
    if (data_file == nullptr) {
        return;
    }
    const OpenFile file = open(file_name);
    const Document document = file.parse(data_file->text);
    if (!document) {
        return;
    }
    yyjson_val *root = yyjson_doc_get_root(document.get());
    file.check_sources(root);
    const Entry top(file, root, "");
    if (whole_file) {
        whole_file(top);
    }
    yyjson_val *list = yyjson_is_obj(root) ? top.find(key) : nullptr;
    if (!yyjson_is_arr(list)) {
        file.complain("", "the file has no list called " + quoted(key));
        return;
    }
    std::set<std::string> ids;
    std::map<std::string, std::vector<std::string>> unread; // key to the entries that have it
    std::size_t position = 0;
    yyjson_arr_iter items = yyjson_arr_iter_with(list);
    while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
        ++position;
        yyjson_val *id = yyjson_is_obj(item) ? yyjson_obj_get(item, id_key) : nullptr;
        if (!yyjson_is_str(id) || yyjson_get_len(id) == 0) {
            file.complain("", "entry " + std::to_string(position) + " of " + quoted(key) +
                                  " has no " + id_key);
            continue;
        }
        const Entry entry(file, item, yyjson_get_str(id));
        if (!ids.insert(entry.id()).second) {
            entry.complain("the " + std::string(id_key) + " is used twice");
            continue;
        }
        read(entry);
        for (const std::string &name : entry.unread()) {
            if (name != id_key && name != "source" && name != "note") {
                unread[name].push_back(entry.id());
            }
        }
    }
    for (const auto &[name, entries] : unread) {
        const std::size_t others = entries.size() - 1;
        warn(file_name, entries.front(),
             quoted(name) + " is not read by the library" +
                 (others > 0 ? "; it is also in " + std::to_string(others) + " more" : ""));
    }
}

void DatabaseReader::read_sources() {
    const DataFile *data_file = file_named("sources.json");
    if (data_file == nullptr) {
        return;
    }
    const OpenFile file = open("sources.json");
    const Document document = file.parse(data_file->text);
    if (!document) {
        return;
    }
    yyjson_val *list = yyjson_obj_get(yyjson_doc_get_root(document.get()), "sources");
    if (!yyjson_is_obj(list)) {
        file.complain("", "the file has no object called \"sources\"");
        return;
    }
    yyjson_obj_iter fields = yyjson_obj_iter_with(list);
    while (yyjson_val *key = yyjson_obj_iter_next(&fields)) {
        const Entry entry(file, yyjson_obj_iter_get_val(key), yyjson_get_str(key));
        Source source;
        source.key = entry.id();
        source.title = entry.required_text("title");
        source.url = entry.text("url");
        source.licence = entry.required_text("licence");
        source.retrieved = entry.text("retrieved");
        source.note = entry.text("note");
        if (!source_keys_.insert(source.key).second) {
            entry.complain("the source is listed twice");
        }
        data_->sources_.push_back(std::move(source));
    }
}

void DatabaseReader::read_elements() {
    const auto read_element = [this](const Entry &entry) {
        Element element;
        element.symbol = entry.id();
        element.name = entry.required_text("name");
        element.number = entry.whole_number("number").value_or(0);
        if (element.number < 1) {
            entry.complain("number must be the atomic number");
        }
        element.atomic_mass = entry.required_positive(entry.number("atomic_mass"), "atomic_mass");
        element.category = entry.text("category");
        element.block = entry.text("block");
        element.electron_configuration = entry.text("electron_configuration");
        element.standard_state = entry.text("standard_state");
        element.group = entry.whole_number("group");
        element.period = entry.whole_number("period");
        element.electronegativity = entry.number("electronegativity");
        element.atomic_radius_pm = entry.number("atomic_radius_pm");
        element.ionization_energy_eV = entry.number("ionization_energy_eV");
        element.electron_affinity_eV = entry.number("electron_affinity_eV");
        element.melting_point_K = entry.number("melting_point_K");
        element.boiling_point_K = entry.number("boiling_point_K");
        element.density_g_per_mL = entry.number("density_g_cm3");
        // "1766", or "Ancient" for the ones nobody discovered.
        yyjson_val *year = entry.find("year_discovered");
        element.year_discovered = yyjson_is_num(year)
                                      ? text_of(yyjson_get_num(year))
                                      : entry.text("year_discovered");
        if (yyjson_val *states = entry.find("oxidation_states")) {
            if (!yyjson_is_arr(states)) {
                entry.complain("oxidation_states must be a list of numbers");
            }
            yyjson_arr_iter items = yyjson_arr_iter_with(states);
            while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
                if (yyjson_is_int(item)) {
                    element.oxidation_states.push_back(static_cast<int>(yyjson_get_num(item)));
                } else {
                    entry.complain("oxidation_states must be a list of whole numbers");
                }
            }
        }
        element_by_symbol_.emplace(element.symbol,
                                   static_cast<ElementIndex>(data_->elements_.size()));
        data_->elements_.push_back(std::move(element));
    };
    for_each_entry("elements.json", "elements", "symbol", read_element, [](const Entry &file) {
        if (!file.has("source")) {
            file.complain("the file has no source for its values");
        }
    });
}

void DatabaseReader::read_composition(const Entry &entry, Substance &substance) {
    bool complete = true;
    for (const auto &[symbol, count] : entry.numbers_by_name("composition", no_unit)) {
        const auto element = element_by_symbol_.find(symbol);
        if (element == element_by_symbol_.end()) {
            entry.complain("composition: " + quoted(symbol) +
                           " is not an Element in elements.json");
            complete = false;
        } else if (count <= 0.0) {
            entry.complain("composition: the count of " + symbol + " must be above 0");
            complete = false;
        } else {
            substance.composition.push_back({element->second, count});
            substance.molar_mass_g += count * data_->elements_[element->second].atomic_mass;
        }
    }
    if (!complete || substance.composition.empty()) {
        return;
    }
    // A slip here would give a wrong molar mass without any other sign, so compare it with
    // the formula. Formulas that are written some other way are left alone.
    const std::optional<std::map<std::string, double>> atoms = atoms_in(substance.formula);
    if (!atoms) {
        return;
    }
    const bool same =
        atoms->size() == substance.composition.size() &&
        std::ranges::all_of(substance.composition, [&](const ElementCount &part) {
            const auto counted = atoms->find(data_->elements_[part.element].symbol);
            return counted != atoms->end() && std::abs(counted->second - part.count) < 1e-9;
        });
    if (!same) {
        entry.complain("the composition does not match the formula " + substance.formula);
    }
}

Substance DatabaseReader::read_substance(const Entry &entry) {
    Substance substance;
    substance.id = entry.id();
    substance.name = entry.required_text("name");
    substance.formula = entry.required_text("formula");
    substance.display = entry.required_text("display");
    substance.form = choice<SubstanceForm>(entry, "form",
                                           {{"solid", SubstanceForm::solid},
                                            {"liquid", SubstanceForm::liquid},
                                            {"gas", SubstanceForm::gas},
                                            {"aqueous", SubstanceForm::aqueous}});
    if (const std::string_view suffix = suffix_of(substance.form);
        !substance.id.ends_with(suffix)) {
        entry.complain("the id must end in " + std::string(suffix) + " to match its form");
    }
    const std::optional<int> charge = entry.whole_number("charge");
    if (!charge && !entry.has("charge")) {
        entry.complain("charge is missing");
    }
    substance.charge = charge.value_or(0);
    read_composition(entry, substance);

    substance.enthalpy_of_formation_J = entry.quantity("enthalpy_of_formation", molar_energy);
    substance.entropy_J_per_K = entry.quantity("entropy", molar_heat);
    substance.heat_capacity_J_per_K = entry.quantity("heat_capacity", molar_heat);
    // An ion can lower the heat capacity of the water around it. Nothing else can be negative.
    if (substance.heat_capacity_J_per_K && substance.form != SubstanceForm::aqueous) {
        entry.required_positive(substance.heat_capacity_J_per_K, "heat_capacity");
    }
    substance.density_g_per_mL = entry.quantity("density", density);
    substance.molar_volume_mL = entry.quantity("molar_volume", molar_volume);
    if (const auto activity = entry.part("activity")) {
        activity->require_source("activity");
        substance.activity = Activity{activity->required(activity->number("a"), "a"),
                                      activity->number("b").value_or(0.0)};
    }
    if (const auto absorbs = entry.part("absorptivity")) {
        absorbs->require_source("absorptivity");
        absorbs->unit("absorptivity", absorptivity);
        substance.absorptivity = absorbs->rgb("rgb");
        if (!absorbs->has("rgb")) {
            entry.complain("absorptivity has no rgb");
        }
    }
    substance.color = entry.rgb("color");
    if (substance.color && std::ranges::max(*substance.color) > 1.0) {
        entry.complain("color must be between 0 and 1");
    }
    substance.grain_size_mm = entry.quantity("grain_size", grain_size);
    if (substance.grain_size_mm) {
        entry.required_positive(substance.grain_size_mm, "grain_size");
    }
    substance.solubility_mol_per_kg = entry.quantity("solubility", molality);
    if (substance.solubility_mol_per_kg) {
        entry.required_positive(substance.solubility_mol_per_kg, "solubility");
        if (substance.form != SubstanceForm::solid) {
            entry.complain("solubility is only for solids");
        }
    }
    if (const auto appearance = entry.part("appearance")) {
        appearance->require_source("appearance");
        substance.appearance = appearance->required_text("text");
    }
    if (const auto range = entry.part("transition_range")) {
        range->require_source("transition_range");
        const TransitionRange pH{range->required(range->number("lower"), "lower"),
                                 range->required(range->number("upper"), "upper")};
        if (pH.lower_pH >= pH.upper_pH) {
            entry.complain("transition_range: lower must be below upper");
        }
        substance.transition_range = pH;
    }
    if (const auto vapor = entry.part("vapor_pressure")) {
        vapor->require_source("vapor_pressure");
        const std::optional<Unit> unit = vapor->unit("vapor_pressure", pressure_in_kPa);
        VaporPressure antoine;
        // log10(p / unit) = A - B / (T + C), so another unit of pressure only shifts A.
        antoine.a = vapor->required(vapor->number("A"), "A") +
                    std::log10(unit.value_or(Unit{""}).factor);
        antoine.b = vapor->required(vapor->number("B"), "B");
        antoine.c = vapor->required(vapor->number("C"), "C");
        antoine.min_K = vapor->required(vapor->number("min_K"), "min_K");
        antoine.max_K = vapor->required(vapor->number("max_K"), "max_K");
        if (antoine.min_K >= antoine.max_K) {
            entry.complain("vapor_pressure: min_K must be below max_K");
        }
        substance.vapor_pressure = antoine;
    }
    substance.flash_point_K = entry.quantity("flash_point", temperature);
    if (const auto range = entry.part("flammable_range")) {
        range->require_source("flammable_range");
        range->unit("flammable_range", percent);
        const FlammableRange limits{range->required(range->number("lower"), "lower"),
                                    range->required(range->number("upper"), "upper")};
        if (limits.lower_percent >= limits.upper_percent) {
            entry.complain("flammable_range: lower must be below upper");
        }
        substance.flammable_range = limits;
    }

    const bool condensed =
        substance.form == SubstanceForm::solid || substance.form == SubstanceForm::liquid;
    // The density of water is calculated from its temperature instead.
    if (condensed && substance.id != "H2O(l)") {
        entry.required_positive(substance.density_g_per_mL, "density");
    }
    if (substance.form == SubstanceForm::liquid && substance.id != "H2O(l)") {
        const std::optional<bool> miscible = entry.flag("miscible_with_water");
        substance.miscible_with_water = miscible.value_or(true);
        if (!miscible) {
            warn("substances.json", substance.id,
                 "miscible_with_water is not given; taken to mix with water");
        }
    }
    if (!substance.heat_capacity_J_per_K) {
        warn("substances.json", substance.id,
             "heat_capacity is not given; it takes up no heat when the temperature changes");
    }
    if (substance.form == SubstanceForm::solid && !substance.color) {
        warn("substances.json", substance.id, "color is not given; drawn white");
    }
    return substance;
}

void DatabaseReader::read_substances() {
    std::vector<Substance> substances;
    for_each_entry("substances.json", "substances", "id",
                   [&](const Entry &entry) { substances.push_back(read_substance(entry)); });
    if (substances.empty()) {
        return;
    }
    if (std::ranges::find(substances, "H2O(l)", &Substance::id) == substances.end()) {
        open("substances.json")
            .complain("H2O(l)", "water is missing, and nothing works without it");
        return;
    }
    if (substances.size() >= 0xffff) {
        open("substances.json").complain("", "there are too many Substances");
        return;
    }
    order_substances(std::move(substances));
}

// Puts the Substances of one Phase next to each other, so that a Phase is one unbroken run of
// slots. Inside a Phase the order of the file is kept.
void DatabaseReader::order_substances(std::vector<Substance> substances) {
    enum Rank { water, mixes_with_water, dissolved, organic, gas, solid, rank_count };
    const auto rank = [](const Substance &substance) {
        switch (substance.form) {
        case SubstanceForm::aqueous: return dissolved;
        case SubstanceForm::gas: return gas;
        case SubstanceForm::solid: return solid;
        case SubstanceForm::liquid: break;
        }
        if (substance.id == "H2O(l)") {
            return water;
        }
        return substance.miscible_with_water ? mixes_with_water : organic;
    };
    std::ranges::stable_sort(substances, {}, rank);

    std::array<SlotRange, rank_count> ranges{};
    for (const Substance &substance : substances) {
        ++ranges[rank(substance)].count;
    }
    for (std::size_t i = 1; i < ranges.size(); ++i) {
        ranges[i].first = ranges[i - 1].first + ranges[i - 1].count;
    }
    const auto slots = [this](Phase phase) -> SlotRange & {
        return data_->slots_[static_cast<std::size_t>(phase)];
    };
    slots(Phase::aqueous) = {0, ranges[organic].first};
    slots(Phase::organic) = ranges[organic];
    slots(Phase::gas) = ranges[gas];
    slots(Phase::settled) = ranges[solid];
    slots(Phase::suspended) = {substances.size(), ranges[solid].count};
    data_->solutes_ = ranges[dissolved];

    for (std::size_t i = 0; i < substances.size(); ++i) {
        data_->substance_by_id_.emplace(substances[i].id, static_cast<SubstanceIndex>(i));
    }
    data_->substances_ = std::move(substances);
}

std::optional<SubstanceIndex> DatabaseReader::substance_named(const Entry &entry,
                                                              std::string_view id) {
    const std::optional<SubstanceIndex> index = data_->find_substance(id);
    if (!index) {
        entry.complain(quoted(id) + " is not a Substance in substances.json");
    }
    return index;
}

std::vector<ReactionTerm> DatabaseReader::read_terms(const Entry &entry, const char *key,
                                                     double *electrons) {
    std::vector<ReactionTerm> terms;
    for (const auto &[id, coefficient] : entry.numbers_by_name(key, no_unit)) {
        if (id == "e-") {
            if (electrons != nullptr) {
                *electrons = coefficient;
            } else {
                entry.complain("\"e-\" may only be used in half_reactions.json");
            }
        } else if (const auto index = substance_named(entry, id)) {
            terms.push_back({*index, coefficient});
        }
    }
    return terms;
}

std::vector<ReactionTerm> DatabaseReader::read_reaction(const Entry &entry, double *electrons) {
    const std::size_t errors_before = loaded_.errors.size();
    std::vector<ReactionTerm> reaction = read_terms(entry, "reaction", electrons);
    if (loaded_.errors.size() != errors_before) {
        return reaction; // It cannot balance with a part missing.
    }
    std::vector<double> atoms(data_->elements_.size(), 0.0);
    double charge = electrons != nullptr ? -*electrons : 0.0;
    for (const ReactionTerm &term : reaction) {
        if (term.coefficient == 0.0) {
            entry.complain("the coefficient of " + data_->substance(term.substance).id + " is 0");
        }
        const Substance &substance = data_->substance(term.substance);
        charge += term.coefficient * substance.charge;
        for (const ElementCount &part : substance.composition) {
            atoms[part.element] += term.coefficient * part.count;
        }
    }
    constexpr double tolerance = 1e-6; // for coefficients such as 0.3333333
    const auto signed_text = [](double number) {
        return (number > 0.0 ? "+" : "") + text_of(number);
    };
    std::string imbalance;
    for (std::size_t element = 0; element < atoms.size(); ++element) {
        if (std::abs(atoms[element]) > tolerance) {
            imbalance +=
                data_->elements_[element].symbol + " " + signed_text(atoms[element]) + ", ";
        }
    }
    if (std::abs(charge) > tolerance) {
        imbalance += "charge " + signed_text(charge) + ", ";
    }
    if (!imbalance.empty()) {
        imbalance.resize(imbalance.size() - 2);
        entry.complain("the reaction does not balance; products minus reactants: " + imbalance);
    }
    return reaction;
}

void DatabaseReader::read_equilibria() {
    std::map<SubstanceIndex, std::string> defined_by;
    for_each_entry("equilibria.json", "equilibria", "id", [&](const Entry &entry) {
        Equilibrium equilibrium;
        equilibrium.id = entry.id();
        equilibrium.reaction = read_reaction(entry, nullptr);
        equilibrium.log10_k = entry.required(entry.quantity("log10_k", no_unit), "log10_k");
        equilibrium.enthalpy_J = entry.quantity("enthalpy", molar_energy);
        equilibrium.relaxation_time_s = entry.quantity("relaxation_time", seconds);
        if (equilibrium.relaxation_time_s && *equilibrium.relaxation_time_s <= 0.0) {
            entry.complain("relaxation_time must be above 0");
        }
        equilibrium.precipitates = entry.flag("precipitates").value_or(true);
        const std::string defines = entry.required_text("defines");
        if (const auto index = defines.empty() ? std::nullopt : substance_named(entry, defines)) {
            equilibrium.defines = *index;
            if (std::ranges::find(equilibrium.reaction, *index, &ReactionTerm::substance) ==
                equilibrium.reaction.end()) {
                entry.complain(defines + " does not take part in the reaction that defines it");
            }
            const auto [earlier, is_new] = defined_by.emplace(*index, entry.id());
            if (!is_new) {
                entry.complain(defines + " is already defined by " + earlier->second);
            }
        }
        data_->equilibria_.push_back(std::move(equilibrium));
    });
    for (const Equilibrium &equilibrium : data_->equilibria_) {
        for (const ReactionTerm &term : equilibrium.reaction) {
            const auto definition = defined_by.find(term.substance);
            if (term.substance != equilibrium.defines && definition != defined_by.end()) {
                open("equilibria.json")
                    .complain(equilibrium.id,
                              "the reaction must be written in master species, but " +
                                  data_->substance(term.substance).id + " is defined by " +
                                  definition->second);
            }
        }
    }
}

void DatabaseReader::read_half_reactions() {
    for_each_entry("half_reactions.json", "half_reactions", "id", [&](const Entry &entry) {
        HalfReaction half;
        half.id = entry.id();
        double electrons = 0.0;
        half.reaction = read_reaction(entry, &electrons);
        half.electrons = -electrons;
        if (half.electrons <= 0.0) {
            entry.complain("a reduction must have e- as a reactant, with a negative number");
        }
        half.standard_potential_V =
            entry.required(entry.quantity("standard_potential", volts), "standard_potential");
        data_->half_reactions_.push_back(std::move(half));
    });
}

// The block `rates`: transport, dissolving, precipitation, gas exchange and sizes of pieces.
void DatabaseReader::read_rates() {
    const std::size_t solids = data_->slots(Phase::settled).count;
    data_->pieces_.assign(solids, Pieces{});
    const DataFile *data_file = file_named("curated_reactions.json");
    if (data_file == nullptr) {
        return;
    }
    OpenFile file = open("curated_reactions.json");
    std::vector<DataError> already_reported;
    file.errors = &already_reported;
    const Document document = file.parse(data_file->text);
    file.errors = &loaded_.errors;
    yyjson_val *block =
        document ? yyjson_obj_get(yyjson_doc_get_root(document.get()), "rates") : nullptr;
    if (block == nullptr) {
        return;
    }
    const Entry all(file, block, "rates");
    ProcessRates &rates = data_->rates_;
    rates.given = true;
    constexpr double um = 1e-3;
    const auto positive = [](const Entry &entry, const char *key, Units units) {
        return entry.required_positive(entry.quantity(key, units), key);
    };
    const auto section = [&](const char *key) {
        std::optional<Entry> part = all.part(key);
        if (!part) {
            all.complain(quoted(key) + " is missing");
        }
        return part;
    };
    if (const auto transport = section("transport")) {
        rates.diffusion_m2_per_s = positive(*transport, "diffusion_coefficient", {{"m2/s"}});
        rates.film_still_m = positive(*transport, "film_still", {{"m"}});
        rates.film_stirred_m = positive(*transport, "film_stirred", {{"m"}});
    }
    if (const auto precipitation = section("precipitation")) {
        rates.precipitation_time_s = positive(*precipitation, "relaxation_time", {{"s"}});
        rates.fresh_grain_mm =
            positive(*precipitation, "settling_grain_size", {{"um", um}, {"mm"}});
        rates.digested_grain_mm =
            positive(*precipitation, "digested_grain_size", {{"um", um}, {"mm"}});
    }
    if (const auto gas = section("gas_exchange")) {
        rates.gas_transfer_still_m_per_s = positive(*gas, "transfer_still", {{"m/s"}});
        rates.gas_transfer_stirred_m_per_s = positive(*gas, "transfer_stirred", {{"m/s"}});
        rates.bubble_time_s = positive(*gas, "bubble_relaxation_time", {{"s"}});
    }
    if (const auto acid = all.part("salt_in_acid")) {
        rates.salt_in_acid_m_per_s = positive(*acid, "rate_constant", {{"m/s"}});
    }
    if (yyjson_val *minerals = all.find("mineral_dissolution"); yyjson_is_obj(minerals)) {
        yyjson_obj_iter items = yyjson_obj_iter_with(minerals);
        while (yyjson_val *key = yyjson_obj_iter_next(&items)) {
            const Entry mineral(file, yyjson_obj_iter_get_val(key), yyjson_get_str(key));
            const std::optional<SubstanceIndex> solid = substance_named(mineral, mineral.id());
            if (!solid) {
                continue;
            }
            MineralRate rate;
            rate.solid = *solid;
            if (const auto neutral = mineral.part("neutral")) {
                rate.neutral_mol_per_m2_s = std::pow(
                    10.0, neutral->required(neutral->quantity("log10_k", log_flux), "log10_k"));
                rate.neutral_activation_J =
                    neutral->quantity("activation_energy", molar_energy).value_or(0.0);
            }
            if (const auto acid = mineral.part("acid")) {
                rate.acid_mol_per_m2_s = std::pow(
                    10.0, acid->required(acid->quantity("log10_k", log_flux), "log10_k"));
                rate.acid_activation_J =
                    acid->quantity("activation_energy", molar_energy).value_or(0.0);
                rate.acid_order = acid->required(acid->number("order_in_H+"), "order_in_H+");
            }
            rates.minerals.push_back(rate);
        }
    }
    yyjson_arr_iter items = yyjson_arr_iter_with(all.find("reagent_pieces"));
    while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
        const Entry entry(file, item, "reagent_pieces");
        const std::string reagent = entry.required_text("reagent");
        Pieces pieces;
        pieces.size_mm = positive(entry, "size", {{"mm"}, {"um", um}});
        const std::string shape = entry.required_text("shape");
        if (shape == "wire") {
            pieces.area_factor = 4.0;
            pieces.shrink_exponent = 0.5;
        } else if (shape == "ribbon" || shape == "sheet") {
            pieces.area_factor = 2.0;
            pieces.shrink_exponent = 0.0;
        } else if (shape != "sphere") {
            entry.complain("shape is " + quoted(shape) +
                           "; it should be sphere, wire, ribbon or sheet");
        }
        if (reagent == "default") {
            for (std::size_t i = 0; i < solids; ++i) {
                if (data_->pieces_[i].size_mm <= 0.0) {
                    data_->pieces_[i] = pieces;
                }
            }
            continue;
        }
        const auto found = std::ranges::find(data_->reagents_, reagent, &Reagent::id);
        if (found == data_->reagents_.end() || found->form != ReagentForm::solid) {
            entry.complain(quoted(reagent) + " is not a solid Reagent");
            continue;
        }
        data_->pieces_[found->substance - data_->slots(Phase::settled).first] = pieces;
    }
}

void DatabaseReader::read_curated_reactions() {
    for_each_entry("curated_reactions.json", "curated_reactions", "id", [&](const Entry &entry) {
        CuratedReaction curated;
        curated.id = entry.id();
        curated.reaction = read_reaction(entry, nullptr);
        if (const auto rate = entry.part("rate")) {
            curated.rate.law = rate->required_text("law");
            // The unit depends on the law, so the code for that law has to check it.
            if (const auto constant = rate->part("rate_constant")) {
                curated.rate.rate_constant =
                    constant->required_positive(constant->number("value"), "rate_constant");
                curated.rate.rate_constant_unit = constant->text("unit");
                if (curated.rate.rate_constant_unit.empty()) {
                    entry.complain("rate_constant has no unit");
                }
            } else if (!rate->has("rate_constant")) {
                entry.complain("rate_constant is missing");
            }
            if (rate->has("orders")) {
                curated.rate.orders = read_terms(*rate, "orders", nullptr);
            }
            curated.rate.activation_energy_J = rate->quantity("activation_energy", molar_energy);
            curated.rate.induction_s = rate->quantity("induction_s", {{"s"}});
        } else if (!entry.has("rate")) {
            entry.complain("rate is missing");
        }
        curated.requirements = yyjson_is_str(entry.find("requires"))
                                   ? std::vector<std::string>{entry.text("requires")}
                                   : entry.texts("requires");
        curated.lost_as_smoke = entry.quantity("products_lost_as_smoke", no_unit).value_or(0.0);
        curated.autoignition_K = entry.quantity("autoignition", {{"K"}});
        curated.flame_color = entry.rgb("flame_color");
        data_->curated_reactions_.push_back(std::move(curated));
    });
}

// The block `solutions`: what was measured of strong solutions and away from 25 C.
void DatabaseReader::read_strong_solutions() {
    const DataFile *data_file = file_named("curated_reactions.json");
    if (data_file == nullptr) {
        return;
    }
    OpenFile file = open("curated_reactions.json");
    std::vector<DataError> already_reported;
    file.errors = &already_reported;
    const Document document = file.parse(data_file->text);
    file.errors = &loaded_.errors;
    yyjson_val *block =
        document ? yyjson_obj_get(yyjson_doc_get_root(document.get()), "solutions") : nullptr;
    if (block == nullptr) {
        return;
    }
    const Entry all(file, block, "solutions");
    // Calls `read` with each entry of a list and the Substance under `key`.
    const auto each = [&](const char *list, const char *key, const auto &read) {
        yyjson_arr_iter items = yyjson_arr_iter_with(all.find(list));
        while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
            const Entry unnamed(file, item, list);
            const Entry entry(file, item, std::string(list) + " " + unnamed.required_text(key));
            entry.require_source(key);
            if (const auto substance = substance_named(entry, entry.text(key))) {
                read(entry, *substance);
            }
        }
    };
    const auto numbers = [](const Entry &entry, const char *key) {
        std::vector<double> result;
        yyjson_arr_iter items = yyjson_arr_iter_with(entry.find(key));
        while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
            if (!yyjson_is_num(item)) {
                entry.complain(quoted(key) + " must be a list of numbers");
                return std::vector<double>{};
            }
            result.push_back(yyjson_get_num(item));
        }
        return result;
    };

    each("constants", "defines", [&](const Entry &entry, SubstanceIndex defines) {
        const auto equilibrium =
            std::ranges::find(data_->equilibria_, defines, &Equilibrium::defines);
        if (equilibrium == data_->equilibria_.end() ||
            data_->substance(defines).form != SubstanceForm::aqueous) {
            entry.complain("only for a dissolved Substance that an equilibrium defines");
            return;
        }
        const std::vector<double> terms = numbers(entry, "log10_k_terms");
        const std::vector<double> range = numbers(entry, "range_C");
        ConstantCurve curve;
        if (terms.size() != curve.terms.size() || range.size() != 2 || range[0] > 25.0 ||
            range[1] < 25.0) {
            entry.complain("it needs 6 log10_k_terms, and a range_C of two numbers with 25 "
                           "between them");
            return;
        }
        std::ranges::copy(terms, curve.terms.begin());
        curve.least_K = zero_celsius_K + range[0];
        curve.most_K = zero_celsius_K + range[1];
        const double at_25 = curve.log10_k(reference_temperature_K);
        if (std::abs(at_25 - equilibrium->log10_k) > 0.1) {
            entry.complain("log10_k_terms give " + text_of(at_25) + " at 25 C, but log10_k is " +
                           text_of(equilibrium->log10_k));
        }
        equilibrium->curve = curve;
    });
    each("solubilities", "solid", [&](const Entry &entry, SubstanceIndex index) {
        Substance &solid = data_->substances_[index];
        const std::vector<double> celsius = numbers(entry, "at_C");
        const std::vector<double> grams = numbers(entry, "g_per_100_g_water");
        if (!solid.solubility_mol_per_kg || solid.formula.find(':') != std::string::npos) {
            entry.complain("only for a solid without water of crystallization that has a "
                           "solubility at 25 C");
        } else if (celsius.empty() || celsius.size() != grams.size() ||
                   std::ranges::adjacent_find(celsius, std::greater_equal{}) != celsius.end() ||
                   std::ranges::find(celsius, 25.0) != celsius.end() ||
                   std::ranges::min(grams) <= 0.0) {
            entry.complain("at_C and g_per_100_g_water must be equally long, with rising "
                           "temperatures other than 25 and amounts above 0");
        } else {
            for (std::size_t i = 0; i < celsius.size(); ++i) {
                solid.solubility_elsewhere.push_back(
                    {zero_celsius_K + celsius[i], 10.0 * grams[i] / solid.molar_mass_g});
            }
        }
    });
    each("interactions", "of", [&](const Entry &entry, SubstanceIndex first) {
        const auto second = substance_named(entry, entry.required_text("with"));
        const double strength =
            entry.required(entry.quantity("coefficient", {{"kg/mol"}}), "coefficient");
        if (!second) {
            return;
        }
        if (first == *second || data_->substance(first).form != SubstanceForm::aqueous ||
            data_->substance(*second).form != SubstanceForm::aqueous) {
            entry.complain("an interaction is between two different dissolved Substances");
            return;
        }
        data_->interactions_.push_back(
            {first, *second, strength,
             entry.quantity("change_with_inverse_temperature", {{"kg K/mol"}}).value_or(0.0)});
    });
    each("other_anions", "with", [&](const Entry &entry, SubstanceIndex cation) {
        const auto example = substance_named(entry, entry.required_text("like"));
        if (!example) {
            return;
        }
        const auto between = [&](SubstanceIndex anion) {
            return std::ranges::find_if(data_->interactions_, [&](const Interaction &one) {
                return (one.first == cation && one.second == anion) ||
                       (one.first == anion && one.second == cation);
            });
        };
        const auto known = between(*example);
        const double charge = data_->substance(*example).charge;
        if (known == data_->interactions_.end() || charge >= 0.0) {
            entry.complain("there is no interaction with an anion " +
                           quoted(data_->substance(*example).id) + " to go by");
            return;
        }
        const Interaction model = *known;
        const SlotRange solutes = data_->solutes();
        for (std::size_t i = solutes.first; i < solutes.first + solutes.count; ++i) {
            const auto anion = static_cast<SubstanceIndex>(i);
            const double times = data_->substance(anion).charge / charge;
            if (times > 0.0 && between(anion) == data_->interactions_.end()) {
                data_->interactions_.push_back({cation, anion, times * model.kg_per_mol,
                                                times * model.per_inverse_K});
            }
        }
    });
    each("activities", "of", [&](const Entry &entry, SubstanceIndex index) {
        if (data_->substance(index).form != SubstanceForm::aqueous ||
            data_->substance(index).activity) {
            entry.complain("only for a dissolved Substance without an activity of its own");
            return;
        }
        data_->substances_[index].activity =
            Activity{entry.required(entry.number("a"), "a"), entry.number("b").value_or(0.0)};
    });
    each("strong_solution_shifts", "of", [&](const Entry &entry, SubstanceIndex index) {
        const double shift =
            entry.required(entry.quantity("log10_activity_coefficient", no_unit),
                           "log10_activity_coefficient");
        if (data_->substance(index).form != SubstanceForm::aqueous) {
            entry.complain("only for a dissolved Substance");
            return;
        }
        data_->strong_solution_shifts_.push_back({index, shift});
    });
    // Two lists of the same length, the first one rising.
    const auto curve = [&](const Entry &entry, const char *x_key, const char *y_key) {
        const std::vector<double> x = numbers(entry, x_key);
        const std::vector<double> y = numbers(entry, y_key);
        MeasuredCurve result;
        if (x.size() < 2 || x.size() != y.size() || x.front() < 0.0 ||
            std::ranges::adjacent_find(x, std::greater_equal{}) != x.end()) {
            entry.complain(quoted(x_key) + " and " + quoted(y_key) +
                           " must be equally long, and the first must rise from 0 or more");
            return result;
        }
        for (std::size_t i = 0; i < x.size(); ++i) {
            result.points.push_back({x[i], y[i]});
        }
        return result;
    };
    each("heats_of_dilution", "acid", [&](const Entry &entry, SubstanceIndex acid) {
        const auto hydrogen = substance_named(entry, entry.required_text("hydrogen"));
        const auto anion = substance_named(entry, entry.required_text("anion"));
        const auto heat = entry.part("enthalpy_of_formation");
        const auto capacity = entry.part("heat_capacity");
        if (!hydrogen || !anion || !heat || !capacity ||
            data_->substance(acid).form != SubstanceForm::liquid) {
            entry.complain("it needs a liquid acid, hydrogen, anion, enthalpy_of_formation and "
                           "heat_capacity");
            return;
        }
        heat->require_source("enthalpy_of_formation");
        capacity->require_source("heat_capacity");
        measured_dilutions_.push_back({acid, curve(*heat, "water_per_mol", "kJ_per_mol"),
                                       curve(*capacity, "water_per_mol", "J_per_g_K")});
        data_->heats_of_dilution_.push_back({*hydrogen, *anion, {}, {}, {}});
    });
    double other_atoms = 0.0;
    yyjson_arr_iter atoms = yyjson_arr_iter_with(all.find("atomic_heats"));
    while (yyjson_val *item = yyjson_arr_iter_next(&atoms)) {
        const Entry unnamed(file, item, "atomic_heats");
        const std::string symbol = unnamed.required_text("element");
        const Entry entry(file, item, "atomic_heats " + symbol);
        entry.require_source("element");
        const double heat = entry.required_positive(entry.quantity("heat_capacity", molar_heat),
                                                    "heat_capacity");
        atomic_heats_.resize(data_->elements_.size(), 0.0);
        const auto element = std::ranges::find(data_->elements_, symbol, &Element::symbol);
        if (element != data_->elements_.end()) {
            atomic_heats_[static_cast<std::size_t>(element - data_->elements_.begin())] = heat;
        } else if (symbol == "others") {
            other_atoms = heat;
        } else {
            entry.complain("there is no Element " + quoted(symbol));
        }
    }
    std::ranges::replace(atomic_heats_, 0.0, other_atoms);
    each("water_over_acids", "acid", [&](const Entry &entry, SubstanceIndex acid) {
        const auto hydrogen = substance_named(entry, entry.required_text("hydrogen"));
        const auto anion = substance_named(entry, entry.required_text("anion"));
        const std::vector<double> percent = numbers(entry, "percent");
        const std::vector<double> a = numbers(entry, "a"), b = numbers(entry, "b");
        if (!hydrogen || !anion || percent.size() < 2 || percent.size() != a.size() ||
            percent.size() != b.size() || percent.front() <= 0.0 || percent.back() >= 100.0 ||
            std::ranges::adjacent_find(percent, std::greater_equal{}) != percent.end()) {
            entry.complain("it needs hydrogen, anion, and percent, a and b, equally long, with "
                           "percent rising between 0 and 100");
            return;
        }
        const double acid_per_water = data_->substance(acid).molar_mass_g /
                                      data_->substance(water_index).molar_mass_g;
        const double kPa_per_mmHg = standard_atmosphere_kPa / 760.0;
        WaterOverAcid measured{acid, *hydrogen, *anion, {}};
        for (std::size_t i = 0; i < percent.size(); ++i) {
            measured.points.push_back({(100.0 - percent[i]) / percent[i] * acid_per_water,
                                       a[i] + std::log10(kPa_per_mmHg), b[i]});
        }
        data_->water_over_acids_.push_back(std::move(measured));
    });
    each("salting_out_of_gases", "gas", [&](const Entry &entry, SubstanceIndex gas) {
        const auto solute = substance_named(entry, entry.required_text("solute"));
        if (!solute || data_->substance(gas).form != SubstanceForm::gas ||
            data_->substance(*solute).form != SubstanceForm::aqueous) {
            entry.complain("it needs a gas and a dissolved solute");
            return;
        }
        data_->salting_out_of_gases_.push_back(
            {gas, *solute, curve(entry, "mol_per_kg", "log10_pressure")});
    });
}

// What is left of the measured heat of an acid in little water once its ions, as in infinitely
// much water, and the water have been taken off. The ions alone go on splitting as the acid gets
// weaker and give that heat themselves, so from where nothing is left, nothing is added.
void DatabaseReader::work_out_heats_of_dilution() {
    const SlotProperties &by_slot = data_->by_slot_;
    for (std::size_t i = 0; i < measured_dilutions_.size(); ++i) {
        const MeasuredDilution &measured = measured_dilutions_[i];
        HeatOfDilution &heat = data_->heats_of_dilution_[i];
        const auto of_ions = [&](const std::vector<double> &property) {
            return property[heat.hydrogen] + property[heat.anion];
        };
        const auto add = [](MeasuredCurve &curve, double water, double value) {
            curve.points.insert(curve.points.begin(), {1.0 / (1.0 + water), value});
        };
        add(heat.enthalpy_J, 0.0,
            by_slot.enthalpy_J[measured.acid] - of_ions(by_slot.enthalpy_J));
        for (const auto &[water, value] : measured.kJ_per_mol.points) {
            add(heat.enthalpy_J, water,
                std::max(1000.0 * value - of_ions(by_slot.enthalpy_J), 0.0));
        }
        const double water_g = by_slot.molar_mass_g[water_index];
        const double water_J_per_K = by_slot.heat_capacity_J_per_K[water_index];
        for (const auto &[water, value] : measured.J_per_g_K.points) {
            add(heat.heat_capacity_J_per_K, water,
                value * (by_slot.molar_mass_g[measured.acid] + water * water_g) -
                    water * water_J_per_K - of_ions(by_slot.heat_capacity_J_per_K));
        }
        for (MeasuredCurve *curve : {&heat.enthalpy_J, &heat.heat_capacity_J_per_K}) {
            curve->points.insert(curve->points.begin(), {0.0, 0.0});
        }
        // With W mol of water, d (n h(x)) / dn = h + x (1 - x) dh/dx, as x = n / (n + W).
        const std::vector<MeasuredCurve::Point> &h = heat.enthalpy_J.points;
        for (std::size_t p = 0; p < h.size(); ++p) {
            const auto &left = h[p > 0 ? p - 1 : 0], &right = h[std::min(p + 1, h.size() - 1)];
            heat.partial_J.points.push_back(
                {h[p].x, h[p].y + h[p].x * (1.0 - h[p].x) * (right.y - left.y) /
                                      (right.x - left.x)});
        }
    }
}

// The heat of a reaction comes from the enthalpies of formation on both sides. Where a
// Substance has none, it is worked out from the enthalpy of an equilibrium it takes part in,
// so that the equilibrium gives off exactly the heat its own entry says.
void DatabaseReader::complete_enthalpies() {
    for (const Substance &substance : data_->substances_) {
        enthalpies_.push_back(substance.enthalpy_of_formation_J);
    }
    const auto unknown_in = [this](const std::vector<ReactionTerm> &reaction) {
        return std::ranges::count_if(reaction, [this](const ReactionTerm &term) {
            return !enthalpies_[term.substance].has_value();
        });
    };
    const auto sum_of_known = [this](const std::vector<ReactionTerm> &reaction) {
        double sum = 0.0;
        for (const ReactionTerm &term : reaction) {
            sum += term.coefficient * enthalpies_[term.substance].value_or(0.0);
        }
        return sum;
    };

    for (const Equilibrium &equilibrium : data_->equilibria_) {
        if (!equilibrium.enthalpy_J || unknown_in(equilibrium.reaction) > 0) {
            continue;
        }
        const double difference = sum_of_known(equilibrium.reaction) - *equilibrium.enthalpy_J;
        if (std::abs(difference) > 10000.0) {
            warn("equilibria.json", equilibrium.id,
                 "the enthalpies of formation give " +
                     text_of((*equilibrium.enthalpy_J + difference) / 1000.0) +
                     " kJ/mol, but enthalpy says " + text_of(*equilibrium.enthalpy_J / 1000.0));
        }
    }

    // Solve every equilibrium with one unknown. Each answer can make another one solvable.
    // Those with an enthalpy go first; without one the reaction is taken to give off no heat.
    const auto solve_one = [&](bool with_enthalpy) {
        for (const Equilibrium &equilibrium : data_->equilibria_) {
            if (equilibrium.enthalpy_J.has_value() != with_enthalpy ||
                unknown_in(equilibrium.reaction) != 1) {
                continue;
            }
            const auto unknown = std::ranges::find_if(
                equilibrium.reaction,
                [&](const ReactionTerm &term) { return !enthalpies_[term.substance]; });
            enthalpies_[unknown->substance] =
                (equilibrium.enthalpy_J.value_or(0.0) - sum_of_known(equilibrium.reaction)) /
                unknown->coefficient;
            warn("substances.json", data_->substance(unknown->substance).id,
                 "enthalpy_of_formation is not given; " +
                     std::string(with_enthalpy ? "worked out from the enthalpy of "
                                               : "taken as if no heat came from ") +
                     equilibrium.id);
            return true;
        }
        return false;
    };
    // What is left takes part only in equilibria with two or more unknowns. Counting one
    // master species from 0 changes no heat of reaction, because every Substance made from
    // it is then worked out relative to it.
    const auto start_from_zero = [&] {
        for (const Equilibrium &equilibrium : data_->equilibria_) {
            for (const ReactionTerm &term : equilibrium.reaction) {
                if (term.substance != equilibrium.defines && !enthalpies_[term.substance]) {
                    enthalpies_[term.substance] = 0.0;
                    warn("substances.json", data_->substance(term.substance).id,
                         "enthalpy_of_formation is not given; counted from 0");
                    return true;
                }
            }
        }
        return false;
    };
    while (solve_one(true) || solve_one(false) || start_from_zero()) {
    }

    // Other reactions have no enthalpy of their own to fall back on.
    const auto need_all = [&](const char *file, const std::string &id,
                              const std::vector<ReactionTerm> &reaction) {
        for (const ReactionTerm &term : reaction) {
            if (!enthalpies_[term.substance]) {
                open(file).complain(id, data_->substance(term.substance).id +
                                            " has no enthalpy_of_formation, so the heat of this "
                                            "reaction cannot be calculated");
            }
        }
    };
    for (const HalfReaction &half : data_->half_reactions_) {
        need_all("half_reactions.json", half.id, half.reaction);
    }
    for (const CuratedReaction &curated : data_->curated_reactions_) {
        need_all("curated_reactions.json", curated.id, curated.reaction);
    }
}

// A dissolved Substance without a molar volume gets the one that lets its defining reaction happen
// without a change of volume. Everything else in that reaction is water or a master species.
void DatabaseReader::work_out_volumes() {
    const std::vector<Substance> &substances = data_->substances_;
    for (const Substance &substance : substances) {
        dissolved_volumes_mL_.push_back(substance.molar_volume_mL.value_or(0.0));
    }
    std::vector<const Equilibrium *> definition(substances.size(), nullptr);
    for (const Equilibrium &equilibrium : data_->equilibria_) {
        definition[equilibrium.defines] = &equilibrium;
    }
    for (std::size_t i = 0; i < substances.size(); ++i) {
        const Substance &substance = substances[i];
        const Equilibrium *equilibrium = definition[i];
        if (substance.form == SubstanceForm::solid && substance.solubility_mol_per_kg &&
            equilibrium == nullptr) {
            warn("substances.json", substance.id,
                 "solubility has no effect, because no equilibrium defines the solid");
        }
        if (substance.form != SubstanceForm::aqueous || substance.molar_volume_mL) {
            continue;
        }
        if (equilibrium == nullptr) {
            warn("substances.json", substance.id,
                 "molar_volume is not given; it adds nothing to the volume of a liquid");
            continue;
        }
        double others_mL = 0.0;
        double own_count = 0.0;
        for (const ReactionTerm &term : equilibrium->reaction) {
            if (term.substance == equilibrium->defines) {
                own_count = term.coefficient;
            } else if (term.substance == water_index) {
                others_mL += term.coefficient * substances[water_index].molar_mass_g /
                             water_density_g_per_mL(reference_temperature_K);
            } else {
                others_mL += term.coefficient *
                             substances[term.substance].molar_volume_mL.value_or(0.0);
            }
        }
        if (own_count != 0.0) { // reported already
            dissolved_volumes_mL_[i] = -others_mL / own_count;
        }
        warn("substances.json", substance.id,
             "molar_volume is not given; worked out from the volumes in " + equilibrium->id);
    }
}

// Checks that one litre can be made up, and that it weighs what the label says.
void DatabaseReader::read_solution(const Entry &entry, Reagent &reagent) {
    double charge = 0.0;
    double ions = 0.0;
    double solute_mol = 0.0;
    double solute_g = 0.0;
    double solute_mL = 0.0;
    for (const auto &[id, mol_per_L] : entry.numbers_by_name("dissolved", molarity)) {
        const std::optional<SubstanceIndex> index = substance_named(entry, id);
        if (!index) {
            continue;
        }
        const Substance &substance = data_->substance(*index);
        const bool liquid = substance.form == SubstanceForm::liquid;
        if (substance.form != SubstanceForm::aqueous &&
            !(liquid && substance.miscible_with_water && *index != water_index)) {
            entry.complain(id + " cannot be dissolved in a solution; use its (aq) form");
            continue;
        }
        if (mol_per_L <= 0.0) {
            entry.complain("the concentration of " + id + " must be above 0");
            continue;
        }
        reagent.dissolved.push_back({*index, mol_per_L});
        charge += mol_per_L * substance.charge;
        ions += mol_per_L * std::abs(substance.charge);
        solute_mol += mol_per_L;
        solute_g += mol_per_L * substance.molar_mass_g;
        solute_mL += mol_per_L * (liquid ? substance.molar_mass_g /
                                               substance.density_g_per_mL.value_or(1.0)
                                         : dissolved_volumes_mL_[*index]);
    }
    if (std::abs(charge) > 1e-6 * ions) {
        entry.complain("the dissolved ions do not balance; their charge adds up to " +
                       text_of(charge) + " mol/L");
        return;
    }
    if (solute_mL >= 1000.0) {
        entry.complain("what is dissolved fills " + text_of(solute_mL) +
                       " mL of each litre and leaves no room for water");
        return;
    }
    if (reagent.density_g_per_mL && !reagent.dissolved.empty()) {
        const double calculated =
            (solute_g + (1000.0 - solute_mL) * water_density_g_per_mL(reference_temperature_K)) /
            1000.0;
        const double off = std::abs(calculated / *reagent.density_g_per_mL - 1.0);
        // Molar volumes are those of dilute solutions, so allow more the stronger it is.
        if (off > 0.02 * (1.0 + solute_mol)) {
            entry.complain("density is given as " + text_of(*reagent.density_g_per_mL) +
                           " g/mL, but what is dissolved in it makes " + text_of(calculated));
        } else if (off > 0.01) {
            warn("reagents.json", reagent.id,
                 "1 mL will weigh " + text_of(calculated) + " g, not the " +
                     text_of(*reagent.density_g_per_mL) +
                     " g of its density: molar volumes hold for dilute solutions");
        }
    }
}

void DatabaseReader::read_reagents() {
    for_each_entry("reagents.json", "reagents", "id", [&](const Entry &entry) {
        Reagent reagent;
        reagent.id = entry.id();
        reagent.name = entry.required_text("name");
        reagent.label = entry.required_text("label");
        reagent.shelf = entry.text("shelf");
        reagent.safety_note = entry.text("safety_note");
        reagent.hazards = entry.texts("hazards");
        reagent.form = choice<ReagentForm>(entry, "form",
                                           {{"solution", ReagentForm::solution},
                                            {"solid", ReagentForm::solid},
                                            {"liquid", ReagentForm::liquid}});
        reagent.density_g_per_mL = entry.number_or_quantity("density", density);
        if (reagent.density_g_per_mL) {
            entry.required_positive(reagent.density_g_per_mL, "density");
        }
        reagent.concentration_spread =
            entry.number_or_quantity("concentration_spread", no_unit).value_or(0.0);
        if (reagent.concentration_spread < 0.0 || reagent.concentration_spread >= 1.0) {
            entry.complain("concentration_spread must be at least 0 and below 1");
        }
        const std::string unit = entry.required_text("unit");
        const std::string expected = reagent.measured_by_mass() ? "g" : "mL";
        if (!unit.empty() && unit != expected) {
            entry.complain("unit is " + quoted(unit) + "; it should be " + quoted(expected) +
                           " for this form");
        }
        if (reagent.form == ReagentForm::solution) {
            read_solution(entry, reagent);
        } else if (const std::string id = entry.required_text("substance"); !id.empty()) {
            if (const auto index = substance_named(entry, id)) {
                reagent.substance = *index;
                const bool solid = reagent.form == ReagentForm::solid;
                if (data_->substance(*index).form !=
                    (solid ? SubstanceForm::solid : SubstanceForm::liquid)) {
                    entry.complain(id + " is not a " + (solid ? "solid" : "liquid"));
                }
            }
        }
        data_->reagents_.push_back(std::move(reagent));
    });
}

void DatabaseReader::read_apparatus() {
    bool file_has_source = false;
    const auto read_graduations = [](const Entry &entry) {
        Graduations marks;
        marks.from_mL = entry.required(entry.number_or_quantity("from_mL", {{"mL"}}), "from_mL");
        marks.to_mL = entry.required(entry.number_or_quantity("to_mL", {{"mL"}}), "to_mL");
        marks.step_mL =
            entry.required_positive(entry.number_or_quantity("step_mL", {{"mL"}}), "step_mL");
        marks.tolerance_mL =
            entry.required(entry.number_or_quantity("tolerance_mL", {{"mL"}}), "tolerance_mL");
        marks.reads_from_top =
            choice<bool>(entry, "reads_from", {{"bottom", false}, {"top", true}});
        if (marks.to_mL <= marks.from_mL) {
            entry.complain("graduations must run from a smaller to a larger volume");
        }
        return marks;
    };
    const auto read_profile = [](const Entry &entry) -> std::optional<InnerProfile> {
        yyjson_val *list = entry.find("inner_profile_mm");
        if (yyjson_is_obj(list)) {
            list = yyjson_obj_get(list, "value");
        }
        if (!yyjson_is_arr(list)) {
            entry.complain("a Container needs inner_profile_mm, a list of [height, radius]");
            return std::nullopt;
        }
        std::vector<ProfilePoint> points;
        yyjson_arr_iter items = yyjson_arr_iter_with(list);
        while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
            yyjson_val *height = yyjson_arr_get(item, 0);
            yyjson_val *radius = yyjson_arr_get(item, 1);
            if (yyjson_arr_size(item) != 2 || !yyjson_is_num(height) || !yyjson_is_num(radius)) {
                entry.complain("inner_profile_mm must be a list of [height, radius]");
                return std::nullopt;
            }
            points.push_back({yyjson_get_num(height), yyjson_get_num(radius)});
        }
        std::string problem;
        std::optional<InnerProfile> profile = InnerProfile::create(points, problem);
        if (!profile) {
            entry.complain("inner_profile_mm: " + problem);
        }
        return profile;
    };

    const auto read_instrument = [](const Entry &entry, Apparatus &apparatus) {
        apparatus.full_flow_mL_per_s = entry.number("full_flow_mL_per_s").value_or(0.0);
        apparatus.drop_mL = entry.number("drop_mL").value_or(0.0);
        if (entry.has("fits")) {
            apparatus.fits = entry.texts("fits");
        }
        const auto block = entry.part("instrument");
        if (!block) {
            return;
        }
        InstrumentData data;
        data.measures = block->required_text("measures");
        if (data.measures != "mass" && data.measures != "pH" && data.measures != "temperature" &&
            data.measures != "pressure") {
            entry.complain("an instrument measures mass, pH, temperature or pressure, not " +
                           quoted(data.measures));
        }
        data.unit = block->text("unit");
        data.min = block->required(block->number("min"), "min");
        data.max = block->required(block->number("max"), "max");
        if (data.max <= data.min) {
            entry.complain("the range of an instrument must run from min to a larger max");
        }
        data.resolution = block->required_positive(block->number("resolution"), "resolution");
        data.response_time_s =
            block->required_positive(block->number("response_time_s"), "response_time_s");
        data.response_time_in_air_s =
            block->number("response_time_in_air_s").value_or(data.response_time_s);
        const auto optional = [&](const char *key, double otherwise = 0.0) {
            return block->number(key).value_or(otherwise);
        };
        data.noise = optional("noise");
        data.accuracy = optional("accuracy");
        data.linearity = optional("linearity");
        data.stable_after_s = optional("stable_after_s");
        data.drift_per_hour =
            data.measures == "mass" ? optional("zero_drift_per_hour") : optional("drift_per_hour");
        data.span_drift_per_K = optional("span_drift_per_K");
        data.warm_object_error_per_K = optional("warm_object_error_per_K");
        data.uncalibrated_offset = optional("uncalibrated_offset");
        data.uncalibrated_slope_min = optional("uncalibrated_slope_min", 1.0);
        data.uncalibrated_slope_max = optional("uncalibrated_slope_max", 1.0);
        data.min_depth_mm = optional("min_depth_mm");
        apparatus.instrument = std::move(data);
    };

    const auto read_heat = [](const Entry &entry, Apparatus &apparatus) {
        yyjson_val *size = entry.find("size_mm");
        for (std::size_t i = 0; i < 3 && yyjson_arr_size(size) == 3; ++i) {
            apparatus.size_mm[i] = yyjson_get_num(yyjson_arr_get(size, i));
        }
        apparatus.has_lid = entry.flag("has_lid").value_or(false);
        if (const auto block = entry.part("heat")) {
            HeatOutput heat;
            const auto celsius = [&](const char *key) {
                const std::optional<double> value = block->number(key);
                return value ? *value + zero_celsius_K : 0.0;
            };
            heat.max_power_W =
                block->required_positive(block->number("max_power_W"), "max_power_W");
            heat.max_temperature_K = celsius("max_temperature_C");
            if (heat.max_temperature_K <= zero_celsius_K) {
                entry.complain("max_temperature_C must be given and above 0");
            }
            heat.time_constant_s = block->number("time_constant_s").value_or(0.0);
            heat.open_flame = block->flag("open_flame").value_or(false);
            heat.efficiency = block->number("efficiency").value_or(1.0);
            heat.plate_heat_capacity_J_per_K =
                block->number("plate_heat_capacity_J_per_K").value_or(0.0);
            heat.contact_W_per_K = block->number("contact_W_per_K").value_or(0.0);
            heat.min_temperature_K = celsius("min_temperature_C");
            heat.default_temperature_K = celsius("default_temperature_C");
            heat.heat_transfer_W_per_m2_K = block->number("heat_transfer_W_per_m2_K").value_or(0.0);
            apparatus.heat = heat;
        }
        if (const auto block = entry.part("safety"); block && block->number("capture_fraction")) {
            apparatus.fume_hood = FumeHood{block->number("face_velocity_m_per_s").value_or(0.0),
                                           *block->number("capture_fraction")};
        }
    };

    for_each_entry(
        "apparatus.json", "apparatus", "id",
        [&](const Entry &entry) {
            Apparatus apparatus;
            apparatus.id = entry.id();
            apparatus.name = entry.required_text("name");
            apparatus.shape = entry.text("shape");
            apparatus.apparatus_class =
                choice<ApparatusClass>(entry, "class",
                                       {{"container", ApparatusClass::container},
                                        {"instrument", ApparatusClass::instrument},
                                        {"heat_source", ApparatusClass::heat_source},
                                        {"safety", ApparatusClass::safety},
                                        {"support", ApparatusClass::support}});
            if (!file_has_source && !entry.has("source")) {
                entry.complain("neither the entry nor the file has a source for its values");
            }
            const std::optional<double> mass = entry.number_or_quantity("mass_g", {{"g"}});
            read_heat(entry, apparatus);
            read_instrument(entry, apparatus);
            if (apparatus.apparatus_class != ApparatusClass::container &&
                !entry.has("inner_profile_mm")) {
                apparatus.mass_g = mass.value_or(0.0);
                data_->apparatus_.push_back(std::move(apparatus));
                return;
            }
            apparatus.mass_g = entry.required_positive(mass, "mass_g");
            apparatus.capacity_mL = entry.required_positive(
                entry.number_or_quantity("capacity_mL", {{"mL"}}), "capacity_mL");
            apparatus.inner_profile = read_profile(entry);
            if (apparatus.inner_profile &&
                apparatus.inner_profile->brim_mL() < apparatus.capacity_mL) {
                entry.complain("the inner profile holds " +
                               text_of(apparatus.inner_profile->brim_mL()) +
                               " mL up to the rim, less than the capacity of " +
                               text_of(apparatus.capacity_mL) + " mL");
            }
            apparatus.wall_mm = entry.number_or_quantity("wall_mm", {{"mm"}}).value_or(0.0);
            if (const auto marks = entry.part("graduations")) {
                apparatus.graduations = read_graduations(*marks);
            }
            apparatus.wall_heat_capacity_J_per_K = entry.required_positive(
                entry.number_or_quantity("wall_heat_capacity_J_per_K", {{"J/K"}}),
                "wall_heat_capacity_J_per_K");
            apparatus.loss_W_per_K = entry.required_positive(
                entry.number_or_quantity("loss_W_per_K", {{"W/K"}}), "loss_W_per_K");
            apparatus.max_thermal_shock_K =
                entry.number_or_quantity("max_thermal_shock_K", {{"K"}});
            apparatus.breaks_above_m_per_s =
                entry.number_or_quantity("breaks_above_m_per_s", {{"m/s"}});
            data_->apparatus_.push_back(std::move(apparatus));
        },
        [&](const Entry &file) { file_has_source = file.has("source"); });
}

void DatabaseReader::fill_slot_properties() {
    SlotProperties &by_slot = data_->by_slot_;
    const auto add = [&](const Substance &substance, double enthalpy) {
        const double density_or_0 = substance.density_g_per_mL.value_or(0.0);
        double volume = 0.0; // water and gases
        if (substance.form == SubstanceForm::aqueous) {
            volume = dissolved_volumes_mL_[by_slot.molar_volume_mL.size()];
        } else if (substance.form != SubstanceForm::gas && substance.id != "H2O(l)" &&
                   density_or_0 > 0.0) {
            volume = substance.molar_mass_g / density_or_0;
        }
        by_slot.molar_mass_g.push_back(substance.molar_mass_g);
        by_slot.molar_volume_mL.push_back(volume);
        by_slot.heat_capacity_J_per_K.push_back(substance.heat_capacity_J_per_K.value_or(0.0));
        double least = std::max(by_slot.heat_capacity_J_per_K.back(), 0.0);
        if (substance.id == "H2O(l)") {
            least *= 0.5;
        } else if (substance.form == SubstanceForm::aqueous) {
            least *= 0.5;
            if (!atomic_heats_.empty()) {
                least = 0.0;
                for (const ElementCount &part : substance.composition) {
                    least += part.count * atomic_heats_[part.element];
                }
            }
        }
        by_slot.least_heat_capacity_J_per_K.push_back(least);
        by_slot.enthalpy_J.push_back(enthalpy);
        by_slot.charge.push_back(substance.charge);
        by_slot.absolute_charge.push_back(std::abs(substance.charge));
        // Grains of diameter d block 3 / d cm2 of light for each cm3 of solid: twice the area
        // of their shadows, as all particles much larger than a wavelength do.
        by_slot.scattering_cm2.push_back(
            substance.form == SubstanceForm::solid
                ? 3.0 / (substance.grain_size_mm.value_or(fine_grain_mm) * 0.1) * volume
                : 0.0);
        for (std::size_t channel = 0; channel < 3; ++channel) {
            by_slot.absorptivity[channel].push_back(
                substance.absorptivity ? (*substance.absorptivity)[channel] : 0.0);
            by_slot.color[channel].push_back(
                linear_light(substance.color ? (*substance.color)[channel] : 1.0));
        }
    };
    for (std::size_t i = 0; i < data_->substances_.size(); ++i) {
        add(data_->substances_[i], enthalpies_[i].value_or(0.0));
    }
    // Suspended solids: the same solids again.
    const SlotRange solids = data_->slots(Phase::settled);
    for (std::size_t i = solids.first; i < solids.first + solids.count; ++i) {
        add(data_->substances_[i], enthalpies_[i].value_or(0.0));
    }
}

} // namespace chemlab::detail

namespace chemlab {

LoadedData load_database(std::span<const DataFile> files) {
    try {
        return detail::DatabaseReader(files).read();
    } catch (const std::exception &failure) {
        LoadedData failed;
        failed.errors.push_back({"", "", failure.what()});
        return failed;
    }
}

} // namespace chemlab
