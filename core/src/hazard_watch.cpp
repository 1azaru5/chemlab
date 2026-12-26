#include "hazard_watch.h"

#include "guided_json.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace chemlab {

namespace {

using detail::Json;

// Our own choices, beside those in hazards.json. Distances are level with the floor.
constexpr double handling_s = 10.0;    // how long an action counts as handling
constexpr double within_reach_m = 1.5; // for goggles, and for turning off a flame nearby
constexpr double worth_noticing_mL = 0.5; // of an overflow, or of concentrated acid
constexpr double clear_after_s = 30.0; // a Hazard that is over and was not answered
constexpr double told_apart = 0.01;    // share of the Contents below which a Reagent is ignored
constexpr double still_strong = 0.2;   // share above which a diluted Reagent still gives off gas
constexpr double fans_are = 9.0;       // the hood clears the air ten times faster in all
constexpr int slow_steps = 5;          // for what need not be looked at every 0.1 s
constexpr double own_heat_K = 10.0;    // warming by a Reaction that can make it boil over
constexpr double heating_is_over_s = 30.0;
constexpr double heating_counts_K_per_s = 0.02;
constexpr double seen_again_s = 5.0;
constexpr double pour_window_s = 1.0;
constexpr std::size_t timeline_lines = 25;
constexpr double least_solid_g = 0.01;

constexpr const char *kind_names[] = {"fire", "toxic_gas", "splash", "thermal_runaway",
                                      "broken_glassware"};

int id_in(const Record &entry, const char *name) {
    const Value *value = entry.find(name);
    const auto *number = value != nullptr ? std::get_if<std::int64_t>(&value->is) : nullptr;
    return number != nullptr ? static_cast<int>(*number) : 0;
}

double level_distance_m(Position a, Position b) { return std::hypot(a.x - b.x, a.z - b.z); }

bool has_word(const Reagent &reagent, std::string_view word) {
    return std::ranges::find(reagent.hazards, word) != reagent.hazards.end();
}

bool is_open_flame(const LabItem &item) {
    return item.heat != nullptr && item.on && item.apparatus->heat->open_flame;
}

} // namespace

// ---- The file -----------------------------------------------------------------------------

std::string HazardWatch::load(const std::string *text, const Database &database) {
    database_ = &database;
    is_loaded_ = false;
    kinds_.clear();
    limits_.clear();
    rules_.clear();
    concentrated_acid_ = nullptr;
    for (const Reagent &reagent : database.reagents()) {
        if (reagent.form == ReagentForm::liquid &&
            database.substance(reagent.substance).id == "H2SO4(l)") {
            concentrated_acid_ = &reagent;
        }
    }
    acid_ions_.reset();
    if (const auto hydrogen = database.find_substance("H+(aq)"),
        anion = database.find_substance("HSO4-(aq)");
        hydrogen && anion) {
        acid_ions_ = {*hydrogen, *anion};
    }
    if (text == nullptr) {
        return "";
    }
    const detail::JsonDocument document(*text);
    const Json root = document.root();
    std::string wrong;
    const auto complain = [&](const std::string &what) {
        wrong += "hazards.json: " + what + "\n";
    };
    const auto need = [&](const Json &from, const char *name) {
        const Json value = from[name];
        const double number = value.number(std::nan(""));
        if (!std::isfinite(number)) {
            complain(std::string(name) + " is missing");
            return 0.0;
        }
        return number;
    };
    const Json score = root["score"];
    start_score_ = need(score, "start");
    lowest_score_ = need(score, "lowest");
    returned_share_ = need(score, "corrected_in_time_returns");
    corrected_s_ = need(score, "corrected_within_s");
    wrong_penalty_ = need(root, "wrong_response_penalty");

    const std::vector<Json> all = root["hazards"].list();
    for (const char *kind : kind_names) {
        const auto found =
            std::ranges::find_if(all, [&](const Json &one) { return one["id"].text() == kind; });
        if (found == all.end()) {
            complain(std::string("the Hazard ") + kind + " is missing");
            continue;
        }
        HazardData hazard;
        hazard.id = kind;
        hazard.minor_penalty = need((*found)["minor"], "penalty");
        hazard.minor_text = (*found)["minor"]["text"].text();
        hazard.severe_penalty = need((*found)["severe"], "penalty");
        hazard.severe_text = (*found)["severe"]["text"].text();
        for (const Json &one : (*found)["responses"].list()) {
            Response response{one["action"].text(), one["text"].text(), one["works"].flag(),
                              one["takes_s"].number(), {}};
            for (const std::string &id : one["if_burning"].texts()) {
                if (const auto substance = database.find_substance(id)) {
                    response.if_burning.push_back(*substance);
                } else {
                    complain("there is no Substance " + id);
                }
            }
            hazard.responses.push_back(std::move(response));
        }
        for (const Json &one : (*found)["incident_reports"].list()) {
            hazard.incidents.push_back({one["cause"].text(), one["title"].text(),
                                        one["what_happened"].text(), one["why"].text(),
                                        one["correct_practice"].text(),
                                        one["severe_text"].text()});
        }
        const Json limits = (*found)["thresholds"];
        switch (static_cast<Kind>(kinds_.size())) {
        case Kind::fire:
            limit_.flammable_share = need(limits, "flammable_share_of_lower_limit");
            limit_.ignition_distance_m = need(limits, "ignition_distance");
            limit_.minor_max_burning_cm2 = need(limits, "minor_max_burning_area");
            limit_.fire_severe_after_s = need(limits, "severe_after");
            limit_.explosive_mL = need(limits, "explosive_gas_volume");
            break;
        case Kind::toxic_gas:
            limit_.gas_minor_after_s = need(limits, "minor_after");
            limit_.gas_severe_after_s = need(limits, "severe_after");
            for (const Json &one : limits["exposure_limits"].list()) {
                const auto gas = database.find_substance(one["substance"].text());
                if (!gas) {
                    complain("there is no Substance " + one["substance"].text());
                    continue;
                }
                limits_.push_back({*gas, need(one, "minor_above"), need(one, "severe_above"),
                                   one["effect"].text()});
            }
            break;
        case Kind::splash:
            limit_.pH_low = need(limits, "corrosive_pH_low");
            limit_.pH_high = need(limits, "corrosive_pH_high");
            limit_.concentrated_M = need(limits, "concentrated_above");
            limit_.hot_minor_C = need(limits, "hot_minor");
            limit_.hot_severe_C = need(limits, "hot_severe");
            limit_.pour_height_m = need(limits, "pour_height_max");
            limit_.pour_rate_mL_per_s = need(limits, "pour_rate_max");
            limit_.water_into_acid_ratio = need(limits, "water_into_acid_ratio");
            limit_.water_into_acid_least_mL = need(limits, "water_into_acid_least");
            limit_.reach_m = need(limits, "reach");
            limit_.rinse_within_s = need(limits, "rinse_within");
            break;
        case Kind::thermal_runaway:
            limit_.heating_K_per_s = need(limits, "heating_rate_minor");
            limit_.runaway_above_C = need(limits, "minor_above");
            limit_.below_boiling_K = need(limits, "below_boiling_severe");
            limit_.min_volume_mL = need(limits, "min_volume");
            limit_.pressure_minor_kPa = need(limits, "stoppered_overpressure_minor");
            limit_.pressure_severe_kPa = need(limits, "stoppered_overpressure_severe");
            break;
        case Kind::broken_glassware:
            limit_.clean_up_within_s = need(limits, "clean_up_within");
            break;
        }
        kinds_.push_back(std::move(hazard));
    }
    for (const Json &one : root["rules"].list()) {
        Rule rule;
        rule.id = one["id"].text();
        rule.item = one["item"].text();
        rule.text = one["text"].text();
        rule.grace_s = need(one, "grace_s");
        rule.penalty = need(one, "penalty");
        rule.repeat_after_s = need(one, "repeat_after_s");
        rule.distance_m = one["distance_mm"].number() / 1000.0;
        rule.hazards = one["hazards"].texts();
        rule.reagents = one["reagents"].texts();
        rules_.push_back(std::move(rule));
    }
    is_loaded_ = wrong.empty();
    return wrong;
}

