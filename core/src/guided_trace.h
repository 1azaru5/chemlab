#pragma once

// Follows every Reagent from bottle to Container, and remembers what grading and Hazards have
// to know about a Container after it has been emptied or has broken. Shared by HazardWatch and
// GuidedRun, and attached to the Lab before them.

#include "chemlab/lab.h"

#include <limits>
#include <string_view>
#include <vector>

namespace chemlab {

// How much of one Reagent got into a Container. mL or g, as the Reagent is measured.
struct Portion {
    const Reagent *reagent = nullptr;
    double received = 0.0; // in all
    double holds = 0.0;    // and what has not been taken out again
    bool weighed = false;  // it has been on a balance, here or on its way
    static constexpr double never_s = std::numeric_limits<double>::infinity();
    // When it first came in.
    double arrived_s = 0.0;
    double before_K = 0.0; // the Contents just before
    double lowest_K = 0.0, highest_K = 0.0; // and since then
    // The same as a thermometer in there could show, which follows with a delay.
    double lowest_felt_K = 0.0, highest_felt_K = 0.0; // 0 without a thermometer
    double lowest_s = 0.0, highest_s = 0.0; // when it was that cold and that hot
    // How long after that a thermometer was first in there.
    double lowest_missed_s = never_s, highest_missed_s = never_s;
    // What counts as the lowest and the highest temperature for grading.
    double lowest_shown_K() const;
    double highest_shown_K() const;
    double stirred_before_s = 0.0;
    bool had_thermometer = false;
    // How much of it came through which kind of Container.
    std::vector<std::pair<const Apparatus *, double>> through;
};

// What was done with one Container between the times when it was empty.
struct Trial {
    int item = 0;
    const Apparatus *apparatus = nullptr;
    bool open = true; // false once it was emptied, broken or put away
    std::vector<Portion> portions;
    // The last of what was in it before. It is not part of this trial, but whatever of it still
    // comes out counts where it arrives.
    std::vector<Portion> clinging;

    // As last seen, at most half a second ago.
    std::vector<double> mol; // by Substance
    double liquid_mL = 0.0, solid_g = 0.0, most_g = 0.0;
    double temperature_K = 0.0;
    bool has_pH = false;
    double pH = 0.0;

    double stirred_s = 0.0;
    double thermometer_s = 0.0, pH_probe_s = 0.0; // how long these were in it
    double pH_ready_s = 0.0;                      // and a pH meter that had been calibrated
    // On a balance: the mass and temperature the last time, and the mass when it was empty.
    double weighed_g = 0.0, weighed_K = 0.0, weighed_empty_g = 0.0;
    // Of a gas collection tube in its trough.
    double gas_mL = 0.0, air_mL = 0.0; // air_mL was there when the delivery tube was joined
    double escaped_mL = 0.0;                   // bubbled out of its mouth, because it was full
    double connected_s = -1.0;         // of a flask: when its delivery tube was joined

    const Portion *portion(const Reagent *reagent) const;
    double mass_g() const { return liquid_mL + solid_g; } // roughly
    // Share of all the liquid Reagents, or of the solid ones.
    double share(const Portion &portion) const;
};

class Trace : public LabObserver {
public:
    explicit Trace(Lab &lab) : lab_(lab) {}

    void on_entry(const Record &entry) override;
    void on_step(double seconds) override;

    const std::vector<std::unique_ptr<Trial>> &trials() const { return trials_; }
    // The one that is going on in this Container, or the last one. Null for anything else.
    const Trial *of(int item) const;
    // Where something poured into this Apparatus ends up, as Lab::receiver sees it.
    int behind(int item) const;

private:
    Trial *open(int item);
    void begin(const LabItem &item);
    void arrive(Trial &to, const Reagent *reagent, double quantity, const Portion *from,
                const Apparatus *passed);
    void hand_over(Trial &source, std::vector<Portion> &portions, Trial *target, double share,
                   bool solid, std::vector<double> &solids_g);
    void move(int from, int to, double amount, bool solid);
    void refresh(const LabItem &item, double seconds);
    void refresh_all(double seconds);
    void close_if_empty(int item);
    void watch_thermometers();

    Lab &lab_;
    std::vector<std::unique_ptr<Trial>> trials_;
    int steps_ = 0;
};

} // namespace chemlab
