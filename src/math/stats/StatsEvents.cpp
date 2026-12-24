// SPDX-License-Identifier: GPL-3.0-or-later
// The distributions of the Probability app (PROBABILITY-REVAMP-01), on top of
// StatsDistributions. Pure C++, no heap, checked on the PC against mpmath and
// scipy (scripts/validate-probability.py).
//
// Conventions
//  - Geometric(p) and NegBinomial(r, p) count trials, the last one included:
//    the trial of the first success (k ≥ 1) and of the r-th success (k ≥ r).
//  - Exponential(λ) takes the rate λ: density λe^(−λx), mean 1/λ.
//  - lower(x) = P(X ≤ x) and upper(x) = P(X ≥ x). For the discrete laws both
//    include x, so they overlap in P(X = x). Each is computed directly on the
//    side where it is small: a tail of 1e-15 keeps its digits.
//  - The inverse of a discrete law is the smallest k with P(X ≤ k) ≥ p; the
//    right-tail inverse is the smallest k with P(X ≥ k) ≤ q.
//  - Moments that do not exist or are not finite are NaN.

#include "StatsEvents.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace numos::stats {
namespace {
constexpr double NOT_DEFINED = std::numeric_limits<double>::quiet_NaN();
constexpr double SLACK = 1e-12;   // typed decimals may break a limit by rounding only

// 0.5 + 0.4 − 0.9 is 5.6e-17 in binary: that is 0.
double clean(double v) { return std::fabs(v) <= 4e-16 ? 0.0 : v; }
bool isProbability(double v) { return v >= 0 && v <= 1; }   // false for NaN
}  // namespace

double eventFact(const TwoEvents& e, EventFact fact) {
    switch (fact) {
        case EventFact::BOTH: return e.both;
        case EventFact::EITHER: return 1 - e.neither;
        case EventFact::A_GIVEN_B: return e.b > 0 ? e.both / e.b : NOT_DEFINED;
        case EventFact::B_GIVEN_A: return e.a > 0 ? e.both / e.a : NOT_DEFINED;
        default: return NOT_DEFINED;
    }
}

TwoEvents solveTwoEvents(double a, double b, EventFact fact, double value) {
    TwoEvents e;
    e.a = a;
    e.b = b;
    auto fail = [&](EventError error, int field) { e.error = error; e.field = field; return e; };
    if (!isProbability(a)) return fail(EventError::RANGE, 0);
    if (!isProbability(b)) return fail(EventError::RANGE, 1);
    if (fact == EventFact::INDEPENDENT) {
        e.both = a * b;
        e.onlyA = a * (1 - b);
        e.onlyB = b * (1 - a);
        e.neither = (1 - a) * (1 - b);
        return e;
    }
    if (fact == EventFact::EXCLUSIVE) {
        if (a + b > 1 + SLACK) return fail(EventError::NOT_EXCLUSIVE, 2);
        e.onlyA = a;
        e.onlyB = b;
        e.neither = std::max(0.0, clean(1 - a - b));
        return e;
    }
    if (!isProbability(value)) return fail(EventError::RANGE, 2);
    const double least = std::max(0.0, clean(a + b - 1)), most = std::min(a, b);   // of P(A ∩ B)
    const double base = fact == EventFact::A_GIVEN_B ? b : fact == EventFact::B_GIVEN_A ? a : 1;
    if (!(base > 0)) return fail(EventError::CONDITION_ZERO, 2);
    if (fact == EventFact::EITHER) { e.lo = std::max(a, b); e.hi = std::min(1.0, a + b); }
    else { e.lo = least / base; e.hi = std::min(1.0, most / base); }
    if (value < e.lo - SLACK || value > e.hi + SLACK) return fail(EventError::FACT_RANGE, 2);
    value = std::min(std::max(value, e.lo), e.hi);
    e.both = fact == EventFact::EITHER ? clean(a + b - value) : value * base;
    e.both = std::min(std::max(e.both, least), most);
    // Each region from what was typed, so a small one is not a difference of big ones.
    e.onlyA = std::max(0.0, fact == EventFact::EITHER ? clean(value - b) : fact == EventFact::B_GIVEN_A ? a * (1 - value) : clean(a - e.both));
    e.onlyB = std::max(0.0, fact == EventFact::EITHER ? clean(value - a) : fact == EventFact::A_GIVEN_B ? b * (1 - value) : clean(b - e.both));
    e.neither = std::max(0.0, fact == EventFact::EITHER ? 1 - value : clean(1 - (a + b - e.both)));
    return e;
}

bool eventsIndependent(const TwoEvents& e) { return std::fabs(e.both - e.a * e.b) <= 1e-11 * std::max(e.a, e.b); }
bool eventsExclusive(const TwoEvents& e) { return e.both == 0; }

EventAnswer askEvents(const TwoEvents& e, EventQuestion q) {
    auto ratio = [](double top, double bottom) { return EventAnswer{bottom > 0 ? std::min(1.0, top / bottom) : NOT_DEFINED, top, bottom}; };
    auto plain = [](double v) { return EventAnswer{v, v, 1}; };
    switch (q) {
        case EventQuestion::EITHER: return plain(1 - e.neither);
        case EventQuestion::BOTH: return plain(e.both);
        case EventQuestion::A_GIVEN_B: return ratio(e.both, e.b);
        case EventQuestion::B_GIVEN_A: return ratio(e.both, e.a);
        case EventQuestion::ONLY_A: return plain(e.onlyA);
        case EventQuestion::ONLY_B: return plain(e.onlyB);
        case EventQuestion::NEITHER: return plain(e.neither);
        case EventQuestion::ONE: return plain(e.onlyA + e.onlyB);
        case EventQuestion::A_GIVEN_NOT_B: return ratio(e.onlyA, 1 - e.b);
        case EventQuestion::B_GIVEN_NOT_A: return ratio(e.onlyB, 1 - e.a);
        case EventQuestion::NOT_A: return plain(1 - e.a);
        case EventQuestion::NOT_B: return plain(1 - e.b);
    }
    return plain(NOT_DEFINED);
}

EventTree solveTree(int branches, const double* prior, const double* given) {
    EventTree t;
    t.branches = std::min(std::max(branches, 2), MAX_BRANCHES);
    auto fail = [&](EventError error, int field) { t.error = error; t.field = field; return t; };
    double sum = 0;
    for (int i = 0; i < t.branches - 1; ++i) {
        if (!isProbability(prior[i])) return fail(EventError::RANGE, i);
        t.prior[i] = prior[i];
        sum += prior[i];
        if (sum > 1 + SLACK) return fail(EventError::SUM_ABOVE_ONE, i);
    }
    t.prior[t.branches - 1] = std::max(0.0, clean(1 - sum));
    for (int i = 0; i < t.branches; ++i) {
        if (!isProbability(given[i])) return fail(EventError::RANGE, 2 + i);
        t.given[i] = given[i];
        t.with[i] = t.prior[i] * given[i];
        t.without[i] = t.prior[i] * (1 - given[i]);
        t.total += t.with[i];
        t.rest += t.without[i];
    }
    return t;
}

double posterior(const EventTree& t, int branch, bool happened) {
    const double bottom = happened ? t.total : t.rest;
    if (branch < 0 || branch >= t.branches || !(bottom > 0)) return NOT_DEFINED;
    return std::min(1.0, (happened ? t.with : t.without)[branch] / bottom);
}

}  // namespace numos::stats
