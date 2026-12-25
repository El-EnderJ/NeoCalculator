// SPDX-License-Identifier: GPL-3.0-or-later
// StatsCounting.h — how many ways there are to choose k of n: with or without
// order, with or without repetition. Plain numbers, no heap, no LVGL.

#pragma once

#include <cstdint>

namespace numos::stats {

enum class CountKind : uint8_t {
    COMBINATIONS,           // n! / (k! (n − k)!)
    PERMUTATIONS,           // n! / (n − k)!
    REPEATED_COMBINATIONS,  // C(n + k − 1, k)
    REPEATED_PERMUTATIONS,  // nᵏ
    FACTORIAL               // n!, whatever k is
};
constexpr int COUNT_KINDS = 5;
constexpr double COUNT_MAX = 1e6;   // n and k

// mantissa · 10^exponent, with 1 ≤ mantissa < 10 (or 0). The result is not
// limited to what a double holds: 1000! is 4.02387260077·10^2567.
struct Count {
    double mantissa = 0;
    int32_t exponent = 0;
    bool exact = false;     // `whole` is the number, to its last digit
    uint64_t whole = 0;
    int digits = 0;         // of the mantissa that can be trusted
    double value() const;   // infinity when it is above 1.8e308
};
/// n and k must be whole numbers from 0 to COUNT_MAX.
Count countWays(CountKind kind, double n, double k);

/// The orders in which x₁ of one kind, x₂ of another… can come: n! / (x₁! x₂! …).
Count countOrders(const double* x, int kinds);

/// The same for any input: NaN when n or k is negative, not whole or too large.
double combinations(double n, double k);
double permutations(double n, double k);
double factorial(double n);

}  // namespace numos::stats
