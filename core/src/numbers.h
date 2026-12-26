#pragma once

#include <algorithm>
#include <cstddef>
#include <span>

namespace chemlab::detail {

// term(0) + term(1) + ... Eight sums side by side let the compiler use vector instructions,
// which it may not do for a single one because that would change the rounding.
template <typename Term>
double sum_of(std::size_t count, Term &&term) {
    constexpr std::size_t lanes = 8;
    double sums[lanes] = {};
    std::size_t i = 0;
    for (; i + lanes <= count; i += lanes) {
        for (std::size_t lane = 0; lane < lanes; ++lane) {
            sums[lane] += term(i + lane);
        }
    }
    double total = 0.0;
    for (; i < count; ++i) {
        total += term(i);
    }
    for (const double sum : sums) {
        total += sum;
    }
    return total;
}

// Sum of a[i] * b[i].
inline double dot(std::span<const double> a, const double *b) {
    return sum_of(a.size(), [&](std::size_t i) { return a[i] * b[i]; });
}

} // namespace chemlab::detail
