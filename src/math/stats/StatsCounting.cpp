// SPDX-License-Identifier: GPL-3.0-or-later
// See StatsCounting.h.

#include "StatsCounting.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace numos::stats {

namespace {

constexpr int DIRECT = 2000;      // factors multiplied one by one; more go through log-gamma
constexpr int GOOD = 12, ROUGH = 8;

bool usable(double v) { return v >= 0 && v <= COUNT_MAX && v == std::floor(v); }

uint64_t gcd(uint64_t a, uint64_t b) { while (b) { const uint64_t r = a % b; a = b; b = r; } return a; }

double powerOfTen(int e) { return std::pow(10.0, e); }

// m · 10^e with the mantissa brought to [1, 10).
Count scaled(double m, int32_t e, int digits) {
    Count c;
    c.digits = digits;
    if (m == 0) return c;
    const int shift = static_cast<int>(std::floor(std::log10(m)));
    m = shift >= 0 ? m / powerOfTen(shift) : m * powerOfTen(-shift);
    e += shift;
    if (m >= 10) { m /= 10; ++e; }
    if (m < 1) { m *= 10; --e; }
    c.mantissa = m;
    c.exponent = e;
    return c;
}

Count whole(uint64_t v) {
    Count c = scaled(static_cast<double>(v), 0, GOOD);
    c.exact = true;
    c.whole = v;
    return c;
}

Count fromLog(double ln) {
    const double ten = ln / 2.30258509299404568402, e = std::floor(ten);
    return scaled(std::pow(10.0, ten - e), static_cast<int32_t>(e), ROUGH);
}

double lnFactorial(double n) { return std::lgamma(n + 1); }

// n (n − 1) … (n − k + 1), over k! when `choose`. k ≤ n.
Count product(double n, double k, bool choose) {
    if (choose) k = std::min(k, n - k);
    if (k > DIRECT) return fromLog(lnFactorial(n) - lnFactorial(n - k) - (choose ? lnFactorial(k) : 0));
    const int factors = static_cast<int>(k);
    uint64_t v = 1;
    bool fits = true;
    for (int i = 1; fits && i <= factors; ++i) {   // C(n − k + i, i) is whole at every step
        uint64_t top = static_cast<uint64_t>(n - k) + i, bottom = choose ? i : 1;
        const uint64_t g = gcd(v, bottom);
        v /= g;
        top /= bottom / g;
        fits = !__builtin_mul_overflow(v, top, &v);
    }
    if (fits) return whole(v);
    double m = 1;
    int32_t e = 0;
    for (int i = 1; i <= factors; ++i) {
        m = choose ? m * (n - k + i) / i : m * (n - k + i);
        if (m >= 1e100) { m /= 1e100; e += 100; }
    }
    return scaled(m, e, GOOD);
}

Count power(double n, double k) {
    if (k == 0) return whole(1);
    if (n <= 1) return whole(static_cast<uint64_t>(n));
    uint64_t v = 1;
    int i = 0;
    while (i < k && !__builtin_mul_overflow(v, static_cast<uint64_t>(n), &v)) ++i;
    if (i == k) return whole(v);
    // Squaring, with every partial result back in [1, 10).
    Count result = scaled(1, 0, GOOD), base = scaled(n, 0, GOOD);
    for (uint32_t bits = static_cast<uint32_t>(k); bits; bits >>= 1) {
        if (bits & 1) result = scaled(result.mantissa * base.mantissa, result.exponent + base.exponent, GOOD);
        if (bits > 1) base = scaled(base.mantissa * base.mantissa, 2 * base.exponent, GOOD);
    }
    if (k > DIRECT) result.digits = ROUGH;   // the rounding of n is multiplied by k
    return result;
}

double ways(CountKind kind, double n, double k) {
    return usable(n) && usable(k) ? countWays(kind, n, k).value() : std::numeric_limits<double>::quiet_NaN();
}

}  // namespace

double Count::value() const {
    if (exact) return static_cast<double>(whole);
    if (exponent > 308) return std::numeric_limits<double>::infinity();
    return exponent > 300 ? mantissa * 1e300 * powerOfTen(exponent - 300) : mantissa * powerOfTen(exponent);
}

Count countWays(CountKind kind, double n, double k) {
    switch (kind) {
        case CountKind::COMBINATIONS: return k > n ? whole(0) : product(n, k, true);
        case CountKind::PERMUTATIONS: return k > n ? whole(0) : product(n, k, false);
        case CountKind::REPEATED_COMBINATIONS: return n == 0 ? whole(k == 0) : product(n + k - 1, k, true);
        case CountKind::REPEATED_PERMUTATIONS: return power(n, k);
        case CountKind::FACTORIAL: return product(n, n, false);
    }
    return {};
}

Count countOrders(const double* x, int kinds) {
    double n = x[0];
    Count total = whole(1);
    for (int i = 1; i < kinds; ++i) {
        n += x[i];
        const Count c = product(n, x[i], true);
        uint64_t v;
        if (total.exact && c.exact && !__builtin_mul_overflow(total.whole, c.whole, &v)) total = whole(v);
        else total = scaled(total.mantissa * c.mantissa, total.exponent + c.exponent, std::min(total.digits, c.digits));
    }
    return total;
}

double combinations(double n, double k) { return ways(CountKind::COMBINATIONS, n, k); }
double permutations(double n, double k) { return ways(CountKind::PERMUTATIONS, n, k); }
double factorial(double n) { return ways(CountKind::FACTORIAL, n, 0); }

}  // namespace numos::stats
