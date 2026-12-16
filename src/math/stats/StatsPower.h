// SPDX-License-Identifier: GPL-3.0-or-later
// Power and sample size (STATISTICS-REVAMP-01, phase 5B) for the 1-sample
// (or paired) t test, the 2-sample pooled t test with n per group, and the
// 1- and 2-proportion z tests with n per group. Given all but one of power,
// n and the effect, finds the last. Pure C++, host-checked against scipy.stats
// (nct for the t tests; the textbook normal formulas for proportions).
//
// t: the noncentral t, λ = (δ/σ)·√n (1 sample, df n − 1) or (δ/σ)·√(n/2)
// (2 samples, df 2n − 2). Two-sided power counts both rejection tails.
// Proportions (normal approximation, no continuity correction):
//   1 proportion: H0 SE √(p0 q0 / n), true SE √(p q / n);
//   2 proportions: H0 SE √(2 p̄ q̄ / n) with p̄ = (p1 + p2)/2, true SE
//   √((p1 q1 + p2 q2) / n).
#pragma once
#include "StatsInference.h"

namespace numos::stats {

enum class PowerKind : uint8_t { T1, T2, PROP1, PROP2 };

struct PowerSpec {
    PowerKind kind = PowerKind::T1;
    Tail tail = Tail::TWO;
    double alpha = 0.05;
    double n = NAN;                  // per group (whole, ≥ 2 for t, ≥ 1 for proportions)
    double delta = NAN, sigma = NAN; // t: the true difference (μ − μ0, or μ1 − μ2) and the SD
    double pa = NAN, pb = NAN;       // 1 proportion: p0 (H0) and the true p; 2 proportions: p1 and p2
};

struct PowerResult {
    bool ok = false;
    double power = NAN;
    double df = NAN, nc = NAN;       // t: degrees of freedom and noncentrality λ
    double crit = NAN;               // the critical t or z (two-sided: ±crit)
};

PowerResult power(const PowerSpec& s);
// The smallest whole n (per group) with power ≥ target; NaN when the effect
// points away from H1 or more than 10 000 000 would be needed.
double solveN(const PowerSpec& s, double target);
// The effect that gives power = target at s.n: δ (t; negative for H1 <),
// the true p (1 proportion: above p0, or below for H1 <) or p2 (2 proportions:
// below p1 for H1 >, above for H1 <; two-sided: away from ½). NaN when none.
// Needs α < target < 1.
double solveEffect(const PowerSpec& s, double target);

// The noncentral t: P(T ≤ t) and P(T > t).
double nctCdf(double t, double df, double nc);
double nctSf(double t, double df, double nc);

}  // namespace numos::stats
