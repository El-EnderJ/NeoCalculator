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
#pragma once

#include <cstdint>

namespace numos::stats {

enum class ProbKind : uint8_t {
    BINOMIAL, GEOMETRIC, HYPERGEOMETRIC, POISSON, NEGBINOMIAL,   // discrete
    UNIFORM, EXPONENTIAL, NORMAL, STUDENT, CHI2, FISHER,         // continuous
    GAMMA, BETA, WEIBULL, LOGNORMAL                              // continuous: new kinds go at the end, saved files count them
};
constexpr int PROB_KINDS = 15;

// par: Binomial n, p · Geometric p · Hypergeometric N (population), K
// (successes in it), n (drawn) · Poisson λ · NegBinomial r, p · Uniform a, b ·
// Exponential λ · Normal μ, σ · Student ν · χ² ν · F d1, d2 · Gamma α, λ (rate) ·
// Beta α, β · Weibull β (shape), η (scale) · Log-normal μ, σ of ln X.
struct ProbModel {
    ProbKind kind = ProbKind::NORMAL;
    double par[3] = {0, 1, 0};
};

inline bool probDiscrete(ProbKind k) { return k <= ProbKind::NEGBINOMIAL; }
int probParams(ProbKind k);

// ── Parameters ──────────────────────────────────────────────────────────────
// Limits: they keep every evaluation bounded, so no input can stall the device.
constexpr double PROB_MAX_N = 1e6;         // binomial n, hypergeometric N
constexpr double PROB_MAX_R = 1e5;         // negative binomial r
constexpr double PROB_MIN_P = 1e-9;        // geometric and negative binomial p
constexpr double PROB_MAX_LAMBDA = 1e6;    // Poisson λ
constexpr double PROB_MAX_DF = 1e5;        // ν, d1, d2 (whole or not, at least 1)
constexpr double PROB_MIN_SHAPE = 0.1;     // α, β
constexpr double PROB_MAX_SHAPE = 1e5;     // α, β of the gamma and the beta
constexpr double PROB_MAX_WEIBULL = 1000;  // β of the Weibull
constexpr double PROB_MAX_LOG = 100;       // |μ| of ln X
constexpr double PROB_MIN_LOG_SD = 1e-3, PROB_MAX_LOG_SD = 10;   // σ of ln X
constexpr double PROB_MAX_ABS = 1e100;     // any other number
constexpr double PROB_MIN_SPREAD = 1e-10;  // σ/|μ| and (b − a)/max(|a|, |b|)

enum class ProbError : uint8_t {
    NONE,
    MISSING,       // no value (NaN)
    NOT_WHOLE,     // must be a whole number
    RANGE,         // must be from `lo` to `hi`
    NOT_POSITIVE,  // must be above 0
    ZERO_P,        // p = 0: the success never comes
    K_ABOVE_N,     // K > N
    DRAW_ABOVE_N,  // n > N
    ORDER,         // a must be below b
    TOO_NARROW,    // the spread is lost in the digits of the location
    TOO_LARGE      // beyond PROB_MAX_ABS (or below its inverse)
};
struct ProbCheck {
    ProbError error = ProbError::NONE;
    int param = -1;            // the parameter the message belongs to
    double lo = 0, hi = 0;     // RANGE
    bool ok() const { return error == ProbError::NONE; }
};
ProbCheck checkModel(const ProbModel& m);

// ── Values (the model must pass checkModel) ─────────────────────────────────
void probSupport(const ProbModel& m, double& lo, double& hi);   // ±infinity when unbounded
double probMass(const ProbModel& m, double x);    // P(X = x) if discrete, else the density
double probLower(const ProbModel& m, double x);   // P(X ≤ x)
double probUpper(const ProbModel& m, double x);   // P(X ≥ x)
double probBetween(const ProbModel& m, double a, double b);   // P(a ≤ X ≤ b), 0 if a > b

struct ProbMoments { double mean, variance, sd; };
ProbMoments probMoments(const ProbModel& m);

// The question asked on screen. Strict and non-strict differ only for the
// discrete laws. `complement` is 1 − value, computed directly.
enum class ProbQuestion : uint8_t { LE, LT, GE, GT, BETWEEN, BETWEEN_OPEN, EQUAL };
constexpr int PROB_QUESTIONS = 7;
struct ProbAnswer { double value = 0, complement = 1; };
ProbAnswer probAsk(const ProbModel& m, ProbQuestion q, double a, double b);
// The whole numbers a discrete question covers: first..last (last < first: none).
void probCovered(const ProbModel& m, ProbQuestion q, double a, double b, double& first, double& last);

// ── Inverses ────────────────────────────────────────────────────────────────
// `reached` is the probability at the value found: P(X ≤ k), P(X ≥ k) or
// P(lo ≤ X ≤ hi). NaN for p outside [0, 1]; ±infinity when only the end of an
// unbounded support would do.
// For a discrete law `before` is the probability one value earlier (k − 1), the
// other side of the step that passes over p.
struct ProbInverse { double lo, hi, reached, before = 0; };
ProbInverse probInverseLeft(const ProbModel& m, double p);
ProbInverse probInverseRight(const ProbModel& m, double q);
ProbInverse probInverseCentral(const ProbModel& m, double p);
// Two outer tails: P(X ≤ lo) and P(X ≥ hi) are α/2 each (at most α/2 for a
// discrete law; ±infinity on a side where no value is that rare).
ProbInverse probInverseOuter(const ProbModel& m, double alpha);

// ── A missing parameter ─────────────────────────────────────────────────────
enum class SolveStatus : uint8_t {
    OK,
    BAD_P,        // p must be strictly between 0 and 1
    BAD_INPUT,    // x, μ or σ not usable; `check` says which and why
    WRONG_SIDE,   // that probability needs x on the other side of μ
    AT_MEAN,      // x = μ gives ½ whatever σ is
    NEEDS_MEAN,   // ½ needs x = μ
    NEVER,        // p = 0 or the target 1: no number of trials is enough
    TOO_MANY,     // more than PROB_MAX_N trials
    OUTSIDE       // it exists, but beyond the limits of the parameter
};
// check.param: 0 the known parameter, 1 the bound.
struct SolveResult1 { SolveStatus status = SolveStatus::BAD_INPUT; double value = 0; ProbCheck check = {}; };
// N(μ, σ) with P(X ≤ x) = p (or P(X ≥ x) = p when `right`).
SolveResult1 solveNormalSigma(double mu, double x, double p, bool right);
SolveResult1 solveNormalMu(double sigma, double x, double p, bool right);
// The p of a binomial (known = n), geometric or negative binomial (known = r),
// or the λ of a Poisson or an exponential, with P(X ≤ x) = target (P(X ≥ x)
// when `right`).
SolveResult1 solveParameter(ProbKind kind, double known, double x, double target, bool right);
// The fewest trials n with P(X ≥ k) ≥ target for X ~ B(n, p).
struct SolveTrials { SolveStatus status = SolveStatus::BAD_INPUT; double n = 0, reached = 0, before = 0; };
SolveTrials solveBinomialN(double k, double p, double target);

// ── A simpler law in place of the exact one ─────────────────────────────────
enum class ApproxMethod : uint8_t {
    NORMAL,         // B(n, p) ≈ N(np, √np(1 − p)), half a unit out on each side
    NORMAL_PLAIN,   // the same without that continuity correction
    POISSON,        // B(n, p) ≈ Po(np)
    BINOMIAL        // H(N, K, n) ≈ B(n, K/N)
};
struct Approximation {
    bool ok = false;             // false: that law does not exist here (p = 0…)
    ApproxMethod method = ApproxMethod::NORMAL;
    ProbModel model;             // the simpler law
    double from = 0, to = 0;     // the bounds it is asked for (±infinity when open)
    double exact = 0, approx = 0;
    double rule[2] = {0, 0};     // np and n(1 − p); n and p; n/N
    bool reliable = false;       // both ≥ 5; n ≥ 20 and p ≤ 0.05; n/N ≤ 0.05
};
Approximation approximate(const ProbModel& m, ApproxMethod method, ProbQuestion q, double a, double b);

// ── aX + bY, with X and Y independent and of the same family ────────────────
// The mean and the variance always follow. The law is known for two normals,
// and for X + Y of two Poisson or two binomials with the same p.
enum class SumLaw : uint8_t {
    KNOWN,         // `model` is the law
    CONSTANT,      // a = b = 0
    ONLY_SUM,      // discrete: a and b must both be 1
    OTHER_P,       // binomials with different p
    TOO_LARGE      // the law exists beyond the limits of its parameters
};
struct SumOfTwo {
    SumLaw law = SumLaw::CONSTANT;
    ProbModel model;
    double mean = 0, variance = 0, sd = 0;
};
/// Both models must pass checkModel; for normal, binomial and Poisson only.
SumOfTwo sumOfTwo(const ProbModel& x, const ProbModel& y, double a, double b);


// ── Multinomial ─────────────────────────────────────────────────────────────
// P(X₁ = x₁, …, X_c = x_c) in n = Σ xᵢ trials with c possible outcomes. The last
// probability is what the others leave.
constexpr int MIN_CATEGORIES = 2, MAX_CATEGORIES = 6;
struct Multinomial {
    enum class Error : uint8_t { NONE, P_RANGE, SUM_ABOVE_ONE, NOT_WHOLE, X_RANGE, TOO_MANY };
    Error error = Error::NONE;
    int field = -1;                    // 2i for pᵢ, 2i + 1 for xᵢ
    double p[MAX_CATEGORIES] = {}, x[MAX_CATEGORIES] = {};
    double n = 0, probability = 0;
    bool ok() const { return error == Error::NONE; }
};
/// `p` has categories − 1 values; the xᵢ add up to PROB_MAX_N at most.
Multinomial solveMultinomial(int categories, const double* p, const double* x);

}  // namespace numos::stats
