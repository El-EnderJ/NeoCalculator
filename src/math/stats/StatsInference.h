// SPDX-License-Identifier: GPL-3.0-or-later
// Hypothesis tests and confidence intervals from summary numbers
// (STATISTICS-REVAMP-01, phase 4A): means (z, t; one sample, two samples
// pooled or Welch), proportions (one, two), variances (χ², F). The app turns
// lists into these numbers (paired data: the differences, as one sample).
// Pure C++, host-checked against scipy.stats.
//
// The interval matches the alternative, so it always agrees with the test at
// the same α: two-sided for ≠, a lower bound for >, an upper bound for <
// (the other end is ±∞, or 0 for a variance). This is what scipy's
// confidence_interval() returns for the same alternative.
#pragma once
#include <cmath>
#include <cstdint>

namespace numos::stats {

enum class Tail : uint8_t { TWO, LESS, GREATER };   // H1: ≠, <, >
enum class Dist : uint8_t { NORMAL, T, CHI2, F };

struct Inference {
    bool ok = false;
    Dist dist = Dist::NORMAL;
    double df1 = NAN, df2 = NAN;     // t and χ²: df1; F: df1, df2
    double stat = NAN;               // z, t, χ² or F
    double p = NAN;
    double estimate = NAN;           // x̄, x̄1 − x̄2, p̂, p̂1 − p̂2, s², s1²/s2²
    double se = NAN;                 // of the estimate (z, t, proportions)
    double margin = NAN;             // half width of a two-sided z / t interval
    double lo = NAN, hi = NAN;       // the interval at 1 − α (see above)
    double critLo = NAN, critHi = NAN;   // rejection region on the statistic's scale; NaN: none on that side
    double pooled = NAN;             // pooled s (pooled t) or pooled p̂ (two proportions)
};

// The distribution's pdf, lower and upper tail at x (for drawing the curve).
double distPdf(Dist d, double x, double df1, double df2);
double distCdf(Dist d, double x, double df1, double df2);
double distQuantile(Dist d, double p, double df1, double df2);

// Means. σ known: z; otherwise t (s from the sample, n ≥ 2).
Inference zMean(double mean, double sigma, double n, double mu0, Tail tail, double alpha);
Inference tMean(double mean, double s, double n, double mu0, Tail tail, double alpha);
Inference zMean2(double m1, double sigma1, double n1, double m2, double sigma2, double n2, Tail tail, double alpha);
// pooled: one variance (df n1 + n2 − 2); otherwise Welch (Satterthwaite df).
Inference tMean2(double m1, double s1, double n1, double m2, double s2, double n2, bool pooled, Tail tail,
                 double alpha);

// Proportions: x successes in n trials (whole numbers, 0 ≤ x ≤ n). The test
// uses p0 (one sample) or the pooled p̂ (two samples) in its standard error;
// the interval uses the sample proportions (Wald).
Inference zProp(double x, double n, double p0, Tail tail, double alpha);
Inference zProp2(double x1, double n1, double x2, double n2, Tail tail, double alpha);

// Variances. χ²: H0 σ = sigma0 (a standard deviation), interval for σ².
// F: H0 σ1 = σ2, F = s1²/s2², interval for σ1²/σ2². Two-sided p is twice the
// smaller tail.
Inference chi2Var(double s, double n, double sigma0, Tail tail, double alpha);
Inference fVar2(double s1, double n1, double s2, double n2, Tail tail, double alpha);

// Counts (phase 4B). χ² tests are right-tailed: `tail` does not apply.
// Goodness of fit: k observed counts against expected weights, scaled to the
// observed total (nullptr: equal shares). Fills expected[k] and contrib[k]
// ((O − E)²/E); df = k − 1. Needs k ≥ 2, counts ≥ 0 with a total above 0,
// weights above 0.
Inference chi2Fit(const double* observed, const double* weights, int k, double alpha, double* expected,
                  double* contrib);
// Independence / homogeneity of a rows × cols table (row-major), without a
// continuity correction (scipy.stats.chi2_contingency with correction=False).
// Needs 2 rows and 2 columns or more, every row and column total above 0.
Inference chi2Table(const double* observed, int rows, int cols, double alpha, double* expected, double* contrib);
// Fisher's exact test of [[a, b], [c, d]] (whole counts). estimate is the
// sample odds ratio ad/bc; LESS: P(X ≤ a), GREATER: P(X ≥ a), TWO: the sum of
// the tables no more likely than this one (relative tolerance 1e-7).
Inference fisherExact(double a, double b, double c, double d, Tail tail, double alpha);

}  // namespace numos::stats
