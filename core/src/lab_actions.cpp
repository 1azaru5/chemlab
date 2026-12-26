#include "lab_internal.h"

#include <algorithm>
#include <cmath>

// What the student can do.

namespace chemlab {

using detail::is_shape;
using detail::the;

namespace {

// Wider necks than this take no stopper: our choice, between the neck of a bottle and a beaker.
constexpr double widest_stopper_m = 0.020;
// How deep the mouth of a collection tube lies in the trough, and what must stay below it.
constexpr double immersion_m = 0.03;
constexpr double below_mouth_m = 0.01;
constexpr double least_trough_m = 0.02;

std::string in_words(double number) {
    std::string text = to_json(Record().set("n", std::round(number * 100.0) / 100.0));
    return text.substr(5, text.size() - 6);
}

bool is_delivery(const LabItem &item) {
    return is_shape(item, "burette") || is_shape(item, "pipette");
}

} // namespace

// ---- Looking things up --------------------------------------------------------------------

LabItem &Lab::need(int id) {
    LabItem *item = const_cast<LabItem *>(find(id));
    if (item == nullptr) {
        throw Refused{"That is not in the lab."};
    }
    if (item->broken) {
        throw Refused{"It is broken. Clean up the pieces and take a new one."};
    }
    return *item;
}

LabItem &Lab::need_container(int id) {
    LabItem &item = need(id);
    if (item.container == nullptr) {
        throw Refused{"Nothing can be put into " + the(item) + "."};
    }
    if (item.container->is_inverted()) {
        throw Refused{"It is upside down in the trough. Take it out first."};
    }
    return item;
}

LabItem &Lab::receiver(int id, bool is_liquid) {
    LabItem *item = &need_container(id);
    if (is_shape(*item, "funnel")) {
        const int next = item->paper != 0 ? item->paper : item->drains_into;
        if (item->drains_into == 0 && is_liquid) {
            throw Refused{"Put something under the funnel first."};
        }
        if (next == 0) {
            throw Refused{"Fit a filter paper into the funnel first."};
        }
        item = &need_container(next);
    } else if (is_shape(*item, "filter_paper") && is_liquid) {
        if (item->funnel == 0) {
            throw Refused{"Fit the filter paper into a funnel first."};
        }
        if (need(item->funnel).drains_into == 0) {
            throw Refused{"Put something under the funnel first."};
        }
    }
    return *item;
}

Destination Lab::into(LabItem &item) {
    return {item.container->touch(), processes_->bench()};
}

void Lab::touched(LabItem &item) {
    item.needs_look = true;
    item.needs_sample = item.container != nullptr;
}

ActionResult Lab::moved(const Move &move, const char *field, LabItem *to) {
    if (!move.ok()) {
        throw Refused{explain(move.refusal)};
    }
    ActionResult result;
    result.fields.set(field, move.moved);
    if (move.overflow_mL > 0.0) {
        result.fields.set("overflow_mL", move.overflow_mL);
        raise("overflow", to != nullptr ? to->id : 0, "It has run over onto the bench.",
              Record().set("volume_mL", move.overflow_mL));
    }
    if (to != nullptr) {
        touched(*to);
        check_thermal_shock(*to);
    }
    return result;
}

// Only sudden contact cracks glass. Heating it on a flame or plate is slow enough.
void Lab::check_thermal_shock(LabItem &item) {
    const auto &limit = item.apparatus->max_thermal_shock_K;
    if (item.container == nullptr || item.broken || !limit) {
        return;
    }
    const Container &container = item.container->container();
    double difference = 0.0;
    if (container.contents.liquid_volume_mL() > 0.0) {
        difference = container.contents.temperature_K() - container.wall_temperature_K;
    }
    if (std::abs(difference) > *limit) {
        shatter(item, "thermal_shock");
    }
}

// ---- Taking apart -------------------------------------------------------------------------

// Everything but the gas.
void Lab::empty(LabItem &item, Contents &sink) {
    item.container->set_stopper(false);
    Container &container = item.container->touch();
    Contents &contents = container.contents;
    const SlotRange gas = database_->slots(Phase::gas);
    const double before_J = contents.enthalpy_J();
    const double sink_J = sink.enthalpy_J();
    const auto from = contents.amounts();
    const auto to = sink.amounts();
    for (std::size_t i = 0; i < from.size(); ++i) {
        if (i < gas.first || i >= gas.first + gas.count) {
            to[i] += from[i];
            from[i] = 0.0;
        }
    }
    for (std::size_t i = 0; i < contents.surfaces_m2().size(); ++i) {
        sink.surfaces_m2()[i] += contents.surfaces_m2()[i];
        contents.surfaces_m2()[i] = 0.0;
    }
    sink.set_enthalpy_J(sink_J + before_J - contents.enthalpy_J());
    container.dry_wall();
}

// Undoes everything that joins it to other Apparatus.
void Lab::disconnect(LabItem &item) {
    if (item.gas_into != 0 && item.container != nullptr) {
        processes_->disconnect_gas(*item.container);
        item.container->set_stopper(false);
    }
    if (item.container != nullptr) {
        processes_->set_flow(*item.container, nullptr, 0.0);
        processes_->filter_into(*item.container, nullptr);
        if (item.container->is_inverted()) {
            processes_->invert(*item.container, nullptr);
        }
    }
    const int paper = item.paper;
    for (const auto &other : items_) {
        if (other->flows_into == item.id) {
            processes_->set_flow(*other->container, nullptr, 0.0);
            other->flows_into = 0;
            touched(*other);
        }
        if (other->gas_into == item.id) {
            processes_->disconnect_gas(*other->container);
            other->container->set_stopper(false);
            other->gas_into = 0;
            touched(*other);
        }
        if (other->support == item.id) {
            other->support = 0;
            if (other->container != nullptr && other->container->is_inverted()) {
                processes_->invert(*other->container, nullptr);
            }
            touched(*other);
        }
        if (other->probe_in == item.id) {
            other->probe_in = 0;
        }
        if (other->paper == item.id) {
            other->paper = 0;
        }
        if (other->funnel == item.id) {
            other->funnel = 0;
        }
        if (other->drains_into == item.id) {
            other->drains_into = 0;
            link_drain(*other);
        }
    }
    item.support = item.probe_in = item.paper = item.funnel = 0;
    item.drains_into = item.flows_into = item.gas_into = 0;
    if (LabItem *loose = const_cast<LabItem *>(find(paper))) {
        processes_->filter_into(*loose->container, nullptr);
    }
    update_heating();
}

void Lab::shatter(LabItem &item, std::string_view cause) {
    disconnect(item);
    bool held_something = false;
    if (item.container != nullptr) {
        const Contents &contents = item.container->container().contents;
        held_something = contents.liquid_volume_mL() > 0.1 ||
                         contents.mass_g(Phase::settled) + contents.mass_g(Phase::suspended) > 0.01;
        empty(item, processes_->bench());
    }
    if (item.heat != nullptr) {
        item.heat->set(false, 0.0);
        item.on = false;
    }
    item.broken = true;
    touched(item);
    raise("broke", item.id,
          cause == "thermal_shock" ? "The glass cracked: hot and cold met too suddenly."
          : held_something ? "It broke, and what was in it has run out."
                           : "It broke.",
          Record().set("cause", std::string(cause)));
}

// ---- Apparatus and Contents ---------------------------------------------------------------

int Lab::place(std::string_view apparatus) {
    int id = 0;
    act("place", Record().set("apparatus", std::string(apparatus)), [&]() -> ActionResult {
        const Apparatus *found = database_->find_apparatus(apparatus);
        if (found == nullptr) {
            throw Refused{"There is no such Apparatus in this lab."};
        }
        auto item = std::make_unique<LabItem>();
        item->id = id = ++last_id_;
        item->apparatus = found;
        if (found->inner_profile) {
            item->container = &processes_->add(*found);
        } else if (found->heat) {
            item->heat = &processes_->add_heat_source(*found);
        } else if (found->instrument) {
            item->instrument = std::make_unique<Instrument>(*found->instrument, random_);
        }
        items_.push_back(std::move(item));
        ActionResult result;
        result.fields.set("id", id);
        return result;
    });
    return id;
}

ActionResult Lab::remove(int id) {
    return act("remove", Record().set("id", id), [&]() -> ActionResult {
        LabItem *item = const_cast<LabItem *>(find(id));
        if (item == nullptr) {
            throw Refused{"That is not in the lab."};
        }
        disconnect(*item);
        if (item->container != nullptr) {
            empty(*item, *waste_);
            processes_->remove(*item->container);
        }
        if (item->heat != nullptr) {
            processes_->remove(*item->heat);
        }
        std::erase_if(items_, [&](const auto &other) { return other->id == id; });
        return {};
    });
}

ActionResult Lab::set_position(int id, Position position, bool in_fume_hood) {
    Record values;
    values.set("id", id).set("position", position).set("in_fume_hood", in_fume_hood);
    return act("set_position", values, [&]() -> ActionResult {
        LabItem *item = const_cast<LabItem *>(find(id));
        if (item == nullptr) {
            throw Refused{"That is not in the lab."};
        }
        if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
            !std::isfinite(position.z)) {
            throw Refused{"That is not a place in the lab."};
        }
        const auto put = [&](LabItem &one) {
            one.position = position;
            one.in_fume_hood = in_fume_hood;
            one.needs_look = true;
            if (one.container != nullptr) {
                one.container->set_position(position, in_fume_hood);
            }
        };
        put(*item);
        if (item->paper != 0) {
            put(*const_cast<LabItem *>(find(item->paper)));
        }
        return {};
    });
}

