#pragma once

// Safety: the Hazards and rules of hazards.json, raised by what really happens in the Lab, the
// Safety Score, the student's answers to a Hazard, and the Incident Report.

#include "guided_trace.h"
#include "hazard_timeline.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace chemlab {

class HazardWatch : public LabObserver {
public:
    struct Deduction { // for the report; positive when points come back
        double time = 0.0, change = 0.0;
        std::string text;
    };

    HazardWatch(Lab &lab, const Trace &trace) : lab_(lab), trace_(trace) {}

    // "" or what is wrong. Without the file there are no Hazards and no rules.
    std::string load(const std::string *hazards, const Database &database);

    void on_entry(const Record &entry) override;
    void on_step(double seconds) override;

    ActionResult wear(std::string_view item, bool on);
    ActionResult respond(int hazard, std::string_view action);
    void set_student(Position position);

    double score() const { return score_; }
    bool wears(std::string_view item) const;
    Record safety() const;
    const Record &incident_report() const { return incident_; }
    const std::vector<Deduction> &deductions() const { return deductions_; }

private:
    enum class Kind { fire, toxic_gas, splash, thermal_runaway, broken_glassware };
    using Words = std::map<std::string, std::string>; // for the braces in a text

    struct Response {
        std::string action, text;
        bool works = false;
        double takes_s = 0.0;
        std::vector<SubstanceIndex> if_burning;
    };
    struct Incident {
        std::string cause, title, what_happened, why, correct_practice;
        std::string severe_text; // in the place of that of the Hazard, or empty
    };
    struct HazardData {
        std::string id;
        double minor_penalty = 0.0, severe_penalty = 0.0;
        std::string minor_text, severe_text;
        std::vector<Response> responses;
        std::vector<Incident> incidents;
    };
    struct Limit {
        SubstanceIndex gas = 0;
        double minor_ppm = 0.0, severe_ppm = 0.0;
        std::string effect;
    };
    struct Rule {
        std::string id, item, text;
        double grace_s = 0.0, penalty = 0.0, repeat_after_s = 0.0, distance_m = 0.0;
        std::vector<std::string> hazards, reagents;
        // While it goes on, in the student's own time.
        double broken_for_s = 0.0;
        double told_ago_s = 0.0;
        bool told = false;
    };
    struct Limits { // the thresholds, named as in the file
        double flammable_share = 0, ignition_distance_m = 0, minor_max_burning_cm2 = 0,
               fire_severe_after_s = 0, explosive_mL = 0;
        double gas_minor_after_s = 0, gas_severe_after_s = 0;
        double pH_low = 0, pH_high = 0, concentrated_M = 0, hot_minor_C = 0, hot_severe_C = 0,
               pour_height_m = 0, pour_rate_mL_per_s = 0, water_into_acid_ratio = 0,
               water_into_acid_least_mL = 0, reach_m = 0,
               rinse_within_s = 0;
        double heating_K_per_s = 0, runaway_above_C = 0, below_boiling_K = 0, min_volume_mL = 0,
               pressure_minor_kPa = 0, pressure_severe_kPa = 0;
        double clean_up_within_s = 0;
    };
    struct Active {
        int id = 0;
        Kind kind = Kind::fire;
        int apparatus = 0;
        Position position;
        std::string text;
        double penalty = 0.0;
        double raised_s = 0.0;
        double seen_s = 0.0;    // when its cause was last there
        bool eyes = false;      // a splash that has to be rinsed
        std::string reagent;    // that hit them
        SubstanceIndex gas = 0; // of toxic gas
        bool late = false;      // the penalty for glass left lying has been taken
        std::string action;     // the answer that is under way
        double until_s = 0.0;
        double answered_s = -1.0; // of the last answer that works
    };
    // How bad a liquid is.
    struct Danger {
        bool corrosive = false, concentrated = false, irritating = false, harmful = false,
             flammable = false;
        double celsius = 0.0, mL = 0.0;
        std::string reagent = "liquid";
    };
    struct Gas {
        double removed_ppm = 0.0; // by the fans that the student turned on
        double minor_s = 0.0, severe_s = 0.0;
        bool ventilated = false;
    };
    struct Heating {
        double start_K = 0.0, own_K = 0.0, quiet_s = 0.0;
        double last_K = 0.0; // of the Contents, after the last step or action
        bool on = false;
    };
    struct Handled { // a Reagent just now, or something in a flame
        const Reagent *reagent = nullptr; // null for the flame
        bool on_bench = false;            // outside the fume hood
        double ago_s = 0.0;
    };
    struct Incoming { // something an action or event brought about; judged after the next step
        enum class What { overflow, broke, pour, water_into_acid, ignited } what;
        int apparatus = 0;
        double mL = 0.0;
        std::string cause = {};
        bool flash = false;
        double fuel_mL = 0.0; // hydrogen
        double acid_mL = 0.0; // concentrated acid that the water met
    };
    struct Acid { // sulfuric acid in a Container, and what goes into it
        const Trial *trial = nullptr;
        double acid_mL = 0.0, water_mL = 0.0; // as the Contents are
        double received_mL = 0.0, watery_received_mL = 0.0; // concentrated acid; water, solutions
        double thinner_mL = 0.0; // of what went into it while it was concentrated
        double thinned_s = 0.0;  // and when it last did
    };
    struct Poured {
        int from = 0, to = 0;
        double time = 0.0, mL = 0.0;
    };

