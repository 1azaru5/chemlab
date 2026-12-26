#pragma once

// The hidden, true record of a Session. Students never see it.

#include "chemlab/lab_value.h"

#include <string>

namespace chemlab {

// One JSON object on each line, in the order in which things happened. Every line has `time`
// (simulated seconds) and `entry`, which is
//   session   how the Session was started, with the true strength of every Reagent
//   action    what the student did: `action`, its values, `ok`, `message` and what came of it
//   sample    what is really in one Container: after an action on it, and every minute of change
//   event     what the simulation told the game
// The seed and the actions are enough to repeat the whole Session.
class ExperimentLog {
public:
    void append(const Record &entry) {
        lines_ += to_json(entry);
        lines_ += '\n';
        ++size_;
    }
    void clear() {
        lines_.clear();
        size_ = 0;
    }
    const std::string &json_lines() const { return lines_; }
    std::size_t size() const { return size_; } // entries

private:
    std::string lines_;
    std::size_t size_ = 0;
};

} // namespace chemlab
