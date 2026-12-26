#pragma once

#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>

namespace chemlab {

// The one source of chance in a Session. The distributions of the standard library differ
// between compilers, so they are written out here: the same seed gives the same Session.
class LabRandom {
public:
    explicit LabRandom(std::uint64_t seed) : bits_(seed) {}

    double uniform(double low, double high) {
        return low + (high - low) * static_cast<double>(bits_() >> 11) * 0x1.0p-53;
    }
    // Mean 0, standard deviation 1 (Box and Muller).
    double gaussian() {
        const double radius = std::sqrt(-2.0 * std::log(1.0 - uniform(0.0, 1.0)));
        return radius * std::cos(2.0 * std::numbers::pi * uniform(0.0, 1.0));
    }

private:
    std::mt19937_64 bits_;
};

} // namespace chemlab
