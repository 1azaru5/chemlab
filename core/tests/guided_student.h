#pragma once

// A student at a Guided Experiment, who only does what the game lets a student do: moves things,
// reads instruments and marks on the glass, and calculates from what was read.

#include "lab_session.h"

#include <cmath>
#include <map>
#include <string>

namespace session {

struct Student {
    chemlab::Lab lab;

    explicit Student(std::string_view experiment, std::uint64_t seed = 3) {
        static const std::vector<chemlab::DataFile> files = real::files();
        REQUIRE(lab.load_data(files) == "");
        REQUIRE(lab.start_session({.seed = seed, .guided = std::string(experiment)}).ok);
    }

    static const chemlab::ActionResult &done(const chemlab::ActionResult &result) {
        CHECK_MESSAGE(result.ok, result.message);
        return result;
    }
    void dress() {
        for (const char *item : {"goggles", "gloves", "lab_coat"}) {
            done(lab.wear(item, true));
        }
    }
    int take(std::string_view apparatus) {
        const int id = lab.place(apparatus);
        REQUIRE_MESSAGE(id > 0, "no Apparatus " << std::string(apparatus));
        return id;
    }
    int take(std::string_view apparatus, std::string_view reagent, double quantity) {
        const int id = take(apparatus);
        done(lab.add_reagent(id, reagent, quantity));
        return id;
    }
    void wait(double seconds) { lab.advance(seconds); }
    void wait_long(double seconds) {
        done(lab.set_time_scale(60));
        lab.advance(seconds / 60.0);
        done(lab.set_time_scale(1));
    }
    double read(int instrument) {
        wait(1.0); // or it still shows what was there before
        for (int i = 0; i < 60 && !lab.read(instrument).fields.flag("stable"); ++i) {
            wait(1.0);
        }
        return lab.read(instrument).number("value");
    }
    // Reads the meniscus on the glass, to half a division.
    double level(int id) const {
        const chemlab::Apparatus &glass = *lab.find(id)->apparatus;
        const double half = glass.graduations->step_mL / 2.0;
        const double mL = glass.graduations->reads_from_top
                              ? glass.capacity_mL - lab.state(id).number("volume_mL")
                              : lab.find(id)->container->is_inverted()
                                    ? lab.state(id).number("gas_volume_mL")
                                    : lab.state(id).number("volume_mL");
        return std::round(mL / half) * half;
    }
    double write(const char *label, double value, const char *unit) {
        done(lab.record_reading(label, value, unit));
        return value;
    }

    std::map<std::string, double> score; // by part, once graded
    std::map<std::string, std::string> comment;
    double grade() {
        const chemlab::ActionResult result = lab.finish_guided();
        REQUIRE(result.ok);
        double sum = 0.0, max = 0.0;
        for (const chemlab::Value &value : std::get<chemlab::List>(result.fields.find("parts")->is)) {
            const auto &part = std::get<chemlab::Record>(value.is);
            score[part.text("name")] = part.number("score") / part.number("max");
            comment[part.text("name")] = part.text("comment");
            sum += part.number("score");
            max += part.number("max");
            CHECK_FALSE(part.text("comment").empty());
            INFO(part.text("name") << " " << part.number("score") << " of " << part.number("max")
                                   << ": " << part.text("comment"));
            CHECK(part.number("score") <= part.number("max"));
        }
        CHECK(max == doctest::Approx(100.0));
        CHECK(sum == doctest::Approx(result.number("total")));
        return sum;
    }
    // Everything lost points in, and nothing else did.
    void lost_only_in(std::initializer_list<const char *> names) {
        for (const auto &[name, share] : score) {
            const bool expected = std::ranges::find(names, name) != names.end();
            CHECK_MESSAGE((share < 0.999) == expected, name << ": " << share << ", " << comment[name]);
        }
    }
    int steps_done() const {
        int number = 0;
        const chemlab::Record state = lab.guided_state();
        for (const chemlab::Value &step : std::get<chemlab::List>(state.find("steps")->is)) {
            const auto &one = std::get<chemlab::Record>(step.is);
            number += one.flag("done") ? 1 : 0;
            if (!one.flag("done")) {
                MESSAGE("not done: " << one.text("id"));
            }
        }
        return number;
    }
    int steps() const {
        return static_cast<int>(
            std::get<chemlab::List>(lab.guided_state().find("steps")->is).size());
    }
    double strength(std::string_view reagent) const {
        for (const chemlab::ReagentBottle &bottle : lab.bottles()) {
            if (bottle.reagent().id == reagent) {
                return bottle.strength();
            }
        }
        return 0.0;
    }
};

} // namespace session
