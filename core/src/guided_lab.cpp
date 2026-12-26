#include "lab_internal.h"

#include "guided_run.h"
#include "guided_trace.h"
#include "hazard_watch.h"
#include "report_html.h"

#include <cmath>

// The functions of Lab for safety, Guided Experiments and the report.

namespace chemlab {

struct Lab::Teaching {
    explicit Teaching(Lab &lab)
        : trace(lab), hazards(lab, trace), guided(lab, trace, hazards) {}
    Trace trace;
    HazardWatch hazards;
    GuidedRun guided;
};

Lab::Lab() : teaching_(std::make_unique<Teaching>(*this)) {
    // In this order: the others ask the Trace.
    attach(teaching_->trace);
    attach(teaching_->hazards);
    attach(teaching_->guided);
}
Lab::~Lab() = default;

std::string Lab::load_teaching() {
    return teaching_->hazards.load(file("hazards.json"), *database_) +
           teaching_->guided.load(files_, *database_);
}

bool Lab::knows_guided(std::string_view id) const { return teaching_->guided.knows(id); }

List Lab::guided_experiments() const { return teaching_->guided.catalog(); }

ActionResult Lab::wear(std::string_view item, bool on) {
    return act("wear", Record().set("item", std::string(item)).set("on", on),
               [&] { return teaching_->hazards.wear(item, on); });
}

ActionResult Lab::respond(int hazard, std::string_view action) {
    return act("respond", Record().set("hazard", hazard).set("response", std::string(action)),
               [&] { return teaching_->hazards.respond(hazard, action); });
}

ActionResult Lab::set_student_position(Position position) {
    // The game may call this in every frame. Only a real step is written down and counts, so
    // that the log is enough to repeat the Session.
    constexpr double step_m = 0.25;
    if (is_running() && student_ &&
        std::hypot(position.x - student_->x, position.y - student_->y,
                   position.z - student_->z) < step_m) {
        return {};
    }
    return act("set_student_position", Record().set("position", position), [&]() -> ActionResult {
        if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
            !std::isfinite(position.z)) {
            throw Refused{"That is not a place in the lab."};
        }
        student_ = position;
        teaching_->hazards.set_student(position);
        return {};
    });
}

Record Lab::safety() const { return teaching_->hazards.safety(); }
Record Lab::incident_report() const { return teaching_->hazards.incident_report(); }
Record Lab::guided_state() const { return teaching_->guided.state(); }

ActionResult Lab::submit_answer(std::string_view id, double value) {
    return act("submit_answer", Record().set("id", std::string(id)).set("value", value),
               [&] { return teaching_->guided.submit(id, value); });
}

// Also after a severe Hazard has ended the Session: then for what was done until then.
ActionResult Lab::finish_guided() {
    if (processes_ == nullptr) {
        return {false, "Start a Session first.", {}};
    }
    const bool again = teaching_->guided.is_finished();
    ActionResult result = teaching_->guided.finish();
    if (result.ok && !again) {
        write("action", Record().set("action", "finish_guided").set("ok", true).add(result.fields));
    }
    return result;
}

std::string Lab::report_html() const {
    return processes_ == nullptr
               ? std::string()
               : chemlab::report_html(*this, teaching_->guided, teaching_->hazards);
}

void Lab::wipe_bench() {
    if (processes_ == nullptr) {
        return;
    }
    Contents &bench = processes_->bench();
    const double heat_J = waste_->enthalpy_J() + bench.enthalpy_J();
    for (std::size_t i = 0; i < bench.amounts().size(); ++i) {
        waste_->amounts()[i] += bench.amounts()[i];
    }
    for (std::size_t i = 0; i < bench.surfaces_m2().size(); ++i) {
        waste_->surfaces_m2()[i] += bench.surfaces_m2()[i];
        bench.surfaces_m2()[i] = 0.0;
    }
    bench.clear();
    waste_->set_enthalpy_J(heat_J);
}

} // namespace chemlab
