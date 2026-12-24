// SPDX-License-Identifier: GPL-3.0-or-later
// Host checks of the Probability engine's contract (PROBABILITY-REVAMP-01):
// anchors, question types, parameter errors, moments, inverses, solvers, the
// normal approximation, and no heap use. The accuracy table against mpmath and
// scipy is scripts/validate-probability.py.
#include "math/stats/StatsDistributions.h"
#include "math/stats/StatsProbability.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <new>

using namespace numos::stats;

static long g_allocs = 0;
void* operator new(std::size_t n) { ++g_allocs; if (void* p = std::malloc(n)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    if (ok) ++g_pass; else { ++g_fail; std::printf("FAIL - %s\n", what); }
}
static void near(double got, double want, const char* what, double rel = 1e-12) {
    const bool ok = want == 0 ? std::fabs(got) <= rel : std::fabs(got - want) <= rel * std::fabs(want);
    if (!ok) std::printf("       got %.17g, want %.17g\n", got, want);
    check(ok, what);
}
static ProbModel model(ProbKind k, double a, double b = 0, double c = 0) { return ProbModel{k, {a, b, c}}; }
static void error(const ProbModel& m, ProbError e, int param, const char* what) {
    const ProbCheck c = checkModel(m);
    if (c.error != e || c.param != param) std::printf("       got error %d on parameter %d\n", int(c.error), c.param);
    check(c.error == e && c.param == param, what);
}

int main() {
    using K = ProbKind;
    using Q = ProbQuestion;
    using E = ProbError;
    const double inf = INFINITY;
    const ProbModel b20 = model(K::BINOMIAL, 20, .5), iq = model(K::NORMAL, 100, 15), poi = model(K::POISSON, 4);

    // Anchors of the specification.
    near(probLower(iq, 120), .9087887802741, "N(100,15) P(X<=120)", 1e-13);
    near(probBetween(iq, 90, 110), .4950149249062, "N(100,15) P(90<=X<=110)", 1e-13);
    near(probInverseLeft(iq, .95).hi, 124.6728044043, "N(100,15) 95 %", 1e-12);
    near(probUpper(model(K::NORMAL, 0, 1), 6), 9.865876450377e-10, "N(0,1) P(X>=6)", 1e-12);
    near(probMass(b20, 6), .03696441650390625, "B(20,.5) P(X=6)", 1e-14);
    near(probLower(b20, 6), .05765914916992188, "B(20,.5) P(X<=6)", 1e-14);
    near(probUpper(b20, 12), .2517223358154, "B(20,.5) P(X>=12)", 1e-12);
    check(probInverseLeft(b20, .95).hi == 14, "B(20,.5) inverse of .95 is 14");
    near(probInverseLeft(b20, .95).reached, .9793052673, "B(20,.5) reached at 14", 1e-10);
    near(probLower(poi, 2), .2381033055536, "Poisson(4) P(X<=2)", 1e-12);
    near(probMass(model(K::GEOMETRIC, .2), 3), .128, "Geometric(.2) P(X=3)", 1e-14);
    near(probLower(model(K::GEOMETRIC, .2), 3), .488, "Geometric(.2) P(X<=3)", 1e-14);
    near(probMass(model(K::HYPERGEOMETRIC, 50, 5, 10), 2), .2098397175707, "H(50,5,10) P(X=2)", 1e-12);
    near(probInverseLeft(model(K::STUDENT, 9), .975).hi, 2.262157162798, "t(9) 97.5 %", 1e-12);
    near(probInverseLeft(model(K::CHI2, 4), .95).hi, 9.487729036781, "chi2(4) 95 %", 1e-12);
    near(probLower(model(K::FISHER, 5, 5), 2), .7674886808696, "F(5,5) P(X<=2)", 1e-12);
    near(probLower(model(K::EXPONENTIAL, .5), 3), .7768698398516, "Exp(.5) P(X<=3)", 1e-12);

    // Questions. Strict and non-strict differ only for the discrete laws.
    near(probAsk(b20, Q::LT, 7, 0).value, probLower(b20, 6), "P(X<7) = P(X<=6)");
    near(probAsk(b20, Q::GT, 11, 0).value, probUpper(b20, 12), "P(X>11) = P(X>=12)");
    near(probAsk(b20, Q::BETWEEN, 9, 11).value, probMass(b20, 9) + probMass(b20, 10) + probMass(b20, 11), "P(9<=X<=11)");
    near(probAsk(b20, Q::BETWEEN_OPEN, 9, 11).value, probMass(b20, 10), "P(9<X<11) = P(X=10)");
    check(probAsk(b20, Q::BETWEEN_OPEN, 9, 10).value == 0, "P(9<X<10) is 0");
    near(probAsk(iq, Q::LT, 120, 0).value, probLower(iq, 120), "continuous: < is the same as <=");
    check(probAsk(iq, Q::EQUAL, 100, 0).value == 0, "continuous: P(X=k) is 0");
    check(probAsk(b20, Q::BETWEEN, 11, 9).value == 0, "an interval with a > b is 0");
    check(probAsk(b20, Q::EQUAL, 6.5, 0).value == 0, "P(X=6.5) is 0 for a discrete law");
    check(probAsk(b20, Q::LE, -1, 0).value == 0 && probAsk(b20, Q::GE, -1, 0).value == 1, "bounds below the support");
    check(probAsk(b20, Q::LE, 21, 0).value == 1 && probAsk(b20, Q::GE, 21, 0).value == 0, "bounds above the support");
    near(probAsk(model(K::NORMAL, 0, 1), Q::LE, 6, 0).complement, 9.865876450376981e-10, "the complement keeps its digits");
    for (int k = 0; k < PROB_KINDS; ++k) {   // every law, every question: value + complement = 1
        static const double P[PROB_KINDS][3] = {{20, .5}, {.2}, {50, 5, 10}, {4}, {3, .4}, {2, 6}, {.5}, {100, 15}, {9}, {4}, {5, 5},
                                                  {2, .5}, {2, 3}, {1.5, 10}, {1, .5}};
        const ProbModel m = model(static_cast<K>(k), P[k][0], P[k][1], P[k][2]);
        check(checkModel(m).ok(), "a valid model passes");
        const double mean = probMoments(m).mean, a = std::floor(mean), b = a + 2;
        for (int q = 0; q < PROB_QUESTIONS; ++q) {
            const ProbAnswer r = probAsk(m, static_cast<Q>(q), a, b);
            check(r.value >= 0 && r.value <= 1 && std::fabs(r.value + r.complement - 1) < 1e-14, "value + complement = 1");
        }
        for (double p : {.01, .3, .5, .9, .999}) {
            const ProbInverse l = probInverseLeft(m, p), r = probInverseRight(m, p), c = probInverseCentral(m, p);
            if (probDiscrete(m.kind)) {
                double lo, hi;
                probSupport(m, lo, hi);
                check(l.reached >= p * (1 - 1e-12) && (l.hi <= lo || probLower(m, l.hi - 1) < p), "smallest k, left");
                check(r.reached <= p * (1 + 1e-12) && (r.lo <= lo + 1 || probUpper(m, r.lo - 1) > p), "smallest k, right");
                check(c.reached >= p * (1 - 1e-12), "central interval holds at least p");
            } else {
                near(l.reached, p, "left inverse round trip");
                near(r.reached, p, "right inverse round trip");
                near(c.reached, p, "central inverse round trip");
            }
        }
    }

    // Parameters: one message, on the field that caused it.
    error(model(K::BINOMIAL, 2.5, .5), E::NOT_WHOLE, 0, "n = 2.5");
    error(model(K::BINOMIAL, 0, .5), E::RANGE, 0, "n = 0");
    error(model(K::BINOMIAL, 1e6 + 1, .5), E::RANGE, 0, "n above the limit");
    error(model(K::BINOMIAL, 20, 1.2), E::RANGE, 1, "p = 1.2");
    error(model(K::BINOMIAL, 20, -.1), E::RANGE, 1, "p = -.1");
    error(model(K::BINOMIAL, NAN, .1), E::MISSING, 0, "n missing");
    check(checkModel(model(K::BINOMIAL, 20, 0)).ok() && checkModel(model(K::BINOMIAL, 20, 1)).ok(), "B: p = 0 and 1 are valid");
    error(model(K::GAMMA, .05, 1), E::RANGE, 0, "gamma shape below 0.1");
    error(model(K::GAMMA, 2, 0), E::NOT_POSITIVE, 1, "gamma rate 0");
    error(model(K::BETA, 2, 2e5), E::RANGE, 1, "beta shape above 100000");
    error(model(K::WEIBULL, 1001, 1), E::RANGE, 0, "Weibull shape above 1000");
    error(model(K::WEIBULL, 2, -1), E::NOT_POSITIVE, 1, "Weibull scale -1");
    error(model(K::LOGNORMAL, 101, 1), E::RANGE, 0, "log-normal mu above 100");
    error(model(K::LOGNORMAL, 0, 0), E::RANGE, 1, "log-normal sigma 0");
    error(model(K::LOGNORMAL, 0, .001), E::NONE, -1, "the smallest log-normal sigma");

    // Densities at the ends of the support.
    check(std::isinf(probMass(model(K::BETA, .5, 2), 0)) && probMass(model(K::BETA, 1, 3), 0) == 3 && probMass(model(K::BETA, 2, 3), 0) == 0, "beta density at 0");
    check(std::isinf(probMass(model(K::BETA, 2, .5), 1)) && probMass(model(K::BETA, 3, 1), 1) == 3 && probMass(model(K::BETA, 3, 2), 1) == 0, "beta density at 1");
    check(std::isinf(probMass(model(K::GAMMA, .5, 2), 0)) && probMass(model(K::GAMMA, 1, 2), 0) == 2 && probMass(model(K::GAMMA, 3, 2), 0) == 0, "gamma density at 0");
    check(std::isinf(probMass(model(K::WEIBULL, .5, 2), 0)) && probMass(model(K::WEIBULL, 1, 2), 0) == .5 && probMass(model(K::WEIBULL, 3, 2), 0) == 0, "Weibull density at 0");
    check(probMass(model(K::LOGNORMAL, 0, 1), 0) == 0 && probLower(model(K::LOGNORMAL, 0, 1), -3) == 0, "log-normal at and below 0");
    // The same law under two names.
    for (double x : {.01, .5, 1., 3., 20.}) {
        near(probLower(model(K::GAMMA, 1, .5), x), probLower(model(K::EXPONENTIAL, .5), x), "Ga(1, r) = Exp(r)", 1e-13);
        near(probUpper(model(K::WEIBULL, 1, 2), x), probUpper(model(K::EXPONENTIAL, .5), x), "W(1, 1/r) = Exp(r)", 1e-13);
        near(probUpper(model(K::GAMMA, 4.5, .5), x), probUpper(model(K::CHI2, 9), x), "Ga(n/2, 1/2) = chi2(n)", 1e-13);
        near(probMass(model(K::BETA, 1, 1), x / 20), 1, "Be(1, 1) = U(0, 1)", 1e-13);
    }

    // Multinomial.
    {
        using M = Multinomial::Error;
        const double die[5] = {1 / 6., 1 / 6., 1 / 6., 1 / 6., 1 / 6.}, twos[6] = {2, 2, 2, 2, 2, 2};
        near(solveMultinomial(6, die, twos).probability, 0.00343828589391861, "12 dice, two of each", 1e-13);
        const double p[2] = {.5, .3}, x[3] = {3, 2, 1};
        near(solveMultinomial(3, p, x).probability, .135, "60 orders of .00225", 1e-14);
        const double big[3] = {500000, 300000, 200000};
        near(solveMultinomial(3, p, big).probability, 9.1888077768432617e-7, "a million trials", 1e-9);
        for (int k = 0; k <= 20; ++k) {
            const double two[2] = {static_cast<double>(k), 20. - k};
            near(solveMultinomial(2, p + 1, two).probability, probMass(model(K::BINOMIAL, 20, .3), k), "two outcomes: a binomial", 1e-13);
        }
        double all = 0;
        for (int i = 0; i <= 9; ++i) for (int j = 0; i + j <= 9; ++j) { const double c[3] = {double(i), double(j), 9. - i - j}; all += solveMultinomial(3, p, c).probability; }
        near(all, 1, "all the outcomes add up to 1", 1e-13);
        const double sure[2] = {1, 0}, only[3] = {4, 0, 0}, never[3] = {3, 0, 1}, none[3] = {0, 0, 0};
        check(solveMultinomial(3, sure, only).probability == 1 && solveMultinomial(3, sure, never).probability == 0 && solveMultinomial(3, p, none).probability == 1, "certain, impossible and no trials");
        const double thirds[3] = {1 / 3., 1 / 3., 1 / 3.}, some[4] = {1, 1, 1, 0}, more[4] = {1, 1, 1, 1};
        check(solveMultinomial(4, thirds, some).p[3] == 0 && solveMultinomial(4, thirds, more).probability == 0, "three thirds leave nothing");
        const auto fails = [&](std::initializer_list<double> ps, std::initializer_list<double> xs, M e, int field, const char* what) {
            const Multinomial m = solveMultinomial(static_cast<int>(xs.size()), ps.begin(), xs.begin());
            check(m.error == e && m.field == field, what);
        };
        fails({.5, 1.2}, {1, 1, 1}, M::P_RANGE, 2, "p = 1.2");
        fails({.5, .6}, {1, 1, 1}, M::SUM_ABOVE_ONE, 2, "probabilities above 1");
        fails({.5, .3}, {1, 1.5, 1}, M::NOT_WHOLE, 3, "x = 1.5");
        fails({.5, .3}, {1, 1, -1}, M::X_RANGE, 5, "x = -1");
        fails({.5, .3}, {1, 1e6, 1}, M::TOO_MANY, 3, "over a million trials");
    }
    error(model(K::GEOMETRIC, 0), E::ZERO_P, 0, "geometric p = 0");
    error(model(K::NEGBINOMIAL, 3, 0), E::ZERO_P, 1, "negative binomial p = 0");
    error(model(K::NEGBINOMIAL, 0, .5), E::RANGE, 0, "r = 0");
    error(model(K::HYPERGEOMETRIC, 50, 51, 10), E::K_ABOVE_N, 1, "K > N");
    error(model(K::HYPERGEOMETRIC, 50, 5, 51), E::DRAW_ABOVE_N, 2, "n > N");
    error(model(K::HYPERGEOMETRIC, 50, 5.5, 10), E::NOT_WHOLE, 1, "K = 5.5");
    error(model(K::POISSON, 0), E::NOT_POSITIVE, 0, "lambda = 0");
    error(model(K::POISSON, -2), E::NOT_POSITIVE, 0, "lambda < 0");
    error(model(K::UNIFORM, 5, 5), E::ORDER, 1, "a = b");
    error(model(K::UNIFORM, 6, 5), E::ORDER, 1, "a > b");
    error(model(K::EXPONENTIAL, 0), E::NOT_POSITIVE, 0, "rate 0");
    error(model(K::NORMAL, 0, 0), E::NOT_POSITIVE, 1, "sigma = 0");
    error(model(K::NORMAL, 0, -1), E::NOT_POSITIVE, 1, "sigma < 0");
    error(model(K::NORMAL, 1e15, 1), E::TOO_NARROW, 1, "sigma lost in the digits of mu");
    error(model(K::NORMAL, 1e200, 1), E::TOO_LARGE, 0, "mu beyond the limit");
    error(model(K::STUDENT, .5), E::RANGE, 0, "nu below 1");
    error(model(K::STUDENT, 1e6), E::RANGE, 0, "nu above the limit");
    error(model(K::FISHER, 5, 0), E::RANGE, 1, "d2 = 0");

    // Undefined moments are NaN, never a number.
    check(std::isnan(probMoments(model(K::STUDENT, 1)).mean), "t(1) has no mean");
    check(probMoments(model(K::STUDENT, 2)).mean == 0 && std::isnan(probMoments(model(K::STUDENT, 2)).variance), "t(2): mean 0, no variance");
    near(probMoments(model(K::STUDENT, 3)).variance, 3, "t(3) variance");
    check(std::isnan(probMoments(model(K::FISHER, 5, 2)).mean), "F(5,2) has no mean");
    check(std::isnan(probMoments(model(K::FISHER, 5, 4)).variance), "F(5,4) has no variance");
    near(probMoments(model(K::FISHER, 5, 5)).mean, 5. / 3, "F(5,5) mean");
    near(probMoments(model(K::GEOMETRIC, .2)).mean, 5, "geometric mean counts the trial of the success");
    near(probMoments(model(K::NEGBINOMIAL, 3, .4)).mean, 7.5, "negative binomial mean counts trials");
    check(probMass(model(K::GEOMETRIC, .2), 0) == 0 && probMass(model(K::NEGBINOMIAL, 3, .4), 2) == 0, "first trials: k >= 1, k >= r");

    // Inverse edges.
    check(std::isnan(probInverseLeft(iq, -.1).hi) && std::isnan(probInverseLeft(iq, 1.1).hi), "p outside [0, 1]");
    check(probInverseLeft(iq, 1).hi == inf && probInverseRight(iq, 1).lo == -inf, "the end of an unbounded support");
    check(probInverseLeft(b20, 1).hi == 20, "B(20,.5) inverse of 1");
    check(probInverseLeft(b20, 0).hi == 0, "B(20,.5) inverse of 0");
    near(probInverseCentral(iq, .95).lo, 100 - 15 * 1.959963984540054, "central 95 %, low");
    near(probInverseCentral(iq, .95).hi, 100 + 15 * 1.959963984540054, "central 95 %, high");

    // A missing parameter.
    near(solveNormalSigma(100, 120, .9, false).value, 15.6060829214, "sigma from mu = 100, P(X<=120) = .9", 1e-11);
    near(solveNormalSigma(100, 120, .1, true).value, 15.6060829214, "the same from P(X>=120) = .1", 1e-11);
    near(solveNormalMu(15, 120, .9, false).value, 120 - 15 * 1.2815515655446004, "mu from sigma");
    check(solveNormalSigma(100, 80, .9, false).status == SolveStatus::WRONG_SIDE, "x below mu cannot have P(X<=x) = .9");
    check(solveNormalSigma(100, 100, .5, false).status == SolveStatus::AT_MEAN, "x = mu, p = .5: any sigma");
    check(solveNormalSigma(100, 100, .6, false).status == SolveStatus::AT_MEAN, "x = mu always gives .5, so .6 has no sigma");
    check(solveNormalSigma(100, 120, .5, false).status == SolveStatus::NEEDS_MEAN, "p = .5 away from the mean");
    for (double p : {0., 1., -1., 2.}) check(solveNormalSigma(100, 120, p, false).status == SolveStatus::BAD_P, "p must be inside (0, 1)");
    const SolveTrials t = solveBinomialN(1, 1. / 6, .95);   // 1 − (5/6)^n ≥ .95: n = 17
    check(t.status == SolveStatus::OK && t.n == 17 && t.reached >= .95 && t.before < .95, "fewest throws for a six, 95 %");
    near(t.reached, 1 - std::pow(5. / 6, 17), "probability reached with 17 throws");
    check(solveBinomialN(3, .5, .9).n == 9, "P(X>=3) >= .9 with p = .5 needs n = 9");
    check(solveBinomialN(1, 0, .5).status == SolveStatus::NEVER, "p = 0 never reaches it");
    check(solveBinomialN(1, .5, 1).status == SolveStatus::NEVER, "certainty is never reached");
    check(solveBinomialN(5, 1, .9).n == 5, "p = 1 needs exactly k");
    check(solveBinomialN(1000, 1e-6, .99).status == SolveStatus::TOO_MANY, "more trials than the limit");

    // The other parameters: the law found gives back the probability asked for,
    // and where there is a closed form the value is that one.
    using S = SolveStatus;
    near(solveParameter(K::BINOMIAL, 1, 0, .3, false).value, .7, "B(1,p): P(X=0) = 1 - p");
    near(solveParameter(K::BINOMIAL, 20, 1, .95, true).value, 1 - std::pow(.05, 1. / 20), "P(B(20,p)>=1) = .95");
    near(solveParameter(K::BINOMIAL, 10, 9, .4, false).value, std::pow(.6, .1), "P(B(10,p)<=9) = .4", 1e-13);
    near(solveParameter(K::BINOMIAL, 10, 3, .2, false).value, .48365723741485167, "P(B(10,p)<=3) = .2", 1e-12);
    near(solveParameter(K::GEOMETRIC, 0, 3, .488, false).value, .2, "geometric p from P(X<=3)");
    near(solveParameter(K::GEOMETRIC, 0, 3, .64, true).value, .2, "geometric p from P(X>=3)");
    near(solveParameter(K::EXPONENTIAL, 0, 3, .7768698398515702, false).value, .5, "exponential rate from P(X<=3)");
    near(solveParameter(K::EXPONENTIAL, 0, 3, .22313016014842982, true).value, .5, "exponential rate from P(X>=3)");
    near(solveParameter(K::POISSON, 0, 0, .05, false).value, -std::log(.05), "P(Po(l)=0) = .05");
    near(solveParameter(K::POISSON, 0, 2, .2381033055535443, false).value, 4, "Poisson mean from P(X<=2)", 1e-13);
    for (K kind : {K::BINOMIAL, K::GEOMETRIC, K::POISSON, K::NEGBINOMIAL, K::EXPONENTIAL})
        for (double known : {1., 2., 10., 137., 50000.}) for (double part : {0., .1, .5, 1.}) for (bool right : {false, true})
            for (double t : {1e-12, .001, .05, .5, .9, .999, 1 - 1e-9}) {
                const bool two = kind == K::BINOMIAL || kind == K::NEGBINOMIAL;
                const double lo = kind == K::BINOMIAL ? 0 : kind == K::NEGBINOMIAL ? known : kind == K::POISSON ? 0 : 1;
                const double top = kind == K::BINOMIAL ? known - 1 : lo + 4 * known;
                const double x = std::floor(lo + part * (top - lo)) + (right && kind != K::EXPONENTIAL);
                const SolveResult1 r = solveParameter(kind, known, x, t, right);
                if (r.status == S::OUTSIDE) { check(r.value < PROB_MIN_P || r.value > PROB_MAX_LAMBDA, "outside the limits"); continue; }
                const ProbModel m = model(kind, two ? known : r.value, r.value);
                // p itself near 1 carries only 16 digits, so the way back does not either.
                const double back = right ? probUpper(m, x) : probLower(m, x);
                const double slack = two || kind == K::GEOMETRIC ? 1e-15 * (known + x) / std::max(1 - r.value, 1e-16) / std::max(r.value, 1e-9) : 0;
                if (r.status != S::OK || std::fabs(back - t) > t * std::max(1e-11, 20 * slack) + 1e-16 * slack)
                    std::printf("       kind %d known %g x %g target %.12g right %d: status %d value %.17g back %.17g\n", int(kind), known, x, t, right, int(r.status), r.value, back);
                check(r.status == S::OK && std::fabs(back - t) <= t * std::max(1e-11, 20 * slack) + 1e-16 * slack, "the parameter found gives the probability asked for");
            }
    auto refused = [](const SolveResult1& r, int which, ProbError e, double lo, double hi, const char* what) {
        check(r.status == S::BAD_INPUT && r.check.param == which && r.check.error == e && (e != E::RANGE || (r.check.lo == lo && r.check.hi == hi)), what);
    };
    refused(solveParameter(K::BINOMIAL, 10, 10, .5, false), 1, E::RANGE, 0, 9, "P(X<=n) is 1 for every p");
    refused(solveParameter(K::BINOMIAL, 10, 0, .5, true), 1, E::RANGE, 1, 10, "P(X>=0) is 1 for every p");
    refused(solveParameter(K::BINOMIAL, 10, 2.5, .5, false), 1, E::NOT_WHOLE, 0, 0, "k = 2.5");
    refused(solveParameter(K::BINOMIAL, 0, 1, .5, false), 0, E::RANGE, 1, PROB_MAX_N, "n = 0");
    refused(solveParameter(K::NEGBINOMIAL, 3, 2, .5, false), 1, E::RANGE, 3, PROB_MAX_N, "k < r");
    refused(solveParameter(K::GEOMETRIC, 0, 1, .5, true), 1, E::RANGE, 2, PROB_MAX_N, "P(X>=1) is 1 for every p");
    refused(solveParameter(K::EXPONENTIAL, 0, 0, .5, false), 1, E::NOT_POSITIVE, 0, 0, "x = 0");
    for (double p : {0., 1., -.2, 1.5}) check(solveParameter(K::POISSON, 0, 3, p, false).status == S::BAD_P, "the target must be inside (0, 1)");
    check(solveParameter(K::GEOMETRIC, 0, 1000, 1e-9, false).status == S::OUTSIDE, "a p below the limit is reported");

    // The step of a discrete inverse, and the two outer tails.
    near(probInverseLeft(b20, .95).before, probLower(b20, 13), "B(20,.5): one value before 14");
    near(probInverseRight(b20, .05).before, probUpper(b20, 14), "B(20,.5): one value before 15");
    check(probInverseLeft(b20, 1e-9).before == 0, "nothing before the first value");
    const ProbInverse o = probInverseOuter(iq, .05);
    near(o.lo, 100 - 15 * 1.959963984540054, "outer 5 %, low");
    near(o.hi, 100 + 15 * 1.959963984540054, "outer 5 %, high");
    near(probInverseOuter(model(K::STUDENT, 9), .05).hi, 2.262157162798, "t(9), two tails of 5 %", 1e-12);
    for (int kind = 0; kind <= int(K::NEGBINOMIAL); ++kind) for (double al : {1e-6, .01, .05, .2, .5, .9}) {
        static const double P[5][3] = {{20, .5}, {.2}, {50, 5, 10}, {4}, {3, .4}};
        const ProbModel m = model(static_cast<K>(kind), P[kind][0], P[kind][1], P[kind][2]);
        const ProbInverse t = probInverseOuter(m, al);
        double lo, hi;
        probSupport(m, lo, hi);
        check(probLower(m, t.lo) <= al / 2 * (1 + 1e-12) && probLower(m, std::isfinite(t.lo) ? t.lo + 1 : lo) > al / 2, "outer: the largest lower region");
        check(probUpper(m, t.hi) <= al / 2 * (1 + 1e-12) && probUpper(m, std::isfinite(t.hi) ? t.hi - 1 : hi) > al / 2, "outer: the largest upper region");
        near(t.reached, probLower(m, t.lo) + probUpper(m, t.hi), "outer: probability reached");
    }
    check(probInverseOuter(b20, 0).lo == -inf && probInverseOuter(b20, 0).hi == inf, "alpha = 0: no value on either side");
    check(probInverseOuter(b20, .5).lo == 7 && probInverseOuter(b20, .5).hi == 13, "B(20,.5) two tails of 50 %");
    check(probInverseOuter(iq, 1).lo == 100 && probInverseOuter(iq, 1).hi == 100 && std::isnan(probInverseOuter(iq, 1.5).lo), "alpha = 1 and beyond");

    // Normal approximation with continuity correction.
    using A = ApproxMethod;
    auto approximateBinomial = [](const ProbModel& m, Q q, double x, double y) { return approximate(m, A::NORMAL, q, x, y); };
    const Approximation a = approximateBinomial(model(K::BINOMIAL, 100, .5), Q::LE, 55, 0);
    near(a.exact, .8643734880, "B(100,.5) P(X<=55) exact", 1e-10);
    near(a.approx, .8643339391, "B(100,.5) P(X<=55) approximated", 1e-10);
    check(a.ok && a.to == 55.5 && a.from == -inf && a.rule[0] == 50 && a.rule[1] == 50 && a.reliable && a.model.par[1] == 5, "corrected bound 55.5, N(50, 5)");
    const Approximation e = approximateBinomial(model(K::BINOMIAL, 100, .5), Q::EQUAL, 55, 0);
    check(e.from == 54.5 && e.to == 55.5, "P(X=55) becomes 54.5..55.5");
    const Approximation lt = approximateBinomial(model(K::BINOMIAL, 100, .5), Q::LT, 55, 0);
    check(lt.to == 54.5, "P(X<55) becomes X <= 54.5");
    check(!approximateBinomial(model(K::BINOMIAL, 100, 0), Q::LE, 5, 0).ok, "no approximation for p = 0");
    // Without it, and the Poisson and binomial ones.
    const ProbModel half = model(K::BINOMIAL, 100, .5), rare = model(K::BINOMIAL, 100, .02), cards = model(K::HYPERGEOMETRIC, 1000, 100, 20);
    near(approximate(half, A::NORMAL_PLAIN, Q::LE, 55, 0).approx, normalCdf(1), "without correction: P(Y<=55) = Phi(1)");
    near(approximate(half, A::NORMAL_PLAIN, Q::LT, 55, 0).approx, normalCdf(1), "without correction < and <= are the same");
    near(approximate(half, A::NORMAL_PLAIN, Q::BETWEEN, 45, 55).approx, normalCdf(1) - normalCdf(-1), "without correction, an interval");
    near(approximate(half, A::NORMAL_PLAIN, Q::GE, 55, 0).approx, normalSf(1), "without correction, a right tail");
    check(approximate(half, A::NORMAL_PLAIN, Q::EQUAL, 55, 0).approx == 0, "without correction a single value gets 0");
    const Approximation po = approximate(rare, A::POISSON, Q::LE, 3, 0);
    near(po.approx, std::exp(-2.) * (1 + 2 + 2 + 8. / 6), "Po(2) P(X<=3)");
    near(po.exact, probLower(rare, 3), "B(100,.02) P(X<=3)");
    check(po.ok && po.reliable && po.model.par[0] == 2 && !approximate(half, A::POISSON, Q::LE, 3, 0).reliable, "n >= 20 and p <= .05");
    near(approximate(rare, A::POISSON, Q::GT, 3, 0).approx, probUpper(model(K::POISSON, 2), 4), "Poisson: > stays strict");
    near(approximate(rare, A::POISSON, Q::BETWEEN_OPEN, 1, 4).approx, probBetween(model(K::POISSON, 2), 2, 3), "Poisson: strict interval");
    check(!approximate(model(K::BINOMIAL, 10, 0), A::POISSON, Q::LE, 3, 0).ok, "no Poisson with mean 0");
    const Approximation bi = approximate(cards, A::BINOMIAL, Q::EQUAL, 2, 0);
    near(bi.approx, probMass(model(K::BINOMIAL, 20, .1), 2), "H(1000,100,20) by B(20,.1)");
    check(bi.reliable && bi.rule[0] == .02 && !approximate(model(K::HYPERGEOMETRIC, 50, 5, 10), A::BINOMIAL, Q::LE, 2, 0).reliable, "n/N up to 5 %");
    check(!approximate(half, A::BINOMIAL, Q::LE, 2, 0).ok && !approximate(cards, A::NORMAL, Q::LE, 2, 0).ok, "each method for its own law");

    // Shared beta: the case that lost seven digits (P(NB(3, 1e-9) >= k)).
    near(betaI(4732050804., 3, 1 - 1e-9, 1e-9), .14911018551049608, "incomplete beta with a = 4.7e9, b = 3", 1e-12);

    // Nothing above allocates, and no accepted input is slow.
    long before = g_allocs;
    // aX + bY: the law, against the sum over every way of adding up.
    auto convolution = [](const ProbModel& x, const ProbModel& y, const ProbModel& s, int last) {
        double off = 0;
        for (int k = 0; k <= last; ++k) {
            double p = 0;
            for (int i = 0; i <= k; ++i) p += probMass(x, i) * probMass(y, k - i);
            off = std::max(off, std::fabs(p / probMass(s, k) - 1));
        }
        return off;
    };
    {
        const ProbModel b1 = model(K::BINOMIAL, 20, .3), b2 = model(K::BINOMIAL, 35, .3), p1 = model(K::POISSON, 4), p2 = model(K::POISSON, 2.5);
        SumOfTwo s = sumOfTwo(b1, b2, 1, 1);
        check(s.law == SumLaw::KNOWN && s.model.par[0] == 55 && s.model.par[1] == .3, "B(20, p) + B(35, p) = B(55, p)");
        check(convolution(b1, b2, s.model, 55) < 1e-12, "binomial sum against the convolution");
        near(s.mean, 16.5, "mean of the binomial sum"); near(s.variance, 11.55, "variance of the binomial sum");
        s = sumOfTwo(p1, p2, 1, 1);
        check(s.law == SumLaw::KNOWN && s.model.par[0] == 6.5 && convolution(p1, p2, s.model, 60) < 1e-12, "Poisson sum against the convolution");
        s = sumOfTwo(p1, p2, 1, -1);
        check(s.law == SumLaw::ONLY_SUM, "a difference of Poisson is not Poisson"); near(s.mean, 1.5, "its mean"); near(s.variance, 6.5, "its variance");
        check(sumOfTwo(b1, model(K::BINOMIAL, 5, .4), 1, 1).law == SumLaw::OTHER_P, "binomials with different p");
        check(sumOfTwo(b1, model(K::BINOMIAL, 5, .4), 1, 0).model.par[0] == 20, "1X + 0Y is X");
        check(sumOfTwo(model(K::BINOMIAL, 6e5, .3), model(K::BINOMIAL, 6e5, .3), 1, 1).law == SumLaw::TOO_LARGE, "beyond the limit of n");
        s = sumOfTwo(model(K::NORMAL, 100, 15), model(K::NORMAL, 65, 20), 3, -2);
        check(s.law == SumLaw::KNOWN, "normals, any a and b"); near(s.model.par[0], 170, "3X − 2Y: mean"); near(s.model.par[1], std::sqrt(3625.), "3X − 2Y: σ");
        check(sumOfTwo(model(K::NORMAL, 0, 1), model(K::NORMAL, 0, 1), 0, 0).law == SumLaw::CONSTANT, "0X + 0Y is a number");
    }

    double worst = 0;
    const ProbModel heavy[] = {model(K::BINOMIAL, 1e6, .5), model(K::HYPERGEOMETRIC, 1e6, 5e5, 5e5), model(K::POISSON, 1e6), model(K::GEOMETRIC, 1e-9),
                               model(K::NEGBINOMIAL, 1e5, 1e-9), model(K::STUDENT, 1e5), model(K::STUDENT, 1), model(K::CHI2, 1e5), model(K::FISHER, 1e5, 1e5),
                               model(K::FISHER, 1, 1), model(K::FISHER, 1, 1e5), model(K::FISHER, 1e5, 1), model(K::NORMAL, 0, 1),
                               model(K::UNIFORM, 0, 1), model(K::EXPONENTIAL, 1),
                               model(K::GAMMA, 1e5, 1), model(K::GAMMA, .1, 1), model(K::BETA, 1e5, 1e5), model(K::BETA, .1, 1e5), model(K::WEIBULL, .1, 1),
                               model(K::WEIBULL, 1000, 1), model(K::LOGNORMAL, 0, 10)};
    volatile double sink = 0;
    // The best of three runs: a busy PC is not a slow algorithm.
    auto timed = [&](auto&& call) {
        double best = 1e9;
        for (int i = 0; i < 3; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            sink = sink + call();
            best = std::min(best, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count());
        }
        worst = std::max(worst, best / 1000);
        return best;
    };
    static const char* const names[PROB_KINDS] = {"Binomial", "Geometric", "Hypergeometric", "Poisson", "NegBinomial", "Uniform",
                                                  "Exponential", "Normal", "Student", "Chi2", "F", "Gamma", "Beta", "Weibull", "Lognormal"};
    double ask[PROB_KINDS] = {}, inverse[PROB_KINDS] = {}, graph[PROB_KINDS] = {};
    for (const ProbModel& m : heavy) {
        const int kind = static_cast<int>(m.kind);
        const ProbMoments mo = probMoments(m);
        const double c = std::isnan(mo.mean) ? 1 : std::floor(mo.mean), s = std::isnan(mo.sd) ? 1 : std::ceil(mo.sd);
        for (double z : {-8., -1., 0., 1., 8., 1e6})
            for (int q = 0; q < PROB_QUESTIONS; ++q)
                ask[kind] = std::max(ask[kind], timed([&] { return probAsk(m, static_cast<Q>(q), c + z * s, c + (z + 1) * s).value; }));
        for (double p : {1e-300, 1e-15, .3, .5, .999999}) {
            inverse[kind] = std::max(inverse[kind], timed([&] { return probInverseLeft(m, p).reached; }));
            inverse[kind] = std::max(inverse[kind], timed([&] { return probInverseRight(m, p).reached; }));
            inverse[kind] = std::max(inverse[kind], timed([&] { return probInverseCentral(m, p).reached; }));
        }
        graph[kind] = std::max(graph[kind], timed([&] {   // the 150 heights of a curve
            double sum = 0;
            for (int i = 0; i < 150; ++i) sum += probMass(m, std::floor(c + (i - 75) * s / 20));
            return sum;
        }));
    }
    std::printf("worst case, microseconds on this PC\n%-16s %10s %10s %10s\n", "distribution", "question", "inverse", "graph");
    for (int k = 0; k < PROB_KINDS; ++k) std::printf("%-16s %10.1f %10.1f %10.1f\n", names[k], ask[k], inverse[k], graph[k]);
    check(g_allocs == before, "no heap allocation");
    check(worst < 20, "the slowest accepted input stays under 20 ms on a PC");
    std::printf("slowest call: %.3f ms\n%d checks, %d failed\n", worst, g_pass + g_fail, g_fail);
    return g_fail ? 1 : 0;
}
