#include "lab_simulation.h"

#include "convert.h"

#include <chemlab/version.h>

#include <godot_cpp/core/class_db.hpp>

#include <vector>

namespace chemlab_godot {

using godot::Array;
using godot::Dictionary;
using godot::String;

void LabSimulation::_bind_methods() {
    using godot::ClassDB;
    using godot::D_METHOD;
    using Self = LabSimulation;
    ClassDB::bind_method(D_METHOD("core_version"), &Self::core_version);
    ClassDB::bind_method(D_METHOD("data_warnings"), &Self::data_warnings);
    ClassDB::bind_method(D_METHOD("time_scale"), &Self::time_scale);
    ClassDB::bind_method(D_METHOD("clock"), &Self::clock);
    ClassDB::bind_method(D_METHOD("take_events"), &Self::take_events);
    ClassDB::bind_method(D_METHOD("elements"), &Self::elements);
    ClassDB::bind_method(D_METHOD("reagents"), &Self::reagents);
    ClassDB::bind_method(D_METHOD("apparatus"), &Self::apparatus);
    ClassDB::bind_method(D_METHOD("experiment_log"), &Self::experiment_log);
    ClassDB::bind_method(D_METHOD("load_data", "files"), &Self::load_data);
    ClassDB::bind_method(D_METHOD("start_session", "options"), &Self::start_session);
    ClassDB::bind_method(D_METHOD("advance", "real_seconds"), &Self::advance);
    ClassDB::bind_method(D_METHOD("place", "apparatus"), &Self::place);
    ClassDB::bind_method(D_METHOD("revision", "id"), &Self::revision);
    ClassDB::bind_method(D_METHOD("remove", "id"), &Self::remove);
    ClassDB::bind_method(D_METHOD("set_position", "id", "position", "in_fume_hood"),
                         &Self::set_position);
    ClassDB::bind_method(D_METHOD("add_reagent", "container", "reagent", "quantity"),
                         &Self::add_reagent);
    ClassDB::bind_method(D_METHOD("pour", "from", "to", "volume_mL"), &Self::pour);
    ClassDB::bind_method(D_METHOD("transfer_solid", "from", "to", "mass_g"), &Self::transfer_solid);
    ClassDB::bind_method(D_METHOD("stir", "container", "intensity"), &Self::stir);
    ClassDB::bind_method(D_METHOD("set_stopper", "container", "closed"), &Self::set_stopper);
    ClassDB::bind_method(D_METHOD("set_flow", "burette", "to", "mL_per_s"), &Self::set_flow);
    ClassDB::bind_method(D_METHOD("release_drop", "burette", "to"), &Self::release_drop);
    ClassDB::bind_method(D_METHOD("draw_up", "pipette", "from", "volume_mL"), &Self::draw_up);
    ClassDB::bind_method(D_METHOD("dispense", "pipette", "to", "volume_mL"), &Self::dispense);
    ClassDB::bind_method(D_METHOD("fit_filter_paper", "paper", "funnel"), &Self::fit_filter_paper);
    ClassDB::bind_method(D_METHOD("set_drain", "funnel", "receiver"), &Self::set_drain);
    ClassDB::bind_method(D_METHOD("connect_gas", "from", "collector"), &Self::connect_gas);
    ClassDB::bind_method(D_METHOD("drop", "id", "impact_m_per_s"), &Self::drop);
    ClassDB::bind_method(D_METHOD("set_heat", "source", "on", "level"), &Self::set_heat);
    ClassDB::bind_method(D_METHOD("set_oven", "oven", "celsius"), &Self::set_oven);
    ClassDB::bind_method(D_METHOD("place_on", "item", "support"), &Self::place_on);
    ClassDB::bind_method(D_METHOD("apply_flame", "target"), &Self::apply_flame);
    ClassDB::bind_method(D_METHOD("insert_probe", "instrument", "container"), &Self::insert_probe);
    ClassDB::bind_method(D_METHOD("tare", "balance"), &Self::tare);
    ClassDB::bind_method(D_METHOD("calibrate", "ph_meter", "buffer_pH"), &Self::calibrate);
    ClassDB::bind_method(D_METHOD("read", "instrument"), &Self::read);
    ClassDB::bind_method(D_METHOD("write_note", "text"), &Self::write_note);
    ClassDB::bind_method(D_METHOD("record_reading", "label", "value", "unit", "written"),
                         &Self::record_reading, DEFVAL(""));
    ClassDB::bind_method(D_METHOD("set_time_scale", "factor"), &Self::set_time_scale);
    ClassDB::bind_method(D_METHOD("state", "id"), &Self::state);
    ClassDB::bind_method(D_METHOD("guided_experiments"), &Self::guided_experiments);
    ClassDB::bind_method(D_METHOD("wear", "item", "on"), &Self::wear);
    ClassDB::bind_method(D_METHOD("respond", "hazard", "action"), &Self::respond);
    ClassDB::bind_method(D_METHOD("set_student_position", "position"),
                         &Self::set_student_position);
    ClassDB::bind_method(D_METHOD("safety"), &Self::safety);
    ClassDB::bind_method(D_METHOD("incident_report"), &Self::incident_report);
    ClassDB::bind_method(D_METHOD("guided_state"), &Self::guided_state);
    ClassDB::bind_method(D_METHOD("submit_answer", "id", "value"), &Self::submit_answer);
    ClassDB::bind_method(D_METHOD("finish_guided"), &Self::finish_guided);
    ClassDB::bind_method(D_METHOD("report_html"), &Self::report_html);
}

String LabSimulation::core_version() const { return to_godot(std::string(chemlab::version())); }

String LabSimulation::load_data(const Dictionary &files) {
    std::vector<chemlab::DataFile> all;
    const Array names = files.keys();
    for (int64_t i = 0; i < names.size(); ++i) {
        all.push_back({to_text(names[i]), to_text(files[names[i]])});
    }
    return to_godot(lab_.load_data(all));
}

String LabSimulation::data_warnings() const { return to_godot(lab_.data_warnings()); }

Dictionary LabSimulation::start_session(const Dictionary &options) {
    chemlab::SessionOptions session;
    session.seed = static_cast<std::uint64_t>(static_cast<int64_t>(options.get("seed", 0)));
    session.guided = to_text(options.get("guided", ""));
    session.ambient_C = options.get("ambient_C", session.ambient_C);
    session.pressure_kPa = options.get("pressure_kPa", session.pressure_kPa);
    return to_godot(lab_.start_session(session));
}

// ARCHITECTURE.md allows 6 ms a frame. The rest is for the looks, which are brought up to date after
// the steps, and for a step that takes longer than those before it.
constexpr double frame_budget_ms = 3.8;
constexpr double longest_frame_s = 0.25; // anything longer is not a frame, and is done in full

void LabSimulation::advance(double real_seconds) {
    if (real_seconds <= longest_frame_s) {
        lab_.advance(real_seconds, frame_budget_ms);
    } else {
        lab_.advance(real_seconds);
    }
}
int LabSimulation::time_scale() const { return lab_.time_scale(); }
double LabSimulation::clock() const { return lab_.clock(); }
Array LabSimulation::take_events() { return to_godot(lab_.take_events()); }
Array LabSimulation::elements() const { return to_godot(lab_.elements()); }
Array LabSimulation::reagents() const { return to_godot(lab_.reagents()); }
Array LabSimulation::apparatus() const { return to_godot(lab_.apparatus()); }
int LabSimulation::place(const String &apparatus) { return lab_.place(to_text(apparatus)); }
int LabSimulation::revision(int id) const { return lab_.revision(id); }
String LabSimulation::experiment_log() const { return to_godot(lab_.experiment_log()); }

Array LabSimulation::guided_experiments() const { return to_godot(lab_.guided_experiments()); }
Dictionary LabSimulation::wear(const String &item, bool on) {
    return to_godot(lab_.wear(to_text(item), on));
}
Dictionary LabSimulation::respond(int hazard, const String &action) {
    return to_godot(lab_.respond(hazard, to_text(action)));
}
Dictionary LabSimulation::set_student_position(const godot::Vector3 &position) {
    return to_godot(lab_.set_student_position({position.x, position.y, position.z}));
}
Dictionary LabSimulation::safety() const { return to_godot(lab_.safety()); }
Dictionary LabSimulation::incident_report() const { return to_godot(lab_.incident_report()); }
Dictionary LabSimulation::guided_state() const { return to_godot(lab_.guided_state()); }
Dictionary LabSimulation::submit_answer(const String &id, double value) {
    return to_godot(lab_.submit_answer(to_text(id), value));
}
Dictionary LabSimulation::finish_guided() { return to_godot(lab_.finish_guided()); }
String LabSimulation::report_html() const { return to_godot(lab_.report_html()); }

Dictionary LabSimulation::remove(int id) {
    return to_godot(lab_.remove(id));
}
Dictionary LabSimulation::set_position(int id, const godot::Vector3 &position, bool in_fume_hood) {
    return to_godot(lab_.set_position(id, {position.x, position.y, position.z}, in_fume_hood));
}
Dictionary LabSimulation::add_reagent(int container, const godot::String &reagent,
                                      double quantity) {
    return to_godot(lab_.add_reagent(container, to_text(reagent), quantity));
}
Dictionary LabSimulation::pour(int from, int to, double volume_mL) {
    return to_godot(lab_.pour(from, to, volume_mL));
}
Dictionary LabSimulation::transfer_solid(int from, int to, double mass_g) {
    return to_godot(lab_.transfer_solid(from, to, mass_g));
}
Dictionary LabSimulation::stir(int container, double intensity) {
    return to_godot(lab_.stir(container, intensity));
}
Dictionary LabSimulation::set_stopper(int container, bool closed) {
    return to_godot(lab_.set_stopper(container, closed));
}
Dictionary LabSimulation::set_flow(int burette, int to, double mL_per_s) {
    return to_godot(lab_.set_flow(burette, to, mL_per_s));
}
Dictionary LabSimulation::release_drop(int burette, int to) {
    return to_godot(lab_.release_drop(burette, to));
}
Dictionary LabSimulation::draw_up(int pipette, int from, double volume_mL) {
    return to_godot(lab_.draw_up(pipette, from, volume_mL));
}
Dictionary LabSimulation::dispense(int pipette, int to, double volume_mL) {
    return to_godot(lab_.dispense(pipette, to, volume_mL));
}
Dictionary LabSimulation::fit_filter_paper(int paper, int funnel) {
    return to_godot(lab_.fit_filter_paper(paper, funnel));
}
Dictionary LabSimulation::set_drain(int funnel, int receiver) {
    return to_godot(lab_.set_drain(funnel, receiver));
}
Dictionary LabSimulation::connect_gas(int from, int collector) {
    return to_godot(lab_.connect_gas(from, collector));
}
Dictionary LabSimulation::drop(int id, double impact_m_per_s) {
    return to_godot(lab_.drop(id, impact_m_per_s));
}
Dictionary LabSimulation::set_heat(int source, bool on, double level) {
    return to_godot(lab_.set_heat(source, on, level));
}
Dictionary LabSimulation::set_oven(int oven, double celsius) {
    return to_godot(lab_.set_oven(oven, celsius));
}
Dictionary LabSimulation::place_on(int item, int support) {
    return to_godot(lab_.place_on(item, support));
}
Dictionary LabSimulation::apply_flame(int target) {
    return to_godot(lab_.apply_flame(target));
}
Dictionary LabSimulation::insert_probe(int instrument, int container) {
    return to_godot(lab_.insert_probe(instrument, container));
}
Dictionary LabSimulation::tare(int balance) {
    return to_godot(lab_.tare(balance));
}
Dictionary LabSimulation::calibrate(int ph_meter, double buffer_pH) {
    return to_godot(lab_.calibrate(ph_meter, buffer_pH));
}
Dictionary LabSimulation::read(int instrument) const {
    return to_godot(lab_.read(instrument));
}
Dictionary LabSimulation::write_note(const godot::String &text) {
    return to_godot(lab_.write_note(to_text(text)));
}
Dictionary LabSimulation::record_reading(const godot::String &label, double value,
                                         const godot::String &unit,
                                         const godot::String &written) {
    return to_godot(
        lab_.record_reading(to_text(label), value, to_text(unit), to_text(written)));
}
Dictionary LabSimulation::set_time_scale(int factor) {
    return to_godot(lab_.set_time_scale(factor));
}
Dictionary LabSimulation::state(int id) const {
    return to_godot(lab_.state(id));
}

} // namespace chemlab_godot
