#include "hazard_timeline.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace chemlab {

namespace {

constexpr double same_series_s = 10.0;
constexpr std::size_t most_lines = 500;

int id_in(const Record &entry, const char *name) {
    const Value *value = entry.find(name);
    const auto *number = value != nullptr ? std::get_if<std::int64_t>(&value->is) : nullptr;
    return number != nullptr ? static_cast<int>(*number) : 0;
}

struct Transfer {
    const char *action, *verb, *from, *to, *amount, *unit;
};
constexpr Transfer transfers[] = {
    {"pour", "Poured", "from", "to", "poured_mL", "mL"},
    {"transfer_solid", "Moved", "from", "to", "moved_g", "g"},
    {"draw_up", "Drew up", "from", "pipette", "drawn_mL", "mL"},
    {"dispense", "Let out", "pipette", "to", "dispensed_mL", "mL"},
    {"release_drop", "Dripped", "burette", "to", "released_mL", "mL"},
};

} // namespace

std::string clock_text(double seconds) {
    const int whole = static_cast<int>(std::max(seconds, 0.0));
    char text[40];
    std::snprintf(text, sizeof text, "%d:%02d", whole / 60, whole % 60);
    return text;
}

std::string number_text(double number, int digits) {
    if (!std::isfinite(number)) {
        return "unknown";
    }
    char text[400];
    std::snprintf(text, sizeof text, "%.*f", digits, number);
    std::string all = text;
    if (all.find('.') != std::string::npos) {
        all.erase(all.find_last_not_of('0') + 1);
        if (all.back() == '.') {
            all.pop_back();
        }
    }
    return all == "-0" ? "0" : all;
}

std::string Timeline::name(int id) const {
    const auto found = names_.find(id);
    return found != names_.end() ? "the " + found->second : "the bench";
}

std::string Timeline::describe(const Lab &lab, const Record &entry) const {
    if (entry.text("entry") == "event") {
        const std::string type = entry.text("type");
        for (const char *told : {"reaction_started", "gas_released", "boiling", "overflow",
                                 "broke", "ignited", "flame_out"}) {
            if (type == told) {
                std::string where = name(id_in(entry, "apparatus"));
                where.front() = 'T';
                return where + ": " + entry.text("text");
            }
        }
        if (type == "hazard_raised" || type == "score_changed") {
            return entry.text("text");
        }
        return "";
    }
    const std::string action = entry.text("action");
    if (action == "set_heat" || action == "set_oven") {
        const bool on = action == "set_oven" || entry.flag("on");
        return (on ? "Turned on " : "Turned off ") +
               name(id_in(entry, action == "set_oven" ? "oven" : "source")) + ".";
    }
    if (action == "wear") {
        std::string item = entry.text("item");
        std::ranges::replace(item, '_', ' ');
        return (entry.flag("on") ? "Put on the " : "Took off the ") + item + ".";
    }
    if (action == "set_stopper") {
        return (entry.flag("closed") ? "Closed " : "Opened ") + name(id_in(entry, "container")) +
               ".";
    }
    if (action == "set_flow" && entry.number("mL_per_s") > 0.0) {
        return "Opened the stopcock of " + name(id_in(entry, "burette")) + ".";
    }
    if (action == "apply_flame") {
        return "Held a flame to " + name(id_in(entry, "target")) + ".";
    }
    if (action == "drop") {
        return "Dropped " + name(id_in(entry, "id")) + ".";
    }
    if (action == "place_on" && id_in(entry, "support") != 0) {
        return "Put " + name(id_in(entry, "item")) + " on " + name(id_in(entry, "support")) + ".";
    }
    if (action == "connect_gas" && id_in(entry, "collector") != 0) {
        return "Joined " + name(id_in(entry, "from")) + " to " +
               name(id_in(entry, "collector")) + ".";
    }
    if (action == "respond") {
        std::string what = entry.text("response");
        std::ranges::replace(what, '_', ' ');
        return "Answered the Hazard: " + what + ".";
    }
    return "";
}

void Timeline::on_entry(const Lab &lab, const Record &entry) {
    const std::string kind = entry.text("entry");
    if (kind == "session") {
        *this = {};
        return;
    }
    if ((kind != "action" || !entry.flag("ok")) && kind != "event") {
        return;
    }
    const std::string action = entry.text("action");
    const double time = entry.number("time");
    if (action == "place") {
        if (const LabItem *item = lab.find(id_in(entry, "id"))) {
            names_[item->id] = item->apparatus->name;
        }
        return;
    }
    std::string text;
    std::string series;
    // Holding a button pours in many small steps. They are one line.
    const auto add_up = [&](std::string key, double amount, const auto &words) {
        series = std::move(key);
        const bool goes_on = series == series_ && !lines_.empty() && time - series_s_ <= same_series_s;
        series_mL_ = (goes_on ? series_mL_ : 0.0) + amount;
        series_s_ = time;
        text = words(number_text(series_mL_, series_mL_ >= 10.0 ? 1 : 3));
        if (goes_on) {
            lines_.back().text = std::move(text);
        }
        return goes_on;
    };
    for (const Transfer &one : transfers) {
        if (action != one.action) {
            continue;
        }
        const int to = id_in(entry, one.to);
        const int from = id_in(entry, one.from);
        if (add_up(action + std::to_string(from) + " " + std::to_string(to),
                   entry.number(one.amount), [&](const std::string &amount) {
                       return std::string(one.verb) + " " + amount + " " + one.unit + " from " +
                              name(from) + " into " + (to != 0 ? name(to) : "the waste") + ".";
                   })) {
            return;
        }
    }
    if (action == "add_reagent") {
        const Reagent *reagent = lab.database()->find_reagent(entry.text("reagent"));
        const int to = id_in(entry, "container");
        if (add_up(action + reagent->id + " " + std::to_string(to), entry.number("added"),
                   [&](const std::string &amount) {
                       return "Added " + amount +
                              (reagent->measured_by_mass() ? " g of " : " mL of ") +
                              reagent->name + " to " + name(to) + ".";
                   })) {
            return;
        }
    }
    if (series.empty()) {
        text = describe(lab, entry);
    }
    // A Hazard and the points it costs come with the same words.
    if (text.empty() || (!lines_.empty() && lines_.back().text == text)) {
        return;
    }
    series_ = std::move(series);
    if (lines_.size() == most_lines) {
        lines_.erase(lines_.begin());
    }
    lines_.push_back({time, std::move(text)});
}

List Timeline::last(std::size_t most) const {
    List list;
    for (std::size_t i = lines_.size() - std::min(most, lines_.size()); i < lines_.size(); ++i) {
        list.push_back(Record().set("time", lines_[i].time).set("text", lines_[i].text));
    }
    return list;
}

} // namespace chemlab
