// SPDX-License-Identifier: GPL-3.0-or-later
// See StatsPlots.h.
#include "StatsPlots.h"

#include <algorithm>
#include <cmath>
#include <new>

namespace numos::stats {

namespace {
// ⌊q⌋, except that q within 1e-9 of a whole number counts as that number:
// 30 / 10 computed as 2.9999999999999996 still lands in bin 3.
double floorTol(double q) {
    const double r = std::round(q);
    if (std::fabs(q - r) <= 1e-9 * std::max(1.0, std::fabs(q))) return r;
    return std::floor(q);
}

double ceilTol(double q) {
    const double r = std::round(q);
    if (std::fabs(q - r) <= 1e-9 * std::max(1.0, std::fabs(q))) return r;
    return std::ceil(q);
}
}  // namespace

double niceStep(double rough, bool whole) {
    if (!(rough > 0) || !std::isfinite(rough)) return 1.0;
    if (whole && rough <= 1.0) return 1.0;
    const double base = std::pow(10.0, std::floor(std::log10(rough)));
    static const double kAny[] = {1.0, 2.0, 2.5, 5.0, 10.0};
    static const double kWhole[] = {1.0, 2.0, 5.0, 10.0};
    const double* m = whole ? kWhole : kAny;
    const int count = whole ? 4 : 5;
    for (int i = 0; i < count; ++i)
        if (m[i] * base >= rough * (1.0 - 1e-12)) return m[i] * base;
    return 10.0 * base;
}

Axis niceAxis(double lo, double hi, int maxIntervals) {
    Axis a;
    if (!std::isfinite(lo) || !std::isfinite(hi)) return a;
    if (hi < lo) std::swap(lo, hi);
    if (hi == lo) {
        const double d = lo != 0.0 ? std::fabs(lo) * 0.1 : 1.0;
        lo -= d;
        hi += d;
    }
    maxIntervals = std::max(1, maxIntervals);
    double step = niceStep((hi - lo) / maxIntervals);
    for (int guard = 0; guard < 8; ++guard) {
        a.lo = floorTol(lo / step) * step;
        a.hi = ceilTol(hi / step) * step;
        if (std::round((a.hi - a.lo) / step) <= maxIntervals) break;
        step = niceStep(step * 1.01);
    }
    a.step = step;
    if (a.lo == 0.0) a.lo = 0.0;   // never −0
    return a;
}

void autoBins(const Weighted* sorted, size_t count, double& start, double& width) {
    start = 0.0;
    width = 1.0;
    double n = 0, lo = 0, hi = 0;
    bool whole = true, any = false;
    for (size_t i = 0; i < count; ++i) {
        if (!(sorted[i].w > 0)) continue;
        const double x = sorted[i].x;
        if (!any) lo = x;
        hi = x;
        any = true;
        n += sorted[i].w;
        whole = whole && std::fabs(x) < 1e15 && x == std::floor(x);
    }
    if (!any) return;
    const double range = hi - lo;
    if (range == 0.0) {
        width = whole ? 1.0 : niceStep(lo != 0.0 ? std::fabs(lo) / 10.0 : 1.0);
    } else {
        const double k = std::ceil(std::log2(std::max(1.0, n))) + 1.0;   // Sturges
        width = niceStep(range / k, whole);
    }
    start = floorTol(lo / width) * width;
    if (start == 0.0) start = 0.0;
}

Histogram histogram(const Weighted* data, size_t count, double start, double width) {
    Histogram h;
    h.start = start;
    h.width = width;
    if (!(width > 0) || !std::isfinite(width) || !std::isfinite(start)) {
        h.status = Histogram::BAD_WIDTH;
        return h;
    }
    long last = -1;
    for (size_t i = 0; i < count; ++i) {
        if (!(data[i].w > 0)) continue;
        const double q = (data[i].x - start) / width;
        if (q > kMaxBins + 1.0) { h.status = Histogram::TOO_MANY_BINS; h.bins = kMaxBins + 1; return h; }
        const double k = floorTol(q);
        if (k < 0) { h.below += data[i].w; continue; }
        last = std::max(last, static_cast<long>(k));
    }
    if (last < 0) return h;   // EMPTY (maybe everything below the start)
    h.bins = static_cast<int>(last) + 1;
    if (h.bins > kMaxBins) { h.status = Histogram::TOO_MANY_BINS; return h; }
    try {
        h.counts.assign(static_cast<size_t>(h.bins), 0.0);
    } catch (const std::bad_alloc&) {
        h.bins = 0;
        return h;
    }
    for (size_t i = 0; i < count; ++i) {
        if (!(data[i].w > 0)) continue;
        const double k = floorTol((data[i].x - start) / width);
        if (k < 0) continue;
        h.counts[static_cast<size_t>(k)] += data[i].w;
        h.total += data[i].w;
    }
    for (double c : h.counts) h.maxCount = std::max(h.maxCount, c);
    h.status = Histogram::OK;
    return h;
}

BoxPlot boxPlot(Weighted* data, size_t count, bool modified) {
    BoxPlot b;
    b.modified = modified;
    const Summary s = summarize(data, count, 10.0);
    if (!s.ok || !(s.n > 0)) return b;
    b.ok = true;
    b.n = s.n;
    b.min = s.min;
    b.max = s.max;
    b.median = s.median;
    b.q1 = std::isnan(s.q1) ? s.median : s.q1;   // one value: a box of width 0
    b.q3 = std::isnan(s.q3) ? s.median : s.q3;
    b.lowWhisker = b.min;
    b.highWhisker = b.max;
    if (!modified) return b;
    const double iqr = b.q3 - b.q1;
    b.lowFence = b.q1 - 1.5 * iqr;
    b.highFence = b.q3 + 1.5 * iqr;
    bool lowSet = false;
    for (size_t i = 0; i < count; ++i) {
        if (!(data[i].w > 0)) continue;
        const double x = data[i].x;
        if (x < b.lowFence || x > b.highFence) {
            // Sorted: equal outliers are neighbours, so they merge here.
            const bool same = b.outliers > 0 && b.outliers <= kMaxOutliers && b.outlier[b.outliers - 1] == x;
            if (same) b.outlierW[b.outliers - 1] += data[i].w;
            else {
                if (b.outliers < kMaxOutliers) { b.outlier[b.outliers] = x; b.outlierW[b.outliers] = data[i].w; }
                ++b.outliers;
            }
            b.outlierCount += data[i].w;
            continue;
        }
        if (!lowSet) { b.lowWhisker = x; lowSet = true; }
        b.highWhisker = x;
    }
    // A whisker never reaches inside the box.
    b.lowWhisker = std::min(b.lowWhisker, b.q1);
    b.highWhisker = std::max(b.highWhisker, b.q3);
    return b;
}

BoxPlot boxPlotFromClasses(const GroupedSummary& g) {
    BoxPlot b;
    b.modified = false;
    if (g.status != GroupedSummary::OK) return b;
    b.ok = true;
    b.n = g.moments.n;
    b.min = b.lowWhisker = g.min;
    b.max = b.highWhisker = g.max;
    b.q1 = g.q1;
    b.median = g.median;
    b.q3 = g.q3;
    return b;
}

size_t stacks(const Weighted* sorted, size_t count, Stack* out, size_t max) {
    size_t n = 0;
    bool open = false;
    double x = 0, c = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!(sorted[i].w > 0)) continue;
        if (open && sorted[i].x == x) { c += sorted[i].w; continue; }
        if (open) { if (n < max) out[n] = {x, c}; ++n; }
        x = sorted[i].x;
        c = sorted[i].w;
        open = true;
    }
    if (open) { if (n < max) out[n] = {x, c}; ++n; }
    return n;
}

}  // namespace numos::stats
