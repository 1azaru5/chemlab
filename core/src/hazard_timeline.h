#pragma once

// The Experiment Log in words, for the Incident Report. It tells what the student did and saw,
// and no true values.

#include "chemlab/lab.h"

#include <map>
#include <string>
#include <vector>

namespace chemlab {

class Timeline {
public:
    struct Line {
        double time = 0.0;
        std::string text;
    };

    void on_entry(const Lab &lab, const Record &entry);
    // The last `most` lines.
    List last(std::size_t most) const;

private:
    std::string name(int id) const;
    std::string describe(const Lab &lab, const Record &entry) const;

    std::vector<Line> lines_;
    std::map<int, std::string> names_; // also of what is gone
    // Many small pours in a row make one line.
    std::string series_;
    double series_mL_ = 0.0, series_s_ = 0.0;
};

// Seconds as "2:05".
std::string clock_text(double seconds);
// With at most `digits` digits after the point, and no zeros at the end.
std::string number_text(double number, int digits);

} // namespace chemlab