ActionResult Lab::add_reagent(int container, std::string_view reagent, double quantity) {
    Record values;
    values.set("container", container)
        .set("reagent", std::string(reagent))
        .set("quantity", quantity);
    return act("add_reagent", values, [&]() -> ActionResult {
        const auto bottle = std::ranges::find_if(
            bottles_, [&](const ReagentBottle &one) { return one.reagent().id == reagent; });
        if (bottle == bottles_.end()) {
            throw Refused{"There is no such Reagent on the shelf."};
        }
        const bool solid = bottle->reagent().measured_by_mass();
        LabItem &to = receiver(container, !solid);
        if (is_shape(to, "pipette")) {
            throw Refused{"A pipette is filled by drawing up liquid."};
        }
        if (solid && is_shape(to, "burette")) {
            throw Refused{"A solid would block the burette."};
        }
        return moved(chemlab::add_reagent(*bottle, into(to), quantity), "added", &to);
    });
}

ActionResult Lab::pour(int from, int to, double volume_mL) {
    Record values;
    values.set("from", from).set("to", to).set("volume_mL", volume_mL);
    return act("pour", values, [&]() -> ActionResult {
        LabItem &source = need_container(from);
        if (is_shape(source, "pipette")) {
            throw Refused{"Let the pipette run out instead of pouring from it."};
        }
        if (is_shape(source, "filter_paper") || is_shape(source, "funnel")) {
            throw Refused{"The liquid runs through by itself. Use the spatula for the solid."};
        }
        if (to == 0) {
            const Move move = chemlab::pour(source.container->touch(), *waste_, volume_mL);
            touched(source);
            return moved(move, "poured_mL", nullptr);
        }
        LabItem &target = receiver(to, true);
        if (is_shape(target, "pipette")) {
            throw Refused{"A pipette is filled by drawing up liquid."};
        }
        const Move move =
            chemlab::pour(source.container->touch(), into(target), volume_mL);
        touched(source);
        return moved(move, "poured_mL", &target);
    });
}

