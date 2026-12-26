#pragma once

// The laboratory as the game sees it: everything a student has taken out, what they do with it,
// the instruments, the clock and the Experiment Log. It mirrors LabSimulation in
// docs/ARCHITECTURE.md one to one. The chemistry itself is in Processes.
//
// Every action answers with an ActionResult, and one that cannot be done says why in words a
// student understands. Nothing here throws, whatever the ids and values.
//
// The Lab moves on in steps of 0.1 s of simulated time, and all chance comes from the seed. The
// same seed and actions at the same times therefore give the same Session at any frame rate.
//
// Safety and Guided Experiments are LabObservers that every Lab has: see guided_lab.cpp.

#include "chemlab/experiment_log.h"
#include "chemlab/instrument.h"
#include "chemlab/lab_random.h"
#include "chemlab/lab_value.h"
#include "chemlab/processes.h"
#include "chemlab/transfer.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace chemlab {

struct ActionResult {
    bool ok = true;
    std::string message; // why it was refused, or something worth telling
    Record fields;       // such as `added` or `poured_mL`

    double number(std::string_view name) const { return fields.number(name); }
};

struct SessionOptions {
    std::uint64_t seed = 0;
    std::string guided; // id of a Guided Experiment; empty in the Sandbox
    double ambient_C = 25.0;
    double pressure_kPa = standard_atmosphere_kPa;
};

// What there is to see of one Apparatus. Strengths run from 0 to 1 and are for effects only.
struct LabLook {
    Appearance appearance;
    double temperature_C = 0.0, wall_temperature_C = 0.0;
    bool broken = false, stoppered = false, in_fume_hood = false, inverted = false, on = false;
    int support = 0;
    double level = 0.0;
    double gas_volume_mL = 0.0; // of an inverted tube
    double bubbling = 0.0, boiling = 0.0, steam = 0.0, fumes = 0.0, burning = 0.0;
    Color fume_color, flame_color;
    double flow_mL_per_s = 0.0;
};

// One Apparatus that has been taken out.
struct LabItem {
    int id = 0;
    const Apparatus *apparatus = nullptr;
    Position position;
    bool in_fume_hood = false;
    bool broken = false;
    // At most one of these three; none for a stand, for example.
    ActiveContainer *container = nullptr;
    HeatSource *heat = nullptr;
    std::unique_ptr<Instrument> instrument;

    // Other Apparatus, by id. 0 is none.
    int support = 0;      // what it stands on
    int probe_in = 0;     // where the probe of this instrument is
    int paper = 0;        // the filter paper in this funnel
    int funnel = 0;       // the funnel this paper is in
    int drains_into = 0;  // what stands under this funnel
    int flows_into = 0;   // what this burette runs into
    int gas_into = 0;     // the collection tube at the end of its delivery tube
    bool on = false;      // a heat source
    double level = 0.0;

    LabLook look;
    int revision = 0;

private:
    friend class Lab;
    // Something that goes on for a while and is told once.
    struct Spell {
        bool on = false;
        double quiet_s = 0.0;
    };
    const HeatSource *heated_by = nullptr;
    Spell reaction, solid, gas, boiling;
    const CuratedReaction *burned = nullptr;
    double overflow_told_mL = 0.0;
    double overflow_quiet_s = 0.0;
    bool has_color = false;
    Color told_color;
    double color_quiet_s = 0.0;
    bool needs_look = true;
    bool needs_sample = false;
    double sampled_s = 0.0;
};

// Whoever has to know everything that happens. Called while the Lab is at work: it may look at
// everything, call Lab::raise, set_time_scale, end_session and break_apparatus, but no actions.
class LabObserver {
public:
    virtual ~LabObserver() = default;
    // Every line of the Experiment Log as it is written: `entry` is "session", "action",
    // "sample" or "event". See experiment_log.h.
    virtual void on_entry(const Record &) {}
    // After every step of simulated time.
    virtual void on_step(double) {}
};

class Lab {
public:
    static constexpr double step_s = Processes::step_s;

