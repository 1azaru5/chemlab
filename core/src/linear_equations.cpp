#include "linear_equations.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace chemlab::detail {

bool factorize(double *matrix, std::size_t *order, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) {
        double *pivot_row = matrix + i * n;
        std::size_t best = i;
        double largest = std::abs(pivot_row[i]);
        for (std::size_t r = i + 1; r < n; ++r) {
            const double size = std::abs(matrix[r * n + i]);
            if (size > largest) {
                largest = size;
                best = r;
            }
        }
        if (!(largest > 0.0) || !std::isfinite(largest)) {
            return false;
        }
        order[i] = best;
        if (best != i) {
            std::swap_ranges(pivot_row, pivot_row + n, matrix + best * n);
        }
        const double inverse = 1.0 / pivot_row[i];
        for (std::size_t r = i + 1; r < n; ++r) {
            double *row = matrix + r * n;
            if (row[i] != 0.0) {
                const double times = row[i] * inverse;
                row[i] = times;
                for (std::size_t c = i + 1; c < n; ++c) {
                    row[c] -= times * pivot_row[c];
                }
            }
        }
    }
    return true;
}

void substitute(const double *factors, const std::size_t *order, double *right, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) {
        std::swap(right[i], right[order[i]]);
    }
    for (std::size_t i = 1; i < n; ++i) {
        const double *row = factors + i * n;
        double sum = right[i];
        for (std::size_t c = 0; c < i; ++c) {
            sum -= row[c] * right[c];
        }
        right[i] = sum;
    }
    for (std::size_t i = n; i-- > 0;) {
        const double *row = factors + i * n;
        double sum = right[i];
        for (std::size_t c = i + 1; c < n; ++c) {
            sum -= row[c] * right[c];
        }
        right[i] = sum / row[i];
    }
}

} // namespace chemlab::detail
