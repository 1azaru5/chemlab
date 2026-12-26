#include "guided_trace.h"

#include <algorithm>
#include <cmath>

namespace chemlab {

namespace {

constexpr int steps_per_refresh = 5;
// Less than this share of what it held, and less than this much, is what clings to the glass.
constexpr double leftover_share = 0.04;
constexpr double leftover_g = 2.0;
constexpr double least_liquid_mL = 0.01;
// A thermometer that comes this soon after a peak has not missed it, and one this late has. A cup
// with 100 mL in it loses 1.4 % of its rise in the first of these times, an open beaker 13 %.
constexpr double soon_after_s = 60.0, long_after_s = 300.0;

// From what the thermometer showed to what was true, without a step that would make one second
// decide over the marks.
double shown(double felt_K, double true_K, double missed_s) {
    return std::lerp(felt_K, true_K,
                     std::clamp((missed_s - soon_after_s) / (long_after_s - soon_after_s), 0.0, 1.0));
}

} // namespace

double Portion::lowest_shown_K() const { return shown(lowest_felt_K, lowest_K, lowest_missed_s); }

double Portion::highest_shown_K() const {
    return shown(highest_felt_K, highest_K, highest_missed_s);
}

const Portion *Trial::portion(const Reagent *reagent) const {
    const auto found = std::ranges::find(portions, reagent, &Portion::reagent);
    return found != portions.end() ? &*found : nullptr;
}

double Trial::share(const Portion &portion) const {
    double sum = 0.0;
    for (const Portion &one : portions) {
        if (one.reagent->measured_by_mass() == portion.reagent->measured_by_mass()) {
            sum += one.holds;
        }
    }
    return sum > 0.0 ? portion.holds / sum : 0.0;
}

const Trial *Trace::of(int item) const {
    for (auto trial = trials_.rbegin(); trial != trials_.rend(); ++trial) {
        if ((*trial)->item == item) {
            return trial->get();
        }
    }
    return nullptr;
}

Trial *Trace::open(int item) {
    Trial *trial = const_cast<Trial *>(of(item));
    return trial != nullptr && trial->open ? trial : nullptr;
}

int Trace::behind(int id) const {
    const LabItem *item = lab_.find(id);
    if (item == nullptr || item->apparatus->shape != "funnel") {
        return id;
    }
    return item->paper != 0 ? item->paper : item->drains_into;
}

void Trace::begin(const LabItem &item) {
    auto trial = std::make_unique<Trial>();
    trial->item = item.id;
    trial->apparatus = item.apparatus;
    trial->temperature_K = item.container->container().contents.temperature_K();
    trials_.push_back(std::move(trial));
    refresh(item, 0.0);
}

void Trace::arrive(Trial &to, const Reagent *reagent, double quantity, const Portion *from,
                   const Apparatus *passed) {
    if (!(quantity > 0.0)) {
        return;
    }
    auto found = std::ranges::find(to.portions, reagent, &Portion::reagent);
    if (found == to.portions.end()) {
        Portion fresh;
        fresh.reagent = reagent;
        fresh.arrived_s = lab_.clock();
        fresh.before_K = fresh.lowest_K = fresh.highest_K = to.temperature_K;
        fresh.lowest_s = fresh.highest_s = lab_.clock();
        fresh.stirred_before_s = to.stirred_s;
        for (const auto &item : lab_.items()) {
            fresh.had_thermometer =
                fresh.had_thermometer ||
                (item->instrument != nullptr && item->probe_in == to.item &&
                 item->apparatus->instrument->measures == "temperature");
        }
        found = to.portions.insert(to.portions.end(), std::move(fresh));
    }
    found->received += quantity;
    found->holds += quantity;
    const auto note = [&](const Apparatus *kind, double amount) {
        const auto place = std::ranges::find(found->through, kind,
                                             &std::pair<const Apparatus *, double>::first);
        if (place != found->through.end()) {
            place->second += amount;
        } else {
            found->through.emplace_back(kind, amount);
        }
    };
    if (from != nullptr) {
        found->weighed = found->weighed || from->weighed;
        for (const auto &[kind, amount] : from->through) {
            if (kind != passed && from->received > 0.0) {
                note(kind, quantity * std::min(1.0, amount / from->received));
            }
        }
    }
    if (passed != nullptr) {
        note(passed, quantity);
    }
}

// Takes `share` of the liquid or the solid out of these portions. `solids_g` is what lies
// undissolved in the source by Substance, and is used up as portions account for it.
void Trace::hand_over(Trial &source, std::vector<Portion> &portions, Trial *target, double share,
                      bool solid, std::vector<double> &solids_g) {
    for (Portion &portion : portions) {
        double there = portion.holds;
        if (portion.reagent->measured_by_mass()) {
            // A pour takes along what has dissolved, and the spatula what has not.
            double &left_g = solids_g[portion.reagent->substance];
            const double g = std::min(left_g, portion.holds);
            left_g -= g;
            there = solid ? g : portion.holds - g;
        } else if (solid) {
            continue;
        }
        const double quantity = there * share;
        portion.holds -= quantity;
        if (target != nullptr && target != &source) {
            arrive(*target, portion.reagent, quantity, &portion, source.apparatus);
        }
    }
}

// `amount` is in mL of liquid or g of solid.
void Trace::move(int from, int to, double amount, bool solid) {
    Trial *source = open(from);
    if (source == nullptr || !(amount > 0.0) ||
        (source->portions.empty() && source->clinging.empty())) {
        return;
    }
    Trial *target = to != 0 ? open(to) : nullptr;
    const double before = solid ? source->solid_g : source->liquid_mL;
    const double share = before > 0.0 ? std::min(1.0, amount / before) : 0.0;
    std::vector<double> solids_g(lab_.database()->substances().size(), 0.0);
    for (std::size_t i = 0; i < source->mol.size(); ++i) {
        solids_g[i] = source->mol[i] *
                      lab_.database()->substance(static_cast<SubstanceIndex>(i)).molar_mass_g;
    }
    hand_over(*source, source->clinging, target, share, solid, solids_g);
    hand_over(*source, source->portions, target, share, solid, solids_g);
}

void Trace::refresh(const LabItem &item, double seconds) {
    Trial *trial = open(item.id);
    if (trial == nullptr || item.container == nullptr || item.broken) {
        return;
    }
    const Contents &contents = item.container->container().contents;
    const std::size_t count = lab_.database()->substances().size();
    trial->mol.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        trial->mol[i] = contents.amount(static_cast<SubstanceIndex>(i));
    }
    trial->liquid_mL = contents.liquid_volume_mL();
    trial->solid_g = contents.mass_g(Phase::settled) + contents.mass_g(Phase::suspended);
    trial->temperature_K = contents.temperature_K();
    trial->most_g = std::max(trial->most_g, trial->mass_g());
    trial->has_pH = item.container->speciation().known();
    trial->pH = trial->has_pH ? item.container->speciation().pH() : 0.0;
    if (item.container->is_inverted()) {
        trial->gas_mL = item.container->gas_volume_mL();
        trial->escaped_mL = item.container->state().escaped_gas_mL;
    }
    const LabItem *below = lab_.find(item.support);
    if (below != nullptr && below->apparatus->shape == "balance") {
        trial->weighed_g = item.container->weighable_mass_g();
        trial->weighed_K = item.container->container().wall_temperature_K;
        if (trial->portions.empty()) {
            trial->weighed_empty_g = trial->weighed_g;
        }
        for (Portion &portion : trial->portions) {
            portion.weighed = true;
        }
    }
    if (item.container->stirring() > 0.0) {
        trial->stirred_s += seconds;
    }
}

