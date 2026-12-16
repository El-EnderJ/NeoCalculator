// SPDX-License-Identifier: GPL-3.0-or-later
// Tests and intervals from summary numbers (STATISTICS-REVAMP-01, phase 4A).
#include "StatsInference.h"

#include <algorithm>

#include "StatsDistributions.h"

namespace numos::stats {

namespace {

bool finite(double v) { return std::isfinite(v); }
bool whole(double v) { return finite(v) && v == std::floor(v); }
bool alphaOk(double a) { return finite(a) && a > 0.0 && a < 1.0; }

double cdfOf(Dist d, double x, double a, double b) {
    switch (d) {
        case Dist::NORMAL: return normalCdf(x);
        case Dist::T: return tCdf(x, a);
        case Dist::CHI2: return chi2Cdf(x, a);
        case Dist::F: return fCdf(x, a, b);
    }
    return NAN;
}
double sfOf(Dist d, double x, double a, double b) {
    switch (d) {
        case Dist::NORMAL: return normalSf(x);
        case Dist::T: return tSf(x, a);
        case Dist::CHI2: return chi2Sf(x, a);
        case Dist::F: return fSf(x, a, b);
    }
    return NAN;
}
double qOf(Dist d, double p, double a, double b) {
    switch (d) {
        case Dist::NORMAL: return normalQuantile(p);
        case Dist::T: return tQuantile(p, a);
        case Dist::CHI2: return chi2Quantile(p, a);
        case Dist::F: return fQuantile(p, a, b);
    }
    return NAN;
}
double isfOf(Dist d, double q, double a, double b) {
    switch (d) {
        case Dist::NORMAL: return normalIsf(q);
        case Dist::T: return tIsf(q, a);
        case Dist::CHI2: return chi2Isf(q, a);
        case Dist::F: return fIsf(q, a, b);
    }
    return NAN;
}

// p-value and rejection region of `r.stat` under r.dist. Symmetric
// distributions: two-sided p = 2·P(|X| ≥ |stat|); χ² and F: twice the
// smaller tail, capped at 1.
void finishTest(Inference& r, Tail tail, double alpha) {
    const Dist d = r.dist;
    const double a = r.df1, b = r.df2, x = r.stat;
    const bool symmetric = d == Dist::NORMAL || d == Dist::T;
    switch (tail) {
        case Tail::GREATER:
            r.p = sfOf(d, x, a, b);
            r.critHi = isfOf(d, alpha, a, b);
            break;
        case Tail::LESS:
            r.p = cdfOf(d, x, a, b);
            r.critLo = qOf(d, alpha, a, b);
            break;
        case Tail::TWO:
            if (symmetric) {
                r.p = 2.0 * sfOf(d, std::fabs(x), a, b);
                r.critHi = isfOf(d, alpha / 2.0, a, b);
                r.critLo = -r.critHi;
            } else {
                r.p = 2.0 * std::min(cdfOf(d, x, a, b), sfOf(d, x, a, b));
                r.critLo = qOf(d, alpha / 2.0, a, b);
                r.critHi = isfOf(d, alpha / 2.0, a, b);
            }
            break;
    }
    r.p = std::min(1.0, std::max(0.0, r.p));
}

// est ± q·se, one side open for a one-sided alternative.
void locationInterval(Inference& r, Tail tail, double alpha) {
    const Dist d = r.dist;
    if (tail == Tail::TWO) {
        const double q = isfOf(d, alpha / 2.0, r.df1, r.df2);
        r.margin = q * r.se;
        r.lo = r.estimate - r.margin;
        r.hi = r.estimate + r.margin;
    } else {
        const double q = isfOf(d, alpha, r.df1, r.df2);
        if (tail == Tail::GREATER) { r.lo = r.estimate - q * r.se; r.hi = INFINITY; }
        else { r.lo = -INFINITY; r.hi = r.estimate + q * r.se; }
    }
}

}  // namespace

double distPdf(Dist d, double x, double a, double b) {
    switch (d) {
        case Dist::NORMAL: return normalPdf(x);
        case Dist::T: return tPdf(x, a);
        case Dist::CHI2: return chi2Pdf(x, a);
        case Dist::F: return fPdf(x, a, b);
    }
    return NAN;
}
double distCdf(Dist d, double x, double a, double b) { return cdfOf(d, x, a, b); }
double distQuantile(Dist d, double p, double a, double b) { return qOf(d, p, a, b); }

Inference zMean(double mean, double sigma, double n, double mu0, Tail tail, double alpha) {
    Inference r;
    if (!finite(mean) || !finite(sigma) || sigma <= 0 || !finite(n) || n < 1 || !finite(mu0) || !alphaOk(alpha))
        return r;
    r.dist = Dist::NORMAL;
    r.estimate = mean;
    r.se = sigma / std::sqrt(n);
    r.stat = (mean - mu0) / r.se;
    finishTest(r, tail, alpha);
    locationInterval(r, tail, alpha);
    r.ok = true;
    return r;
}

Inference tMean(double mean, double s, double n, double mu0, Tail tail, double alpha) {
    Inference r;
    if (!finite(mean) || !finite(s) || s <= 0 || !finite(n) || n < 2 || !finite(mu0) || !alphaOk(alpha)) return r;
    r.dist = Dist::T;
    r.df1 = n - 1;
    r.estimate = mean;
    r.se = s / std::sqrt(n);
    r.stat = (mean - mu0) / r.se;
    finishTest(r, tail, alpha);
    locationInterval(r, tail, alpha);
    r.ok = true;
    return r;
}

Inference zMean2(double m1, double sigma1, double n1, double m2, double sigma2, double n2, Tail tail, double alpha) {
    Inference r;
    if (!finite(m1) || !finite(m2) || !finite(sigma1) || !finite(sigma2) || sigma1 <= 0 || sigma2 <= 0 ||
        !finite(n1) || !finite(n2) || n1 < 1 || n2 < 1 || !alphaOk(alpha))
        return r;
    r.dist = Dist::NORMAL;
    r.estimate = m1 - m2;
    r.se = std::sqrt(sigma1 * sigma1 / n1 + sigma2 * sigma2 / n2);
    r.stat = r.estimate / r.se;
    finishTest(r, tail, alpha);
    locationInterval(r, tail, alpha);
    r.ok = true;
    return r;
}

Inference tMean2(double m1, double s1, double n1, double m2, double s2, double n2, bool pooled, Tail tail,
                 double alpha) {
    Inference r;
    if (!finite(m1) || !finite(m2) || !finite(s1) || !finite(s2) || s1 < 0 || s2 < 0 || !finite(n1) ||
        !finite(n2) || n1 < 2 || n2 < 2 || !alphaOk(alpha))
        return r;
    const double v1 = s1 * s1 / n1, v2 = s2 * s2 / n2;
    r.dist = Dist::T;
    r.estimate = m1 - m2;
    if (pooled) {
        const double sp2 = ((n1 - 1) * s1 * s1 + (n2 - 1) * s2 * s2) / (n1 + n2 - 2);
        r.pooled = std::sqrt(sp2);
        r.se = r.pooled * std::sqrt(1.0 / n1 + 1.0 / n2);
        r.df1 = n1 + n2 - 2;
    } else {
        r.se = std::sqrt(v1 + v2);
        r.df1 = (v1 + v2) * (v1 + v2) / (v1 * v1 / (n1 - 1) + v2 * v2 / (n2 - 1));
    }
    if (!(r.se > 0) || !finite(r.df1)) return Inference{};
    r.stat = r.estimate / r.se;
    finishTest(r, tail, alpha);
    locationInterval(r, tail, alpha);
    r.ok = true;
    return r;
}

Inference zProp(double x, double n, double p0, Tail tail, double alpha) {
    Inference r;
    if (!whole(x) || !whole(n) || n < 1 || x < 0 || x > n || !finite(p0) || p0 <= 0 || p0 >= 1 || !alphaOk(alpha))
        return r;
    r.dist = Dist::NORMAL;
    r.estimate = x / n;
    r.stat = (r.estimate - p0) / std::sqrt(p0 * (1 - p0) / n);
    finishTest(r, tail, alpha);
    r.se = std::sqrt(r.estimate * (1 - r.estimate) / n);   // the interval's (Wald)
    locationInterval(r, tail, alpha);
    r.ok = true;
    return r;
}

Inference zProp2(double x1, double n1, double x2, double n2, Tail tail, double alpha) {
    Inference r;
    if (!whole(x1) || !whole(n1) || !whole(x2) || !whole(n2) || n1 < 1 || n2 < 1 || x1 < 0 || x2 < 0 || x1 > n1 ||
        x2 > n2 || !alphaOk(alpha))
        return r;
    const double p1 = x1 / n1, p2 = x2 / n2;
    r.pooled = (x1 + x2) / (n1 + n2);
    const double se0 = std::sqrt(r.pooled * (1 - r.pooled) * (1 / n1 + 1 / n2));
    if (!(se0 > 0)) return Inference{};   // no successes or no failures at all
    r.dist = Dist::NORMAL;
    r.estimate = p1 - p2;
    r.stat = r.estimate / se0;
    finishTest(r, tail, alpha);
    r.se = std::sqrt(p1 * (1 - p1) / n1 + p2 * (1 - p2) / n2);
    locationInterval(r, tail, alpha);
    r.ok = true;
    return r;
}

Inference chi2Var(double s, double n, double sigma0, Tail tail, double alpha) {
    Inference r;
    if (!finite(s) || s < 0 || !finite(n) || n < 2 || !finite(sigma0) || sigma0 <= 0 || !alphaOk(alpha)) return r;
    r.dist = Dist::CHI2;
    r.df1 = n - 1;
    r.estimate = s * s;
    r.stat = r.df1 * r.estimate / (sigma0 * sigma0);
    finishTest(r, tail, alpha);
    const double ss = r.df1 * r.estimate;
    if (tail == Tail::TWO) {
        r.lo = ss / chi2Isf(alpha / 2.0, r.df1);
        r.hi = ss / chi2Quantile(alpha / 2.0, r.df1);
    } else if (tail == Tail::GREATER) {
        r.lo = ss / chi2Isf(alpha, r.df1);
        r.hi = INFINITY;
    } else {
        r.lo = 0.0;
        r.hi = ss / chi2Quantile(alpha, r.df1);
    }
    r.ok = true;
    return r;
}

Inference fVar2(double s1, double n1, double s2, double n2, Tail tail, double alpha) {
    Inference r;
    if (!finite(s1) || !finite(s2) || s1 < 0 || s2 <= 0 || !finite(n1) || !finite(n2) || n1 < 2 || n2 < 2 ||
        !alphaOk(alpha))
        return r;
    r.dist = Dist::F;
    r.df1 = n1 - 1;
    r.df2 = n2 - 1;
    r.estimate = s1 * s1 / (s2 * s2);
    r.stat = r.estimate;
    finishTest(r, tail, alpha);
    const double f = r.estimate;
    if (tail == Tail::TWO) {
        r.lo = f / fIsf(alpha / 2.0, r.df1, r.df2);
        r.hi = f / fQuantile(alpha / 2.0, r.df1, r.df2);
    } else if (tail == Tail::GREATER) {
        r.lo = f / fIsf(alpha, r.df1, r.df2);
        r.hi = INFINITY;
    } else {
        r.lo = 0.0;
        r.hi = f / fQuantile(alpha, r.df1, r.df2);
    }
    r.ok = true;
    return r;
}

// ── Counts ───────────────────────────────────────────────────────────────────

Inference chi2Fit(const double* observed, const double* weights, int k, double alpha, double* expected,
                  double* contrib) {
    Inference r;
    if (k < 2 || !alphaOk(alpha)) return r;
    double total = 0, wsum = 0;
    for (int i = 0; i < k; ++i) {
        if (!finite(observed[i]) || observed[i] < 0) return r;
        const double w = weights ? weights[i] : 1.0;
        if (!finite(w) || w <= 0) return r;
        total += observed[i];
        wsum += w;
    }
    if (!(total > 0)) return r;
    double x = 0;
    for (int i = 0; i < k; ++i) {
        expected[i] = total * (weights ? weights[i] : 1.0) / wsum;
        const double dv = observed[i] - expected[i];
        contrib[i] = dv * dv / expected[i];
        x += contrib[i];
    }
    r.dist = Dist::CHI2;
    r.df1 = k - 1;
    r.stat = x;
    finishTest(r, Tail::GREATER, alpha);
    r.ok = true;
    return r;
}

Inference chi2Table(const double* observed, int rows, int cols, double alpha, double* expected, double* contrib) {
    Inference r;
    if (rows < 2 || cols < 2 || !alphaOk(alpha)) return r;
    double total = 0;
    for (int i = 0; i < rows * cols; ++i) {
        if (!finite(observed[i]) || observed[i] < 0) return r;
        total += observed[i];
    }
    double x = 0;
    for (int i = 0; i < rows; ++i) {
        double rowSum = 0;
        for (int j = 0; j < cols; ++j) rowSum += observed[i * cols + j];
        if (!(rowSum > 0)) return Inference{};
        for (int j = 0; j < cols; ++j) {
            double colSum = 0;
            for (int m = 0; m < rows; ++m) colSum += observed[m * cols + j];
            if (!(colSum > 0)) return Inference{};
            const int c = i * cols + j;
            expected[c] = rowSum * colSum / total;
            const double dv = observed[c] - expected[c];
            contrib[c] = dv * dv / expected[c];
            x += contrib[c];
        }
    }
    r.dist = Dist::CHI2;
    r.df1 = static_cast<double>(rows - 1) * (cols - 1);
    r.stat = x;
    finishTest(r, Tail::GREATER, alpha);
    r.ok = true;
    return r;
}

Inference fisherExact(double a, double b, double c, double d, Tail tail, double alpha) {
    Inference r;
    for (double v : {a, b, c, d})
        if (!whole(v) || v < 0) return r;
    if (!alphaOk(alpha)) return r;
    // X = the top-left cell, hypergeometric with the margins fixed.
    const double n = a + b + c + d, row1 = a + b, col1 = a + c;
    if (!(n > 0)) return r;
    const double lo = std::max(0.0, row1 + col1 - n), hi = std::min(row1, col1);
    auto lnChoose = [](double m, double k) { return std::lgamma(m + 1) - std::lgamma(k + 1) - std::lgamma(m - k + 1); };
    const double lnDen = lnChoose(n, col1);
    auto pmf = [&](double x) { return std::exp(lnChoose(row1, x) + lnChoose(n - row1, col1 - x) - lnDen); };
    const double pObs = pmf(a);
    double p = 0;
    for (double x = lo; x <= hi; x += 1) {
        const double px = pmf(x);
        if (tail == Tail::LESS ? x <= a : tail == Tail::GREATER ? x >= a : px <= pObs * (1 + 1e-7)) p += px;
    }
    r.p = std::min(1.0, p);
    r.estimate = b * c > 0 ? a * d / (b * c) : a * d > 0 ? INFINITY : NAN;
    r.stat = r.estimate;
    r.ok = true;
    return r;
}

}  // namespace numos::stats