ActionResult Lab::transfer_solid(int from, int to, double mass_g) {
    Record values;
    values.set("from", from).set("to", to).set("mass_g", mass_g);
    return act("transfer_solid", values, [&]() -> ActionResult {
        LabItem &source = need_container(from);
        if (is_delivery(source)) {
            throw Refused{"The spatula does not fit into it."};
        }
        if (to == 0) {
            const Move move =
                chemlab::transfer_solid(source.container->touch(), *waste_, mass_g);
            touched(source);
            return moved(move, "moved_g", nullptr);
        }
        LabItem &target = receiver(to, false);
        if (is_delivery(target)) {
            throw Refused{"A solid would block " + the(target) + "."};
        }
        const Move move =
            chemlab::transfer_solid(source.container->touch(), into(target), mass_g);
        touched(source);
        return moved(move, "moved_g", &target);
    });
}

ActionResult Lab::stir(int container, double intensity) {
    Record values;
    values.set("container", container).set("intensity", intensity);
    return act("stir", values, [&]() -> ActionResult {
        LabItem &item = need_container(container);
        if (!(intensity >= 0.0 && intensity <= 1.0)) {
            throw Refused{"Choose a stirring speed between 0 and 1."};
        }
        if (is_delivery(item) || is_shape(item, "filter_paper") || is_shape(item, "funnel")) {
            throw Refused{"There is no room to stir in " + the(item) + "."};
        }
        item.container->set_stirring(intensity);
        touched(item);
        return {};
    });
}