void Trace::refresh_all(double seconds) {
    for (const auto &item : lab_.items()) {
        if (item->container != nullptr) {
            refresh(*item, seconds);
        } else if (item->instrument != nullptr && item->probe_in != 0) {
            if (Trial *trial = open(item->probe_in)) {
                const bool is_pH = item->apparatus->instrument->measures == "pH";
                (is_pH ? trial->pH_probe_s : trial->thermometer_s) += seconds;
                if (is_pH && item->instrument->calibration_points() > 0) {
                    trial->pH_ready_s += seconds;
                }
            }
        }
    }
}

// The next thing that comes into an emptied Container starts something new. The last drops and
// grains may still follow the rest, when a student empties it bit by bit, so they are kept.
void Trace::close_if_empty(int id) {
    const LabItem *item = lab_.find(id);
    Trial *trial = open(id);
    if (item == nullptr || trial == nullptr || item->container == nullptr ||
        trial->portions.empty()) {
        return;
    }
    const Contents &contents = item->container->container().contents;
    const double left_g = contents.liquid_volume_mL() + contents.mass_g(Phase::settled) +
                          contents.mass_g(Phase::suspended);
    if (left_g < leftover_g && left_g <= leftover_share * trial->most_g) {
        std::vector<Portion> last = std::move(trial->clinging);
        for (const Portion &portion : trial->portions) {
            const auto same = std::ranges::find(last, portion.reagent, &Portion::reagent);
            if (same == last.end()) {
                last.push_back(portion);
            } else {
                const double holds = same->holds + portion.holds;
                *same = portion;
                same->holds = holds;
            }
        }
        std::erase_if(last, [](const Portion &portion) { return !(portion.holds > 0.0); });
        trial->clinging.clear();
        trial->open = false;
        begin(*item);
        trials_.back()->clinging = std::move(last);
    }
}

