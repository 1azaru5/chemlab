#include "guided_run.h"

#include "chemlab/constants.h"
#include "guided_json.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace chemlab {

namespace {

using detail::Json;

constexpr int steps_per_look = 10;
constexpr double never_s = 1e9;

// What the arguments of a function are: s a subject, r a Reagent, x a Substance, a an Apparatus,
// t one of the fixed words, i an answer, u free text, n a number. The last one may be repeated
// when a + follows.
struct Function {
    const char *name, *arguments;
};
constexpr Function functions[] = {
    // About the Container of a subject, and a Reagent in it
    {"received", "sr"}, {"through", "sra+"}, {"weighed", "sr"}, {"delay_to_tube", "sr"},
    {"is_kind", "sa+"}, {"holds", "sx"}, {"trials", "s"}, {"stirred", "s"},
    {"start_temperature", "s"}, {"extreme_temperature", "s"}, {"thermometer_ready", "s"},
    {"probed", "st"}, {"pH_meter_ready", "s"}, {"balance_mass", "s"}, {"empty_mass", "s"}, {"weighed_empty", "s"},
    {"gas_volume", "s"}, {"trapped_air", "s"}, {"escaped_gas", "s"},
    // About the lab
    {"strength", "r"}, {"dissolved", "rx"}, {"molar_mass", "x"}, {"heat_capacity", "x"},
    {"vapor_pressure", "x"}, {"room_temperature", ""}, {"room_pressure", ""},
    {"gas_constant", ""},
    {"wearing", "t"}, {"readings", "u"}, {"answered", "i"}, {"given", "i"}, {"weighed_clean", "a+"},
    // Arithmetic
    {"abs", "n"}, {"min", "nn+"}, {"max", "nn+"}, {"ramp", "nnn"}, {"choose", "nnn"},
};

double clamp01(double value) { return std::isfinite(value) ? std::clamp(value, 0.0, 1.0) : 0.0; }

// 1 up to `full`, falling to 0 at `none`.
double ramp(double value, double full, double none) {
    if (!std::isfinite(value)) {
        return 0.0;
    }
    if (full == none) {
        return value <= full ? 1.0 : 0.0;
    }
    return std::clamp((none - value) / (none - full), 0.0, 1.0);
}

} // namespace

// ---- What a formula can ask ---------------------------------------------------------------

class GuidedRun::World : public FormulaWorld {
public:
    // `trial` counts the Containers that fit the first subject, latest first.
    World(const GuidedRun &run, std::size_t trial, double answer = 0.0) : run_(run) {
        for (std::size_t i = 0; i < run.running_->subjects.size(); ++i) {
            const auto fitting = run.candidates(run.running_->subjects[i]);
            const std::size_t which = i == 0 ? trial : 0;
            trials_.push_back(which < fitting.size() ? fitting[which] : nullptr);
        }
        answer_.number = answer;
    }

    const Formula *value(const std::string &name) const override {
        if (name == "answer") {
            return &answer_;
        }
        for (const auto &[known, formula] : run_.running_->values) {
            if (known == name) {
                return &formula;
            }
        }
        return nullptr;
    }