// ---- What the student does for safety -----------------------------------------------------

bool HazardWatch::wears(std::string_view item) const {
    return item == "goggles" ? goggles_ : item == "gloves" ? gloves_ : item == "lab_coat" && coat_;
}

ActionResult HazardWatch::wear(std::string_view item, bool on) {
    bool *which = item == "goggles"    ? &goggles_
                  : item == "gloves"   ? &gloves_
                  : item == "lab_coat" ? &coat_
                                       : nullptr;
    if (which == nullptr) {
        return {false, "You can wear goggles, gloves and a lab coat.", {}};
    }
    *which = on;
    return {};
}

void HazardWatch::set_student(Position position) {
    has_student_ = true;
    student_ = position;
}

ActionResult HazardWatch::respond(int id, std::string_view action) {
    const auto found = std::ranges::find(active_, id, &Active::id);
    if (found == active_.end()) {
        return {false, "That Hazard is over.", {}};
    }
    Active &hazard = *found;
    if (!hazard.action.empty()) {
        return {false, "You are already doing something about it.", {}};
    }
    const LabItem *item = lab_.find(hazard.apparatus);
    const CuratedReaction *burning =
        item != nullptr && item->container != nullptr ? item->container->state().burning : nullptr;
    const auto burns = [&](SubstanceIndex substance) {
        return burning != nullptr &&
               std::ranges::any_of(burning->reaction, [&](const ReactionTerm &term) {
                   return term.substance == substance && term.coefficient < 0.0;
               });
    };
    const Response *response = nullptr;
    bool feeds_fire = false;
    for (const Response &one : data(hazard.kind).responses) {
        if (one.action != action) {
            continue;
        }
        if (one.if_burning.empty()) {
            response = response != nullptr ? response : &one;
        } else if (std::ranges::any_of(one.if_burning, burns)) {
            response = &one;
            feeds_fire = true;
        }
    }
    if (response == nullptr) {
        return {false, "That is not one of the things you can do.", {}};
    }
    ActionResult result;
    result.message = response->text;
    result.fields.set("works", response->works).set("takes_s", response->takes_s);
    if (feeds_fire) {
        severe(Kind::fire, hazard.apparatus, "magnesium", {});
        return result;
    }
    if (!response->works) {
        change_score(-wrong_penalty_, response->text, "wrong_response");
        return result;
    }
    hazard.answered_s = lab_.clock();
    hazard.action = action;
    hazard.until_s = lab_.clock() + response->takes_s;
    if (action == "turn_off_heat") {
        const Position place = hazard.position;
        for (const auto &one : lab_.items()) {
            if (one->heat != nullptr && one->on && !one->apparatus->heat->is_oven() &&
                level_distance_m(one->position, place) <= within_reach_m) {
                lab_.set_heat(one->id, false, 0.0);
            }
        }
    }
    return result;
}

// An answer has taken its time.
void HazardWatch::finish(Active &hazard) {
    const std::string action = std::exchange(hazard.action, {});
    const LabItem *item = lab_.find(hazard.apparatus);
    if (action == "extinguisher") {
        if (item != nullptr && item->container != nullptr) {
            item->container->extinguish();
        }
        for (const auto &other : lab_.items()) {
            if (other->container != nullptr && other->container->state().burning != nullptr &&
                level_distance_m(other->position, hazard.position) <= within_reach_m) {
                other->container->extinguish();
            }
        }
    } else if (action == "ventilate") {
        for (Gas &gas : gases_) {
            gas.ventilated = true;
        }
    } else if (action == "eyewash") {
        for (Active &one : active_) {
            one.eyes = false;
        }
    } else if (action == "clean_up") {
        if (item != nullptr && item->broken) {
            is_cleaning_ = true;
            lab_.remove(item->id);
            is_cleaning_ = false;
        }
        lab_.wipe_bench();
    }
}

// ---- Raising ------------------------------------------------------------------------------

std::string HazardWatch::name(int apparatus) const {
    const LabItem *item = lab_.find(apparatus);
    return item != nullptr ? item->apparatus->name : "bench";
}

std::string HazardWatch::fill(std::string_view text, const Words &words) const {
    std::string all;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::size_t end = text[i] == '{' ? text.find('}', i) : std::string_view::npos;
        if (end == std::string_view::npos) {
            all += text[i];
            continue;
        }
        const auto word = words.find(std::string(text.substr(i + 1, end - i - 1)));
        std::string value = word != words.end() ? word->second : "?";
        if (all.empty() || all.ends_with(". ")) {
            value.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(value[0])));
        }
        all += value;
        i = end;
    }
    return all;
}

void HazardWatch::change_score(double change, std::string_view text, std::string_view rule) {
    const double before = score_;
    score_ = std::clamp(score_ + change, lowest_score_, start_score_);
    deductions_.push_back({lab_.clock(), score_ - before, std::string(text)});
    lab_.raise("score_changed", 0, text,
               Record()
                   .set("score", score_)
                   .set("change", score_ - before)
                   .set("rule", std::string(rule)));
}

