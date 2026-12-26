#include "doctest.h"

#include "chemlab/water.h"

using chemlab::water_density_g_per_mL;

TEST_CASE("the density of water matches the NIST table at 1 atm") {
    // NIST IR 6969-2019, Table 9.8, "Density of Air-free Water in g/cm3".
    struct Row {
        double celsius;
        double density;
    };
    const Row table[] = {{0.0, 0.999840},  {4.0, 0.999972},  {10.0, 0.999699},
                         {15.0, 0.999098}, {20.0, 0.998202}, {25.0, 0.997043},
                         {30.0, 0.995645}, {35.0, 0.994030}, {39.0, 0.992592}};
    for (const Row &row : table) {
        CAPTURE(row.celsius);
        // 5 parts per million: 200 times finer than the best burette can be read.
        CHECK(water_density_g_per_mL(row.celsius + 273.15) ==
              doctest::Approx(row.density).epsilon(5e-6));
    }
}

TEST_CASE("the density of water at its boiling point matches the IAPWS check value") {
    // IAPWS SR1-86(1992), Table 1: 958.365 kg/m3 at 373.1243 K, where the vapour
    // pressure is exactly 1 atm.
    CHECK(water_density_g_per_mL(373.1243) == doctest::Approx(0.958365).epsilon(1e-6));
}

TEST_CASE("water is densest near 4 C") {
    const double at_4 = water_density_g_per_mL(277.13);
    CHECK(at_4 > water_density_g_per_mL(274.15));
    CHECK(at_4 > water_density_g_per_mL(280.15));
}

TEST_CASE("the density of water stays usable outside the range where it is a liquid") {
    CHECK(water_density_g_per_mL(200.0) == water_density_g_per_mL(273.15));
    CHECK(water_density_g_per_mL(2000.0) == water_density_g_per_mL(623.15));
    CHECK(water_density_g_per_mL(383.15) < water_density_g_per_mL(373.15));
    CHECK(water_density_g_per_mL(623.15) > 0.5);
}