    Lab();
    ~Lab();
    Lab(const Lab &) = delete;
    Lab &operator=(const Lab &) = delete;

    // ---- Session and time
    // "" or everything that is wrong with the files. Ends the Session that is going on.
    std::string load_data(std::span<const DataFile> files);
    const std::string &data_warnings() const { return data_warnings_; }
    ActionResult start_session(const SessionOptions &options);
    // Every call takes as many whole steps as fit and keeps the rest for the next one.
    // With a budget, it takes at least one step and stops when another one would not fit. The
    // next calls catch up. The steps are the same either way. A frame that took long would otherwise ask for more steps,
    // take even longer because of them, and so on.
    void advance(double real_seconds,
                 double budget_ms = std::numeric_limits<double>::infinity());
    ActionResult set_time_scale(int factor); // 1, 10 or 60
    int time_scale() const { return time_scale_; }
    double clock() const;
    List take_events();

    // ---- Catalogs
    List elements() const;
    List reagents() const;
    List apparatus() const;
    List guided_experiments() const;

    // ---- Apparatus and Contents
    int place(std::string_view apparatus); // 0 when there is no such Apparatus
    ActionResult remove(int id);           // its Contents go to the waste
    ActionResult set_position(int id, Position position, bool in_fume_hood);
    ActionResult add_reagent(int container, std::string_view reagent, double quantity);
    ActionResult pour(int from, int to, double volume_mL);
    ActionResult transfer_solid(int from, int to, double mass_g);
    ActionResult stir(int container, double intensity);
    ActionResult set_stopper(int container, bool closed);
    ActionResult set_flow(int burette, int to, double mL_per_s);
    ActionResult release_drop(int burette, int to);
    ActionResult draw_up(int pipette, int from, double volume_mL);
    ActionResult dispense(int pipette, int to, double volume_mL);
    ActionResult fit_filter_paper(int paper, int funnel); // funnel 0 takes it out
    ActionResult set_drain(int funnel, int receiver);     // receiver 0 takes it away
    ActionResult connect_gas(int from, int collector);    // collector 0 takes the tube off
    ActionResult drop(int id, double impact_m_per_s);

    // ---- Heat
    ActionResult set_heat(int source, bool on, double level);
    ActionResult set_oven(int oven, double celsius); // and switches it on
    // On a hot plate, burner, oven, balance or stand. A burner on a tripod stands under it and
    // heats what is on top. A gas collection tube on a water trough is upside down in it.
    ActionResult place_on(int item, int support);
    ActionResult apply_flame(int target);

    // ---- Instruments
    ActionResult insert_probe(int instrument, int container);
    ActionResult tare(int balance);
    ActionResult calibrate(int ph_meter, double buffer_pH);
    ActionResult read(int instrument) const; // `text`, `value`, `unit`, `stable`

    // ---- Lab Notebook
    ActionResult write_note(std::string_view text);
    // `written` is the number as the student wrote it, such as "0.950", for the report.
    ActionResult record_reading(std::string_view label, double value, std::string_view unit,
                                std::string_view written = {});
    std::string experiment_log() const { return log_.json_lines(); }

    // ---- Safety
    ActionResult wear(std::string_view item, bool on); // "goggles", "gloves" or "lab_coat"
    // An answer to a Hazard: "extinguisher", "eyewash", "clean_up", "turn_off_heat" or
    // "ventilate". It takes effect after `takes_s`.
    ActionResult respond(int hazard, std::string_view action);
    // Where the student stands. Until the first call they are where they last did something.
    ActionResult set_student_position(Position position);
    Record safety() const;
    Record incident_report() const; // empty unless a severe Hazard ended the Session

    // ---- Guided Experiments and the report
    Record guided_state() const; // empty in the Sandbox
    ActionResult submit_answer(std::string_view id, double value);
    ActionResult finish_guided(); // `total` and `parts`
    std::string report_html() const;