HazardWatch::Active *HazardWatch::find(Kind kind, int apparatus) {
    const auto found = std::ranges::find_if(active_, [&](const Active &one) {
        return one.kind == kind && one.apparatus == apparatus;
    });
    return found != active_.end() ? &*found : nullptr;
}

void HazardWatch::raise(Kind kind, int apparatus, const Words &more, bool eyes,
                        const std::string &reagent, SubstanceIndex gas) {
    if (!lab_.is_running()) {
        return;
    }
    for (Active &one : active_) {
        if (one.kind == kind && one.apparatus == apparatus && one.gas == gas) {
            one.seen_s = lab_.clock();
            if (eyes && !one.eyes) {
                one.eyes = true;
                one.reagent = reagent;
            }
            return;
        }
    }
    Words words = more;
    words.emplace("apparatus", name(apparatus));
    const LabItem *item = lab_.find(apparatus);
    Active hazard;
    hazard.id = ++last_hazard_;
    hazard.kind = kind;
    hazard.apparatus = apparatus;
    hazard.position = item != nullptr ? item->position : last_used_;
    hazard.text = fill(data(kind).minor_text, words);
    hazard.penalty = data(kind).minor_penalty;
    hazard.raised_s = hazard.seen_s = lab_.clock();
    hazard.eyes = eyes;
    hazard.reagent = reagent;
    hazard.gas = gas;
    active_.push_back(hazard);
    if (lab_.time_scale() != 1) {
        lab_.set_time_scale(1);
    }
    lab_.raise("hazard_raised", apparatus, hazard.text,
               Record()
                   .set("id", hazard.id)
                   .set("kind", kind_names[static_cast<std::size_t>(kind)])
                   .set("severity", "minor")
                   .set("position", hazard.position));
    change_score(-hazard.penalty, hazard.text, data(kind).id);
}

void HazardWatch::severe(Kind kind, int apparatus, std::string_view cause, Words words) {
    if (!lab_.is_running()) {
        return;
    }
    const HazardData &all = data(kind);
    words.emplace("apparatus", name(apparatus));
    const LabItem *item = lab_.find(apparatus);
    const auto report = std::ranges::find(all.incidents, cause, &Incident::cause);
    const bool has_own_text = report != all.incidents.end() && !report->severe_text.empty();
    const std::string text = fill(has_own_text ? report->severe_text : all.severe_text, words);
    Active *known = find(kind, apparatus);
    Active hazard;
    hazard.id = known != nullptr ? known->id : ++last_hazard_;
    hazard.kind = kind;
    hazard.apparatus = apparatus;
    hazard.position = item != nullptr ? item->position : last_used_;
    hazard.text = text;
    if (lab_.time_scale() != 1) {
        lab_.set_time_scale(1);
    }
    lab_.raise("hazard_raised", apparatus, text,
               Record()
                   .set("id", hazard.id)
                   .set("kind", all.id)
                   .set("severity", "severe")
                   .set("position", hazard.position));
    change_score(-all.severe_penalty, text, all.id);
    active_.assign(1, hazard);
    if (report != all.incidents.end()) {
        incident_ = Record()
                        .set("title", report->title)
                        .set("what_happened", fill(report->what_happened, words))
                        .set("why", fill(report->why, words))
                        .set("correct_practice", fill(report->correct_practice, words))
                        .set("kind", all.id)
                        .set("timeline", timeline_.last(timeline_lines));
    }
    lab_.end_session(text);
}

Record HazardWatch::safety() const {
    List list;
    for (const Active &hazard : active_) {
        list.push_back(Record()
                           .set("id", hazard.id)
                           .set("kind", kind_names[static_cast<std::size_t>(hazard.kind)])
                           .set("severity", lab_.is_running() ? "minor" : "severe")
                           .set("position", hazard.position)
                           .set("apparatus", hazard.apparatus)
                           .set("text", hazard.text)
                           .set("answering", hazard.action));
    }
    return Record()
        .set("score", score_)
        .set("ppe", Record().set("goggles", goggles_).set("gloves", gloves_).set("lab_coat", coat_))
        .set("active", std::move(list));
}

// ---- Liquids that reach the student -------------------------------------------------------

HazardWatch::Danger HazardWatch::danger_of(const Contents &contents, const Trial *trial,
                                           bool has_pH, double pH) const {
    Danger danger;
    danger.celsius = contents.temperature_K() - zero_celsius_K;
    danger.mL = contents.liquid_volume_mL();
    const auto mol = [&](const char *id) {
        const auto substance = database_->find_substance(id);
        return substance ? contents.amount(*substance) : 0.0;
    };
    const double litres = std::max(danger.mL, 1e-3) / 1000.0;
    const double acid = (mol("H+(aq)") + 2.0 * mol("H2SO4(l)")) / litres;
    const double strongest = std::max(acid, mol("OH-(aq)") / litres);
    danger.concentrated = strongest > limit_.concentrated_M;
    danger.corrosive = danger.concentrated ||
                       (has_pH && (pH <= limit_.pH_low || pH >= limit_.pH_high));
    if (trial != nullptr) {
        double worst = 0.0;
        for (const Portion &portion : trial->portions) {
            const double share = trial->share(portion);
            if (share < told_apart || !(portion.holds > 0.0)) {
                continue;
            }
            const Reagent &reagent = *portion.reagent;
            const bool harmful = has_word(reagent, "toxic") || has_word(reagent, "health_hazard");
            const bool corrosive = has_word(reagent, "corrosive");
            // An acid that has been neutralized is not corrosive any more.
            danger.corrosive = danger.corrosive || (corrosive && !has_pH);
            if (!has_pH) { // not mixed yet: as strong as it was in the bottle
                for (const DissolvedAmount &one : reagent.dissolved) {
                    const std::string &id = database_->substance(one.substance).id;
                    if (id == "H+(aq)" || id == "OH-(aq)") {
                        danger.concentrated =
                            danger.concentrated || one.mol_per_L > limit_.concentrated_M;
                        const double limit_M = std::pow(
                            10.0, id == "H+(aq)" ? -limit_.pH_low : limit_.pH_high - 14.0);
                        danger.corrosive = danger.corrosive || one.mol_per_L >= limit_M;
                    }
                }
            }
            danger.harmful = danger.harmful || harmful;
            danger.irritating =
                danger.irritating || harmful || corrosive || has_word(reagent, "irritant");
            danger.flammable = danger.flammable || (share > still_strong &&
                                                    has_word(reagent, "flammable") &&
                                                    !reagent.measured_by_mass());
            const double rank = share + (corrosive ? 4.0 : 0.0) + (harmful ? 2.0 : 0.0) +
                                (reagent.hazards.empty() ? 0.0 : 1.0);
            if (rank > worst) {
                worst = rank;
                danger.reagent = reagent.name;
            }
        }
    }
    danger.irritating = danger.irritating || danger.corrosive;
    return danger;
}