ActionResult Lab::set_stopper(int container, bool closed) {
    Record values;
    values.set("container", container).set("closed", closed);
    return act("set_stopper", values, [&]() -> ActionResult {
        LabItem &item = need_container(container);
        const InnerProfile &profile = item.container->container().profile();
        if (closed && (is_delivery(item) || is_shape(item, "filter_paper") ||
                       is_shape(item, "funnel") ||
                       profile.radius_at_m(profile.height_m()) > widest_stopper_m)) {
            throw Refused{"No stopper fits " + the(item) + "."};
        }
        if (closed) {
            for (const auto &other : items_) {
                if (other->probe_in == item.id) {
                    throw Refused{"Take the " + other->apparatus->name + " out first."};
                }
                if (other->flows_into == item.id || other->drains_into == item.id) {
                    throw Refused{"Take the " + other->apparatus->name +
                                  " away or close it first."};
                }
            }
        }
        if (!closed && item.gas_into != 0) { // the delivery tube goes through the stopper
            processes_->disconnect_gas(*item.container);
            item.gas_into = 0;
        }
        item.container->set_stopper(closed);
        touched(item);
        return {};
    });
}

ActionResult Lab::set_flow(int burette, int to, double mL_per_s) {
    Record values;
    values.set("burette", burette).set("to", to).set("mL_per_s", mL_per_s);
    return act("set_flow", values, [&]() -> ActionResult {
        LabItem &from = need_container(burette);
        if (!is_shape(from, "burette")) {
            throw Refused{"Only a burette has a stopcock."};
        }
        if (!(mL_per_s >= 0.0) || !std::isfinite(mL_per_s)) {
            throw Refused{"The flow cannot be below zero."};
        }
        ActionResult result;
        if (LabItem *before = const_cast<LabItem *>(find(from.flows_into))) {
            touched(*before);
        }
        touched(from);
        if (mL_per_s == 0.0) {
            processes_->set_flow(*from.container, nullptr, 0.0);
            from.flows_into = 0;
        } else {
            if (to == 0) {
                throw Refused{"Put a Container under the burette first."};
            }
            LabItem &target = receiver(to, true);
            if (&target == &from) {
                throw Refused{explain(Refusal::same_container)};
            }
            if (target.container->container().stoppered) {
                throw Refused{explain(Refusal::stoppered)};
            }
            // As fast as the open stopcock lets it, at most.
            if (from.apparatus->full_flow_mL_per_s > 0.0) {
                mL_per_s = std::min(mL_per_s, from.apparatus->full_flow_mL_per_s);
            }
            processes_->set_flow(*from.container, target.container, mL_per_s);
            from.flows_into = target.id;
            touched(target);
        }
        result.fields.set("flow_mL_per_s", mL_per_s);
        return result;
    });
}

ActionResult Lab::release_drop(int burette, int to) {
    Record values;
    values.set("burette", burette).set("to", to);
    return act("release_drop", values, [&]() -> ActionResult {
        LabItem &from = need_container(burette);
        if (!is_shape(from, "burette")) {
            throw Refused{"Only a burette has a stopcock."};
        }
        const double drop = from.apparatus->drop_mL > 0.0 ? from.apparatus->drop_mL : drop_mL;
        LabItem *target = to != 0 ? &receiver(to, true) : nullptr;
        Container &source = from.container->touch();
        const Move move = target != nullptr ? drain(source, into(*target), drop)
                                            : drain(source, *waste_, drop);
        touched(from);
        return moved(move, "released_mL", target);
    });
}

