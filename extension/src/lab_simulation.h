#pragma once

#include <chemlab/lab.h>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace chemlab_godot {

// chemlab::Lab for Godot. It converts types and does nothing else: see "Library interface" in
// docs/ARCHITECTURE.md for what each function means, and chemlab/lab.h for the code behind it.
class LabSimulation : public godot::RefCounted {
    GDCLASS(LabSimulation, godot::RefCounted)

protected:
    static void _bind_methods();

public:
    godot::String core_version() const;

    godot::String load_data(const godot::Dictionary &files);
    godot::String data_warnings() const;
    godot::Dictionary start_session(const godot::Dictionary &options);
    void advance(double real_seconds);
    godot::Dictionary set_time_scale(int factor);
    int time_scale() const;
    double clock() const;
    godot::Array take_events();

    godot::Array elements() const;
    godot::Array reagents() const;
    godot::Array apparatus() const;
    godot::Array guided_experiments() const;

    int place(const godot::String &apparatus);
    godot::Dictionary remove(int id);
    godot::Dictionary set_position(int id, const godot::Vector3 &position, bool in_fume_hood);
    godot::Dictionary add_reagent(int container, const godot::String &reagent, double quantity);
    godot::Dictionary pour(int from, int to, double volume_mL);
    godot::Dictionary transfer_solid(int from, int to, double mass_g);
    godot::Dictionary stir(int container, double intensity);
    godot::Dictionary set_stopper(int container, bool closed);
    godot::Dictionary set_flow(int burette, int to, double mL_per_s);
    godot::Dictionary release_drop(int burette, int to);
    godot::Dictionary draw_up(int pipette, int from, double volume_mL);
    godot::Dictionary dispense(int pipette, int to, double volume_mL);
    godot::Dictionary fit_filter_paper(int paper, int funnel);
    godot::Dictionary set_drain(int funnel, int receiver);
    godot::Dictionary connect_gas(int from, int collector);
    godot::Dictionary drop(int id, double impact_m_per_s);

    godot::Dictionary set_heat(int source, bool on, double level);
    godot::Dictionary set_oven(int oven, double celsius);
    godot::Dictionary place_on(int item, int support);
    godot::Dictionary apply_flame(int target);

    godot::Dictionary insert_probe(int instrument, int container);
    godot::Dictionary tare(int balance);
    godot::Dictionary calibrate(int ph_meter, double buffer_pH);
    godot::Dictionary read(int instrument) const;

    godot::Dictionary write_note(const godot::String &text);
    godot::Dictionary record_reading(const godot::String &label, double value,
                                     const godot::String &unit,
                                     const godot::String &written);
    godot::String experiment_log() const;

    godot::Dictionary wear(const godot::String &item, bool on);
    godot::Dictionary respond(int hazard, const godot::String &action);
    godot::Dictionary set_student_position(const godot::Vector3 &position);
    godot::Dictionary safety() const;
    godot::Dictionary incident_report() const;

    godot::Dictionary guided_state() const;
    godot::Dictionary submit_answer(const godot::String &id, double value);
    godot::Dictionary finish_guided();
    godot::String report_html() const;

    godot::Dictionary state(int id) const;
    int revision(int id) const;

private:
    chemlab::Lab lab_;
};

} // namespace chemlab_godot
