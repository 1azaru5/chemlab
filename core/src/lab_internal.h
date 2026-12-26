#pragma once

// Shared by the files of Lab.

#include "chemlab/lab.h"

#include <string>
#include <string_view>

namespace chemlab {

// Ends an action. Never leaves Lab::act.
struct Lab::Refused {
    std::string why;
};

struct Lab::Gas {
    SubstanceIndex substance;
    Color color;
};

template <class Body> ActionResult Lab::act(const char *name, Record values, Body body) {
    ActionResult result;
    if (processes_ == nullptr) {
        return {false, "Start a Session first.", {}};
    }
    if (ended_) {
        return {false, "This Session has ended.", {}};
    }
    try {
        result = body();
    } catch (const Refused &refused) {
        result = {false, refused.why, {}};
    }
    Record entry;
    entry.set("action", name).add(values);
    entry.set("ok", result.ok);
    if (!result.message.empty()) {
        entry.set("message", result.message);
    }
    entry.add(result.fields);
    write("action", entry);
    for (const auto &item : items_) {
        if (item->needs_look) {
            look_at(*item);
        }
    }
    return result;
}

namespace detail {

inline bool is_shape(const LabItem &item, std::string_view shape) {
    return item.apparatus->shape == shape;
}
// "the 250 mL beaker"
inline std::string the(const LabItem &item) { return "the " + item.apparatus->name; }

} // namespace detail

} // namespace chemlab