HazardWatch::Danger HazardWatch::danger_of(int apparatus) const {
    const LabItem *item = lab_.find(apparatus);
    if (item == nullptr || item->container == nullptr) {
        return {};
    }
    const Speciation &speciation = item->container->speciation();
    return danger_of(item->container->container().contents, trace_.of(apparatus),
                     speciation.known(), speciation.known() ? speciation.pH() : 7.0);
}

// It reaches hands and clothes, and the eyes too when it flies. The place that comes off worst
// decides.
void HazardWatch::splash(int apparatus, const Danger &danger, bool eyes, std::string_view cause) {
    const bool scalds = danger.celsius > limit_.hot_severe_C;
    Words words{{"reagent", danger.reagent}, {"temperature", number_text(danger.celsius, 0)}};
    const char *bare = eyes && !goggles_ ? "eyes" : !gloves_ ? "hands" : !coat_ ? "body" : nullptr;
    if (bare != nullptr) {
        words["place"] = bare;
        const bool in_eyes = eyes && !goggles_;
        if ((in_eyes && danger.corrosive) || danger.concentrated) {
            severe(Kind::splash, apparatus, !cause.empty() ? cause : in_eyes ? "eyes" : "skin",
                   words);
            return;
        }
        if (scalds) {
            severe(Kind::splash, apparatus, "hot_liquid", words);
            return;
        }
        if (danger.irritating || danger.celsius > limit_.hot_minor_C || eyes) {
            raise(Kind::splash, apparatus, words, in_eyes && danger.irritating, danger.reagent);
        }
        return;
    }
    if (danger.corrosive || danger.celsius > limit_.hot_minor_C) {
        raise(Kind::splash, apparatus, words);
    }
}

void HazardWatch::judge(const Incoming &one) {
    using What = Incoming::What;
    const LabItem *item = lab_.find(one.apparatus);
    const Position place = item != nullptr ? item->position : last_used_;
    switch (one.what) {
    case What::overflow:
        if (one.mL >= worth_noticing_mL &&
            student_distance_m(place) <= std::max(limit_.reach_m, within_reach_m)) {
            const Danger danger = danger_of(one.apparatus);
            if (danger.irritating || danger.celsius > limit_.hot_minor_C) {
                splash(one.apparatus, danger, false, {});
            }
        }
        break;
    case What::pour: splash(one.apparatus, danger_of(one.apparatus), true, {}); break;
    case What::water_into_acid: {
        Danger danger = danger_of(one.apparatus);
        const auto acid = acids_.find(one.apparatus);
        const bool boiled =
            danger.celsius + zero_celsius_K >= water_boils_K() - limit_.below_boiling_K;
        // Plenty of water on a little acid leaves only dilute acid to splash.
        if (boiled || one.acid_mL >= limit_.water_into_acid_least_mL ||
            (acid != acids_.end() && is_concentrated(acid->second))) {
            danger.concentrated = danger.corrosive = true;
            danger.reagent = concentrated_acid_->name;
        }
        splash(one.apparatus, danger, true, boiled ? "water_into_acid" : "water_into_acid_cooler");
        break;
    }
    case What::ignited: {
        if (one.flash) {
            const double mL = one.fuel_mL;
            if (mL >= limit_.explosive_mL) {
                lab_.break_apparatus(one.apparatus, "explosion");
                severe(Kind::fire, one.apparatus, "hydrogen", {{"volume", number_text(mL, 0)}});
            } else {
                raise(Kind::fire, one.apparatus, {});
            }
            break;
        }
        const double radius_cm =
            item == nullptr || item->container == nullptr
                ? 0.0
                : 100.0 * item->container->container().profile().radius_at_m(
                              item->container->container().surface_height_m());
        const Danger danger = danger_of(one.apparatus);
        const Words words{{"reagent", danger.reagent}};
        const bool liquid = danger.flammable;
        const bool spread = std::ranges::any_of(burning_since_, [&](const auto &fire) {
            return fire.first != one.apparatus;
        });
        if ((liquid && std::numbers::pi * radius_cm * radius_cm > limit_.minor_max_burning_cm2) ||
            spread) {
            severe(Kind::fire, one.apparatus, liquid ? "flammable_liquid" : "magnesium", words);
        } else {
            raise(Kind::fire, one.apparatus, words);
        }
        break;
    }
    case What::broke: {
        const Trial *trial = trace_.of(one.apparatus);
        Danger danger;
        double left_g = 0.0;
        if (trial != nullptr) {
            Contents was(*database_, trial->temperature_K);
            for (std::size_t i = 0; i < trial->mol.size(); ++i) {
                was.amounts()[i] = trial->mol[i];
            }
            danger = danger_of(was, trial, trial->has_pH, trial->pH);
            for (const Portion &portion : trial->portions) {
                left_g += portion.holds;
            }
        }
        if (one.cause == "explosion" || one.cause == "pressure") {
            break; // the severe Hazard behind it has told already
        }
        const Words words{{"reagent", danger.reagent},
                          {"difference", number_text(one.mL, 0)}};
        const bool protects = goggles_ && gloves_ && coat_;
        const bool reaches = left_g > least_solid_g &&
                             (((danger.corrosive || danger.harmful) && !protects) ||
                              (danger.flammable && near_flame(place, limit_.ignition_distance_m)));
        if (reaches) {
            severe(Kind::broken_glassware, one.apparatus,
                   one.cause == "thermal_shock" ? "thermal_shock" : "dropped", words);
        } else {
            raise(Kind::broken_glassware, one.apparatus, words);
        }
        break;
    }
    }
}

// ---- Listening ----------------------------------------------------------------------------

