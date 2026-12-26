#pragma once

// A Lab with the real data and a Session, for tests of what a student does.

#include "real_data.h"

#include "chemlab/lab.h"

#include <initializer_list>
#include <string>
#include <string_view>

namespace session {

struct Bench {
    chemlab::Lab lab;

    explicit Bench(std::uint64_t seed = 1, double ambient_C = 25.0) {
        static const std::vector<chemlab::DataFile> files = real::files();
        REQUIRE(lab.load_data(files) == "");
        REQUIRE(lab.start_session({.seed = seed, .guided = "", .ambient_C = ambient_C}).ok);
    }

    int place(std::string_view apparatus) {
        const int id = lab.place(apparatus);
        REQUIRE_MESSAGE(id > 0, "no Apparatus " << std::string(apparatus));
        return id;
    }
    // A new Apparatus with Reagents in it.
    int with(std::string_view apparatus,
             std::initializer_list<std::pair<const char *, double>> reagents) {
        const int id = place(apparatus);
        for (const auto &[reagent, quantity] : reagents) {
            done(lab.add_reagent(id, reagent, quantity));
        }
        return id;
    }
    // In simulated seconds at true speed.
    void wait(double seconds) { lab.advance(seconds); }

    static const chemlab::ActionResult &done(const chemlab::ActionResult &result) {
        CHECK_MESSAGE(result.ok, result.message);
        return result;
    }
    const chemlab::Contents &contents(int id) const {
        return lab.find(id)->container->container().contents;
    }
    double mol(int id, std::string_view substance) const {
        return contents(id).amount(real::index_of(substance));
    }
    double celsius(int id) const { return contents(id).temperature_K() - chemlab::zero_celsius_K; }
    double volume_mL(int id) const { return lab.state(id).number("volume_mL"); }
};

inline void refused(const chemlab::ActionResult &result, std::string_view word) {
    CHECK_FALSE(result.ok);
    CHECK_MESSAGE(result.message.find(word) != std::string::npos,
                  "\"" << result.message << "\" does not say \"" << std::string(word) << '"');
}

inline int count(const chemlab::List &events, std::string_view type) {
    int number = 0;
    for (const chemlab::Value &event : events) {
        number += std::get<chemlab::Record>(event.is).text("type") == type ? 1 : 0;
    }
    return number;
}

} // namespace session
