#include "lab_internal.h"

// The lists behind the shelves and the periodic table.

namespace chemlab {

namespace {

Value or_unknown(const std::optional<double> &value) {
    return value ? Value(*value) : Value();
}
Value or_unknown(const std::optional<int> &value) { return value ? Value(*value) : Value(); }

List texts(const std::vector<std::string> &all) {
    List list;
    for (const std::string &text : all) {
        list.emplace_back(text);
    }
    return list;
}

const char *name_of(ApparatusClass apparatus_class) {
    switch (apparatus_class) {
    case ApparatusClass::container: return "container";
    case ApparatusClass::instrument: return "instrument";
    case ApparatusClass::heat_source: return "heat_source";
    case ApparatusClass::safety: return "safety";
    case ApparatusClass::support: return "support";
    }
    return "";
}

const char *name_of(ReagentForm form) {
    switch (form) {
    case ReagentForm::solution: return "solution";
    case ReagentForm::solid: return "solid";
    case ReagentForm::liquid: return "liquid";
    }
    return "";
}

} // namespace

List Lab::elements() const {
    List list;
    if (database_ == nullptr) {
        return list;
    }
    for (const Element &element : database_->elements()) {
        List states;
        for (const int state : element.oxidation_states) {
            states.emplace_back(state);
        }
        list.push_back(Record()
                           .set("number", element.number)
                           .set("symbol", element.symbol)
                           .set("name", element.name)
                           .set("atomic_mass", element.atomic_mass)
                           .set("category", element.category)
                           .set("group", or_unknown(element.group))
                           .set("period", or_unknown(element.period))
                           .set("block", element.block)
                           .set("electron_configuration", element.electron_configuration)
                           .set("electronegativity", or_unknown(element.electronegativity))
                           .set("atomic_radius_pm", or_unknown(element.atomic_radius_pm))
                           .set("ionization_energy_eV", or_unknown(element.ionization_energy_eV))
                           .set("electron_affinity_eV", or_unknown(element.electron_affinity_eV))
                           .set("oxidation_states", std::move(states))
                           .set("standard_state", element.standard_state)
                           .set("melting_point_K", or_unknown(element.melting_point_K))
                           .set("boiling_point_K", or_unknown(element.boiling_point_K))
                           .set("density_g_cm3", or_unknown(element.density_g_per_mL))
                           .set("year_discovered", element.year_discovered));
    }
    return list;
}

List Lab::reagents() const {
    List list;
    if (database_ == nullptr) {
        return list;
    }
    for (std::size_t i = 0; i < database_->reagents().size(); ++i) {
        // Not a word about concentration_spread: that is for the student to find out.
        const Reagent &reagent = database_->reagents()[i];
        list.push_back(Record()
                           .set("id", reagent.id)
                           .set("name", reagent.name)
                           .set("form", name_of(reagent.form))
                           .set("unit", reagent.measured_by_mass() ? "g" : "mL")
                           .set("label", reagent.label)
                           .set("shelf", reagent.shelf)
                           .set("color", reagent_colors_[i])
                           .set("hazards", texts(reagent.hazards))
                           .set("safety_note", reagent.safety_note));
    }
    return list;
}

List Lab::apparatus() const {
    List list;
    if (database_ == nullptr) {
        return list;
    }
    for (const Apparatus &apparatus : database_->apparatus()) {
        Record record;
        record.set("id", apparatus.id)
            .set("name", apparatus.name)
            .set("class", name_of(apparatus.apparatus_class))
            .set("shape", apparatus.shape)
            .set("holds_contents", apparatus.inner_profile.has_value())
            .set("capacity_mL", apparatus.capacity_mL);
        if (apparatus.inner_profile) {
            record.set("brim_mL", apparatus.inner_profile->brim_mL());
        }
        if (const auto &marks = apparatus.graduations) {
            record.set("graduations", Record()
                                          .set("from_mL", marks->from_mL)
                                          .set("to_mL", marks->to_mL)
                                          .set("step_mL", marks->step_mL)
                                          .set("tolerance_mL", marks->tolerance_mL)
                                          .set("reads_from",
                                               marks->reads_from_top ? "top" : "bottom"));
        }
        if (apparatus.full_flow_mL_per_s > 0.0) {
            record.set("full_flow_mL_per_s", apparatus.full_flow_mL_per_s);
        }
        list.push_back(std::move(record));
    }
    return list;
}

} // namespace chemlab
