// Acids, bases and buffers. Expected values are from the literature named beside them, or worked
// out by hand from the constants in /data:
//     water             log10 K = -13.997     acetic acid       pK 4.757
//     ammonium ion      pK 9.244              phosphoric acid   pK 2.148, 7.198, 12.375
// Where the ideal model is asked for, activities are concentrations in mol per kg of water, and
// a dissolved particle lowers the activity of water by one part in 55.508 per mol/kg.

#include "doctest.h"
#include "molal.h"

#include "debye_huckel.h"

#include <cmath>

using namespace chemlab;
using doctest::Approx;
using molal::settle;

constexpr ActivityModel ideal = ActivityModel::ideal;
constexpr ActivityModel debye_huckel = ActivityModel::debye_huckel;

namespace {

// Certified pH of standard buffers for pH meters. R. A. Durst, Standard Reference Materials:
// Standardization of pH Measurements, NBS Special Publication 260-53 (1975). Good to 0.005.
struct Certified {
    double celsius, phthalate, phosphate, blood_phosphate, carbonate;
};
constexpr double none = 0.0;
constexpr Certified certified[] = {
    {0.0, 4.003, 6.982, 7.534, 10.321},  {10.0, 3.996, 6.921, 7.472, 10.181},
    {25.0, 4.004, 6.863, 7.415, 10.014}, {37.0, 4.024, 6.839, 7.392, none},
    {50.0, 4.055, 6.831, 7.384, 9.831},  {95.0, 4.21, none, none, none},
};

double phthalate_pH(ActivityModel model, double celsius) {
    return settle(model, {{"K+(aq)", 0.05}, {"C8H5O4-(aq)", 0.05}}, celsius).pH();
}
double phosphate_pH(double acid, double base, double celsius) {
    return settle(debye_huckel,
                  {{"K+(aq)", acid}, {"H2PO4-(aq)", acid}, {"Na+(aq)", 2.0 * base},
                   {"HPO4-2(aq)", base}},
                  celsius)
        .pH();
}
double carbonate_pH(double celsius) {
    return settle(debye_huckel,
                  {{"Na+(aq)", 0.075}, {"HCO3-(aq)", 0.025}, {"CO3-2(aq)", 0.025}}, celsius)
        .pH();
}

// The mean activity coefficient of a salt of two ions with one charge each.
double mean_coefficient(const char *cation, const char *anion, double molality) {
    const molal::Settled salt =
        settle(debye_huckel, {{cation, molality}, {anion, molality}});
    return std::sqrt(salt.speciation.activity(real::index_of(cation)) *
                     salt.speciation.activity(real::index_of(anion))) /
           molality;
}

} // namespace

TEST_CASE("water, from freezing to boiling") {
    CHECK(settle(ideal, {}).pH() == Approx(13.997 / 2.0).epsilon(1e-6));
    CHECK(settle(debye_huckel, {}).pH() == Approx(13.997 / 2.0).epsilon(1e-6));
    // The formula of USGS phreeqc.dat for the change with temperature:
    // log10 K = 293.29227 + 0.1360833 T - 10576.913 / T - 123.73158 log10 T - 6.996455e-5 T^2
    // is -14.9385 at 0 C, -13.9948 at 25 C and -12.2383 at 100 C. Added to -13.997 at 25 C.
    CHECK(settle(ideal, {}, 0.0).pH() == Approx(7.47036).epsilon(1e-6));
    CHECK(settle(ideal, {}, 100.0).pH() == Approx(6.12028).epsilon(1e-6));
}

TEST_CASE("a strong acid and a strong base, without activities") {
    CHECK(settle(ideal, {{"H+(aq)", 0.1}, {"Cl-(aq)", 0.1}}).pH() == Approx(1.0).epsilon(1e-6));
    // [H+] = K * activity of water / 0.1, and the activity of water is exp(-0.2 / 55.508).
    CHECK(settle(ideal, {{"Na+(aq)", 0.1}, {"OH-(aq)", 0.1}}).pH() ==
          Approx(12.99856).epsilon(1e-6));
    // So little acid that water makes more H+ itself: h = 1e-8 + K / h, h = 1.0547e-7.
    CHECK(settle(ideal, {{"H+(aq)", 1e-8}, {"Cl-(aq)", 1e-8}}).pH() ==
          Approx(6.97687).epsilon(1e-6));
}