void Trace::on_entry(const Record &entry) {
    const std::string kind = entry.text("entry");
    if (kind == "session") {
        trials_.clear();
        steps_ = 0;
        return;
    }
    if (kind == "event") {
        if (entry.text("type") == "broke") {
            if (Trial *trial = open(static_cast<int>(
                    std::get<std::int64_t>(entry.find("apparatus")->is)))) {
                trial->open = false;
            }
        }
        return;
    }
    if (kind != "action" || !entry.flag("ok")) {
        return;
    }
    const std::string action = entry.text("action");
    const auto id = [&](const char *name) {
        const Value *value = entry.find(name);
        const auto *number = value != nullptr ? std::get_if<std::int64_t>(&value->is) : nullptr;
        return number != nullptr ? static_cast<int>(*number) : 0;
    };
    int source = 0;
    if (action == "place") {
        if (const LabItem *item = lab_.find(id("id")); item != nullptr && item->container) {
            begin(*item);
        }
    } else if (action == "add_reagent") {
        const Reagent *reagent = lab_.database()->find_reagent(entry.text("reagent"));
        // Also when the glass has just cracked: what broke it counts.
        if (Trial *to = const_cast<Trial *>(of(behind(id("container"))))) {
            arrive(*to, reagent, entry.number("added"), nullptr, nullptr);
        }
    } else if (action == "pour") {
        source = id("from");
        move(source, behind(id("to")), entry.number("poured_mL"), false);
    } else if (action == "transfer_solid") {
        source = id("from");
        move(source, behind(id("to")), entry.number("moved_g"), true);
    } else if (action == "draw_up") {
        source = id("from");
        move(source, id("pipette"), entry.number("drawn_mL"), false);
    } else if (action == "dispense") {
        source = id("pipette");
        move(source, behind(id("to")), entry.number("dispensed_mL"), false);
    } else if (action == "release_drop") {
        source = id("burette");
        move(source, behind(id("to")), entry.number("released_mL"), false);
    } else if (action == "remove") {
        if (Trial *trial = open(id("id"))) {
            trial->open = false;
        }
    } else if (action == "connect_gas" && id("collector") != 0) {
        if (Trial *flask = open(id("from")); flask != nullptr && flask->connected_s < 0.0) {
            flask->connected_s = lab_.clock();
        }
        if (Trial *tube = open(id("collector"))) {
            tube->air_mL = lab_.find(id("collector"))->container->gas_volume_mL();
        }
    } else if (action == "write_note" || action == "record_reading" || action == "set_position") {
        return;
    }
    refresh_all(0.0);
    if (source != 0) {
        close_if_empty(source);
    }
}

// A short peak passes before a thermometer has caught up. What the student could read counts for
// grading, by whichever of the thermometers in there saw most of it. One that comes long after the
// peak has missed it, and that is no fault of the thermometer.
void Trace::watch_thermometers() {
    for (const auto &item : lab_.items()) {
        if (item->instrument == nullptr || item->probe_in == 0 ||
            item->apparatus->instrument->measures != "temperature") {
            continue;
        }
        const auto felt_C = item->instrument->felt();
        Trial *trial = open(item->probe_in);
        if (trial == nullptr || !felt_C) {
            continue;
        }
        const double felt_K = *felt_C + zero_celsius_K;
        for (Portion &portion : trial->portions) {
            // One that comes from somewhere hotter or colder tells nothing about these Contents yet.
            const double seen_K = std::clamp(felt_K, portion.lowest_K, portion.highest_K);
            const bool first = portion.highest_felt_K == 0.0;
            portion.lowest_felt_K = first ? seen_K : std::min(portion.lowest_felt_K, seen_K);
            portion.highest_felt_K = first ? seen_K : std::max(portion.highest_felt_K, seen_K);
            portion.lowest_missed_s =
                std::min(portion.lowest_missed_s, lab_.clock() - portion.lowest_s);
            portion.highest_missed_s =
                std::min(portion.highest_missed_s, lab_.clock() - portion.highest_s);
        }
    }
}

void Trace::on_step(double seconds) {
    for (const auto &item : lab_.items()) {
        if (item->container == nullptr) {
            continue;
        }
        const double flow_mL = item->container->state().flow_mL_per_s * seconds;
        if (flow_mL > 0.0) {
            const LabItem *funnel = lab_.find(item->funnel);
            const int to = funnel != nullptr ? funnel->drains_into : item->flows_into;
            if (Trial *from = open(item->id); from != nullptr && to != 0) {
                move(item->id, to, flow_mL, false);
                from->liquid_mL = std::max(from->liquid_mL - flow_mL, least_liquid_mL);
            }
        }
        if (!item->container->at_rest()) {
            if (Trial *trial = open(item->id)) {
                const double now_K = item->container->container().contents.temperature_K();
                trial->temperature_K = now_K;
                for (Portion &portion : trial->portions) {
                    if (now_K < portion.lowest_K) {
                        portion.lowest_K = now_K;
                        portion.lowest_s = lab_.clock();
                        portion.lowest_missed_s = Portion::never_s;
                    }
                    if (now_K > portion.highest_K) {
                        portion.highest_K = now_K;
                        portion.highest_s = lab_.clock();
                        portion.highest_missed_s = Portion::never_s;
                    }
                }
            }
        }
    }
    watch_thermometers();
    if (++steps_ % steps_per_refresh == 0) {
        refresh_all(seconds * steps_per_refresh);
    }
}

} // namespace chemlab
