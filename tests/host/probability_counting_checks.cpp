// SPDX-License-Identifier: GPL-3.0-or-later
// Host checks of counting (PROBABILITY-REVAMP-01, phase 5B). References: mpmath,
// 30 digits, and every small case against its recurrence.
#include "math/stats/StatsCounting.h"

#include <chrono>
#include <cmath>
#include <cstdio>

using namespace numos::stats;

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) { if (ok) ++g_pass; else { ++g_fail; std::printf("FAIL - %s\n", what); } }
static double g_slowest = 0;
static Count timed(CountKind kind, double n, double k) {
    const auto t = std::chrono::steady_clock::now();
    const Count c = countWays(kind, n, k);
    g_slowest = std::fmax(g_slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
    return c;
}

static void exact(CountKind kind, double n, double k, uint64_t want) {
    const Count c = timed(kind, n, k);
    char what[90];
    std::snprintf(what, sizeof(what), "kind %d of %g, %g = %llu, got %llu exact %d", int(kind), n, k, (unsigned long long)want, (unsigned long long)c.whole, c.exact);
    check(c.exact && c.whole == want && c.value() == static_cast<double>(want), what);
}
static void large(CountKind kind, double n, double k, double mantissa, int exponent) {
    const Count c = timed(kind, n, k);
    char what[120];
    std::snprintf(what, sizeof(what), "kind %d of %g, %g = %.12fE%d, got %.12fE%d (%d digits)", int(kind), n, k, mantissa, exponent, c.mantissa, int(c.exponent), c.digits);
    // Every digit announced is right: half a unit of the last one.
    check(!c.exact && c.exponent == exponent && std::fabs(c.mantissa - mantissa) <= 0.5 * std::pow(10, 1 - c.digits) && (c.digits == 12 || c.digits == 8), what);
}

int main() {
    using K = CountKind;
    exact(K::COMBINATIONS, 10, 3, 120);          exact(K::PERMUTATIONS, 10, 3, 720);
    exact(K::REPEATED_COMBINATIONS, 10, 3, 220); exact(K::REPEATED_PERMUTATIONS, 10, 3, 1000);
    exact(K::FACTORIAL, 10, 3, 3628800);         exact(K::COMBINATIONS, 49, 6, 13983816);
    exact(K::PERMUTATIONS, 5, 5, 120);           exact(K::COMBINATIONS, 3, 5, 0);
    exact(K::PERMUTATIONS, 3, 5, 0);             exact(K::REPEATED_COMBINATIONS, 3, 5, 21);
    exact(K::REPEATED_PERMUTATIONS, 3, 5, 243);  exact(K::FACTORIAL, 0, 0, 1);
    exact(K::COMBINATIONS, 0, 0, 1);             exact(K::PERMUTATIONS, 0, 0, 1);
    exact(K::REPEATED_COMBINATIONS, 0, 0, 1);    exact(K::REPEATED_COMBINATIONS, 0, 4, 0);
    exact(K::REPEATED_PERMUTATIONS, 0, 0, 1);    exact(K::REPEATED_PERMUTATIONS, 0, 4, 0);
    exact(K::REPEATED_PERMUTATIONS, 1, 1e6, 1);  exact(K::COMBINATIONS, 1e6, 999999, 1000000);
    exact(K::FACTORIAL, 20, 0, 2432902008176640000ull);
    exact(K::COMBINATIONS, 67, 33, 14226520737620288370ull);   // the largest row whose middle fits
    exact(K::REPEATED_PERMUTATIONS, 2, 63, 9223372036854775808ull);
    exact(K::COMBINATIONS, 1e6, 2, 499999500000ull);
    large(K::COMBINATIONS, 68, 34, 2.8453041475240577, 19);
    large(K::FACTORIAL, 21, 0, 5.109094217170944, 19);
    large(K::REPEATED_PERMUTATIONS, 2, 64, 1.8446744073709552, 19);
    large(K::COMBINATIONS, 1000, 500, 2.7028824094543657, 299);
    large(K::PERMUTATIONS, 1000, 300, 1.6613567048918418, 878);
    large(K::REPEATED_COMBINATIONS, 200, 300, 2.0219799399742129, 144);
    large(K::REPEATED_PERMUTATIONS, 7, 1000, 1.2532566399657183, 845);
    large(K::REPEATED_PERMUTATIONS, 999999, 1e6, 3.6787925723164509, 5999999);
    large(K::FACTORIAL, 1000, 0, 4.0238726007709377, 2567);
    large(K::FACTORIAL, 2001, 0, 6.6358664599937171, 5738);
    large(K::FACTORIAL, 1e6, 0, 8.2639316883312401, 5565708);
    large(K::COMBINATIONS, 1e6, 5e5, 7.8995787722769708, 301026);
    large(K::COMBINATIONS, 1e6, 2000, 4.0795811585685438, 6263);
    large(K::COMBINATIONS, 1e5, 3000, 4.4357137460577387, 5849);

    // Pascal's triangle and the recurrences, wherever the sum fits.
    for (int n = 1; n <= 66; ++n) for (int k = 1; k <= n; ++k) {
        const Count c = countWays(K::COMBINATIONS, n, k), a = countWays(K::COMBINATIONS, n - 1, k - 1), b = countWays(K::COMBINATIONS, n - 1, k);
        check(c.exact && c.whole == a.whole + b.whole, "Pascal's rule");
    }
    for (int n = 1; n <= 15; ++n) for (int k = 1; k <= 15; ++k) {
        const Count p = countWays(K::PERMUTATIONS, n, k), q = countWays(K::PERMUTATIONS, n - 1, k - 1);
        check(p.exact && p.whole == n * q.whole, "nPk = n · (n−1)P(k−1)");
        const Count r = countWays(K::REPEATED_COMBINATIONS, n, k), s = countWays(K::REPEATED_COMBINATIONS, n, k - 1), t = countWays(K::REPEATED_COMBINATIONS, n - 1, k);
        check(r.exact && r.whole == s.whole + t.whole, "with repetition: first element used or not");
    }

    const double dice[6] = {2, 2, 2, 2, 2, 2}, big[3] = {500, 300, 200}, one[3] = {0, 7, 0};
    const Count a = countOrders(dice, 6), b = countOrders(big, 3), c = countOrders(one, 3);
    check(a.exact && a.whole == 7484400u && c.exact && c.whole == 1, "orders of two of each, and of a single kind");
    check(b.exponent == 444 && std::fabs(b.mantissa / 1.3662935030064736 - 1) < 1e-11, "1000! / (500! 300! 200!)");

    check(std::isnan(combinations(5.5, 2)) && std::isnan(combinations(-1, 2)) && std::isnan(combinations(5, 1.5)) && std::isnan(factorial(1e7)), "not a count");
    check(combinations(10, 3) == 120 && permutations(10, 3) == 720 && factorial(5) == 120, "plain numbers");
    check(std::fabs(factorial(170) / 7.257415615307994e306 - 1) < 1e-13 && std::isinf(factorial(171)), "the largest factorial of a double");
    std::printf("slowest %.3f ms\n%d checks, %d failed\n", g_slowest, g_pass + g_fail, g_fail);
    return g_fail ? 1 : 0;
}