    const HazardData &data(Kind kind) const { return kinds_[static_cast<std::size_t>(kind)]; }
    Active *find(Kind kind, int apparatus);
    void raise(Kind kind, int apparatus, const Words &words, bool eyes = false,
               const std::string &reagent = {}, SubstanceIndex gas = 0);
    void severe(Kind kind, int apparatus, std::string_view cause, Words words);
    void change_score(double change, std::string_view text, std::string_view rule);
    std::string fill(std::string_view text, const Words &words) const;
    std::string name(int apparatus) const;
    bool ongoing(const Active &hazard) const;
    void finish(Active &hazard);

    Danger danger_of(int apparatus) const;
    Danger danger_of(const Contents &contents, const Trial *trial, bool has_pH, double pH) const;
    bool pours_fast(int from, int to, double mL);
    void splash(int apparatus, const Danger &danger, bool eyes, std::string_view cause);
    void judge(const Incoming &one);
    void noticed(const Record &entry); // actions

    void watch_fires();
    void watch_gases(double seconds);
    void watch_heat(double seconds);
    void watch_acid();
    bool is_concentrated(const Acid &acid) const;
    double water_boils_K() const;
    void watch_active();
    void watch_rules(double seconds);
    bool is_broken_rule(const Rule &rule) const;
    bool near_flame(Position position, double distance_m) const;
    double student_distance_m(Position position) const; // 0 while nobody told where they are

    Lab &lab_;
    const Trace &trace_;
    const Database *database_ = nullptr;
    bool is_loaded_ = false;

    double start_score_ = 100.0, lowest_score_ = 0.0, returned_share_ = 0.0, corrected_s_ = 0.0,
           wrong_penalty_ = 0.0;
    std::vector<HazardData> kinds_;
    std::vector<Limit> limits_;
    std::vector<Rule> rules_;
    Limits limit_;
    const Reagent *concentrated_acid_ = nullptr;
    std::optional<std::pair<SubstanceIndex, SubstanceIndex>> acid_ions_; // H+ and HSO4-

    double score_ = 100.0;
    bool picked_hot_ = false; // hot glass was lifted off its place
    bool goggles_ = false, gloves_ = false, coat_ = false;
    std::vector<Active> active_;
    int last_hazard_ = 0;
    std::vector<Deduction> deductions_;
    Record incident_;
    Timeline timeline_;

    bool has_student_ = false;
    Position student_, last_used_;
    std::vector<Gas> gases_;
    std::map<int, Heating> heating_;
    std::map<int, Acid> acids_; // by Container
    std::map<int, double> burning_since_;
    std::vector<Handled> handled_;
    std::vector<Incoming> incoming_;
    std::vector<Poured> poured_;
    bool is_cleaning_ = false;
    int steps_ = 0;
};

} // namespace chemlab