void HazardWatch::on_entry(const Record &entry) {
    const std::string kind = entry.text("entry");
    if (kind == "session") {
        score_ = start_score_;
        goggles_ = gloves_ = coat_ = false;
        active_.clear();
        last_hazard_ = 0;
        deductions_.clear();
        incident_ = {};
        has_student_ = false;
        last_used_ = {};
        gases_.assign(limits_.size(), {});
        heating_.clear();
        acids_.clear();
        burning_since_.clear();
        handled_.clear();
        picked_hot_ = false;
        incoming_.clear();
        poured_.clear();
        steps_ = 0;
        for (Rule &rule : rules_) {
            rule.broken_for_s = rule.told_ago_s = 0.0;
            rule.told = false;
        }
        timeline_.on_entry(lab_, entry);
        return;
    }
    timeline_.on_entry(lab_, entry);
    if (!is_loaded_) {
        return;
    }
    if (kind == "action" && entry.flag("ok")) {
        noticed(entry);
        watch_acid();
        // What was poured together starts from the temperature of the mixture.
        for (const auto &item : lab_.items()) {
            if (item->container != nullptr) {
                heating_[item->id].last_K = item->container->container().contents.temperature_K();
            }
        }
        return;
    }
    if (kind != "event") {
        return;
    }
    const std::string type = entry.text("type");
    const int id = id_in(entry, "apparatus");
    if (type == "overflow" && id != 0) {
        incoming_.push_back({Incoming::What::overflow, id, entry.number("volume_mL"), {}});
    } else if (type == "broke") {
        const LabItem *item = lab_.find(id);
        // Both keep the temperatures they had. Against a hot plate only the limit is known.
        double difference = item != nullptr ? item->apparatus->max_thermal_shock_K.value_or(0.0) : 0.0;
        if (item != nullptr && item->container != nullptr) {
            const Container &container = item->container->container();
            difference = std::max(difference, std::abs(container.contents.temperature_K() -
                                                       container.wall_temperature_K));
        }
        incoming_.push_back({Incoming::What::broke, id, difference, entry.text("cause")});
    } else if (type == "ignited") {
        Incoming one{Incoming::What::ignited, id, 0.0, {}, entry.flag("flash"), 0.0};
        const Trial *trial = trace_.of(id);
        const auto hydrogen = database_->find_substance("H2(g)");
        if (trial != nullptr && hydrogen && *hydrogen < trial->mol.size()) {
            const RoomConditions &room = lab_.processes()->room().conditions();
            one.fuel_mL = trial->mol[*hydrogen] * gas_constant_J_per_mol_K * trial->temperature_K /
                          room.pressure_kPa * 1000.0;
        }
        incoming_.push_back(one);
    }
}

// One pour in one go says nothing about its speed. Several in a row do. `from` is 0 for a bottle.
bool HazardWatch::pours_fast(int from, int to, double mL) {
    const double now = lab_.clock();
    std::erase_if(poured_, [&](const Poured &one) {
        return one.from != from || one.to != to || now - one.time > pour_window_s;
    });
    poured_.push_back({from, to, now, mL});
    const double span = now - poured_.front().time;
    double sum = -poured_.front().mL;
    for (const Poured &one : poured_) {
        sum += one.mL;
    }
    return span >= 0.5 * pour_window_s && poured_.size() > 2 &&
           sum / span > limit_.pour_rate_mL_per_s;
}

void HazardWatch::noticed(const Record &entry) {
    const std::string action = entry.text("action");
    int used = 0;
    for (const char *name : {"to", "container", "from", "burette", "pipette", "target", "item",
                             "source", "id", "receiver"}) {
        if (used = id_in(entry, name); used != 0) {
            break;
        }
    }
    const LabItem *item = lab_.find(used);
    if (item != nullptr && action != "place") {
        last_used_ = item->position;
    }
    const auto handle = [&](const Reagent *reagent, bool on_bench) {
        const auto found = std::ranges::find(handled_, reagent, &Handled::reagent);
        if (found != handled_.end()) {
            found->ago_s = 0.0;
            found->on_bench = on_bench;
        } else {
            handled_.push_back({reagent, on_bench, 0.0});
        }
    };
    const auto handle_contents = [&](int id) {
        const Trial *trial = trace_.of(id);
        if (trial == nullptr) {
            return;
        }
        for (const Portion &portion : trial->portions) {
            if (portion.holds > 0.0 && trial->share(portion) >= told_apart) {
                handle(portion.reagent, false);
            }
        }
    };
    if (action == "add_reagent") {
        const Reagent *reagent = database_->find_reagent(entry.text("reagent"));
        handle(reagent, item == nullptr || !item->in_fume_hood);
        if (item != nullptr && !reagent->measured_by_mass() &&
            pours_fast(0, used, entry.number("added"))) {
            // Filling something with water at the tap is not careless pouring.
            const Danger danger = danger_of(trace_.behind(used));
            if (reagent->form == ReagentForm::solution ||
                reagent->substance != database_->find_substance("H2O(l)") || danger.irritating ||
                danger.celsius > limit_.hot_minor_C) {
                poured_.clear();
                incoming_.push_back(
                    {Incoming::What::pour, trace_.behind(used), entry.number("added"), {}});
            }
        }
    } else if (action == "pour" || action == "dispense" || action == "draw_up" ||
               action == "transfer_solid" || action == "release_drop") {
        const int from = id_in(entry, action == "dispense"       ? "pipette"
                                      : action == "release_drop" ? "burette"
                                                                 : "from");
        handle_contents(from);
        const int to = id_in(entry, action == "draw_up" ? "pipette" : "to");
        if (to != 0) {
            handle_contents(trace_.behind(to));
        }
        if (action == "pour" && to != 0) {
            const double mL = entry.number("poured_mL");
            const LabItem *source_item = lab_.find(from);
            const int into = trace_.behind(to);
            const LabItem *target = lab_.find(into);
            const bool high =
                source_item != nullptr && target != nullptr && target->container != nullptr &&
                mL >= worth_noticing_mL &&
                source_item->position.y - target->position.y -
                        target->container->container().profile().height_m() >
                    limit_.pour_height_m;
            if (pours_fast(from, to, mL) || high) {
                poured_.clear();
                incoming_.push_back({Incoming::What::pour, into, mL, {}});
            }
        }
    } else if (action == "set_heat" || action == "place_on" || action == "apply_flame") {
        const LabItem *below = lab_.find(id_in(entry, "support"));
        if (action == "place_on" && below == nullptr && item != nullptr &&
            item->container != nullptr && item->apparatus->max_thermal_shock_K &&
            item->container->container().wall_temperature_K - zero_celsius_K > limit_.hot_minor_C) {
            picked_hot_ = true;
        }
        bool flame = action == "apply_flame" ||
                     (action == "set_heat" && item != nullptr && is_open_flame(*item));
        if (below != nullptr) {
            flame = flame || is_open_flame(*below);
            for (const auto &one : lab_.items()) {
                flame = flame || (one->support == below->id && is_open_flame(*one));
            }
        }
        if (flame) {
            handle(nullptr, true);
        }
    } else if (action == "remove" && !is_cleaning_) {
        const int id = id_in(entry, "id");
        Active *glass = find(Kind::broken_glassware, id);
        if (glass != nullptr) {
            if (!gloves_) {
                severe(Kind::broken_glassware, id, "picked_up",
                       {{"apparatus", trace_.of(id) != nullptr ? trace_.of(id)->apparatus->name
                                                               : "glass"}});
            } else {
                glass->answered_s = lab_.clock();
            }
        }
    }
}

