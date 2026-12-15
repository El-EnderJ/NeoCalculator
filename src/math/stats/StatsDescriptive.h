// SPDX-License-Identifier: GPL-3.0-or-later
// One-variable summaries for the Statistics app (STATISTICS-REVAMP-01).
// Pure C++, checked against numpy/scipy (scripts/validate-stats-core.py).
//
// Conventions (fixed; the app shows them where they matter):
//  - Frequencies are whole numbers ≥ 0; a value with frequency 0 is ignored.
//  - Quartiles: medians of the lower and upper halves, the median itself
//    excluded when n is odd (the rule of most graphing calculators).
//  - Skewness G1 and excess kurtosis G2 are the sample-adjusted forms
//    (scipy.stats.skew/kurtosis with bias=False).
//  - Trimmed mean drops ⌊n·p⌋ values at each end (scipy.stats.trim_mean).
#pragma once

#include <cstddef>
#include <cstdint>

namespace numos::stats {

struct Weighted {
    double x;
    double w;   // frequency
};

struct Summary {
    static constexpr int kMaxModes = 6;
    bool ok = false;           // false: no values, or a bad frequency
    bool badFrequency = false; // a frequency that is negative, fractional or too large
    double n = 0;              // total frequency
    int distinct = 0;
    double mean = 0, sum = 0, sumSq = 0;
    double s = 0, sigma = 0, var = 0, varPop = 0, se = 0;   // s, var, se need n ≥ 2 (else NaN)
    double min = 0, q1 = 0, median = 0, q3 = 0, max = 0, iqr = 0, range = 0;   // q1, q3 need n ≥ 2
    double trimPercent = 10, trimmedMean = 0;
    double skew = 0, kurt = 0;   // NaN below n = 3 / n = 4, or when every value is equal
    int modeCount = 0;           // 0: no mode (every distinct value equally frequent, more than one value)
    double modes[kMaxModes] = {};
    double modeFrequency = 0;
};

// `data` is sorted in place by x. trimPercent in [0, 50).
Summary summarize(Weighted* data, size_t count, double trimPercent = 10.0);

// k-th order statistic (0-based) of sorted weighted data.
double orderStat(const Weighted* sorted, size_t count, double k);

// ── Grouped data: classes [lower, upper) with a frequency each ─────────────
// Moments (mean, s, σ, sums, skewness, kurtosis) use the class marks
// (midpoints). Median and quartiles are interpolated inside their class,
//   P = L + (p·n − F) / f · w     (F: frequency of the classes before),
// and the mode inside the modal class (the highest density f / w),
//   Mo = L + Δ1 / (Δ1 + Δ2) · w   (Δ: density minus that of the touching
//   class before / after, 0 when there is none),
// the formulas of most textbooks; with equal widths densities are frequencies.
struct ClassData {
    double lower, upper, f;
    int row;   // where it came from, for messages
};

struct GroupedSummary {
    enum Status : uint8_t { OK, EMPTY, BAD_CLASS, OVERLAP, BAD_FREQUENCY };
    Status status = EMPTY;
    int badRow = -1;           // BAD_CLASS (lower >= upper), OVERLAP, BAD_FREQUENCY
    int classes = 0;
    Summary moments;           // over the class marks; its quartiles and mode are not used
    double median = 0, q1 = 0, q3 = 0, iqr = 0;
    double min = 0, max = 0, range = 0;   // first lower bound and last upper bound with f > 0
    double mode = 0, modalLower = 0, modalUpper = 0;
};

// `classes` is sorted in place by lower bound.
GroupedSummary summarizeClasses(ClassData* classes, size_t count);

// ── Summary statistics only (x̄, s, n of a textbook problem) ────────────────
// Fills n, mean, s, σ = s·√((n−1)/n), s², σ², SE = s/√n, Σx = n·x̄ and
// Σx² = (n−1)s² + n·x̄²; ok is false unless n ≥ 2 is whole and s ≥ 0.
Summary summaryFromMoments(double mean, double s, double n);

}  // namespace numos::stats