TEST_CASE("strong acids and bases have the measured activity coefficients") {
    // W. J. Hamer and Y.-C. Wu, Osmotic Coefficients and Mean Activity Coefficients of
    // Uni-univalent Electrolytes in Water at 25 C, J. Phys. Chem. Ref. Data 1, 1047 (1972),
    // tables 4, 19 and 16. The model is made for dilute solutions. It is held to 2 % up to
    // 0.1 mol/kg here, and to 10 % where its range ends.
    struct Measured {
        double molality, hcl, naoh, nacl;
    };
    constexpr Measured dilute[] = {
        {0.001, 0.965, 0.965, 0.965}, {0.01, 0.905, 0.902, 0.903}, {0.1, 0.797, 0.775, 0.779}};
    for (const Measured &at : dilute) {
        CAPTURE(at.molality);
        CHECK(mean_coefficient("H+(aq)", "Cl-(aq)", at.molality) == Approx(at.hcl).epsilon(0.02));
        CHECK(mean_coefficient("Na+(aq)", "OH-(aq)", at.molality) ==
              Approx(at.naoh).epsilon(0.02));
        CHECK(mean_coefficient("Na+(aq)", "Cl-(aq)", at.molality) ==
              Approx(at.nacl).epsilon(0.02));
    }
    CHECK(mean_coefficient("H+(aq)", "Cl-(aq)", 0.5) == Approx(0.759).epsilon(0.1));
    CHECK(mean_coefficient("Na+(aq)", "OH-(aq)", 0.5) == Approx(0.685).epsilon(0.1));
    CHECK(mean_coefficient("Na+(aq)", "Cl-(aq)", 0.5) == Approx(0.681).epsilon(0.1));
}

TEST_CASE("activity coefficients above 1 mol/kg change only through interactions") {
    // Nothing is left that would make pairs or react, so only the concentration changes.
    // Na+ and OH- have no interaction in the data.
    const double base_at_one = mean_coefficient("Na+(aq)", "OH-(aq)", 1.0);
    CHECK(mean_coefficient("Na+(aq)", "OH-(aq)", 12.0) == Approx(base_at_one).epsilon(1e-9));
    // H+ and Cl- have 0.126 kg/mol: log10 rises by (1 - 1 / 1.5) x 0.126 x 1.5 = 0.063, by
    // (1 - 1 / 12) x 0.126 x 12 = 1.386, and at 20 mol/kg by (16 - 1) x 0.126 = 1.89.
    const double at_one = mean_coefficient("H+(aq)", "Cl-(aq)", 1.0);
    CHECK(mean_coefficient("H+(aq)", "Cl-(aq)", 1.5) / at_one == Approx(1.15611).epsilon(1e-5));
    CHECK(mean_coefficient("H+(aq)", "Cl-(aq)", 12.0) / at_one == Approx(24.3220).epsilon(1e-5));
    CHECK(mean_coefficient("H+(aq)", "Cl-(aq)", 20.0) / at_one == Approx(77.6247).epsilon(1e-5));
}

TEST_CASE("weak acids and bases, without activities") {
    SUBCASE("0.1 mol/kg acetic acid") {
        // h^2 / (0.1 - h) = 10^-4.757 = 1.7498e-5 gives h = 1.31410e-3.
        const auto acid = settle(ideal, {{"CH3COOH(aq)", 0.1}});
        CHECK(acid.pH() == Approx(2.88137).epsilon(1e-5));
        CHECK(acid.molality("CH3COO-(aq)") == Approx(1.31410e-3).epsilon(1e-5));
    }
    SUBCASE("0.1 mol/kg ammonia") {
        // K = 10^(-13.997 + 9.244) = 1.76604e-5. x^2 / (0.1 - x) = K gives [OH-] = 1.32012e-3,
        // and [H+] = 10^-13.997 / x.
        const auto base = settle(ideal, {{"NH3(aq)", 0.1}});
        CHECK(base.molality("OH-(aq)") == Approx(1.32012e-3).epsilon(1e-3));
        CHECK(base.pH() == Approx(11.1176).epsilon(1e-4));
    }
    SUBCASE("a buffer of 0.1 mol/kg each of acetic acid and sodium acetate") {
        // h (0.1 + h) / (0.1 - h) = K gives h = 1.74923e-5.
        const auto buffer =
            settle(ideal, {{"CH3COOH(aq)", 0.1}, {"Na+(aq)", 0.1}, {"CH3COO-(aq)", 0.1}});
        CHECK(buffer.pH() == Approx(4.75715).epsilon(1e-5));
        // Strong acid takes its amount of acetate away: pH = pK + lg(0.09 / 0.11).
        const auto more_acid = settle(ideal, {{"CH3COOH(aq)", 0.1},
                                              {"Na+(aq)", 0.1},
                                              {"CH3COO-(aq)", 0.1},
                                              {"H+(aq)", 0.01},
                                              {"Cl-(aq)", 0.01}});
        CHECK(more_acid.pH() == Approx(4.757 - 0.08715).epsilon(2e-4));
    }
}