    double call(const std::string &function,
                std::span<const FormulaArgument> arguments) const override {
        const Database &database = *run_.lab_.database();
        const auto number = [&](std::size_t i) { return arguments[i].number; };
        const auto reagent = [&](std::size_t i) { return database.find_reagent(arguments[i].text); };
        const auto substance = [&](std::size_t i) -> const Substance & {
            return database.substance(*database.find_substance(arguments[i].text));
        };
        const RoomConditions &room = run_.lab_.processes()->room().conditions();

        if (function == "abs") return std::abs(number(0));
        if (function == "min" || function == "max") {
            double best = number(0);
            for (const FormulaArgument &one : arguments) {
                best = function == "min" ? std::min(best, one.number) : std::max(best, one.number);
            }
            return best;
        }
        if (function == "ramp") return ramp(number(0), number(1), number(2));
        if (function == "choose") return number(0) != 0.0 ? number(1) : number(2);
        if (function == "wearing") return run_.hazards_.wears(arguments[0].text);
        if (function == "weighed_clean") {
            // Before anything is in it, nobody can tell which one the experiment will be about.
            return std::ranges::any_of(run_.trace_.trials(), [&](const auto &trial) {
                return trial->weighed_empty_g > 0.0 &&
                       std::ranges::any_of(arguments, [&](const FormulaArgument &one) {
                           return trial->apparatus->id == one.text;
                       });
            });
        }
        if (function == "answered") return run_.answers_.contains(arguments[0].text);
        // What the student answered. No number until then, and no comparison with that is true.
        if (function == "given") {
            return run_.answer(arguments[0].text).value_or(std::nan(""));
        }
        if (function == "readings") {
            return static_cast<double>(std::ranges::count(run_.readings_, arguments[0].text,
                                                          &Reading::unit));
        }
        if (function == "room_temperature") return room.temperature_K;
        if (function == "room_pressure") return room.pressure_kPa;
        if (function == "gas_constant") return gas_constant_J_per_mol_K; // or L kPa/(mol K)
        if (function == "molar_mass") return substance(0).molar_mass_g;
        if (function == "heat_capacity") {
            return substance(0).heat_capacity_J_per_K.value_or(0.0) / substance(0).molar_mass_g;
        }
        if (function == "vapor_pressure") {
            const auto &antoine = substance(0).vapor_pressure;
            return antoine ? std::pow(10.0, antoine->a - antoine->b / (room.temperature_K +
                                                                       antoine->c))
                           : 0.0;
        }
        if (function == "strength") {
            for (const ReagentBottle &bottle : run_.lab_.bottles()) {
                if (&bottle.reagent() == reagent(0)) {
                    return bottle.strength();
                }
            }
            return 1.0;
        }
        if (function == "dissolved") {
            for (const DissolvedAmount &one : reagent(0)->dissolved) {
                if (&database.substance(one.substance) == &substance(1)) {
                    return one.mol_per_L;
                }
            }
            return 0.0;
        }

        const std::size_t which = subject(arguments[0].text);
        if (function == "trials") {
            return static_cast<double>(
                run_.candidates(run_.running_->subjects[which]).size());
        }
        const Trial *trial = trials_[which];
        if (trial == nullptr) {
            return function == "delay_to_tube" ? never_s : 0.0;
        }
        const Portion *portion =
            arguments.size() > 1 ? trial->portion(reagent(1)) : nullptr;
        if (function == "received") return portion != nullptr ? portion->received : 0.0;
        if (function == "weighed") return portion != nullptr && portion->weighed;
        if (function == "through") {
            double most = 0.0;
            for (std::size_t i = 2; i < arguments.size() && portion != nullptr; ++i) {
                for (const auto &[kind, amount] : portion->through) {
                    if (kind->id == arguments[i].text) {
                        most = std::max(most, amount / portion->received);
                    }
                }
            }
            return most;
        }
        if (function == "delay_to_tube") {
            return portion != nullptr && trial->connected_s >= 0.0
                       ? std::max(0.0, trial->connected_s - portion->arrived_s)
                       : never_s;
        }
        if (function == "is_kind") {
            return std::ranges::any_of(arguments.subspan(1), [&](const FormulaArgument &one) {
                return trial->apparatus->id == one.text;
            });
        }
        if (function == "holds") {
            const SubstanceIndex index = *database.find_substance(arguments[1].text);
            return index < trial->mol.size() ? trial->mol[index] : 0.0;
        }
        if (function == "probed") {
            return arguments[1].text == "pH" ? trial->pH_probe_s : trial->thermometer_s;
        }
        if (function == "pH_meter_ready") return trial->pH_ready_s;
        if (function == "balance_mass") return trial->weighed_g;
        if (function == "empty_mass") return trial->apparatus->mass_g;
        if (function == "weighed_empty") return trial->weighed_empty_g;
        if (function == "gas_volume") return trial->gas_mL;
        if (function == "trapped_air") return trial->air_mL;
        if (function == "escaped_gas") return trial->escaped_mL;

        // Since the last of the Reagents the subject is about came in.
        const Portion *last = nullptr;
        for (const Reagent *one : run_.running_->subjects[which].receives) {
            const Portion *next = trial->portion(one);
            if (next != nullptr && (last == nullptr || next->arrived_s >= last->arrived_s)) {
                last = next;
            }
        }
        if (last == nullptr) {
            return 0.0;
        }
        if (function == "stirred") return trial->stirred_s - last->stirred_before_s;
        if (function == "thermometer_ready") return last->had_thermometer;
        if (function == "start_temperature") return last->before_K;
        // extreme_temperature, as far as a thermometer that was in there could show it
        return last->highest_K - last->before_K >= last->before_K - last->lowest_K
                   ? last->highest_shown_K()
                   : last->lowest_shown_K();
    }

private:
    std::size_t subject(const std::string &name) const {
        const auto &all = run_.running_->subjects;
        return static_cast<std::size_t>(std::ranges::find(all, name, &GuidedSubject::name) -
                                        all.begin());
    }