// ---- Watching -----------------------------------------------------------------------------

double HazardWatch::student_distance_m(Position position) const {
    return has_student_ ? level_distance_m(student_, position) : 0.0;
}

bool HazardWatch::near_flame(Position position, double distance_m) const {
    return std::ranges::any_of(lab_.items(), [&](const auto &item) {
        const bool burns = is_open_flame(*item) || (item->container != nullptr &&
                                                    item->container->state().burning != nullptr);
        return burns && level_distance_m(item->position, position) <= distance_m;
    });
}

void HazardWatch::on_step(double seconds) {
    if (!is_loaded_ || !lab_.is_running()) {
        return;
    }
    ++steps_;
    watch_acid(); // what came out of a burette or a funnel
    std::vector<Incoming> now;
    now.swap(incoming_);
    for (const Incoming &one : now) {
        judge(one);
    }
    if (lab_.is_running()) {
        watch_heat(seconds);
    }
    if (lab_.is_running()) {
        watch_fires();
    }
    if (lab_.is_running() && steps_ % slow_steps == 0) {
        watch_gases(seconds * slow_steps);
    }
    if (lab_.is_running()) {
        watch_active();
    }
    if (lab_.is_running() && steps_ % slow_steps == 0) {
        // Waiting at 60 times the speed must not count as an hour without goggles.
        watch_rules(seconds * slow_steps / lab_.time_scale());
    }
}

void HazardWatch::watch_fires() {
    const double now = lab_.clock();
    std::erase_if(burning_since_, [&](const auto &fire) {
        const LabItem *item = lab_.find(fire.first);
        return item == nullptr || item->container == nullptr ||
               item->container->state().burning == nullptr;
    });
    for (const auto &item : lab_.items()) {
        if (item->container != nullptr && item->container->state().burning != nullptr) {
            const double since = burning_since_.emplace(item->id, now).first->second;
            if (now - since > limit_.fire_severe_after_s) {
                severe(Kind::fire, item->id, "not_fought",
                       {{"seconds", number_text(now - since, 0)}});
                return;
            }
        }
    }
    if (steps_ % slow_steps != 0) {
        return;
    }
    // What a flame nearby sets alight.
    for (const auto &item : lab_.items()) {
        if (item->container == nullptr || item->broken || item->container->is_inverted() ||
            item->container->container().stoppered || item->container->state().burning != nullptr) {
            continue;
        }
        const Trial *trial = trace_.of(item->id);
        if (trial == nullptr || trial->mol.empty() || trial->portions.empty()) {
            continue;
        }
        double air_mol = 0.0;
        const SlotRange gas = database_->slots(Phase::gas);
        for (std::size_t i = gas.first; i < gas.first + gas.count && i < trial->mol.size(); ++i) {
            air_mol += trial->mol[i];
        }
        bool risky = false;
        for (const auto &[vapor, limits] :
             {std::pair{"H2(g)", "H2(g)"}, {"C2H5OH(g)", "C2H5OH(l)"}, {"C6H14(g)", "C6H14(l)"}}) {
            const auto fuel = database_->find_substance(vapor);
            const auto known = database_->find_substance(limits);
            if (fuel && known && air_mol > 0.0) {
                const auto &range = database_->substance(*known).flammable_range;
                risky = risky || (range && 100.0 * trial->mol[*fuel] / air_mol >
                                               limit_.flammable_share * range->lower_percent);
            }
        }
        if (!risky || !near_flame(item->position, limit_.ignition_distance_m)) {
            continue;
        }
        const Ignition caught = item->container->apply_flame();
        // A Container that goes on burning is told by the Lab at its next step.
        if (caught == Ignition::flash) {
            lab_.raise("ignited", item->id, "The gas burned with a pop.",
                       Record().set("flash", true));
        }
    }
}

void HazardWatch::watch_gases(double seconds) {
    const Position here = has_student_ ? student_ : last_used_;
    const RoomAir &room = lab_.processes()->room();
    const double clearing_s = room.conditions().clearing_time_s;
    for (std::size_t i = 0; i < limits_.size(); ++i) {
        const Limit &limit = limits_[i];
        Gas &gas = gases_[i];
        const double released = room.concentration_ppm(limit.gas, here);
        const double ppm = std::max(0.0, released - gas.removed_ppm);
        if (gas.ventilated) {
            // As if the air were renewed ten times as fast.
            gas.removed_ppm += ppm * -std::expm1(-fans_are * seconds / clearing_s);
        }
        gas.removed_ppm *= std::exp(-seconds / clearing_s);
        gas.minor_s = ppm > limit.minor_ppm ? gas.minor_s + seconds : 0.0;
        gas.severe_s = ppm > limit.severe_ppm ? gas.severe_s + seconds : 0.0;
        if (gas.minor_s < limit_.gas_minor_after_s) {
            continue;
        }
        // The open Container that has most of it.
        int from = 0;
        double most = 0.0;
        const Trial *source = nullptr;
        for (const auto &item : lab_.items()) {
            const Trial *trial = trace_.of(item->id);
            if (item->container == nullptr || item->in_fume_hood || trial == nullptr ||
                trial->mol.empty() || item->container->container().stoppered) {
                continue;
            }
            if (trial->mol[limit.gas] > most) {
                most = trial->mol[limit.gas];
                from = item->id;
                source = trial;
            }
        }
        const Substance &substance = database_->substance(limit.gas);
        Words words{{"gas", substance.name},
                    {"effect", limit.effect},
                    {"limit", number_text(limit.severe_ppm, 0)},
                    {"ppm", number_text(ppm < 100.0 ? ppm : 10.0 * std::round(ppm / 10.0), 0)}};
        if (gas.severe_s >= limit_.gas_severe_after_s) {
            // It came out of the bottle when one of the Reagents in there gives it off by itself.
            const bool bottled =
                source == nullptr ||
                std::ranges::any_of(source->portions, [&](const Portion &portion) {
                    const Reagent &reagent = *portion.reagent;
                    return !reagent.measured_by_mass() && reagent.hazards.size() > 1 &&
                           (has_word(reagent, "toxic") || has_word(reagent, "flammable"));
                });
            severe(Kind::toxic_gas, from, bottled ? "open_bench" : "mixing", words);
            return;
        }
        // One Hazard for each gas, wherever it comes from.
        const auto known = std::ranges::find_if(active_, [&](const Active &one) {
            return one.kind == Kind::toxic_gas && one.gas == limit.gas;
        });
        if (known != active_.end()) {
            known->seen_s = lab_.clock();
        } else {
            raise(Kind::toxic_gas, from, words, false, {}, limit.gas);
        }
    }
}

