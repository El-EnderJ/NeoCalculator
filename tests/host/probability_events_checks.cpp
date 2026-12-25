// SPDX-License-Identifier: GPL-3.0-or-later
// Host checks of two events, the tree and Bayes (PROBABILITY-REVAMP-01). The
// expected values come from counting: a population of N split into whole groups.
#include "math/stats/StatsEvents.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace numos::stats;

static int g_pass = 0, g_fail = 0;
static bool check(bool ok, const char* what) {
    if (ok) ++g_pass; else if (++g_fail <= 20) std::printf("FAIL - %s\n", what);
    return ok;
}
static double g_worst = 0;
static void near(double got, double want, const char* what) {
    if (std::isnan(want)) { check(std::isnan(got), what); return; }
    const double error = std::fabs(got - want) / (want == 0 ? 1 : std::fabs(want));
    if (error > g_worst) g_worst = error;
    if (!check(error <= 1e-13, what) && g_fail <= 20) std::printf("       got %.17g, want %.17g\n", got, want);
}
static double part(int top, int bottom) { return bottom ? double(top) / bottom : NAN; }

// Every split of N into A only, B only, both and neither, asked with each fact.
static void counted(int N) {
    for (int a = 0; a <= N; ++a) for (int b = 0; a + b <= N; ++b) for (int both = 0; a + b + both <= N; ++both) {
        const int none = N - a - b - both, A = a + both, B = b + both;
        const double pa = part(A, N), pb = part(B, N);
        const double facts[] = {part(both, N), part(a + b + both, N), part(both, B), part(both, A)};
        const double want[EVENT_QUESTIONS] = {part(a + b + both, N), part(both, N), part(both, B), part(both, A), part(a, N), part(b, N),
                                              part(none, N), part(a + b, N), part(a, N - B), part(b, N - A), part(N - A, N), part(N - B, N)};
        for (int f = 0; f < EVENT_FACTS; ++f) {
            const auto fact = static_cast<EventFact>(f);
            if (fact == EventFact::INDEPENDENT && both * N != A * B) continue;
            if (fact == EventFact::EXCLUSIVE && both) continue;
            const TwoEvents e = solveTwoEvents(pa, pb, fact, f < EVENT_NUMBERS ? facts[f] : 0);
            if (f < EVENT_NUMBERS && std::isnan(facts[f])) { check(e.error == EventError::CONDITION_ZERO || e.error == EventError::RANGE, "a condition of probability 0"); continue; }
            if (!check(e.ok(), "a possible case is accepted")) continue;
            for (int q = 0; q < EVENT_QUESTIONS; ++q) near(askEvents(e, static_cast<EventQuestion>(q)).value, want[q], "two events");
            for (int g = 0; g < EVENT_NUMBERS; ++g) near(eventFact(e, static_cast<EventFact>(g)), facts[g], "the other facts");
            check(eventsIndependent(e) == (both * N == A * B), "independence");
            check(eventsExclusive(e) == (both == 0), "exclusive");
        }
    }
}

static void trees() {
    const int N = 12;
    for (int n = 2; n <= 3; ++n) for (int a = 0; a <= N; ++a) for (int b = 0; a + b <= N; ++b) {
        if (n == 2 && a + b != N) continue;
        const int size[3] = {a, b, N - a - b};
        for (int code = 0; code < 216; ++code) {
            const int hit[3] = {code % 6, code / 6 % 6, code / 36};   // out of 5
            if (n == 2 && hit[2]) continue;
            const double prior[2] = {part(size[0], N), part(size[1], N)}, given[3] = {hit[0] / 5., hit[1] / 5., hit[2] / 5.};
            const EventTree t = solveTree(n, prior, given);
            if (!check(t.ok(), "a tree")) continue;
            int with = 0;
            for (int i = 0; i < n; ++i) with += size[i] * hit[i];
            near(t.total, part(with, 5 * N), "total probability");
            near(t.rest, part(5 * N - with, 5 * N), "the rest");
            for (int i = 0; i < n; ++i) {
                near(posterior(t, i, true), part(size[i] * hit[i], with), "Bayes");
                near(posterior(t, i, false), part(size[i] * (5 - hit[i]), 5 * N - with), "Bayes, not B");
            }
        }
    }
}

static void fails(double a, double b, EventFact f, double v, EventError want, int field, const char* what) {
    const TwoEvents e = solveTwoEvents(a, b, f, v);
    if (!check(e.error == want && e.field == field, what)) std::printf("       error %d, field %d\n", int(e.error), e.field);
}

