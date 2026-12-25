// SPDX-License-Identifier: GPL-3.0-or-later
// Numerical integration shared by the distributions built from a normal and
// an independent χ² scale (STATISTICS-REVAMP-01): the studentized range
// (StatsAnova) and the noncentral t (StatsPower). Internal to numos::stats.
#pragma once
#include <algorithm>
#include <cmath>

#include "StatsDistributions.h"

namespace numos::stats::glq {

// 16-point Gauss–Legendre on [−1, 1]: the positive nodes and their weights.
constexpr double GL_X[8] = {0.09501250983763744, 0.2816035507792589, 0.45801677765722737, 0.6178762444026438,
                            0.755404408355003,   0.8656312023878318, 0.9445750230732326,  0.9894009349916499};
constexpr double GL_W[8] = {0.18945061045506864, 0.18260341504492364, 0.16915651939500265, 0.1495959888165767,
                            0.12462897125553407, 0.0951585116824926,  0.062253523938647456, 0.027152459411754176};
constexpr int GL_N = 16;

// ∫ f over [a, b] in `panels` equal panels of 16 nodes.
template <typename F>
double integrate(double a, double b, int panels, F f) {
    const double h = (b - a) / panels;
    double sum = 0.0;
    for (int p = 0; p < panels; ++p) {
        const double mid = a + (p + 0.5) * h, half = 0.5 * h;
        for (int i = 0; i < GL_N / 2; ++i) sum += half * GL_W[i] * (f(mid - half * GL_X[i]) + f(mid + half * GL_X[i]));
    }
    return sum;
}

// The scale S = √(χ²_df / df): the log of its density's constant, and
// breakpoints at quantiles of S (the first and last hold all but ~1e-15), in
// increasing order. Density: exp(logC + (df − 1) ln s − df s² / 2).
constexpr int S_BREAKS = 13;
struct ScaleDist {
    double df = -1, logC = 0;
    double at[S_BREAKS] = {};
};
inline void buildScaleDist(double df, ScaleDist& sd) {
    static const double U[S_BREAKS] = {1e-15, 1e-9, 1e-5, 1e-3, 0.02, 0.2, 0.5, 0.8, 0.98, 1e-3, 1e-5, 1e-9, 1e-15};
    sd.logC = std::log(2.0) + 0.5 * df * std::log(df) - 0.5 * df * std::log(2.0) - std::lgamma(0.5 * df);
    for (int i = 0; i < S_BREAKS; ++i) {
        const double x = i < 9 ? chi2Quantile(U[i], df) : chi2Isf(U[i], df);   // the last four: upper tail
        sd.at[i] = std::sqrt(std::max(0.0, x) / df);
    }
    sd.df = df;
}
inline double scaleDensity(const ScaleDist& sd, double s) {
    if (!(s > 0)) return 0.0;
    return std::exp(sd.logC + (sd.df - 1.0) * std::log(s) - 0.5 * sd.df * s * s);
}

}  // namespace numos::stats::glq
