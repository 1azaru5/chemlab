#pragma once

// Guided Experiments: reads data/experiments, recognizes the steps from what the student does,
// keeps the answers, readings and notes, and grades. The format is described in
// docs/ARCHITECTURE.md; the formulas are in guided_formula.h.

#include "guided_formula.h"
#include "guided_trace.h"
#include "hazard_watch.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace chemlab {

struct GuidedComment { // the first one whose formula holds, or that has none
    std::optional<Formula> when;
    std::string text;
};

struct GuidedSubject { // the Container an experiment is about, whichever the student takes
    std::string name;
    std::vector<const Apparatus *> kinds;
    std::vector<const Reagent *> receives;
};

struct GuidedStep {
    std::string id, text, hint;
    Formula done;
};

struct GuidedMistake {
    Formula value;
    double share = 0.0;
    std::string comment;
};

// When the work itself had failed, although the answer follows from it.
struct GuidedCaveat {
    Formula when;
    double share = 0.0; // of the points that are left
    std::string comment;
};

struct GuidedAnswer {
    std::string id, prompt, unit, name;
    double points = 0.0;
    Formula expected;
    double within = 0.0, nothing_beyond = 0.0; // relative
    std::string right, close, wrong;
    std::vector<GuidedMistake> mistakes;
    std::vector<GuidedCaveat> caveats;
};

struct GuidedSkill {
    std::string name;
    double points = 0.0;
    Formula score; // 0 to 1
    std::vector<GuidedComment> comments;
};

struct GuidedExperiment {
    std::string id, title, objective, background;
    List needs;
    std::vector<GuidedSubject> subjects;
    std::vector<std::pair<std::string, Formula>> values;
    std::vector<GuidedStep> steps;
    std::vector<GuidedAnswer> answers;
    std::vector<GuidedSkill> technique;
    double safety_points = 0.0;
};

class GuidedRun : public LabObserver {
public:
    struct Reading {
        double time = 0.0;
        std::string label;
        double value = 0.0;
        std::string unit;
        std::string written; // as the student wrote it, with its zeros at the end
    };
    struct Note {
        double time = 0.0;
        std::string text;
    };
    struct Part {
        std::string name;
        double score = 0.0, max = 0.0;
        std::string comment;
    };

    GuidedRun(Lab &lab, const Trace &trace, const HazardWatch &hazards)
        : lab_(lab), trace_(trace), hazards_(hazards) {}

    std::string load(std::span<const DataFile> files, const Database &database);
    List catalog() const;
    bool knows(std::string_view id) const;

    void on_entry(const Record &entry) override;
    void on_step(double seconds) override;

    Record state() const; // empty in the Sandbox
    ActionResult submit(std::string_view id, double value);
    // Once graded, it stays that way.
    ActionResult finish();

    const GuidedExperiment *experiment() const { return running_; }
    std::optional<double> answer(std::string_view id) const;
    const std::vector<Reading> &readings() const { return readings_; }
    const std::vector<Note> &notes() const { return notes_; }
    bool is_finished() const { return finished_; }
    const std::vector<Part> &parts() const { return parts_; }
    double total() const;

private:
    class World;
    std::vector<const Trial *> candidates(const GuidedSubject &subject) const;
    std::vector<Part> grade(std::size_t trial) const;
    void follow_steps();

    Lab &lab_;
    const Trace &trace_;
    const HazardWatch &hazards_;
    std::vector<GuidedExperiment> experiments_;

    const GuidedExperiment *running_ = nullptr;
    std::vector<bool> done_;
    std::map<std::string, double, std::less<>> answers_;
    std::vector<Reading> readings_;
    std::vector<Note> notes_;
    bool finished_ = false;
    std::vector<Part> parts_;
    bool has_news_ = false;
    int steps_ = 0;
};

} // namespace chemlab