    const GuidedRun &run_;
    std::vector<const Trial *> trials_;
    Formula answer_;
};

// ---- Reading the files --------------------------------------------------------------------

namespace {

class Reader {
public:
    Reader(const std::string &file, const Database &database) : file_(file), database_(database) {}

    GuidedExperiment read(const Json &root) {
        one_.id = need(root, "id");
        one_.title = need(root, "title");
        one_.objective = need(root, "objective");
        one_.background = need(root, "background");
        for (const Json &need_ : root["needs"].list()) {
            read_need(need_);
        }
        for (const Json &entry : root["answers"].list()) {
            answer_ids_.insert(entry["id"].text());
        }
        for (const auto &[name, entry] : root["subjects"].members()) {
            GuidedSubject subject;
            subject.name = name;
            for (const std::string &kind : entry["kinds"].texts()) {
                if (const Apparatus *found = database_.find_apparatus(kind)) {
                    subject.kinds.push_back(found);
                } else {
                    complain("there is no Apparatus " + kind);
                }
            }
            for (const std::string &id : entry["receives"].texts()) {
                if (const Reagent *found = database_.find_reagent(id)) {
                    subject.receives.push_back(found);
                } else {
                    complain("there is no Reagent " + id);
                }
            }
            one_.subjects.push_back(std::move(subject));
        }
        // A value may use only those above it, so none can depend on itself.
        for (const auto &[name, entry] : root["values"].members()) {
            Formula formula;
            if (entry.is_text()) {
                formula = read_formula(entry);
            } else {
                formula.number = entry.number(std::nan(""));
                if (!std::isfinite(formula.number)) {
                    complain("the value " + name + " is no number");
                }
            }
            one_.values.emplace_back(name, std::move(formula));
        }
        for (const Json &entry : root["steps"].list()) {
            one_.steps.push_back({need(entry, "id"), need(entry, "text"), need(entry, "hint"),
                                  read_formula(entry["done"])});
        }
        for (const Json &entry : root["answers"].list()) {
            GuidedAnswer answer;
            answer.id = need(entry, "id");
            answer.prompt = need(entry, "prompt");
            answer.name = need(entry, "name");
            answer.unit = need(entry, "unit");
            answer.points = number(entry, "points");
            answer.expected = read_formula(entry["expected"]);
            answer.within = number(entry, "within");
            answer.nothing_beyond = number(entry, "nothing_beyond");
            answer.right = need(entry, "right");
            answer.close = need(entry, "close");
            answer.wrong = need(entry, "wrong");
            for (const Json &slip : entry["mistakes"].list()) {
                answer.mistakes.push_back({read_formula(slip["answer_is"]), number(slip, "share"),
                                           need(slip, "comment")});
            }
            for (const Json &caveat : entry["caveats"].list()) {
                answer.caveats.push_back({read_formula(caveat["when"]), number(caveat, "share"),
                                          need(caveat, "comment")});
            }
            one_.answers.push_back(std::move(answer));
        }
        const Json grading = root["grading"];
        double points = one_.safety_points = number(grading, "safety_points");
        for (const Json &entry : grading["technique"].list()) {
            GuidedSkill skill;
            skill.name = need(entry, "name");
            skill.points = number(entry, "points");
            skill.score = read_formula(entry["score"]);
            for (const Json &comment : entry["comments"].list()) {
                GuidedComment text;
                text.text = need(comment, "text");
                if (comment["when"]) {
                    text.when = read_formula(comment["when"]);
                }
                skill.comments.push_back(std::move(text));
            }
            points += skill.points;
            one_.technique.push_back(std::move(skill));
        }
        for (const GuidedAnswer &answer : one_.answers) {
            points += answer.points;
        }
        if (std::abs(points - 100.0) > 1e-9) {
            complain("the points add up to " + number_text(points, 2) + " and not to 100");
        }
        if (one_.subjects.empty() || one_.steps.empty() || one_.answers.empty()) {
            complain("subjects, steps and answers are needed");
        }
        return std::move(one_);
    }
    const std::string &errors() const { return errors_; }

private:
    void complain(const std::string &what) { errors_ += file_ + ": " + what + "\n"; }
    std::string need(const Json &from, const char *name) {
        std::string text = from[name].text();
        if (text.empty()) {
            complain(std::string(name) + " is missing");
        }
        return text;
    }
    double number(const Json &from, const char *name) {
        const double value = from[name].number(std::nan(""));
        if (!std::isfinite(value) || value < 0.0) {
            complain(std::string(name) + " must be a number from 0");
            return 0.0;
        }
        return value;
    }
    void read_need(const Json &entry) {
        Record record;
        const double count = entry["count"].number(1.0);
        if (const Json apparatus = entry["apparatus"]) {
            const Apparatus *found = database_.find_apparatus(apparatus.text());
            if (found == nullptr) {
                complain("there is no Apparatus " + apparatus.text());
                return;
            }
            record.set("kind", "apparatus").set("id", found->id).set("name", found->name);
        } else {
            const Reagent *found = database_.find_reagent(entry["reagent"].text());
            if (found == nullptr) {
                complain("there is no Reagent " + entry["reagent"].text());
                return;
            }
            record.set("kind", "reagent").set("id", found->id).set("name", found->name);
        }
        record.set("count", static_cast<int>(count)).set("use", entry["use"].text());
        one_.needs.emplace_back(std::move(record));
    }
    Formula read_formula(const Json &entry) {
        if (entry.is_number()) {
            Formula formula;
            formula.number = entry.number();
            return formula;
        }
        std::string error;
        Formula formula = Formula::parse(entry.text(), error);
        if (!error.empty()) {
            complain(error);
        } else {
            check(formula);
        }
        return formula;
    }
    bool is_value(const std::string &name) const {
        return name == "answer" ||
               std::ranges::any_of(one_.values,
                                   [&](const auto &value) { return value.first == name; });
    }
    void check(const Formula &formula) {
        if (formula.kind == Formula::Kind::name && !is_value(formula.text)) {
            complain("there is no value " + formula.text);
        }
        if (formula.kind == Formula::Kind::text) {
            complain("the text '" + formula.text + "' is no number");
        }
        if (formula.kind != Formula::Kind::call) {
            for (const Formula &part : formula.parts) {
                check(part);
            }
            return;
        }
        const auto known = std::ranges::find_if(
            functions, [&](const Function &one) { return formula.text == one.name; });
        if (known == std::end(functions)) {
            complain("there is no function " + formula.text);
            return;
        }
        std::string kinds = known->arguments;
        const bool repeats = kinds.ends_with('+');
        if (repeats) {
            kinds.pop_back();
        }
        if (formula.parts.size() < kinds.size() ||
            (!repeats && formula.parts.size() > kinds.size())) {
            complain(formula.text + " has the wrong number of arguments");
            return;
        }
        for (std::size_t i = 0; i < formula.parts.size(); ++i) {
            const Formula &part = formula.parts[i];
            const char kind = kinds[std::min(i, kinds.size() - 1)];
            if (kind == 'n') {
                check(part);
                continue;
            }
            const bool is_text =
                part.kind == Formula::Kind::text || part.kind == Formula::Kind::name;
            const auto is_subject = [&] {
                return std::ranges::find(one_.subjects, part.text, &GuidedSubject::name) !=
                       one_.subjects.end();
            };
            const bool fits =
                is_text &&
                (kind == 's'   ? is_subject()
                 : kind == 'r' ? database_.find_reagent(part.text) != nullptr
                 : kind == 'x' ? database_.find_substance(part.text).has_value()
                 : kind == 'a' ? database_.find_apparatus(part.text) != nullptr
                 : kind == 'i' ? answer_ids_.contains(part.text)
                 : kind == 't' ? std::set<std::string>{"goggles", "gloves", "lab_coat", "pH",
                                                       "temperature"}
                                     .contains(part.text)
                               : true);
            if (!fits) {
                complain(formula.text + " cannot be asked about '" + part.text + "'");
            }
        }
    }

