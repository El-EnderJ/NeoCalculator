// SPDX-License-Identifier: GPL-3.0-or-later
// Non-parametric tests (STATISTICS-REVAMP-01, phase 5A): the sign test and
// Wilcoxon's signed-rank test (one sample against a median, or paired
// differences), the Mann–Whitney U test (two independent samples) and the
// Kruskal–Wallis H test (k groups). Pure C++, host-checked against
// scipy.stats (binomtest, wilcoxon, mannwhitneyu, kruskal) with their default
// settings.
//
// How the p-value is found follows scipy's "auto" choice:
//  - sign test: the binomial distribution with p = ½ (always exact);
//  - Wilcoxon: exact when no difference is 0 or tied and there are at most
//    50 values; with ties or zeros and at most 13 values, every one of the 2ⁿ
//    sign patterns is counted (scipy's permutation test, deterministic at that
//    size); otherwise the normal approximation with the tie correction and no
//    continuity correction;
//  - Mann–Whitney: exact when one sample has at most 8 values and there are
//    no ties; otherwise the normal approximation with the tie correction and
//    the continuity correction. One difference from scipy: the exact
//    distribution is only built while n1·n2 ≤ 2000 (above that the normal
//    approximation is used, so a list of 8 against more than 250 values is
//    approximated where scipy would count exactly);
//  - Kruskal–Wallis: χ² with k − 1 degrees of freedom, tie-corrected.
#pragma once
#include "StatsInference.h"

namespace numos::stats {

enum class RankMethod : uint8_t { EXACT, PERMUTATION, NORMAL, CHI2 };

struct RankResult {
    bool ok = false;
    RankMethod method = RankMethod::NORMAL;
    int n = 0;          // values taking part (sign, Wilcoxon: the differences that are not 0)
    int zeros = 0;      // sign, Wilcoxon: differences equal to 0, left out
    bool ties = false;  // tied values (Wilcoxon: tied |d|)
    double stat = NAN;  // sign: S+ (above); Wilcoxon: W+; Mann–Whitney: U1; Kruskal–Wallis: H
    double stat2 = NAN; // sign: S− (below); Wilcoxon: W−; Mann–Whitney: U2 = n1·n2 − U1
    double z = NAN;     // the normal approximation when it gives p, oriented like stat
                        // (p agrees with z on the curve: two-sided 2·P(Z > |z|))
    double df = NAN;    // Kruskal–Wallis: k − 1
    double p = NAN;
};

// d: the differences (x − median under H0, or x − y). Needs one that is not 0.
// GREATER: values tend to be above (S+ large).
RankResult signTest(const double* d, int n, Tail tail);
// d as for the sign test. GREATER: W+ large.
RankResult wilcoxonSignedRank(const double* d, int n, Tail tail);
// GREATER: x tends to be larger than y (U1 large). Needs n1, n2 ≥ 1.
RankResult mannWhitney(const double* x, int n1, const double* y, int n2, Tail tail);
// y[i] in group[i] ∈ [0, k). Needs k ≥ 2 groups with a value each and some
// values that differ. meanRank (k entries, may be null): the groups' mean ranks.
RankResult kruskalWallis(const double* y, const int* group, int n, int k, double* meanRank);

}  // namespace numos::stats
