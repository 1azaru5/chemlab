#include "lab_internal.h"

#include "chemlab/version.h"

#include "yyjson.h"

#include <algorithm>
#include <chrono>
#include <charconv>
#include <cmath>
#include <utility>

namespace chemlab {

namespace {

// What counts as going on, for events. Rates in mol/s and K/s.
constexpr double reacting_mol_per_s = 1e-7;
constexpr double warming_K_per_s = 0.1;
constexpr double forming_mol_per_s = 1e-8;
constexpr double bubbling_mol_per_s = 1e-7;
constexpr double boiling_mol_per_s = 1e-6;
// A spell has ended when nothing happened for so long.
constexpr double quiet_after_s = 10.0;
constexpr double seen_overflow_mL = 0.05;
// Share of light, over 1 cm. A change this large is told, at most once in this time.
constexpr double seen_color = 0.06;
constexpr double color_every_s = 2.0;
constexpr std::uint64_t color_steps = 5;
constexpr double sample_every_s = 60.0;

// How far gas spreads in the room, from the block toxic_gas of hazards.json.
RoomConditions room_from(const std::string *hazards) {
    RoomConditions room;
    if (hazards == nullptr) {
        return room;
    }
    const std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)> document(
        yyjson_read(hazards->data(), hazards->size(), 0), &yyjson_doc_free);
    yyjson_val *list = yyjson_obj_get(yyjson_doc_get_root(document.get()), "hazards");
    yyjson_arr_iter items = yyjson_arr_iter_with(list);
    while (yyjson_val *item = yyjson_arr_iter_next(&items)) {
        if (!yyjson_equals_str(yyjson_obj_get(item, "id"), "toxic_gas")) {
            continue;
        }
        yyjson_val *limits = yyjson_obj_get(item, "thresholds");
        const auto read = [&](const char *key, double &into) {
            const double value =
                yyjson_get_num(yyjson_obj_get(yyjson_obj_get(limits, key), "value"));
            into = value > 0.0 ? value : into;
        };
        read("breathing_volume", room.breathing_volume_m3);
        read("clearing_time_open_bench", room.clearing_time_s);
    }
    return room;
}

} // namespace

// ---- Session and time ---------------------------------------------------------------------

std::string Lab::load_data(std::span<const DataFile> files) {
    LoadedData loaded = load_database(files);
    if (loaded.database == nullptr) {
        return describe(loaded.errors);
    }
    items_.clear();
    bottles_.clear();
    waste_.reset();
    processes_.reset();
    events_.clear();
    log_.clear();
    database_ = std::move(loaded.database);
    data_warnings_ = describe(loaded.warnings);
    files_.assign(files.begin(), files.end());

    room_ = room_from(file("hazards.json"));
    fuming_.clear();
    // Both make a white mist in moist air.
    for (const char *id : {"HCl(g)", "NH3(g)"}) {
        if (const auto gas = database_->find_substance(id)) {
            fuming_.push_back({*gas, {1.0, 1.0, 1.0, 1.0}});
        }
    }
    reagent_colors_.clear();
    const auto beaker = std::ranges::find_if(
        database_->apparatus(), [](const Apparatus &one) { return one.inner_profile.has_value(); });
    for (const Reagent &reagent : database_->reagents()) {
        Color color{1.0, 1.0, 1.0, 0.0};
        if (beaker != database_->apparatus().end()) {
            Container sample(*database_, *beaker, reference_temperature_K);
            Contents bench(*database_);
            const ReagentBottle bottle(*database_, reagent, reference_temperature_K);
            chemlab::add_reagent(bottle, {sample, bench}, 1.0);
            const Appearance look = appearance_of(sample);
            color = look.liquid_count > 0 ? look.liquids[0].color : look.solid.color;
        }
        reagent_colors_.push_back(color);
    }
    if (std::string wrong = load_teaching(); !wrong.empty()) {
        database_.reset();
        return wrong;
    }
    return "";
}

