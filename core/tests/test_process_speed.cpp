// What a step of time costs. Run it with tools/alone.sh build/core/core/test_process_speed.
// The budgets are for LabSimulation.advance in ARCHITECTURE.md: 2 ms a frame at true speed and
// 4 ms at 60 times that, with 12 active Containers. This test only fails far beyond them, so
// that a busy computer does not break the build.

#include "doctest.h"
#include "lab_bench.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

using namespace chemlab;
using lab::Bench;

namespace {

// 12 Containers that all stay busy for minutes.
void fill(Bench &bench) {
    HeatSource &plate = bench.processes.add_heat_source(lab::apparatus("hot_plate"));
    plate.set(true, 0.5);
    for (int i = 0; i < 2; ++i) {
        ActiveContainer &heated = bench.add("beaker_250");
        bench.give(heated, "water", 200.0);
        bench.give(heated, "cuso4_5h2o", 5.0);
        heated.place_on(&plate);

        ActiveContainer &fizzing = bench.add("beaker_250");
        bench.give(fizzing, "acetic_1m", 100.0);
        bench.give(fizzing, "nahco3", 5.0);
        bench.give(fizzing, "zn_granules", 5.0);

        ActiveContainer &zinc = bench.add("beaker_250");
        bench.give(zinc, "cuso4_0_1m", 100.0);
        bench.give(zinc, "zn_granules", 5.0);
        zinc.set_stirring(0.5);

        ActiveContainer &iron = bench.add("flask_250");
        bench.give(iron, "hcl_1m", 100.0);
        bench.give(iron, "fe_filings", 2.0);

        ActiveContainer &receiver = bench.add("beaker_250");
        ActiveContainer &paper = bench.add("filter_paper");
        bench.processes.filter_into(paper, &receiver);
        bench.give(paper, "bacl2_0_1m", 12.0);
        bench.give(paper, "na2so4_0_1m", 12.0);
    }
}

struct Frames {
    double median_ms, slow_ms, worst_ms, mean_ms;
};

Frames measure(double seconds_per_frame, int frames) {
    Bench bench;
    fill(bench);
    REQUIRE(bench.all.size() == 12);
    bench.processes.advance(5.0);
    std::vector<double> times;
    double sum = 0.0;
    for (int i = 0; i < frames; ++i) {
        const auto start = std::chrono::steady_clock::now();
        bench.processes.advance(seconds_per_frame);
        const std::chrono::duration<double, std::milli> time =
            std::chrono::steady_clock::now() - start;
        times.push_back(time.count());
        sum += time.count();
    }
    std::ranges::sort(times);
    return {times[times.size() / 2], times[times.size() * 99 / 100], times.back(),
            sum / static_cast<double>(times.size())};
}

} // namespace

TEST_CASE("12 active Containers") {
    for (const int scale : {1, 10, 60}) {
        const Frames frames = measure(scale / 60.0, scale == 1 ? 1200 : 300);
        MESSAGE(scale << "x: median " << frames.median_ms << " ms a frame, mean " << frames.mean_ms
                      << ", 99 % below " << frames.slow_ms << ", worst " << frames.worst_ms);
#ifndef __SANITIZE_ADDRESS__ // which makes everything some 25 times slower
        CHECK(frames.mean_ms < 40.0);
#endif
    }
}
