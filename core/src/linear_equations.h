#pragma once

#include <cstddef>

namespace chemlab::detail {

// Gaussian elimination with partial pivoting. `matrix` is n x n, row by row, and its factors take
// its place. `order` has room for n numbers. Returns false when the matrix is singular.
bool factorize(double *matrix, std::size_t *order, std::size_t n);

// Solves n linear equations with those factors. The answer replaces `right`.
void substitute(const double *factors, const std::size_t *order, double *right, std::size_t n);

} // namespace chemlab::detail