ActionResult Lab::start_session(const SessionOptions &options) {
    if (database_ == nullptr) {
        return {false, "The data has not been loaded.", {}};
    }
    if (!(options.ambient_C >= 5.0 && options.ambient_C <= 45.0)) {
        return {false, "The room must be between 5 and 45 °C.", {}};
    }
    if (!(options.pressure_kPa >= 60.0 && options.pressure_kPa <= 110.0)) {
        return {false, "The air pressure must be between 60 and 110 kPa.", {}};
    }
    if (!options.guided.empty() && !knows_guided(options.guided)) {
        return {false, "There is no such Guided Experiment.", {}};
    }
    items_.clear();
    bottles_.clear();
    events_.clear();
    log_.clear();
    student_.reset();
    options_ = options;
    random_ = LabRandom(options.seed);
    last_id_ = 0;
    ended_ = false;
    time_scale_ = 1;
    waiting_s_ = 0.0;
    steps_ = 0;
    RoomConditions room = room_;
    room.temperature_K = zero_celsius_K + options.ambient_C;
    room.pressure_kPa = options.pressure_kPa;
    processes_ = std::make_unique<Processes>(*database_, room);
    waste_ = std::make_unique<Contents>(*database_, room.temperature_K);

    Record strengths;
    bottles_.reserve(database_->reagents().size());
    for (const Reagent &reagent : database_->reagents()) {
        const double spread = reagent.concentration_spread;
        const double strength = spread > 0.0 ? 1.0 + random_.uniform(-spread, spread) : 1.0;
        bottles_.emplace_back(*database_, reagent, room.temperature_K, strength);
        if (spread > 0.0) {
            strengths.set(reagent.id, strength);
        }
    }
    Record entry;
    entry.set("version", version())
        .set("seed", std::to_string(options.seed)) // as text: a double would round it
        .set("guided", options.guided)
        .set("ambient_C", options.ambient_C)
        .set("pressure_kPa", options.pressure_kPa)
        .set("true_strength", strengths);
    write("session", entry);
    return {};
}

// Simulated time that a slow frame may leave for the next ones.
constexpr double longest_backlog_s = 5.0;

void Lab::advance(double real_seconds, double budget_ms) {
    if (!is_running() || !std::isfinite(real_seconds) || real_seconds <= 0.0) {
        return;
    }
    waiting_s_ += real_seconds * time_scale_;
    // Many short frames must add up to as many steps as a few long ones.
    constexpr double rounding = 1e-6;
    const int scale = time_scale_;
    using Clock = std::chrono::steady_clock;
    const bool is_limited = std::isfinite(budget_ms);
    const Clock::time_point begun = is_limited ? Clock::now() : Clock::time_point{};
    double spent_ms = 0.0, slowest_ms = 0.0;
    while (is_running() && waiting_s_ >= step_s * (1.0 - rounding)) {
        waiting_s_ = std::max(waiting_s_ - step_s, 0.0);
        step();
        if (time_scale_ != scale) { // a Hazard has ended the fast-forward
            waiting_s_ = 0.0;
        }
        if (is_limited) {
            const double now_ms =
                std::chrono::duration<double, std::milli>(Clock::now() - begun).count();
            slowest_ms = std::max(slowest_ms, now_ms - spent_ms);
            spent_ms = now_ms;
            if (spent_ms + slowest_ms > budget_ms) { // another one like it would not fit
                // On a computer that never catches up, time runs less fast than asked for.
                waiting_s_ = std::min(waiting_s_, longest_backlog_s);
                break;
            }
        }
    }
    for (const auto &item : items_) {
        if (item->needs_look) {
            look_at(*item);
        }
    }
}

ActionResult Lab::set_time_scale(int factor) {
    return act("set_time_scale", Record().set("factor", factor), [&]() -> ActionResult {
        if (factor != 1 && factor != 10 && factor != 60) {
            throw Refused{"Time can run at 1, 10 or 60 times its true speed."};
        }
        if (factor != time_scale_) {
            time_scale_ = factor;
            raise("time_scale_changed", 0,
                  factor == 1 ? "Time runs at its true speed."
                              : "Time runs " + std::to_string(factor) + " times faster.",
                  Record().set("factor", factor));
        }
        return {};
    });
}

double Lab::clock() const { return static_cast<double>(steps_) * step_s; }

List Lab::take_events() { return std::exchange(events_, {}); }

// ---- What others build on -----------------------------------------------------------------

void Lab::attach(LabObserver &observer) {
    if (std::ranges::find(observers_, &observer) == observers_.end()) {
        observers_.push_back(&observer);
    }
}

void Lab::detach(LabObserver &observer) { std::erase(observers_, &observer); }

const std::string *Lab::file(std::string_view name) const {
    const auto found = std::ranges::find(files_, name, &DataFile::name);
    return found != files_.end() ? &found->text : nullptr;
}

const LabItem *Lab::find(int id) const {
    const auto found =
        std::ranges::lower_bound(items_, id, {}, [](const auto &item) { return item->id; });
    return found != items_.end() && (*found)->id == id ? found->get() : nullptr;
}

void Lab::write(const char *entry, const Record &values) {
    Record line;
    line.set("time", clock()).set("entry", entry).add(values);
    log_.append(line);
    for (std::size_t i = 0; i < observers_.size(); ++i) { // one may detach itself
        observers_[i]->on_entry(line);
    }
}