ActionResult Lab::draw_up(int pipette, int from, double volume_mL) {
    Record values;
    values.set("pipette", pipette).set("from", from).set("volume_mL", volume_mL);
    return act("draw_up", values, [&]() -> ActionResult {
        LabItem &to = need_container(pipette);
        if (!is_shape(to, "pipette")) {
            throw Refused{"Only a pipette can draw up liquid."};
        }
        LabItem &source = need_container(from);
        if (is_delivery(source) || is_shape(source, "filter_paper") ||
            is_shape(source, "funnel")) {
            throw Refused{"The pipette does not reach into " + the(source) + "."};
        }
        if (!(volume_mL > 0.0)) {
            throw Refused{explain(Refusal::bad_amount)};
        }
        const Container &filled = to.container->container();
        const double room_mL = filled.profile().brim_mL() - filled.level_mL();
        if (room_mL <= 1e-6) {
            throw Refused{"The pipette is full."};
        }
        const Move move =
            drain(source.container->touch(), into(to), std::min(volume_mL, room_mL));
        touched(source);
        return moved(move, "drawn_mL", &to);
    });
}

ActionResult Lab::dispense(int pipette, int to, double volume_mL) {
    Record values;
    values.set("pipette", pipette).set("to", to).set("volume_mL", volume_mL);
    return act("dispense", values, [&]() -> ActionResult {
        LabItem &from = need_container(pipette);
        if (!is_shape(from, "pipette")) {
            throw Refused{"That is not a pipette."};
        }
        LabItem *target = to != 0 ? &receiver(to, true) : nullptr;
        Container &source = from.container->touch();
        const Move move = target != nullptr ? drain(source, into(*target), volume_mL)
                                            : drain(source, *waste_, volume_mL);
        touched(from);
        return moved(move, "dispensed_mL", target);
    });
}

// Lets the paper in a funnel run into what stands below.
void Lab::link_drain(LabItem &funnel) {
    if (const LabItem *paper = find(funnel.paper)) {
        const LabItem *below = find(funnel.drains_into);
        processes_->filter_into(*paper->container,
                                below != nullptr ? below->container : nullptr);
    }
}

ActionResult Lab::fit_filter_paper(int paper, int funnel) {
    Record values;
    values.set("paper", paper).set("funnel", funnel);
    return act("fit_filter_paper", values, [&]() -> ActionResult {
        LabItem &sheet = need(paper);
        if (!is_shape(sheet, "filter_paper")) {
            throw Refused{"That is not a filter paper."};
        }
        LabItem *into = nullptr;
        if (funnel != 0) {
            into = &need(funnel);
            if (!is_shape(*into, "funnel")) {
                throw Refused{"Filter paper goes into a funnel."};
            }
            if (into->paper != 0 && into->paper != paper) {
                throw Refused{"There is a filter paper in the funnel already."};
            }
        }
        if (LabItem *before = const_cast<LabItem *>(find(sheet.funnel))) {
            before->paper = 0;
        }
        processes_->filter_into(*sheet.container, nullptr);
        sheet.funnel = funnel;
        if (into != nullptr) {
            into->paper = paper;
            sheet.support = 0;
            sheet.position = into->position;
            sheet.in_fume_hood = into->in_fume_hood;
            sheet.container->set_position(into->position, into->in_fume_hood);
            link_drain(*into);
        }
        update_heating();
        touched(sheet);
        return {};
    });
}

ActionResult Lab::set_drain(int funnel, int below) {
    Record values;
    values.set("funnel", funnel).set("receiver", below);
    return act("set_drain", values, [&]() -> ActionResult {
        LabItem &item = need(funnel);
        if (!is_shape(item, "funnel")) {
            throw Refused{"Only a funnel drains into something."};
        }
        if (below != 0) {
            const LabItem &target = need_container(below);
            if (is_shape(target, "funnel") || is_shape(target, "filter_paper") ||
                is_shape(target, "pipette")) {
                throw Refused{"The funnel does not fit on " + the(target) + "."};
            }
            if (target.container->container().stoppered) {
                throw Refused{explain(Refusal::stoppered)};
            }
        }
        item.drains_into = below;
        link_drain(item);
        return {};
    });
}