// Whichever way it came, by pouring, pipette, drops or a running burette: water, or a solution in
// water, got into concentrated acid. What the Container holds decides whether that is concentrated
// acid, so acid that has been boiled down counts too, and acid below another liquid. It is
// concentrated as long as it holds less water than water_into_acid_ratio times the acid.
void HazardWatch::watch_acid() {
    if (concentrated_acid_ == nullptr) {
        return;
    }
    for (const auto &item : lab_.items()) {
        const Trial *trial = item->container != nullptr ? trace_.of(item->id) : nullptr;
        if (trial == nullptr || trial->mol.empty()) {
            continue;
        }
        Acid now;
        now.trial = trial;
        for (const Portion &portion : trial->portions) {
            if (portion.reagent == concentrated_acid_) {
                now.received_mL = portion.received;
            } else if (portion.reagent->form == ReagentForm::solution ||
                       portion.reagent->substance == water_index) {
                now.watery_received_mL += portion.received;
            }
        }
        const Substance &acid_itself = database_->substance(concentrated_acid_->substance);
        const Substance &water = database_->substance(water_index);
        // In water it is there as H+ and HSO4-.
        const double acid_mol =
            trial->mol[concentrated_acid_->substance] +
            (acid_ions_ ? std::min(trial->mol[acid_ions_->first], trial->mol[acid_ions_->second])
                        : 0.0);
        now.acid_mL =
            acid_mol * acid_itself.molar_mass_g / acid_itself.density_g_per_mL.value_or(1.0);
        now.water_mL = trial->mol[water_index] * water.molar_mass_g /
                       water.density_g_per_mL.value_or(1.0);
        Acid &before = acids_[item->id];
        if (before.trial == trial) {
            now.thinner_mL = before.thinner_mL;
            now.thinned_s = before.thinned_s;
            const double watery = now.watery_received_mL - before.watery_received_mL;
            const double acid = now.received_mL - before.received_mL;
            if (watery > 0.0 && watery >= limit_.water_into_acid_ratio * acid &&
                is_concentrated(before)) {
                now.thinner_mL += watery;
                now.thinned_s = lab_.clock();
                if (now.thinner_mL >= worth_noticing_mL) {
                    Incoming one{Incoming::What::water_into_acid, item->id, watery, {}};
                    one.acid_mL = before.acid_mL;
                    incoming_.push_back(one);
                }
            }
        }
        before = now;
    }
}

bool HazardWatch::is_concentrated(const Acid &acid) const {
    return acid.acid_mL >= worth_noticing_mL &&
           acid.water_mL < limit_.water_into_acid_ratio * acid.acid_mL;
}

double HazardWatch::water_boils_K() const {
    const VaporPressure &water = *database_->substance(water_index).vapor_pressure;
    return water.b / (water.a - std::log10(lab_.processes()->room().conditions().pressure_kPa)) -
           water.c;
}

void HazardWatch::watch_heat(double seconds) {
    const RoomConditions &room = lab_.processes()->room().conditions();
    const double boiling_K = water_boils_K();
    for (std::size_t i = 0; i < lab_.items().size(); ++i) {
        const LabItem &item = *lab_.items()[i];
        if (item.container == nullptr || item.broken || item.container->at_rest()) {
            continue;
        }
        const Container &container = item.container->container();
        const ProcessState &state = item.container->state();
        const int id = item.id;
        if (container.stoppered) {
            const double over_kPa = state.pressure_kPa - room.pressure_kPa;
            if (over_kPa > limit_.pressure_severe_kPa) {
                // Hydrogen that was there half a second ago and has burned at once?
                const Trial *trial = trace_.of(id);
                const auto hydrogen = database_->find_substance("H2(g)");
                if (trial != nullptr && hydrogen && *hydrogen < trial->mol.size()) {
                    const double was_mol = trial->mol[*hydrogen];
                    const double was_mL = was_mol * gas_constant_J_per_mol_K *
                                          room.temperature_K / room.pressure_kPa * 1000.0;
                    if (was_mL >= limit_.explosive_mL &&
                        container.contents.amount(*hydrogen) < 0.5 * was_mol) {
                        lab_.break_apparatus(id, "explosion");
                        severe(Kind::fire, id, "hydrogen", {{"volume", number_text(was_mL, 0)}});
                        return;
                    }
                }
                const std::string glass = item.apparatus->name;
                lab_.break_apparatus(id, "pressure");
                severe(Kind::thermal_runaway, id, "closed",
                       {{"apparatus", glass}, {"pressure", number_text(over_kPa, 0)}});
                return;
            }
            if (over_kPa > limit_.pressure_minor_kPa) {
                raise(Kind::thermal_runaway, id, {});
            }
        }
        const double now_K = container.contents.temperature_K();
        const double rate = state.reaction_heating_K_per_s;
        Heating &heat = heating_[id];
        if (rate > heating_counts_K_per_s) {
            if (!heat.on) {
                heat = {heat.last_K > 0.0 ? heat.last_K : now_K - rate * seconds, 0.0, 0.0, 0.0,
                        true};
            }
            heat.own_K += rate * seconds;
            heat.quiet_s = 0.0;
        } else if (heat.on && (heat.quiet_s += seconds) > heating_is_over_s) {
            heat.on = false;
        }
        heat.last_K = now_K;
        if (!heat.on || container.contents.liquid_volume_mL() < limit_.min_volume_mL) {
            continue;
        }
        const bool own = heat.own_K >= own_heat_K && heat.own_K >= 0.5 * (now_K - heat.start_K);
        if (own && now_K >= boiling_K - limit_.below_boiling_K) {
            // Say what the student did, where that is known, and not only that it got hot.
            const auto acid = acids_.find(id);
            if (acid != acids_.end() && acid->second.thinner_mL >= worth_noticing_mL &&
                lab_.clock() - acid->second.thinned_s < heating_is_over_s) {
                severe(Kind::splash, id, "water_into_acid",
                       {{"reagent", concentrated_acid_->name},
                        {"temperature", number_text(now_K - zero_celsius_K, 0)}});
                return;
            }
            severe(Kind::thermal_runaway, id, "too_fast",
                   {{"start", number_text(heat.start_K - zero_celsius_K, 0)},
                    {"temperature", number_text(now_K - zero_celsius_K, 0)}});
            return;
        }
        if (rate > limit_.heating_K_per_s && now_K > limit_.runaway_above_C + zero_celsius_K) {
            raise(Kind::thermal_runaway, id, {});
        }
    }
}

