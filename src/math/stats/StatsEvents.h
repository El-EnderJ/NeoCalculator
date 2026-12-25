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

// StatsEvents.h — two events A and B, and a tree of 2 or 3 branches with total
// probability and Bayes. Plain numbers, no heap, no LVGL.

#pragma once

#include <cstdint>

namespace numos::stats {

// Besides P(A) and P(B), one more fact settles everything about two events.
enum class EventFact : uint8_t { BOTH, EITHER, A_GIVEN_B, B_GIVEN_A, INDEPENDENT, EXCLUSIVE };
constexpr int EVENT_FACTS = 6;
constexpr int EVENT_NUMBERS = 4;           // the facts that are a number

enum class EventError : uint8_t {
    NONE,
    RANGE,           // field `field` must be from 0 to 1
    FACT_RANGE,      // with this P(A) and P(B), the third fact must be from `lo` to `hi`
    CONDITION_ZERO,  // P(A | B) is given but P(B) = 0
    NOT_EXCLUSIVE,   // P(A) + P(B) > 1
    SUM_ABOVE_ONE    // the branches add up to more than 1
};

struct TwoEvents {
    double a = 0, b = 0;
    double both = 0, onlyA = 0, onlyB = 0, neither = 0;   // the four regions of the diagram
    EventError error = EventError::NONE;
    int field = -1;                        // 0 = P(A), 1 = P(B), 2 = the third fact
    double lo = 0, hi = 1;
    bool ok() const { return error == EventError::NONE; }
};
TwoEvents solveTwoEvents(double a, double b, EventFact fact, double value);
/// The third fact those events would have; NaN if it is not a number or not defined.
double eventFact(const TwoEvents& e, EventFact fact);
bool eventsIndependent(const TwoEvents& e);
bool eventsExclusive(const TwoEvents& e);

enum class EventQuestion : uint8_t {
    EITHER, BOTH, A_GIVEN_B, B_GIVEN_A, ONLY_A, ONLY_B, NEITHER, ONE, A_GIVEN_NOT_B, B_GIVEN_NOT_A, NOT_A, NOT_B
};
constexpr int EVENT_QUESTIONS = 12;
struct EventAnswer {
    double value;                          // NaN: the condition has probability 0
    double top, bottom;                    // of a conditional one; bottom = 1 for the others
};
EventAnswer askEvents(const TwoEvents& e, EventQuestion q);

// A₁ … Aₙ share out everything, so the last branch is what the others leave.
constexpr int MAX_BRANCHES = 3;
struct EventTree {
    int branches = 2;
    double prior[MAX_BRANCHES] = {}, given[MAX_BRANCHES] = {};    // P(Aᵢ), P(B | Aᵢ)
    double with[MAX_BRANCHES] = {}, without[MAX_BRANCHES] = {};   // P(Aᵢ ∩ B), P(Aᵢ ∩ not B)
    double total = 0, rest = 0;                                   // P(B), P(not B)
    EventError error = EventError::NONE;
    int field = -1;                        // 0, 1 = P(A₁), P(A₂); 2, 3, 4 = P(B | Aᵢ)
    bool ok() const { return error == EventError::NONE; }
};
/// `prior` has branches − 1 values.
EventTree solveTree(int branches, const double* prior, const double* given);
/// P(Aᵢ | B), or P(Aᵢ | not B); NaN when that condition has probability 0.
double posterior(const EventTree& t, int branch, bool happened);

}  // namespace numos::stats