ActionResult Lab::connect_gas(int from, int collector) {
    Record values;
    values.set("from", from).set("collector", collector);
    return act("connect_gas", values, [&]() -> ActionResult {
        LabItem &source = need_container(from);
        if (collector == 0) {
            if (source.gas_into == 0) {
                throw Refused{"There is no delivery tube on it."};
            }
            processes_->disconnect_gas(*source.container);
            source.container->set_stopper(false);
            source.gas_into = 0;
            touched(source);
            return {};
        }
        bool fits = false;
        std::string names;
        for (const Apparatus &tube : database_->apparatus()) {
            for (const std::string &id : tube.fits) {
                fits = fits || id == source.apparatus->id;
                if (const Apparatus *one = database_->find_apparatus(id)) {
                    names += (names.empty() ? "the " : " and the ") + one->name;
                }
            }
        }
        if (!fits) {
            throw Refused{"The delivery tube does not fit " + the(source) + ". It fits " +
                          names + "."};
        }
        LabItem &target = need(collector);
        if (target.container == nullptr || !target.container->is_inverted()) {
            throw Refused{"Fill a gas collection tube with water and turn it upside down in "
                          "the water trough first."};
        }
        for (const auto &other : items_) {
            if (other->probe_in == source.id) {
                throw Refused{"Take the " + other->apparatus->name + " out first."};
            }
        }
        processes_->connect_gas(*source.container, target.container);
        source.gas_into = collector;
        touched(source);
        touched(target);
        return {};
    });
}

ActionResult Lab::drop(int id, double impact_m_per_s) {
    Record values;
    values.set("id", id).set("impact_m_per_s", impact_m_per_s);
    return act("drop", values, [&]() -> ActionResult {
        LabItem &item = need(id);
        if (!(impact_m_per_s >= 0.0) || !std::isfinite(impact_m_per_s)) {
            throw Refused{"The speed cannot be below zero."};
        }
        const auto &limit = item.apparatus->breaks_above_m_per_s;
        const bool broke = limit && impact_m_per_s > *limit;
        if (broke) {
            shatter(item, "impact");
        }
        ActionResult result;
        result.fields.set("broke", broke);
        return result;
    });
}

// ---- Heat ---------------------------------------------------------------------------------

HeatSource *Lab::heating(const LabItem &item) const {
    const LabItem *funnel = item.support == 0 ? find(item.funnel) : nullptr;
    const LabItem *support = find(funnel != nullptr ? funnel->support : item.support);
    if (support == nullptr) {
        return nullptr;
    }
    if (is_shape(*support, "tripod")) {
        for (const auto &under : items_) {
            if (under->support == support->id && under->heat != nullptr) {
                return under->heat;
            }
        }
    }
    return support->heat;
}

void Lab::update_heating() {
    for (const auto &item : items_) {
        if (item->container == nullptr) {
            continue;
        }
        HeatSource *source = heating(*item);
        if (source != item->heated_by) {
            item->heated_by = source;
            item->container->place_on(source);
            item->needs_look = true;
        }
    }
}

ActionResult Lab::set_heat(int source, bool on, double level) {
    Record values;
    values.set("source", source).set("on", on).set("level", level);
    return act("set_heat", values, [&]() -> ActionResult {
        LabItem &item = need(source);
        if (item.heat == nullptr) {
            throw Refused{"That is not a burner, hot plate or oven."};
        }
        if (!(level >= 0.0 && level <= 1.0)) {
            throw Refused{"Choose a setting between 0 and 1."};
        }
        item.heat->set(on, level);
        item.on = on;
        item.level = level;
        touched(item);
        return {};
    });
}

ActionResult Lab::set_oven(int oven, double celsius) {
    Record values;
    values.set("oven", oven).set("celsius", celsius);
    return act("set_oven", values, [&]() -> ActionResult {
        LabItem &item = need(oven);
        if (item.heat == nullptr || !item.apparatus->heat->is_oven()) {
            throw Refused{"That is not an oven."};
        }
        const HeatOutput &heat = *item.apparatus->heat;
        const double low = heat.min_temperature_K - zero_celsius_K;
        const double high = heat.max_temperature_K - zero_celsius_K;
        if (!(celsius >= low && celsius <= high)) {
            throw Refused{"The oven can be set from " + in_words(low) + " to " + in_words(high) +
                          " °C."};
        }
        item.heat->set_oven(celsius + zero_celsius_K);
        item.heat->set(true, 1.0);
        item.on = true;
        item.level = 1.0;
        touched(item);
        return {};
    });
}