    std::string file_;
    const Database &database_;
    GuidedExperiment one_;
    std::set<std::string> answer_ids_;
    std::string errors_;
};

} // namespace

std::string GuidedRun::load(std::span<const DataFile> files, const Database &database) {
    running_ = nullptr;
    experiments_.clear();
    std::string wrong;
    for (const DataFile &file : files) {
        if (!file.name.starts_with("experiments/")) {
            continue;
        }
        const detail::JsonDocument document(file.text);
        Reader reader(file.name, database);
        GuidedExperiment experiment = reader.read(document.root());
        wrong += reader.errors();
        if (knows(experiment.id)) {
            wrong += file.name + ": the id " + experiment.id + " is used twice\n";
        }
        experiments_.push_back(std::move(experiment));
    }
    return wrong;
}

bool GuidedRun::knows(std::string_view id) const {
    return std::ranges::find(experiments_, id, &GuidedExperiment::id) != experiments_.end();
}

List GuidedRun::catalog() const {
    List list;
    for (const GuidedExperiment &one : experiments_) {
        list.push_back(Record()
                           .set("id", one.id)
                           .set("title", one.title)
                           .set("objective", one.objective)
                           .set("background", one.background)
                           .set("needs", one.needs)
                           .set("steps", static_cast<int>(one.steps.size())));
    }
    return list;
}

