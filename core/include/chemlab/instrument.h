#pragma once

// A measuring instrument with the faults of a real one: it answers slowly, its last digit
// flickers, it drifts, and a pH meter is wrong until it has been calibrated.

#include "chemlab/database.h"
#include "chemlab/lab_random.h"

#include <optional>
#include <string>
#include <vector>

namespace chemlab {

struct Reading {
    std::string text;   // as the display shows it, without the unit
    double value = 0.0; // the number in it, 0 when it shows none
    std::string unit;
    bool stable = false;
};

class Instrument {
public:
    // What it is exposed to.
    struct Signal {
        std::optional<double> value; // nothing when there is nothing to measure
        double time_constant_s = 1.0;
        double room_K = reference_K;
    };
    static constexpr double reference_K = 298.15;
    // The display is renewed after this many steps.
    static constexpr int steps_per_display = 5;

    // Draws the faults that this one was made with.
    Instrument(const InstrumentData &data, LabRandom &random);

    void step(double seconds, const Signal &signal, LabRandom &random);
    const Reading &reading() const { return reading_; }

    // The student's buttons. They return why it did not work, or "".
    std::string tare();
    std::string calibrate(double buffer_pH, LabRandom &random);
    std::size_t calibration_points() const { return points_.size(); }
    // What it has followed up to now, behind what it measures by its response time and without its
    // faults. Nothing before it has measured anything.
    std::optional<double> felt() const {
        return has_felt_ ? std::optional<double>(felt_) : std::nullopt;
    }

private:
    struct Point {
        double raw, pH;
    };
    double raw(double value) const;        // with every constant fault, before the student's zero
    double calibrated(double raw) const;
    void show(LabRandom &random);

    const InstrumentData *data_;
    double offset_ = 0.0, slope_ = 1.0;    // of a pH electrode
    double bias_ = 0.0;                    // constant error
    double bow_ = 0.0;                     // of a balance between zero and full load
    double drift_per_s_ = 0.0;
    double room_K_ = reference_K;

    bool has_signal_ = false;
    double felt_ = 0.0;      // follows the signal with the response time
    bool has_felt_ = false;
    double signal_ = 0.0;
    double reference_ = 0.0; // the signal when it last changed
    double steady_s_ = 0.0;  // since then
    double age_s_ = 0.0;
    double zero_ = 0.0;
    std::vector<Point> points_; // of the calibration, by raw value
    int until_display_ = 0;
    Reading reading_;
};

} // namespace chemlab