ActionResult Lab::place_on(int id, int support) {
    Record values;
    values.set("item", id).set("support", support);
    return act("place_on", values, [&]() -> ActionResult {
        LabItem &item = need(id);
        const bool is_tube = is_shape(item, "gas_tube");
        const HeatSource *hot = nullptr;
        if (support != 0) {
            const LabItem &below = need(support);
            for (const LabItem *next = &below; next != nullptr; next = find(next->support)) {
                if (next->id == id) {
                    throw Refused{"It cannot stand on itself."};
                }
            }
            if (is_shape(below, "balance")) {
                for (const auto &other : items_) {
                    if (other->support == support && other->id != id) {
                        throw Refused{"Take " + the(*other) + " off the balance first."};
                    }
                }
            } else if (is_shape(below, "trough")) {
                if (!is_tube) {
                    throw Refused{"Only a gas collection tube goes upside down into the trough."};
                }
                if (item.container->container().stoppered) {
                    throw Refused{explain(Refusal::stoppered)};
                }
                if (below.container->container().contents.liquid_volume_mL() <= 0.0 ||
                    below.container->container().surface_height_m() < least_trough_m) {
                    throw Refused{"Fill the trough with water first."};
                }
            } else if (below.heat != nullptr) {
                if (item.heat != nullptr) {
                    throw Refused{"Do not put one heat source on another."};
                }
                hot = below.heat;
            } else if (!is_shape(below, "tripod") && !is_shape(below, "burette_stand") &&
                       !is_shape(below, "test_tube_rack")) {
                throw Refused{"Nothing can stand on " + the(below) + "."};
            } else if (item.heat != nullptr && item.apparatus->heat->is_oven()) {
                throw Refused{"The oven is too large for that."};
            }
        }
        if (item.container != nullptr && item.container->is_inverted()) {
            processes_->invert(*item.container, nullptr);
        }
        if (LabItem *funnel = const_cast<LabItem *>(find(item.funnel))) {
            // It has been lifted out of the funnel.
            funnel->paper = 0;
            item.funnel = 0;
            processes_->filter_into(*item.container, nullptr);
        }
        item.support = support;
        if (support != 0) {
            if (LabItem &below = need(support); is_shape(below, "trough")) {
                const double depth = below.container->container().surface_height_m();
                processes_->invert(*item.container, below.container,
                                   std::min(immersion_m, depth - below_mouth_m));
                touched(below);
            }
        }
        update_heating();
        touched(item);
        // Cold glass on a very hot plate cracks at the first touch.
        const auto &limit = item.apparatus->max_thermal_shock_K;
        if (hot != nullptr && hot->apparatus().heat->is_plate() && item.container != nullptr &&
            limit && std::abs(hot->temperature_K() -
                              item.container->container().wall_temperature_K) > *limit) {
            shatter(item, "thermal_shock");
        }
        return {};
    });
}

ActionResult Lab::apply_flame(int target) {
    return act("apply_flame", Record().set("target", target), [&]() -> ActionResult {
        LabItem &item = need(target);
        ActionResult result;
        Ignition ignition = Ignition::nothing;
        if (item.container != nullptr) {
            ignition = item.container->apply_flame();
            touched(item);
        }
        const bool ignited = ignition != Ignition::nothing;
        result.fields.set("ignited", ignited);
        if (!ignited) {
            result.message = "Nothing catches fire.";
        } else if (ignition == Ignition::flash) {
            raise("ignited", item.id, "The gas burned with a pop.", Record().set("flash", true));
        } else {
            item.burned = item.container->state().burning;
            raise("ignited", item.id, "It has caught fire.", Record().set("flash", false));
        }
        return result;
    });
}

// ---- Instruments --------------------------------------------------------------------------

