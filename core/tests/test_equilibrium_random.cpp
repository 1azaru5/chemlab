// Whatever a student mixes, the solver finds the equilibrium, and nothing appears or vanishes.
//
// Every answer is checked by EquilibriumCheck, which works everything out again from the amounts.
// CHEMLAB_RANDOM_SOLVES and CHEMLAB_RANDOM_SEED ask for more or for other ones.

#include "doctest.h"
#include "equilibrium_check.h"
#include "random_contents.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace chemlab;

namespace {

// 100,000 for both activity models together. The sanitizers make each one many times slower.
#ifdef __SANITIZE_ADDRESS__
constexpr unsigned long long solves_per_model = 2000;
#else
constexpr unsigned long long solves_per_model = 50000;
#endif

unsigned long long from_environment(const char *name, unsigned long long otherwise) {
    const char *text = std::getenv(name);
    return text == nullptr ? otherwise : std::strtoull(text, nullptr, 10);
}

std::string listing(const Contents &contents) {
    const Database &database = real::database();
    std::string text;
    char line[128];
    std::snprintf(line, sizeof line, "%.17g K", contents.temperature_K());
    text += line;
    for (std::size_t i = 0; i < database.substances().size(); ++i) {
        const auto index = static_cast<SubstanceIndex>(i);
        if (contents.amount(index) != 0.0) {
            std::snprintf(line, sizeof line, ", %s %.17g", database.substance(index).id.c_str(),
                          contents.amount(index));
            text += line;
        }
    }
    return text;
}

void run(ActivityModel model, unsigned long long solves, unsigned long long seed) {
    EquilibriumSolver solver(real::database(), model);
    EquilibriumCheck check(real::database(), model);
    RandomContents random(seed);
    constexpr std::size_t count = 8;
    std::vector<Contents> contents;
    std::vector<Speciation> speciations;
    for (std::size_t i = 0; i < count; ++i) {
        contents.push_back(random.any_contents());
        speciations.emplace_back(solver);
    }
    const bool verbose = std::getenv("CHEMLAB_RANDOM_VERBOSE") != nullptr;

    EquilibriumErrors worst;
    unsigned long long failures = 0, all_steps = 0, warm_steps = 0, warm = 0, bad = 0;
    std::vector<unsigned long long> histogram(12);
    for (unsigned long long n = 0; n < solves; ++n) {
        const std::size_t i = random.random()() % count;
        if (random.random()() % 4 == 0) {
            contents[i] = random.any_contents();
            speciations[i] = Speciation(solver);
        } else {
            random.disturb(contents[i], contents[random.random()() % count]);
        }
        // Much more than a flood would fill the Lab with salt.
        const Contents start = contents[i];
        const bool was_warm = speciations[i].known();
        check.before(contents[i]);
        const SolveResult result = solver.equilibrate_isothermal(contents[i], speciations[i]);
        if (result != SolveResult::solved) {
            ++failures;
            if (verbose && failures <= 10) {
                std::printf("FAILED %llu (%s, %d steps): %s\n", n, was_warm ? "warm" : "cold",
                            solver.steps(), listing(start).c_str());
            }
            contents[i] = random.any_contents();
            speciations[i] = Speciation(solver);
            continue;
        }
        all_steps += static_cast<unsigned long long>(solver.steps());
        histogram[std::min<std::size_t>(static_cast<std::size_t>(std::log2(solver.steps())), 11)]++;
        if (was_warm) {
            ++warm;
            warm_steps += static_cast<unsigned long long>(solver.steps());
        }
        if (verbose && solver.steps() > 1000) {
            std::printf("SLOW %llu (%s, %d steps): %s\n", n, was_warm ? "warm" : "cold",
                        solver.steps(), listing(start).c_str());
        }
        const EquilibriumErrors errors = check.after(contents[i], speciations[i]);
        const bool wrong = !(errors.elements < 1e-9 && errors.charge < 1e-9 &&
                             errors.mass_action < 1e-6 && errors.solids < 1e-6 &&
                             errors.water_activity < 1.0 && errors.pH < 1e-6 &&
                             errors.least_amount >= 0.0);
        if (wrong) {
            ++bad;
            if (verbose && bad <= 10) {
                std::printf("WRONG %llu (%s, %d steps) elements %.3g (%s) charge %.3g mass action %.3g (%s) solids %.3g (%s) "
                            "water %.3g pH %.3g least %.3g: %s\n",
                            n, was_warm ? "warm" : "cold", solver.steps(), errors.elements, errors.element.c_str(), errors.charge, errors.mass_action,
                            errors.mass_action_of.c_str(), errors.solids, errors.solid.c_str(),
                            errors.water_activity, errors.pH, errors.least_amount,
                            listing(start).c_str());
            }
        }
        worst.elements = std::max(worst.elements, errors.elements);
        worst.charge = std::max(worst.charge, errors.charge);
        worst.mass_action = std::max(worst.mass_action, errors.mass_action);
        worst.solids = std::max(worst.solids, errors.solids);
        worst.water_activity = std::max(worst.water_activity, errors.water_activity);
        worst.pH = std::max(worst.pH, errors.pH);
        worst.least_amount = std::min(worst.least_amount, errors.least_amount);
    }
    std::printf("%llu solves, %llu failures, %llu wrong; steps %.2f on average, %.2f warm\n", solves,
                failures, bad, double(all_steps) / double(solves), double(warm_steps) / double(warm));
    std::printf("worst: elements %.3g charge %.3g mass action %.3g solids %.3g water %.3g pH %.3g least %.3g\n",
                worst.elements, worst.charge, worst.mass_action, worst.solids, worst.water_activity,
                worst.pH, worst.least_amount);
    for (std::size_t h = 0; h < histogram.size(); ++h) {
        std::printf(" %d+:%llu", 1 << h, histogram[h]);
    }
    std::printf("\n");
    CHECK(failures == 0);
    CHECK(bad == 0);
}

} // namespace

TEST_CASE("random Contents reach equilibrium") {
    const unsigned long long solves = from_environment("CHEMLAB_RANDOM_SOLVES", solves_per_model);
    const unsigned long long seed = from_environment("CHEMLAB_RANDOM_SEED", 1);
    run(ActivityModel::debye_huckel, solves, seed);
    run(ActivityModel::ideal, solves, seed + 1);
}