TEST_CASE("phosphoric acid loses its three H+ one after the other") {
    // 0.1 mol/kg: h^2 / (0.1 - h) = 10^-2.148 = 7.1121e-3 gives h = 0.0233486. As much H2PO4- is
    // there as H+, so [HPO4-2] = K2 = 10^-7.198 and [PO4-3] = K3 K2 / h = 1.1448e-18.
    const auto acid = settle(ideal, {{"H3PO4(aq)", 0.1}});
    CHECK(acid.pH() == Approx(1.63174).epsilon(1e-5));
    CHECK(acid.molality("H2PO4-(aq)") == Approx(0.0233486).epsilon(1e-5));
    CHECK(acid.molality("HPO4-2(aq)") == Approx(6.3387e-8).epsilon(1e-4));
    CHECK(acid.molality("PO4-3(aq)") == Approx(1.1448e-18).epsilon(1e-4));

    // Half way to each end point as much is left as has reacted, so there pH is pK. The base has
    // to be one whose ion does not pair up with phosphate; there is none, so the amounts of the
    // two forms are compared instead: their ratio is h / K.
    for (const auto &[base, acid_form, base_form, pK] :
         {std::tuple{0.05, "H3PO4(aq)", "H2PO4-(aq)", 2.148},
          std::tuple{0.15, "H2PO4-(aq)", "HPO4-2(aq)", 7.198},
          std::tuple{0.25, "HPO4-2(aq)", "PO4-3(aq)", 12.375}}) {
        CAPTURE(base);
        const auto partly =
            settle(ideal, {{"H3PO4(aq)", 0.1}, {"Na+(aq)", base}, {"OH-(aq)", base}});
        CHECK(partly.pH() - pK ==
              Approx(std::log10(partly.mol(base_form) / partly.mol(acid_form))).epsilon(1e-6));
        CHECK(std::abs(partly.pH() - pK) < 0.6);
    }
}

TEST_CASE("certified buffers at 25 C") {
    // The certificates rest on a convention for the activity of single ions (Bates and
    // Guggenheim) which the Debye-Huckel equation with the size of each ion does not share. That,
    // and the uncertainty of the constants, allow 0.02.
    CHECK(std::abs(phthalate_pH(debye_huckel, 25.0) - 4.004) < 0.02);
    CHECK(std::abs(phosphate_pH(0.025, 0.025, 25.0) - 6.863) < 0.02);
    CHECK(std::abs(phosphate_pH(0.008695, 0.03043, 25.0) - 7.415) < 0.02);
    CHECK(std::abs(carbonate_pH(25.0) - 10.014) < 0.02);
    // A student who leaves activities out gets this one wrong. With pK 2.950 and 5.408, and
    // K = 10^0.7 for the pair of a potassium and a phthalate ion, the balances of phthalate,
    // potassium and charge hold at 0.0023636 mol/kg free phthalate, 0.0494146 mol/kg free
    // potassium and pH 4.1364.
    CHECK(phthalate_pH(ideal, 25.0) == Approx(4.1364).epsilon(1e-5));
}

TEST_CASE("certified buffers at other temperatures") {
    // The van 't Hoff equation takes the heat of a reaction as constant. It changes by the
    // difference in heat capacity, which is -224 J/(mol K) for water and -215 for H2PO4- with the
    // values in /data. That leaves log10 K off by
    //     224 / (2 * 298.15^2 * 8.3145 * 2.3026) = 6.6e-5
    // times the square of the distance from 25 C.
    for (const Certified &at : certified) {
        CAPTURE(at.celsius);
        const double distance = at.celsius - 25.0;
        const double allowed = 0.02 + 6.6e-5 * distance * distance;
        CHECK(std::abs(phthalate_pH(debye_huckel, at.celsius) - at.phthalate) < allowed);
        if (at.phosphate != none) {
            CHECK(std::abs(phosphate_pH(0.025, 0.025, at.celsius) - at.phosphate) < allowed);
        }
        if (at.blood_phosphate != none) {
            CHECK(std::abs(phosphate_pH(0.008695, 0.03043, at.celsius) - at.blood_phosphate) <
                  allowed);
        }
        if (at.carbonate != none) {
            CHECK(std::abs(carbonate_pH(at.celsius) - at.carbonate) < allowed);
        }
    }
}

TEST_CASE("the Debye-Huckel constant of water") {
    // R. G. Bates, J. Res. NBS 66A, 179 (1962), table 1, for mol per kg of water. Both sides
    // rest on a measured dielectric constant, and measurements of it differ by up to 0.4 %,
    // which makes 0.6 % here.
    for (const auto &[celsius, a] : {std::pair{0.0, 0.4918}, std::pair{25.0, 0.5108},
                                     std::pair{50.0, 0.5341}, std::pair{95.0, 0.5886}}) {
        CAPTURE(celsius);
        CHECK(detail::debye_huckel(zero_celsius_K + celsius).a == Approx(a).epsilon(0.007));
    }
}
