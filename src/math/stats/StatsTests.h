// SPDX-License-Identifier: GPL-3.0-or-later
// Tests on the data themselves (STATISTICS-REVAMP-01, phase 3): normality of
// one sample and equality of spread across groups. Pure C++, host-checked
// against scipy.stats.
#pragma once
#include <cmath>
#include <cstddef>

#include "StatsDescriptive.h"

namespace numos::stats {

// Above this many values (frequencies counted) the tests are not run.
constexpr size_t kMaxTestValues = 5000;

// ── Normality ───────────────────────────────────────────────────────────────
// Shapiro–Wilk: W and its p-value by Royston's approximation (AS R94, as in
// scipy.stats.shapiro); needs 3 ≤ n ≤ 5000 and values that are not all equal.
// Lilliefors: the Kolmogorov–Smirnov distance D to the normal with the
// sample's own mean and s, and its p-value by the Dallal–Wilkinson
// approximation, which only holds up to 0.10: above it pAbove is set and p is
// 0.10. Needs n ≥ 5.
struct Normality {
    bool swOk = false;
    double w = NAN, pW = NAN;
    bool lfOk = false;
    double d = NAN, pD = NAN;
    bool pDAbove = false;   // p > 0.10 (not computed more precisely)
};
// `sorted`: by x, frequencies whole (each copy is one value).
Normality normality(const Weighted* sorted, size_t count);

// ── Equal spread across groups ──────────────────────────────────────────────
// Levene's test centred on the group medians (Brown–Forsythe; scipy's
// default): F with k − 1 and N − k degrees of freedom. Bartlett's test: χ²
// with k − 1 degrees of freedom, assumes normal data and needs every group's
// variance above 0. Only groups with at least 2 values take part; at least
// 2 such groups are needed.
struct Homogeneity {
    bool ok = false;        // Levene computed
    int k = 0;              // groups taking part
    double n = 0;           // their values
    double levene = NAN, leveneP = NAN, df1 = 0, df2 = 0;
    bool bartlettOk = false;
    double bartlett = NAN, bartlettP = NAN;
};
// groups[i]: the values of group i (any order, frequencies whole).
Homogeneity homogeneity(const Weighted* const* groups, const size_t* sizes, int k);

// ── Two variables ───────────────────────────────────────────────────────────
// Pearson's r with r² and the p-value of r = 0 (t with n − 2 df), Spearman's
// ρ (r of the ranks, ties sharing their average rank) with the same t
// approximation as scipy.stats.spearmanr, and the covariances s_xy (n − 1)
// and σ_xy (n). Frequencies count as copies of the pair.
struct Pair {
    double x, y, w;
};
struct Correlation {
    bool ok = false;        // at least 2 pairs (covariances)
    double n = 0;
    double meanX = 0, meanY = 0;
    double sxy = NAN, sigmaXY = NAN;
    bool rOk = false;       // neither variable constant
    double r = NAN, r2 = NAN, pR = NAN;       // pR needs n ≥ 3
    double rho = NAN, pRho = NAN;
};
Correlation correlate(const Pair* pairs, size_t count);

}  // namespace numos::stats