ActionResult Lab::insert_probe(int instrument, int container) {
    Record values;
    values.set("instrument", instrument).set("container", container);
    return act("insert_probe", values, [&]() -> ActionResult {
        LabItem &item = need(instrument);
        if (item.instrument == nullptr || (item.apparatus->instrument->measures != "pH" &&
                                           item.apparatus->instrument->measures != "temperature")) {
            throw Refused{"Only a thermometer or a pH meter has a probe."};
        }
        if (container != 0) {
            const LabItem &into = need_container(container);
            if (is_delivery(into) || is_shape(into, "filter_paper") || is_shape(into, "funnel")) {
                throw Refused{"The probe does not fit into " + the(into) + "."};
            }
            if (into.container->container().stoppered) {
                throw Refused{explain(Refusal::stoppered)};
            }
        }
        item.probe_in = container;
        return {};
    });
}

ActionResult Lab::tare(int balance) {
    return act("tare", Record().set("balance", balance), [&]() -> ActionResult {
        LabItem &item = need(balance);
        if (item.instrument == nullptr || item.apparatus->instrument->measures != "mass") {
            throw Refused{"That is not a balance."};
        }
        if (std::string why = item.instrument->tare(); !why.empty()) {
            throw Refused{std::move(why)};
        }
        return {};
    });
}

ActionResult Lab::calibrate(int ph_meter, double buffer_pH) {
    Record values;
    values.set("ph_meter", ph_meter).set("buffer_pH", buffer_pH);
    return act("calibrate", values, [&]() -> ActionResult {
        LabItem &item = need(ph_meter);
        if (item.instrument == nullptr || item.apparatus->instrument->measures != "pH") {
            throw Refused{"That is not a pH meter."};
        }
        const InstrumentData &data = *item.apparatus->instrument;
        if (!(buffer_pH >= data.min && buffer_pH <= data.max)) {
            throw Refused{"Give the pH that is written on the buffer, between " +
                          in_words(data.min) + " and " + in_words(data.max) + "."};
        }
        if (std::string why = why_unreadable(item); item.probe_in != 0 && !why.empty()) {
            throw Refused{std::move(why)};
        }
        if (std::string why = item.instrument->calibrate(buffer_pH, random_); !why.empty()) {
            throw Refused{std::move(why)};
        }
        ActionResult result;
        result.fields.set("points", static_cast<int>(item.instrument->calibration_points()));
        return result;
    });
}

std::string Lab::why_unreadable(const LabItem &item) const {
    const InstrumentData &data = *item.apparatus->instrument;
    const std::string shown = item.instrument->reading().text;
    if (shown == "Overload") {
        return "There is too much on the balance.";
    }
    if (shown == "Over range" || shown == "Under range") {
        return "This is outside what the instrument can show, " + in_words(data.min) + " to " +
               in_words(data.max) + (data.measures == "pH" ? "" : " " + data.unit) + ".";
    }
    if (shown != "----") {
        return "";
    }
    const LabItem *in = find(item.probe_in);
    if (in == nullptr || in->container == nullptr) {
        return "The electrode is not in anything. Put it into the liquid.";
    }
    const Container &container = in->container->container();
    if (container.contents.liquid_volume_mL() <= 0.0) {
        return "There is no liquid for the electrode here.";
    }
    if (container.surface_height_m() * 1000.0 < data.min_depth_mm) {
        return "The electrode is not deep enough in the liquid. Its tip needs at least " +
               in_words(data.min_depth_mm) + " mm: add more, or use a narrower Container.";
    }
    if (!in->container->speciation().known()) {
        return "This liquid holds no water, so it has no pH.";
    }
    return "The meter needs a moment to show a reading.";
}

// Not written down: the game asks for it all the time.
ActionResult Lab::read(int instrument) const {
    const LabItem *item = find(instrument);
    ActionResult result;
    if (item == nullptr || item->broken || item->instrument == nullptr) {
        result.ok = false;
        result.message = item == nullptr  ? "That is not in the lab."
                         : item->broken ? "It is broken."
                                        : "That is not an instrument.";
    }
    const Reading reading = result.ok ? item->instrument->reading() : Reading{};
    if (result.ok) {
        result.message = why_unreadable(*item);
    }
    result.fields.set("text", reading.text)
        .set("value", reading.value)
        .set("unit", reading.unit)
        .set("stable", reading.stable);
    return result;
}

} // namespace chemlab