bool HazardWatch::ongoing(const Active &hazard) const {
    const LabItem *item = lab_.find(hazard.apparatus);
    switch (hazard.kind) {
    case Kind::fire:
        return item != nullptr && item->container != nullptr &&
               item->container->state().burning != nullptr;
    case Kind::splash: return hazard.eyes;
    case Kind::toxic_gas:
    case Kind::thermal_runaway: return lab_.clock() - hazard.seen_s < seen_again_s;
    case Kind::broken_glassware: return item != nullptr && item->broken;
    }
    return false;
}

void HazardWatch::watch_active() {
    const double now = lab_.clock();
    for (std::size_t i = 0; i < active_.size();) {
        if (!active_[i].action.empty() && now >= active_[i].until_s - 1e-6) {
            finish(active_[i]);
        }
        Active &hazard = active_[i];
        const double age_s = now - hazard.raised_s;
        if (hazard.kind == Kind::splash && hazard.eyes &&
            age_s > limit_.rinse_within_s && hazard.action != "eyewash") {
            severe(Kind::splash, hazard.apparatus, "eyes",
                   {{"reagent", hazard.reagent}, {"place", "eyes"}});
            return;
        }
        if (hazard.kind == Kind::broken_glassware && !hazard.late && hazard.action.empty() &&
            age_s > limit_.clean_up_within_s) {
            hazard.late = true;
            change_score(-hazard.penalty, "Broken glass was left lying. Clean it up at once.",
                         data(hazard.kind).id);
        }
        const bool answered = hazard.answered_s >= 0.0 && hazard.action.empty();
        if (ongoing(hazard) || !(answered || age_s > clear_after_s)) {
            ++i;
            continue;
        }
        const Active gone = hazard;
        active_.erase(active_.begin() + static_cast<std::ptrdiff_t>(i));
        if (gone.kind == Kind::toxic_gas) {
            for (std::size_t k = 0; k < limits_.size(); ++k) {
                gases_[k].ventilated = gases_[k].ventilated && limits_[k].gas != gone.gas;
            }
        }
        lab_.raise("hazard_cleared", gone.apparatus, "The danger is over.",
                   Record()
                       .set("id", gone.id)
                       .set("kind", kind_names[static_cast<std::size_t>(gone.kind)]));
        if (answered && gone.answered_s - gone.raised_s <= corrected_s_) {
            change_score(returned_share_ * gone.penalty, "You did the right thing in time.",
                         data(gone.kind).id);
        }
    }
}

// ---- Rules --------------------------------------------------------------------------------

bool HazardWatch::is_broken_rule(const Rule &rule) const {
    const auto listed = [&](const Reagent &reagent) {
        return std::ranges::any_of(
            rule.hazards, [&](const std::string &word) { return has_word(reagent, word); });
    };
    const bool handles = std::ranges::any_of(handled_, [&](const Handled &one) {
        return one.reagent != nullptr && listed(*one.reagent);
    });
    const auto any_item = [&](auto &&test) {
        return std::ranges::any_of(lab_.items(), [&](const auto &item) { return test(*item); });
    };
    if (rule.id == "goggles") {
        return !goggles_ && any_item([&](const LabItem &item) {
            if (item.broken || (item.heat != nullptr && item.on)) {
                return true;
            }
            const Trial *trial = item.container != nullptr ? trace_.of(item.id) : nullptr;
            return trial != nullptr && trial->open &&
                   student_distance_m(item.position) <= within_reach_m &&
                   std::ranges::any_of(trial->portions, [&](const Portion &portion) {
                       return portion.holds > 0.0 &&
                              (portion.reagent->form == ReagentForm::solution ||
                               portion.reagent->substance != water_index);
                   });
        });
    }
    if (rule.id == "gloves") {
        return !gloves_ && handles;
    }
    if (rule.id == "no_gloves_at_flame") {
        return gloves_ && std::ranges::any_of(handled_, [](const Handled &one) {
            return one.reagent == nullptr;
        });
    }
    if (rule.id == "lab_coat") {
        return !coat_ && (handles || any_item(is_open_flame));
    }
    if (rule.id == "fume_hood") {
        const auto is_listed = [&](const Reagent &reagent) {
            return std::ranges::find(rule.reagents, reagent.id) != rule.reagents.end();
        };
        return std::ranges::any_of(handled_,
                                   [&](const Handled &one) {
                                       return one.reagent != nullptr && one.on_bench &&
                                              is_listed(*one.reagent);
                                   }) ||
               any_item([&](const LabItem &item) {
                   const Trial *trial = item.container != nullptr ? trace_.of(item.id) : nullptr;
                   return trial != nullptr && trial->open && !item.in_fume_hood &&
                          !item.container->container().stoppered &&
                          std::ranges::any_of(trial->portions, [&](const Portion &portion) {
                              return portion.holds > 0.0 && is_listed(*portion.reagent) &&
                                     trial->share(portion) > still_strong;
                          });
               });
    }
    if (rule.id == "flame_unattended") {
        return has_student_ && any_item([&](const LabItem &item) {
            return is_open_flame(item) && student_distance_m(item.position) > rule.distance_m;
        });
    }
    if (rule.id == "hot_glass") {
        return picked_hot_;
    }
    return false; // hood_distance: the Lab does not know where the sash is
}

void HazardWatch::watch_rules(double seconds) {
    for (Rule &rule : rules_) {
        rule.told_ago_s += seconds;
        if (!is_broken_rule(rule)) {
            rule.broken_for_s = 0.0;
            continue;
        }
        rule.broken_for_s += seconds;
        if (rule.broken_for_s >= rule.grace_s &&
            (!rule.told || rule.told_ago_s >= rule.repeat_after_s)) {
            rule.told = true;
            rule.told_ago_s = 0.0;
            change_score(-rule.penalty, rule.text, rule.id);
        }
    }
    picked_hot_ = false;
    for (Handled &one : handled_) {
        one.ago_s += seconds;
    }
    std::erase_if(handled_, [](const Handled &one) { return one.ago_s > handling_s; });
}

} // namespace chemlab