// ---- During the Session -------------------------------------------------------------------

std::vector<const Trial *> GuidedRun::candidates(const GuidedSubject &subject) const {
    std::vector<const Trial *> fitting;
    long most = 1;
    const auto &trials = trace_.trials();
    for (auto one = trials.rbegin(); one != trials.rend(); ++one) {
        const Trial &trial = **one;
        if (std::ranges::find(subject.kinds, trial.apparatus) == subject.kinds.end()) {
            continue;
        }
        const long matches = std::ranges::count_if(subject.receives, [&](const Reagent *reagent) {
            return trial.portion(reagent) != nullptr;
        });
        if (matches > most) {
            most = matches;
            fitting.clear();
        }
        if (matches == most) {
            fitting.push_back(&trial);
        }
    }
    return fitting;
}

void GuidedRun::on_entry(const Record &entry) {
    const std::string kind = entry.text("entry");
    if (kind == "session") {
        const auto found =
            std::ranges::find(experiments_, entry.text("guided"), &GuidedExperiment::id);
        running_ = found != experiments_.end() ? &*found : nullptr;
        done_.assign(running_ != nullptr ? running_->steps.size() : 0, false);
        answers_.clear();
        readings_.clear();
        notes_.clear();
        finished_ = false;
        parts_.clear();
        has_news_ = false;
        steps_ = 0;
        return;
    }
    if (kind != "action" || !entry.flag("ok")) {
        return;
    }
    const std::string action = entry.text("action");
    if (action == "write_note") {
        notes_.push_back({entry.number("time"), entry.text("text")});
    } else if (action == "record_reading") {
        readings_.push_back({entry.number("time"), entry.text("label"), entry.number("value"),
                             entry.text("unit"), entry.text("written")});
    }
    has_news_ = true;
}

void GuidedRun::on_step(double) {
    if (++steps_ % steps_per_look == 0 || has_news_) {
        has_news_ = false;
        follow_steps();
    }
}

void GuidedRun::follow_steps() {
    if (running_ == nullptr || finished_ || !lab_.is_running()) {
        return;
    }
    const std::size_t trials =
        std::max<std::size_t>(1, candidates(running_->subjects.front()).size());
    std::vector<World> worlds;
    for (std::size_t i = 0; i < trials; ++i) {
        worlds.emplace_back(*this, i);
    }
    for (std::size_t i = 0; i < done_.size(); ++i) {
        const GuidedStep &step = running_->steps[i];
        if (!done_[i] && std::ranges::any_of(worlds, [&](const World &world) {
                return evaluate(step.done, world) != 0.0;
            })) {
            done_[i] = true;
            lab_.raise("step_done", 0, "Done: " + step.text,
                       Record().set("step", static_cast<int>(i)).set("id", step.id));
        }
    }
}

Record GuidedRun::state() const {
    if (running_ == nullptr) {
        return {};
    }
    List steps;
    for (std::size_t i = 0; i < done_.size(); ++i) {
        const GuidedStep &step = running_->steps[i];
        steps.push_back(Record()
                            .set("id", step.id)
                            .set("text", step.text)
                            .set("hint", step.hint)
                            .set("done", static_cast<bool>(done_[i])));
    }
    List answers;
    for (const GuidedAnswer &one : running_->answers) {
        const auto value = answer(one.id);
        answers.push_back(Record()
                              .set("id", one.id)
                              .set("prompt", one.prompt)
                              .set("unit", one.unit)
                              .set("value", value ? Value(*value) : Value()));
    }
    // The first one still open; the number of steps when all are done.
    const auto next = std::ranges::find(done_, false) - done_.begin();
    return Record()
        .set("id", running_->id)
        .set("title", running_->title)
        .set("objective", running_->objective)
        .set("background", running_->background)
        .set("step", static_cast<int>(next))
        .set("steps", std::move(steps))
        .set("answers", std::move(answers))
        .set("finished", finished_);
}