    // ---- For drawing
    Record state(int id) const; // empty when there is no such Apparatus
    int revision(int id) const; // changes when state() does; 0 when there is no such Apparatus

    // ---- For what is built on the Lab: Safety, Guided Experiments, grading, the report
    // An observer stays until it is detached or the Lab is gone.
    void attach(LabObserver &observer);
    void detach(LabObserver &observer);
    const Database *database() const { return database_.get(); } // null before load_data
    // A file as it was loaded, or null.
    const std::string *file(std::string_view name) const;
    // Null before the first Session. Holds the room air and the bench.
    Processes *processes() { return processes_.get(); }
    const Contents *waste() const { return waste_.get(); }
    const SessionOptions &options() const { return options_; }
    // By id, in the order in which they were taken out.
    std::span<const std::unique_ptr<LabItem>> items() const { return items_; }
    const LabItem *find(int id) const;
    // The bottles of this Session, with their true strengths.
    std::span<const ReagentBottle> bottles() const { return bottles_; }
    LabRandom &random() { return random_; }
    // Tells the game and the log. `apparatus` may be 0.
    void raise(std::string_view type, int apparatus, std::string_view text,
               const Record &extra = {});
    // `cause` is "impact", "thermal_shock" or the word of whoever calls.
    void break_apparatus(int id, std::string_view cause);
    // Time stands still and every action is refused until the next start_session.
    void end_session(std::string_view text);
    // Whatever was spilled goes to the waste.
    void wipe_bench();
    bool is_running() const { return processes_ != nullptr && !ended_; }

private:
    struct Refused;
    struct Gas;
    struct Teaching; // Hazards, Guided Experiments and what they share: guided_lab.cpp

    std::string load_teaching(); // "" or what is wrong
    bool knows_guided(std::string_view id) const;

    // Runs one action: refuses it when it cannot be done, writes it down and looks again at
    // what it touched.
    template <class Body> ActionResult act(const char *name, Record values, Body body);
    void write(const char *entry, const Record &values);

    LabItem &need(int id);
    LabItem &need_container(int id);
    // Where matter really goes: through a funnel into its paper or what stands below.
    LabItem &receiver(int id, bool is_liquid);
    ActionResult moved(const Move &move, const char *field, LabItem *to);
    Destination into(LabItem &item);
    void touched(LabItem &item);
    void check_thermal_shock(LabItem &item);
    void shatter(LabItem &item, std::string_view cause);
    void empty(LabItem &item, Contents &sink);
    void disconnect(LabItem &item);
    void update_heating();
    HeatSource *heating(const LabItem &item) const;
    void link_drain(LabItem &funnel);

    void step();
    void follow(LabItem &item);
    void follow_color(LabItem &item);
    void spell(LabItem::Spell &spell, bool active, int id, const char *type, const char *text);
    Instrument::Signal signal_for(const LabItem &item) const;
    // In words for the student, or empty when the display shows a number.
    std::string why_unreadable(const LabItem &item) const;
    double load_g(const LabItem &item) const;
    void sample(LabItem &item);
    void look_at(LabItem &item);

    std::vector<DataFile> files_;
    std::unique_ptr<const Database> database_;
    std::string data_warnings_;
    std::vector<Color> reagent_colors_;
    std::vector<Gas> fuming_;
    RoomConditions room_; // with what hazards.json says about gas in the room

    SessionOptions options_;
    LabRandom random_{0};
    std::vector<ReagentBottle> bottles_;
    std::unique_ptr<Processes> processes_;
    std::unique_ptr<Contents> waste_;
    std::vector<std::unique_ptr<LabItem>> items_; // by id
    int last_id_ = 0;
    bool ended_ = false;
    int time_scale_ = 1;
    double waiting_s_ = 0.0; // simulated time that is not yet a whole step
    std::uint64_t steps_ = 0;

    List events_;
    ExperimentLog log_;
    std::vector<LabObserver *> observers_;
    std::unique_ptr<Teaching> teaching_;
    std::optional<Position> student_;
};

} // namespace chemlab