void Lab::raise(std::string_view type, int apparatus, std::string_view text,
                const Record &extra) {
    Record event;
    event.set("type", std::string(type))
        .set("time", clock())
        .set("apparatus", apparatus)
        .set("text", std::string(text))
        .add(extra);
    events_.push_back(event);
    write("event", event);
}

void Lab::break_apparatus(int id, std::string_view cause) {
    if (LabItem *item = const_cast<LabItem *>(find(id)); item != nullptr && !item->broken) {
        shatter(*item, cause);
    }
}

void Lab::end_session(std::string_view text) {
    if (!is_running()) {
        return;
    }
    ended_ = true;
    raise("session_ended", 0, text);
}

ActionResult Lab::write_note(std::string_view text) {
    return act("write_note", Record().set("text", std::string(text)),
               []() -> ActionResult { return {}; });
}

ActionResult Lab::record_reading(std::string_view label, double value, std::string_view unit,
                                 std::string_view written) {
    Record values;
    values.set("label", std::string(label)).set("value", value).set("unit", std::string(unit));
    double said = 0.0;
    const char *end = written.data() + written.size();
    if (const auto read = std::from_chars(written.data(), end, said);
        !written.empty() && read.ec == std::errc{} && read.ptr == end &&
        std::abs(said - value) <= 1e-9 * std::max(1.0, std::abs(value))) {
        values.set("written", std::string(written));
    }
    return act("record_reading", values, [&]() -> ActionResult {
        if (!std::isfinite(value)) {
            throw Refused{"Write down a number."};
        }
        // What was really on the bench at that moment, for grading.
        for (const auto &item : items_) {
            item->needs_sample =
                item->needs_sample || (item->container != nullptr && !item->container->at_rest());
        }
        return {};
    });
}

// ---- A step of time -----------------------------------------------------------------------

void Lab::step() {
    processes_->advance(step_s);
    ++steps_;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        LabItem &item = *items_[i];
        if (item.instrument != nullptr) {
            item.instrument->step(step_s, signal_for(item), random_);
        }
        if (item.heat != nullptr && item.heat->is_active()) {
            item.needs_look = true;
        }
        if (item.container != nullptr) {
            follow(item);
        }
    }
    for (std::size_t i = 0; i < observers_.size(); ++i) {
        observers_[i]->on_step(step_s);
    }
}

void Lab::spell(LabItem::Spell &spell, bool active, int id, const char *type, const char *text) {
    if (active) {
        spell.quiet_s = 0.0;
        if (!spell.on) {
            spell.on = true;
            raise(type, id, text);
        }
    } else if (spell.on && (spell.quiet_s += step_s) >= quiet_after_s) {
        spell.on = false;
    }
}

// Turns what goes on in a Container into events and samples.
void Lab::follow(LabItem &item) {
    const ActiveContainer &active = *item.container;
    const ProcessState &now = active.state();
    const bool rests = active.at_rest();
    item.needs_look = item.needs_look || !rests;
    const auto going = [&](bool is) { return is && !rests; };

    const bool metal = now.metal_reacting_mol_per_s > reacting_mol_per_s;
    const bool heat = std::abs(now.reaction_heating_K_per_s) > warming_K_per_s &&
                      now.solid_dissolving_mol_per_s < forming_mol_per_s;
    spell(item.reaction, going(metal || heat), item.id, "reaction_started",
          metal ? "A Reaction has started: the metal is being used up."
                : "A Reaction has started: the temperature is changing.");
    spell(item.solid, going(now.solid_forming_mol_per_s > forming_mol_per_s), item.id,
          "solid_formed", "A solid is forming.");
    spell(item.gas, going(now.bubbling_mol_per_s > bubbling_mol_per_s), item.id, "gas_released",
          "Gas is bubbling off.");
    spell(item.boiling, going(now.boiling_mol_per_s > boiling_mol_per_s), item.id, "boiling",
          "The liquid is boiling.");

    if (now.burning != item.burned) {
        const bool lit = item.burned == nullptr;
        item.burned = now.burning;
        if (lit) {
            raise("ignited", item.id, "It has caught fire.", Record().set("flash", false));
        } else if (now.burning == nullptr) {
            raise("flame_out", item.id, "The flame has gone out.");
        }
    }
    item.overflow_quiet_s += step_s;
    if (const double more_mL = now.overflow_mL - item.overflow_told_mL;
        more_mL > seen_overflow_mL && item.overflow_quiet_s >= color_every_s) {
        item.overflow_told_mL = now.overflow_mL;
        item.overflow_quiet_s = 0.0;
        raise("overflow", item.id, "It has run over onto the bench.",
              Record().set("volume_mL", more_mL));
    }
    if (steps_ % color_steps == 0 && !rests) {
        follow_color(item);
    }
    if (item.needs_sample || (!rests && clock() - item.sampled_s >= sample_every_s)) {
        sample(item);
    }
}

