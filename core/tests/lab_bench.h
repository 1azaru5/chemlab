#pragma once

// A small lab for tests of what happens over time: Processes with the real data, a bottle of
// every Reagent, and the balances of matter and energy over everything there is.

#include "real_data.h"

#include "chemlab/constants.h"
#include "chemlab/processes.h"
#include "chemlab/transfer.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace lab {

inline const chemlab::Apparatus &apparatus(std::string_view id) {
    const chemlab::Apparatus *found = real::database().find_apparatus(id);
    REQUIRE_MESSAGE(found != nullptr, "no Apparatus " << std::string(id));
    return *found;
}

inline chemlab::ReagentBottle bottle(std::string_view id, double celsius = 25.0) {
    const chemlab::Reagent *found = real::database().find_reagent(id);
    REQUIRE_MESSAGE(found != nullptr, "no Reagent " << std::string(id));
    return {real::database(), *found, chemlab::zero_celsius_K + celsius};
}

struct Bench {
    explicit Bench(const chemlab::RoomConditions &room = {}) : processes(real::database(), room) {}

    chemlab::Processes processes;
    std::vector<chemlab::ActiveContainer *> all;

    chemlab::ActiveContainer &add(std::string_view id) {
        all.push_back(&processes.add(apparatus(id)));
        return *all.back();
    }
    void give(chemlab::ActiveContainer &to, std::string_view reagent, double quantity,
              double celsius = 25.0) {
        const chemlab::Move move =
            chemlab::add_reagent(bottle(reagent, celsius),
                                 {to.touch(), processes.bench()}, quantity);
        REQUIRE_MESSAGE(move.ok(), chemlab::explain(move.refusal));
    }
    double pour(chemlab::ActiveContainer &from, chemlab::ActiveContainer &to, double volume_mL) {
        return chemlab::pour(from.touch(), {to.touch(), processes.bench()}, volume_mL).moved;
    }

    // Of every Element, in all Containers, on the bench and given to the room.
    std::vector<double> elements() {
        const chemlab::Database &database = real::database();
        std::vector<double> totals(database.elements().size(), 0.0);
        for (const chemlab::ActiveContainer *active : all) {
            active->container().contents.add_elements_to(totals);
        }
        processes.bench().add_elements_to(totals);
        chemlab::Contents room(database);
        const auto received = processes.room().received_mol();
        for (std::size_t i = 0; i < received.size(); ++i) {
            room.amounts()[i] = received[i];
        }
        room.add_elements_to(totals);
        return totals;
    }
    // Enthalpy of all that, less the heat that came from burners and hot plates.
    double energy_J() {
        double sum = processes.bench().enthalpy_J() + processes.room().received_J();
        for (const chemlab::ActiveContainer *active : all) {
            sum += active->container().contents.enthalpy_J() +
                   active->container().wall_enthalpy_J() - active->state().heat_from_sources_J;
        }
        return sum;
    }
};

inline double mol(const chemlab::ActiveContainer &active, std::string_view substance) {
    return active.container().contents.amount(real::index_of(substance));
}
inline double celsius(const chemlab::ActiveContainer &active) {
    return active.container().contents.temperature_K() - chemlab::zero_celsius_K;
}

} // namespace lab