std::optional<double> GuidedRun::answer(std::string_view id) const {
    const auto found = answers_.find(id);
    return found != answers_.end() ? std::optional(found->second) : std::nullopt;
}

ActionResult GuidedRun::submit(std::string_view id, double value) {
    if (running_ == nullptr) {
        return {false, "There are no answers to give in the Sandbox.", {}};
    }
    if (finished_) {
        return {false, "This Guided Experiment has been graded already.", {}};
    }
    if (std::ranges::find(running_->answers, id, &GuidedAnswer::id) == running_->answers.end()) {
        return {false, "Nobody asked for that.", {}};
    }
    if (!std::isfinite(value)) {
        return {false, "Give a number.", {}};
    }
    answers_.insert_or_assign(std::string(id), value);
    return {};
}

// ---- Grading ------------------------------------------------------------------------------

std::vector<GuidedRun::Part> GuidedRun::grade(std::size_t trial) const {
    std::vector<Part> parts;
    const World world(*this, trial);
    for (const GuidedAnswer &one : running_->answers) {
        Part part{one.name, 0.0, one.points, "You gave no answer."};
        if (const auto given = answer(one.id)) {
            const double expected = evaluate(one.expected, world);
            const auto off = [&](double value) {
                return std::isfinite(value) && value != 0.0
                           ? std::abs(*given - value) / std::abs(value)
                           : HUGE_VAL;
            };
            const double share = ramp(off(expected), one.within, one.nothing_beyond);
            if (!std::isfinite(off(expected))) {
                part.comment = "There is nothing in your work this answer could come from.";
            } else {
                part.score = share * one.points;
                part.comment = share == 1.0  ? one.right
                               : share > 0.0 ? one.close
                                             : one.wrong;
                for (const GuidedMistake &slip : one.mistakes) {
                    const double score = slip.share * one.points *
                                         ramp(off(evaluate(slip.value, world)), one.within,
                                              one.nothing_beyond);
                    if (score > part.score) {
                        part.score = score;
                        part.comment = slip.comment;
                    }
                }
                // Right by what was measured, but the measurement itself had failed.
                for (const GuidedCaveat &caveat : one.caveats) {
                    if (part.score > 0.0 && evaluate(caveat.when, world) != 0.0) {
                        part.score *= clamp01(caveat.share);
                        part.comment = caveat.comment;
                        break;
                    }
                }
            }
        }
        parts.push_back(std::move(part));
    }
    for (const GuidedSkill &skill : running_->technique) {
        Part part{skill.name, clamp01(evaluate(skill.score, world)) * skill.points, skill.points,
                  ""};
        for (const GuidedComment &comment : skill.comments) {
            if (!comment.when || evaluate(*comment.when, world) != 0.0) {
                part.comment = comment.text;
                break;
            }
        }
        parts.push_back(std::move(part));
    }
    const double safety = hazards_.score();
    parts.push_back({"Safety", safety / 100.0 * running_->safety_points, running_->safety_points,
                     safety >= 100.0 ? "You worked safely all the time."
                     : safety >= 80.0
                         ? "You worked safely most of the time. The report says what cost points."
                         : "Safety needs more care. The report says what went wrong."});
    return parts;
}

double GuidedRun::total() const {
    double sum = 0.0;
    for (const Part &part : parts_) {
        sum += part.score;
    }
    return sum;
}

ActionResult GuidedRun::finish() {
    if (running_ == nullptr) {
        return {false, "There is nothing to grade in the Sandbox.", {}};
    }
    if (!finished_) {
        // A student who did it more than once is judged by the trial that fits the answers best.
        const std::size_t trials =
            std::max<std::size_t>(1, candidates(running_->subjects.front()).size());
        double best = -1.0;
        for (std::size_t i = 0; i < trials; ++i) {
            std::vector<Part> parts = grade(i);
            double sum = 0.0;
            for (const Part &part : parts) {
                sum += part.score;
            }
            if (sum > best) {
                best = sum;
                parts_ = std::move(parts);
            }
        }
        finished_ = true;
    }
    List parts;
    for (const Part &part : parts_) {
        parts.push_back(Record()
                            .set("name", part.name)
                            .set("score", part.score)
                            .set("max", part.max)
                            .set("comment", part.comment));
    }
    ActionResult result;
    result.fields.set("total", total()).set("parts", std::move(parts));
    return result;
}

} // namespace chemlab