void Lab::follow_color(LabItem &item) {
    item.color_quiet_s += step_s * static_cast<double>(color_steps);
    const Appearance look = appearance_of(item.container->container());
    const LiquidLook *liquid = nullptr;
    for (std::size_t i = 0; i < look.liquid_count; ++i) {
        if (liquid == nullptr || look.liquids[i].volume_mL > liquid->volume_mL) {
            liquid = &look.liquids[i];
        }
    }
    if (liquid == nullptr || liquid->volume_mL < 0.5) {
        item.has_color = false;
        return;
    }
    const Color passes{1.0 - liquid->color.a * (1.0 - liquid->color.r),
                       1.0 - liquid->color.a * (1.0 - liquid->color.g),
                       1.0 - liquid->color.a * (1.0 - liquid->color.b), 1.0};
    if (!item.has_color) {
        item.has_color = true;
        item.told_color = passes;
        return;
    }
    const double change = std::max({std::abs(passes.r - item.told_color.r),
                                    std::abs(passes.g - item.told_color.g),
                                    std::abs(passes.b - item.told_color.b)});
    if (change > seen_color && item.color_quiet_s >= color_every_s) {
        item.color_quiet_s = 0.0;
        item.told_color = passes;
        raise("color_changed", item.id, "The color has changed.",
              Record().set("color", liquid->color));
    }
}

void Lab::sample(LabItem &item) {
    item.needs_sample = false;
    item.sampled_s = clock();
    const ActiveContainer &active = *item.container;
    const Contents &contents = active.container().contents;
    Record amounts;
    const std::size_t count = database_->substances().size();
    for (std::size_t i = 0; i < count; ++i) {
        const auto substance = static_cast<SubstanceIndex>(i);
        // Less than this is rounding, or what water alone contains.
        if (const double mol = contents.amount(substance); mol > 1e-10) {
            amounts.set(database_->substance(substance).id, mol);
        }
    }
    Record entry;
    entry.set("apparatus", item.id)
        .set("kind", item.apparatus->id)
        .set("temperature_C", contents.temperature_K() - zero_celsius_K)
        .set("volume_mL", active.container().level_mL())
        .set("mass_g", active.weighable_mass_g());
    if (active.speciation().known()) {
        entry.set("pH", active.speciation().pH());
    }
    entry.set("mol", amounts);
    write("sample", entry);
}

// ---- Instruments --------------------------------------------------------------------------

double Lab::load_g(const LabItem &item) const {
    if (item.container == nullptr) {
        return item.apparatus->mass_g;
    }
    double mass = item.container->weighable_mass_g();
    if (const LabItem *paper = find(item.paper)) {
        mass += paper->container->weighable_mass_g();
    }
    return mass;
}

Instrument::Signal Lab::signal_for(const LabItem &item) const {
    const InstrumentData &data = *item.apparatus->instrument;
    const RoomConditions &room = processes_->room().conditions();
    Instrument::Signal signal;
    signal.time_constant_s = data.response_time_s;
    signal.room_K = room.temperature_K;
    if (item.broken) {
        return signal;
    }
    if (data.measures == "mass") {
        double load = 0.0;
        for (const auto &other : items_) {
            if (other->support == item.id) {
                load += load_g(*other);
                if (other->container != nullptr) {
                    load += data.warm_object_error_per_K *
                            (other->container->container().wall_temperature_K -
                             room.temperature_K);
                }
            }
        }
        signal.value = load;
        return signal;
    }
    if (data.measures == "pressure") {
        signal.value = room.pressure_kPa;
        return signal;
    }
    const LabItem *in = find(item.probe_in);
    const bool is_wet = in != nullptr &&
                        in->container->container().contents.liquid_volume_mL() > 0.0 &&
                        in->container->container().surface_height_m() * 1000.0 >=
                            data.min_depth_mm;
    if (data.measures == "pH") {
        if (is_wet && in->container->speciation().known()) {
            signal.value = in->container->speciation().pH();
        }
        return signal;
    }
    signal.value = (in != nullptr ? in->container->container().contents.temperature_K()
                                  : room.temperature_K) -
                   zero_celsius_K;
    if (!is_wet) {
        signal.time_constant_s = data.response_time_in_air_s;
    }
    return signal;
}

} // namespace chemlab
