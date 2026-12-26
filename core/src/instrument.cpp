#include "chemlab/instrument.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>

namespace chemlab {

namespace {

// Our choices for when a pH meter refuses a buffer. An electrode within the limits of
// apparatus.json never comes near them, but a wrong or spoiled buffer does.
constexpr double furthest_buffer_pH = 0.5;
constexpr double lowest_slope = 0.85, highest_slope = 1.10;
constexpr double same_buffer_pH = 0.5;
constexpr std::size_t most_points = 3;

std::string with_digits(double value, double resolution) {
    const int digits = std::clamp(static_cast<int>(std::ceil(-std::log10(resolution) - 1e-9)), 0, 9);
    std::array<char, 48> text;
    std::snprintf(text.data(), text.size(), "%.*f", digits, value);
    return text.data();
}

} // namespace

Instrument::Instrument(const InstrumentData &data, LabRandom &random) : data_(&data) {
    if (data.measures == "pH") {
        // At least half of the largest error, so that skipping the calibration always shows.
        const double size = random.uniform(0.5, 1.0) * data.uncalibrated_offset;
        offset_ = random.uniform(-1.0, 1.0) < 0.0 ? -size : size;
        slope_ = random.uniform(data.uncalibrated_slope_min, data.uncalibrated_slope_max);
        felt_ = 7.0;
        has_felt_ = true;
    } else {
        bias_ = random.uniform(-1.0, 1.0) * data.accuracy;
    }
    bow_ = random.uniform(-1.0, 1.0) * data.linearity;
    drift_per_s_ = random.uniform(-1.0, 1.0) * data.drift_per_hour / 3600.0;
    reading_.unit = data.unit;
    reading_.text = "----";
    if (data.measures == "mass") {
        has_felt_ = true;
        zero_ = raw(0.0);
    }
}

double Instrument::raw(double value) const {
    const double drift = drift_per_s_ * age_s_;
    if (data_->measures == "pH") {
        return 7.0 + offset_ + slope_ * (value - 7.0) + drift;
    }
    const double load = std::clamp(value / data_->max, 0.0, 1.0);
    return value * (1.0 + data_->span_drift_per_K * (room_K_ - reference_K)) +
           bow_ * std::sin(std::numbers::pi * load) + bias_ + drift;
}

// Straight lines between the buffers, continued beyond the outer ones. One buffer only shifts.
double Instrument::calibrated(double raw_value) const {
    if (points_.empty()) {
        return raw_value;
    }
    if (points_.size() == 1) {
        return raw_value - points_[0].raw + points_[0].pH + bias_;
    }
    std::size_t i = 1;
    while (i + 1 < points_.size() && raw_value > points_[i].raw) {
        ++i;
    }
    const Point &low = points_[i - 1];
    const Point &high = points_[i];
    return low.pH + (raw_value - low.raw) * (high.pH - low.pH) / (high.raw - low.raw) + bias_;
}

void Instrument::step(double seconds, const Signal &signal, LabRandom &random) {
    age_s_ += seconds;
    room_K_ = signal.room_K;
    has_signal_ = signal.value.has_value() && std::isfinite(*signal.value);
    if (has_signal_) {
        signal_ = *signal.value;
        if (!has_felt_) {
            felt_ = signal_;
            reference_ = signal_;
            has_felt_ = true;
        }
        felt_ -= std::expm1(-seconds / signal.time_constant_s) * (signal_ - felt_);
        if (std::abs(signal_ - reference_) > 2.0 * data_->resolution) {
            reference_ = signal_;
            steady_s_ = 0.0;
        } else {
            steady_s_ += seconds;
        }
    } else {
        steady_s_ = 0.0;
    }
    if (--until_display_ <= 0) {
        until_display_ = steps_per_display;
        show(random);
    }
}

void Instrument::show(LabRandom &random) {
    const double flicker = data_->noise * random.gaussian();
    reading_.stable = false;
    reading_.value = 0.0;
    if (!has_signal_) {
        reading_.text = "----";
        return;
    }
    const bool weighs = data_->measures == "mass";
    const double shown = (data_->measures == "pH" ? calibrated(raw(felt_)) : raw(felt_)) - zero_;
    // A balance is limited by what lies on it, whatever its zero is.
    if ((weighs ? felt_ : shown) > data_->max) {
        reading_.text = weighs ? "Overload" : "Over range";
        return;
    }
    if (!weighs && shown < data_->min) {
        reading_.text = "Under range";
        return;
    }
    reading_.value =
        std::round((shown + flicker) / data_->resolution) * data_->resolution + 0.0;
    if (std::abs(reading_.value) < 0.5 * data_->resolution) {
        reading_.value = 0.0; // never "-0.00"
    }
    reading_.text = with_digits(reading_.value, data_->resolution);
    reading_.value = std::strtod(reading_.text.c_str(), nullptr);
    reading_.stable = steady_s_ >= data_->stable_after_s &&
                      std::abs(signal_ - felt_) <= data_->resolution;
}

std::string Instrument::tare() {
    if (reading_.text == "Overload") {
        return "There is too much on the balance.";
    }
    if (!reading_.stable) {
        return "Wait until the reading is steady, then set the balance to zero.";
    }
    zero_ = raw(felt_);
    until_display_ = 0;
    reading_.value = 0.0;
    reading_.text = with_digits(0.0, data_->resolution);
    return "";
}

std::string Instrument::calibrate(double buffer_pH, LabRandom &random) {
    if (!has_signal_) {
        return "Put the electrode into the buffer first.";
    }
    if (!reading_.stable) {
        return "Wait until the reading is steady, then calibrate.";
    }
    const Point point{raw(felt_), buffer_pH};
    if (std::abs(point.raw - buffer_pH) > furthest_buffer_pH) {
        return "The meter does not recognize this buffer. Check that the electrode is in fresh "
               "buffer of the pH you chose.";
    }
    std::vector<Point> points = points_;
    std::erase_if(points, [&](const Point &old) {
        return std::abs(old.pH - buffer_pH) < same_buffer_pH;
    });
    if (points.size() == most_points) { // the one that is furthest away helps least
        points.erase(std::ranges::max_element(points, {}, [&](const Point &old) {
            return std::abs(old.pH - buffer_pH);
        }));
    }
    points.push_back(point);
    std::ranges::sort(points, {}, &Point::pH);
    for (std::size_t i = 1; i < points.size(); ++i) {
        const double slope =
            (points[i].raw - points[i - 1].raw) / (points[i].pH - points[i - 1].pH);
        if (slope < lowest_slope || slope > highest_slope) {
            return "This buffer does not fit the one before. Use fresh buffers and try again.";
        }
    }
    points_ = std::move(points);
    bias_ = random.uniform(-1.0, 1.0) * data_->accuracy;
    until_display_ = 0;
    return "";
}

} // namespace chemlab
