// SPDX-License-Identifier: GPL-3.0-or-later
#include "StatsDescriptive.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "../cas/PSRAMAllocator.h"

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

GroupedSummary summarizeClasses(ClassData* c, size_t count) {
    GroupedSummary g;
    for (size_t i = 0; i < count; ++i) {
        if (!std::isfinite(c[i].lower) || !std::isfinite(c[i].upper) || !(c[i].lower < c[i].upper)) {
            g.status = GroupedSummary::BAD_CLASS;
            g.badRow = c[i].row;
            return g;
        }
        const double f = c[i].f;
        if (!(f >= 0) || f != std::floor(f) || f > 1e9) {
            g.status = GroupedSummary::BAD_FREQUENCY;
            g.badRow = c[i].row;
            return g;
        }
    }
    std::stable_sort(c, c + count, [](const ClassData& a, const ClassData& b) { return a.lower < b.lower; });
    for (size_t i = 1; i < count; ++i) {
        if (c[i].lower < c[i - 1].upper) {
            g.status = GroupedSummary::OVERLAP;
            g.badRow = c[i].row;
            return g;
        }
    }
    g.classes = static_cast<int>(count);

    std::vector<Weighted, cas::PSRAMAllocator<Weighted>> marks;
    marks.reserve(count);
    double n = 0;
    for (size_t i = 0; i < count; ++i) {
        if (c[i].f <= 0) continue;
        marks.push_back({(c[i].lower + c[i].upper) / 2, c[i].f});
        n += c[i].f;
    }
    if (n <= 0) return g;   // EMPTY
    g.moments = summarize(marks.data(), marks.size(), 10.0);

    // Interpolated percentile: the first class whose cumulative frequency
    // reaches p·n, then linearly inside it.
    auto percentile = [&](double p) {
        const double t = p * n;
        double cum = 0;
        for (size_t i = 0; i < count; ++i) {
            if (c[i].f <= 0) continue;
            if (cum + c[i].f >= t) return c[i].lower + (t - cum) / c[i].f * (c[i].upper - c[i].lower);
            cum += c[i].f;
        }
        return c[count - 1].upper;
    };
    g.median = percentile(0.5);
    g.q1 = percentile(0.25);
    g.q3 = percentile(0.75);
    g.iqr = g.q3 - g.q1;
    size_t first = 0, last = count - 1;
    while (c[first].f <= 0) ++first;
    while (c[last].f <= 0) --last;
    g.min = c[first].lower;
    g.max = c[last].upper;
    g.range = g.max - g.min;

    // Mode: the class with the highest density, interpolated with the
    // densities of the classes that touch it.
    auto density = [&](size_t i) { return c[i].f / (c[i].upper - c[i].lower); };
    size_t m = first;
    for (size_t i = first; i <= last; ++i)
        if (density(i) > density(m)) m = i;
    const double hm = density(m);
    const double before = m > 0 && c[m - 1].upper == c[m].lower ? density(m - 1) : 0.0;
    const double after = m + 1 < count && c[m + 1].lower == c[m].upper ? density(m + 1) : 0.0;
    const double d1 = hm - before, d2 = hm - after;
    const double w = c[m].upper - c[m].lower;
    g.mode = d1 + d2 > 0 ? c[m].lower + d1 / (d1 + d2) * w : c[m].lower + w / 2;
    g.modalLower = c[m].lower;
    g.modalUpper = c[m].upper;
    g.status = GroupedSummary::OK;
    return g;
}

Summary summaryFromMoments(double mean, double s, double n) {
    Summary r;
    if (!std::isfinite(mean) || !std::isfinite(s) || s < 0 || !(n >= 2) || n != std::floor(n) || n > 1e12) return r;
    r.n = n;
    r.mean = mean;
    r.s = s;
    r.var = s * s;
    r.sigma = s * std::sqrt((n - 1) / n);
    r.varPop = r.sigma * r.sigma;
    r.se = s / std::sqrt(n);
    r.sum = n * mean;
    r.sumSq = (n - 1) * s * s + n * mean * mean;
    r.min = r.q1 = r.median = r.q3 = r.max = r.iqr = r.range = r.trimmedMean = r.skew = r.kurt = kNaN;
    r.ok = true;
    return r;
}

}  // namespace numos::stats
