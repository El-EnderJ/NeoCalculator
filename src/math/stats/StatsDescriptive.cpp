// SPDX-License-Identifier: GPL-3.0-or-later
#include "StatsDescriptive.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace numos::stats {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kMaxFrequency = 1e9;

// Neumaier-compensated sum.
struct Sum {
    double s = 0, c = 0;
    void add(double v) {
        const double t = s + v;
        c += std::fabs(s) >= std::fabs(v) ? (s - t) + v : (v - t) + s;
        s = t;
    }
    double value() const { return s + c; }
};

// Median of order statistics lo..hi-1.
double medianOf(const Weighted* d, size_t count, double lo, double hi) {
    const double m = hi - lo;
    if (m <= 0) return kNaN;
    const double mid = lo + std::floor(m / 2.0);
    if (std::fmod(m, 2.0) == 1.0) return orderStat(d, count, mid);
    return 0.5 * (orderStat(d, count, mid - 1) + orderStat(d, count, mid));
}

}  // namespace

double orderStat(const Weighted* d, size_t count, double k) {
    double seen = 0;
    for (size_t i = 0; i < count; ++i) {
        seen += d[i].w;
        if (k < seen) return d[i].x;
    }
    return count ? d[count - 1].x : kNaN;
}

Summary summarize(Weighted* d, size_t count, double trimPercent) {
    Summary r;
    r.trimPercent = trimPercent;
    // Frequencies: whole, ≥ 0, bounded; zero-frequency values drop out.
    size_t kept = 0;
    for (size_t i = 0; i < count; ++i) {
        const double w = d[i].w;
        if (!std::isfinite(d[i].x) || !(w >= 0) || w > kMaxFrequency || w != std::floor(w)) {
            r.badFrequency = std::isfinite(d[i].x);
            return r;
        }
        if (w > 0) d[kept++] = d[i];
    }
    count = kept;
    if (count == 0) return r;
    std::stable_sort(d, d + count, [](const Weighted& a, const Weighted& b) { return a.x < b.x; });

    Sum n, sx, sxx;
    for (size_t i = 0; i < count; ++i) {
        n.add(d[i].w);
        sx.add(d[i].w * d[i].x);
        sxx.add(d[i].w * d[i].x * d[i].x);
    }
    const double N = n.value();
    r.n = N;
    r.sum = sx.value();
    r.sumSq = sxx.value();
    // Central moments about a data value c (the middle one), not about the
    // computed mean: x − c is exact for data near c, so a large common offset
    // (1e9 + small noise) costs no digits. The mean of the deviations, dbar, is
    // then small and accurate, and e = (x − c) − dbar.
    const double c = d[count / 2].x;
    Sum m1, m2, m3, m4;
    for (size_t i = 0; i < count; ++i) m1.add(d[i].w * (d[i].x - c));
    const double dbar = m1.value() / N;
    r.mean = c + dbar;
    for (size_t i = 0; i < count; ++i) {
        const double e = (d[i].x - c) - dbar, e2 = e * e;
        m2.add(d[i].w * e2);
        m3.add(d[i].w * e2 * e);
        m4.add(d[i].w * e2 * e2);
    }
    const double M2 = std::max(0.0, m2.value()), M3 = m3.value(), M4 = m4.value();
    r.varPop = M2 / N;
    r.sigma = std::sqrt(r.varPop);
    if (N >= 2) {
        r.var = M2 / (N - 1);
        r.s = std::sqrt(r.var);
        r.se = r.s / std::sqrt(N);
    } else {
        r.var = r.s = r.se = kNaN;
    }

    r.min = d[0].x;
    r.max = d[count - 1].x;
    r.range = r.max - r.min;
    r.median = medianOf(d, count, 0, N);
    if (N >= 2) {
        const double half = std::floor(N / 2.0);
        r.q1 = medianOf(d, count, 0, half);
        r.q3 = medianOf(d, count, N - half, N);
        r.iqr = r.q3 - r.q1;
    } else {
        r.q1 = r.q3 = r.iqr = kNaN;
    }

    // Trimmed mean: drop g = ⌊N·p⌋ order statistics at each end.
    const double g = std::floor(N * trimPercent / 100.0);
    if (trimPercent >= 0 && trimPercent < 50 && N - 2 * g > 0) {
        Sum t;
        double before = 0;
        for (size_t i = 0; i < count; ++i) {
            const double lo = std::max(before, g), hi = std::min(before + d[i].w, N - g);
            if (hi > lo) t.add((hi - lo) * d[i].x);
            before += d[i].w;
        }
        r.trimmedMean = t.value() / (N - 2 * g);
    } else {
        r.trimmedMean = kNaN;
    }

    // Modes: the values with the largest total frequency (equal x merged).
    double best = 0;
    int groups = 0;
    bool allSame = true;
    double firstFreq = -1;
    for (size_t i = 0; i < count;) {
        size_t j = i;
        double f = 0;
        while (j < count && d[j].x == d[i].x) f += d[j++].w;
        ++groups;
        if (firstFreq < 0) firstFreq = f;
        allSame = allSame && f == firstFreq;
        best = std::max(best, f);
        i = j;
    }
    r.distinct = groups;
    r.modeFrequency = best;
    if (!(allSame && groups > 1)) {
        for (size_t i = 0; i < count;) {
            size_t j = i;
            double f = 0;
            while (j < count && d[j].x == d[i].x) f += d[j++].w;
            if (f == best) {
                if (r.modeCount < Summary::kMaxModes) r.modes[r.modeCount] = d[i].x;
                ++r.modeCount;
            }
            i = j;
        }
    }

    // Shape: sample-adjusted G1 and excess G2.
    const double mm2 = M2 / N;
    if (N >= 3 && mm2 > 0) {
        const double g1 = (M3 / N) / std::pow(mm2, 1.5);
        r.skew = g1 * std::sqrt(N * (N - 1)) / (N - 2);
    } else {
        r.skew = kNaN;
    }
    if (N >= 4 && mm2 > 0) {
        const double g2 = (M4 / N) / (mm2 * mm2) - 3.0;
        r.kurt = (N - 1) / ((N - 2) * (N - 3)) * ((N + 1) * g2 + 6.0);
    } else {
        r.kurt = kNaN;
    }
    r.ok = true;
    return r;
}

}  // namespace numos::stats