int main() {
    counted(12);
    counted(7);
    trees();
    const double hugeA = 1e-14, hugeB = 1e-9;   // small regions keep their digits
    const TwoEvents small = solveTwoEvents(hugeA, hugeB, EventFact::INDEPENDENT, 0);
    near(small.both, 1e-23, "small independent events");
    near(solveTwoEvents(0.5, 0.4, EventFact::A_GIVEN_B, 1e-12).both, 4e-13, "a small conditional probability");
    near(askEvents(solveTwoEvents(0.5, 0.4, EventFact::BOTH, 0.3), EventQuestion::A_GIVEN_B).value, 0.75, "the example of the document");
    {
        const double prior[1] = {0.01}, given[2] = {0.95, 0.05};
        const EventTree t = solveTree(2, prior, given);
        near(t.total, 0.059, "a medical test");
        near(posterior(t, 0, true), 0.0095 / 0.059, "Bayes of a medical test");
    }
    // Decimals rounded by hand are still accepted at the limit, and still independent.
    check(solveTwoEvents(0.1, 0.2, EventFact::EITHER, 0.3).ok(), "0.1 + 0.2 and 0.3");
    check(eventsExclusive(solveTwoEvents(0.1, 0.2, EventFact::EITHER, 0.3)), "0.1 + 0.2 = 0.3 is exclusive");
    check(eventsIndependent(solveTwoEvents(0.1, 0.7, EventFact::BOTH, 0.07)), "0.1 · 0.7 = 0.07 is independent");
    check(solveTwoEvents(0.7, 0.3, EventFact::EXCLUSIVE, 0).ok(), "0.7 + 0.3 are exclusive");
    check(!eventsIndependent(solveTwoEvents(0.5, 0.4, EventFact::BOTH, 0.2001)), "nearly independent is not");
    fails(1.2, 0.5, EventFact::BOTH, 0.1, EventError::RANGE, 0, "P(A) above 1");
    fails(0.5, -0.1, EventFact::BOTH, 0.1, EventError::RANGE, 1, "P(B) below 0");
    fails(NAN, 0.5, EventFact::BOTH, 0.1, EventError::RANGE, 0, "P(A) is not a number");
    fails(0.5, 0.4, EventFact::BOTH, 2, EventError::RANGE, 2, "P(A and B) above 1");
    fails(0.5, 0.4, EventFact::BOTH, 0.45, EventError::FACT_RANGE, 2, "P(A and B) above P(B)");
    fails(0.8, 0.7, EventFact::BOTH, 0.4, EventError::FACT_RANGE, 2, "P(A or B) would be above 1");
    fails(0.5, 0.4, EventFact::EITHER, 0.45, EventError::FACT_RANGE, 2, "P(A or B) below P(A)");
    fails(0.5, 0.4, EventFact::EITHER, 0.95, EventError::FACT_RANGE, 2, "P(A or B) above the sum");
    fails(0.1, 0.8, EventFact::A_GIVEN_B, 0.5, EventError::FACT_RANGE, 2, "P(A | B) too big for P(A)");
    fails(0.5, 0, EventFact::A_GIVEN_B, 0.5, EventError::CONDITION_ZERO, 2, "P(B) = 0");
    fails(0.7, 0.4, EventFact::EXCLUSIVE, 0, EventError::NOT_EXCLUSIVE, 2, "exclusive events above 1");
    {
        const TwoEvents e = solveTwoEvents(0.8, 0.7, EventFact::BOTH, 0.4);
        near(e.lo, 0.5, "the least P(A and B)");
        near(e.hi, 0.7, "the most P(A and B)");
        const double prior[2] = {0.6, 0.5}, given[3] = {0.1, 0.1, 0.1}, bad[3] = {0.1, 1.1, 0.1}, fine[2] = {0.6, 0.4};
        EventTree t = solveTree(3, prior, given);
        check(t.error == EventError::SUM_ABOVE_ONE && t.field == 1, "branches above 1");
        t = solveTree(3, fine, bad);
        check(t.error == EventError::RANGE && t.field == 3, "a branch probability above 1");
        check(solveTree(3, fine, given).prior[2] == 0, "nothing left for the last branch");
    }
    std::printf("%d checks, %d failed, worst relative error %.1e\n", g_pass + g_fail, g_fail, g_worst);
    return g_fail ? 1 : 0;
}
