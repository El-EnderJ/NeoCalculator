// SPDX-License-Identifier: GPL-3.0-or-later
// The numbers behind the Statistics graphs (STATISTICS-REVAMP-01, phase 2):
// axes, histogram bins, box plots and dot-plot stacks. Pure C++; the app only
// draws what these return, so every bar height and whisker is host-checked.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "../cas/PSRAMAllocator.h"
#include "StatsDescriptive.h"

namespace numos::stats {

// ── Axes ────────────────────────────────────────────────────────────────────
// The smallest 1, 2, 2.5 or 5 × 10^k that is ≥ rough (rough > 0). With
// `whole`, only 1, 2, 5 × 10^k with k ≥ 0 (integer data is not split).
double niceStep(double rough, bool whole = false);

// [lo, hi] widened to multiples of a nice step, with at most maxIntervals
// steps between them (lo == hi is widened around the value).
struct Axis {
    double lo = 0, hi = 1, step = 1;
};
Axis niceAxis(double lo, double hi, int maxIntervals);

// ── Histogram ───────────────────────────────────────────────────────────────
// Bins [start + k·w, start + (k+1)·w); a value on an edge goes to the bin it
// starts (within 1e-9 of a bin, rounding noise is ignored). Bins run from
// `start` to the bin holding the largest value; values below `start` are
// counted in `below` and not drawn.
constexpr int kMaxBins = 100;

struct Histogram {
    enum Status : uint8_t { OK, EMPTY, BAD_WIDTH, TOO_MANY_BINS };
    Status status = EMPTY;
    double start = 0, width = 1;
    int bins = 0;
    std::vector<double, cas::PSRAMAllocator<double>> counts;   // total frequency per bin
    double total = 0;      // frequency inside the bins
    double below = 0;      // frequency below `start`
    double maxCount = 0;
};

// Sturges' rule (⌈log₂ n⌉ + 1 bins) rounded to a nice width; integer data
// gets a whole width. Start: the largest multiple of the width ≤ the minimum.
// `sorted` must be sorted by x (summarize() leaves it so).
void autoBins(const Weighted* sorted, size_t count, double& start, double& width);

Histogram histogram(const Weighted* data, size_t count, double start, double width);

// ── Box plot ────────────────────────────────────────────────────────────────
// Quartiles exactly as the Stats tab (summarize()). Modified: whiskers end at
// the most extreme values inside the fences Q1 − 1.5·IQR and Q3 + 1.5·IQR,
// and the values beyond are outliers. Standard: whiskers to min and max.
constexpr int kMaxOutliers = 16;   // distinct outlier values kept for drawing

struct BoxPlot {
    bool ok = false;
    bool modified = true;
    double n = 0;
    double min = 0, q1 = 0, median = 0, q3 = 0, max = 0;
    double lowFence = 0, highFence = 0;           // modified only
    double lowWhisker = 0, highWhisker = 0;
    int outliers = 0;                             // distinct outlier values (all of them)
    double outlierCount = 0;                      // their total frequency
    double outlier[kMaxOutliers] = {};            // the first kMaxOutliers, ascending
    double outlierW[kMaxOutliers] = {};
};

// `data` is sorted in place.
BoxPlot boxPlot(Weighted* data, size_t count, bool modified);

// Box plot of classes: interpolated quartiles, whiskers to the first lower
// and last upper bound, no outliers (the values are not known).
BoxPlot boxPlotFromClasses(const GroupedSummary& g);

// ── Dot plot ────────────────────────────────────────────────────────────────
struct Stack {
    double x;
    double count;   // total frequency of that value
};

// Distinct values of sorted data with their total frequency (frequency 0
// dropped). Returns how many there are; at most `max` are written.
size_t stacks(const Weighted* sorted, size_t count, Stack* out, size_t max);

// ── Stem-and-leaf ───────────────────────────────────────────────────────────
// Each value is cut (not rounded) to a whole number of leaf units a; its stem
// is a / 10 and its leaf the last digit. Negative values get their own lines
// ("−0", "−1", …) before the positive ones. With split stems each stem has two
// lines, leaves 0–4 then 5–9. Every line from the first to the last is listed,
// empty ones too; leaves are ascending on each line.
constexpr int kMaxStemLines = 40;
constexpr int kMaxLeaves = 500;
struct StemLine {
    int stem = 0;          // ≥ 0; shown with a minus sign when negative
    bool negative = false;
    bool high = false;     // split stems: the 5–9 line
    int first = 0;         // index of its first leaf in StemPlot::leaves
    int count = 0;
};
struct StemPlot {
    enum Status : uint8_t { OK, EMPTY, TOO_MANY_LINES, TOO_MANY_LEAVES };
    Status status = EMPTY;
    double unit = 1;       // leaf unit, a power of ten
    int split = 1;         // lines per stem: 1 or 2
    double total = 0;      // leaves (total frequency)
    std::vector<StemLine, cas::PSRAMAllocator<StemLine>> lines;
    std::vector<uint8_t, cas::PSRAMAllocator<uint8_t>> leaves;
};
// The automatic leaf unit: the smallest power of ten, not finer than the
// data's own last digit, that needs at most max(5, ⌈2√n⌉) (≤ 20) lines.
double autoLeafUnit(const Weighted* sorted, size_t count);
// unit ≤ 0 or NaN: automatic. Stems are split when that still keeps the
// lines within the same limit and there are at least 2 stems. Frequencies
// must be whole numbers (each copy is a leaf).
StemPlot stemPlot(const Weighted* sorted, size_t count, double unit);

// ── Normal Q-Q plot ─────────────────────────────────────────────────────────
// Each value (each copy, with frequencies) against the normal score of its
// rank: z = Φ⁻¹((i − 0.375) / (n + 0.25)) (Blom). r is the correlation of the
// points: near 1 when the data look normal. The reference line is
// x = x̄ + s·z.
constexpr size_t kMaxQQPoints = 1000;
struct QQPlot {
    enum Status : uint8_t { OK, EMPTY, TOO_MANY };
    Status status = EMPTY;
    size_t n = 0;
    std::vector<double, cas::PSRAMAllocator<double>> z, x;   // x ascending
    double mean = 0, sd = 0;   // sample mean and standard deviation
    double r = 0;              // NaN when every value is the same
};
QQPlot normalQQ(const Weighted* sorted, size_t count);

}  // namespace numos::stats
