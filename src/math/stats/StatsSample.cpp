// SPDX-License-Identifier: GPL-3.0-or-later
// StatsSample.cpp — see StatsSample.h.

#include "StatsSample.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace numos::stats {

namespace {

double open(Rng& r) { return 1.0 - r.uniform(); }   // (0, 1]

// Marsaglia and Tsang, "A simple method for generating gamma variables" (2000).
double gammaDraw(Rng& r, double shape) {
    if (shape < 1) return gammaDraw(r, shape + 1) * std::pow(open(r), 1 / shape);
    const double d = shape - 1.0 / 3, c = 1 / std::sqrt(9 * d);
    for (;;) {
        const double x = r.normal(0, 1), t = 1 + c * x;
        if (t <= 0) continue;
        const double v = t * t * t;
        if (std::log(open(r)) < 0.5 * x * x + d * (1 - v + std::log(v))) return d * v;
    }
}

// Products of uniforms for a small mean; Hörmann's PTRS (1993) for the rest,
// with the mass from the engine so that a huge mean keeps its digits.
double poissonDraw(Rng& r, double mean) {
    if (mean < 10) {
        const double stop = std::exp(-mean);
        double product = open(r);
        int k = 0;
        for (; product > stop; ++k) product *= open(r);
        return k;
    }
    const ProbModel m{ProbKind::POISSON, {mean, 0, 0}};
    const double b = 0.931 + 2.53 * std::sqrt(mean), a = -0.059 + 0.02483 * b;
    const double alpha = 1.1239 + 1.1328 / (b - 3.4), quick = 0.9277 - 3.6224 / (b - 2);
    for (;;) {
        const double u = r.uniform() - 0.5, v = open(r), us = 0.5 - std::fabs(u);
        if (us <= 0) continue;
        const double k = std::floor((2 * a / us + b) * u + mean + 0.43);
        if (us >= 0.07 && v <= quick) return k;
        if (k < 0 || (us < 0.013 && v > us)) continue;
        if (std::log(v * alpha / (a / (us * us) + b)) <= std::log(probMass(m, k))) return k;
    }
}

// Binomial and hypergeometric: the cumulative masses around the mean, once,
// and a binary search for each value. Nine deviations away leave 1e-19 out.
class Table {
public:
    explicit Table(const ProbModel& m) {
        double lo, hi;
        probSupport(m, lo, hi);
        const ProbMoments mo = probMoments(m);
        const double reach = std::ceil(9 * mo.sd) + 20, centre = std::floor(mo.mean);
        lo = std::max(lo, centre - reach);
        hi = std::min(hi, centre + reach);
        _first = lo;
        const size_t n = static_cast<size_t>(hi - lo) + 1, top = static_cast<size_t>(std::min(std::max(centre, lo), hi) - lo);
        _sum.assign(n, 0);
        _sum[top] = probMass(m, lo + static_cast<double>(top));
        for (size_t i = top; i + 1 < n; ++i) _sum[i + 1] = _sum[i] * ratio(m, lo + static_cast<double>(i));
        for (size_t i = top; i > 0; --i) _sum[i - 1] = _sum[i] / ratio(m, lo + static_cast<double>(i) - 1);
        for (size_t i = 1; i < n; ++i) _sum[i] += _sum[i - 1];
    }
    double draw(Rng& r) const {
        const auto at = std::upper_bound(_sum.begin(), _sum.end(), r.uniform() * _sum.back());
        return _first + static_cast<double>(std::min<ptrdiff_t>(at - _sum.begin(), static_cast<ptrdiff_t>(_sum.size()) - 1));
    }

private:
    static double ratio(const ProbModel& m, double k) {   // mass(k + 1) / mass(k)
        const double* a = m.par;
        if (m.kind == ProbKind::BINOMIAL) return (a[0] - k) / (k + 1) * (a[1] / (1 - a[1]));
        return (a[1] - k) * (a[2] - k) / ((k + 1) * (a[0] - a[1] - a[2] + k + 1));
    }
    double _first = 0;
    PsDoubles _sum;
};

double rounded(double v, int digits) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*g", digits, v);
    return std::strtod(buf, nullptr);
}

double draw(const ProbModel& m, Rng& r) {
    const double* a = m.par;
    switch (m.kind) {
        case ProbKind::GEOMETRIC: return a[0] == 1 ? 1 : std::max(1.0, std::ceil(std::log(open(r)) / std::log1p(-a[0])));
        case ProbKind::POISSON: return poissonDraw(r, a[0]);
        case ProbKind::NEGBINOMIAL: return a[1] == 1 ? a[0] : a[0] + poissonDraw(r, gammaDraw(r, a[0]) * (1 - a[1]) / a[1]);
        case ProbKind::UNIFORM: return a[0] + (a[1] - a[0]) * r.uniform();
        case ProbKind::EXPONENTIAL: return -std::log(open(r)) / a[0];
        case ProbKind::NORMAL: return r.normal(a[0], a[1]);
        case ProbKind::STUDENT: { const double z = r.normal(0, 1); return z / std::sqrt(2 * gammaDraw(r, a[0] / 2) / a[0]); }
        case ProbKind::CHI2: return 2 * gammaDraw(r, a[0] / 2);
        case ProbKind::FISHER: { const double top = gammaDraw(r, a[0] / 2) / a[0]; return top / (gammaDraw(r, a[1] / 2) / a[1]); }
        case ProbKind::GAMMA: return gammaDraw(r, a[0]) / a[1];
        case ProbKind::BETA: { const double x = gammaDraw(r, a[0]); return x / (x + gammaDraw(r, a[1])); }
        case ProbKind::WEIBULL: return a[1] * std::pow(-std::log(open(r)), 1 / a[0]);
        case ProbKind::LOGNORMAL: return std::exp(r.normal(a[0], a[1]));
        case ProbKind::BINOMIAL: case ProbKind::HYPERGEOMETRIC: break;   // from the table
    }
    return 0;
}

}  // namespace

void drawSample(const ProbModel& m, int count, uint32_t seed, PsDoubles& out) {
    Rng r(seed);
    out.resize(static_cast<size_t>(count));
    double lo, hi;
    probSupport(m, lo, hi);
    if (lo == hi || (m.kind == ProbKind::BINOMIAL && (m.par[1] == 0 || m.par[1] == 1))) {   // only one possible value
        std::fill(out.begin(), out.end(), lo == hi ? lo : m.par[0] * m.par[1]);
        return;
    }
    if (m.kind == ProbKind::BINOMIAL || m.kind == ProbKind::HYPERGEOMETRIC) {
        const Table t(m);
        for (double& v : out) v = t.draw(r);
        return;
    }
    const double spread = m.kind == ProbKind::UNIFORM ? hi - lo : m.kind == ProbKind::NORMAL ? m.par[1] : m.kind == ProbKind::STUDENT ? 1 : 0;
    const double unit = spread > 0 ? std::pow(10.0, std::floor(std::log10(spread)) - 3) : 0;
    for (double& v : out) {
        v = draw(m, r);
        if (probDiscrete(m.kind)) continue;
        v = unit > 0 ? rounded(std::round(v / unit) * unit, 15) : rounded(v, 5);
        v = std::min(std::max(v, lo), hi);
        if (v == 0) v = 0;   // no −0
    }
}

}  // namespace numos::stats
