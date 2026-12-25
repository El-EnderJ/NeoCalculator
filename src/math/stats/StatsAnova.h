// SPDX-License-Identifier: GPL-3.0-or-later
// Analysis of variance (STATISTICS-REVAMP-01, phase 4C): one-way ANOVA from
// group summaries, two-way ANOVA of a balanced design (with the interaction
// when every cell holds two values or more), and pairwise comparisons after a
// one-way ANOVA: Tukey's HSD (studentized range) and Bonferroni (t with the
// pooled error). Pure C++, host-checked against scipy.stats (f_oneway,
// tukey_hsd, studentized_range) and the textbook formulas.
#pragma once
#include "StatsInference.h"

namespace numos::stats {

struct GroupStat {
    double n = 0, mean = NAN, s = NAN;   // s: sample SD (NaN or 0 when n = 1)
};

// One line of an ANOVA table; f and p are NaN for the error and total lines.
struct AnovaRow {
    double ss = NAN, df = NAN, ms = NAN, f = NAN, p = NAN;
};

// One-way ANOVA of k groups: rows[0] between groups, rows[1] error (within),
// rows[2] total. The result is the F test (right-tailed, critHi at α). Needs
// k ≥ 2, every n ≥ 1, N − k ≥ 1 and some spread inside the groups.
Inference anova1(const GroupStat* g, int k, double alpha, AnovaRow rows[3]);

// Pairwise comparisons of group means after a one-way ANOVA.
enum class PostHoc : uint8_t { NONE, TUKEY, BONFERRONI };
struct Comparison {
    int i = 0, j = 0;                    // groups, i < j
    double diff = NAN;                   // mean_i − mean_j
    double se = NAN;                     // Tukey: √(MSE/2·(1/n_i + 1/n_j)); Bonferroni: √(MSE·(1/n_i + 1/n_j))
    double stat = NAN;                   // q (Tukey) or t (Bonferroni), from |diff|
    double p = NAN;                      // adjusted (Bonferroni: min(1, m·p))
    double lo = NAN, hi = NAN;           // simultaneous interval at 1 − α
};
// Fills out[] with the pairs (0,1), (0,2) … (k−2,k−1), at most `max`; the
// number written, or 0 when the inputs do not allow it (mse ≤ 0, dfe < 1).
int comparePairs(PostHoc kind, const GroupStat* g, int k, double mse, double dfe, double alpha, Comparison* out,
                 int max);

// The studentized range of k means with df error degrees of freedom:
// P(Q ≤ q), P(Q > q) and the quantile.
double rangeCdf(double q, double k, double df);
double rangeSf(double q, double k, double df);
double rangeQuantile(double p, double k, double df);

// Two-way ANOVA of a balanced design: n observations y with levels
// ia ∈ [0, la) and ib ∈ [0, lb); every cell holds the same r ≥ 1 values.
// r ≥ 2: rows a, b, ab and error; r = 1: no interaction, the error is the
// residual with (la − 1)(lb − 1) df.
struct Anova2 {
    enum Status : uint8_t { OK, EMPTY_CELL, UNBALANCED, NO_SPREAD, TOO_SMALL };
    Status status = TOO_SMALL;
    bool interaction = false;
    int r = 0;                           // values per cell
    AnovaRow a, b, ab, error, total;
};
Anova2 anova2(const double* y, const int* ia, const int* ib, int n, int la, int lb);

}  // namespace numos::stats
