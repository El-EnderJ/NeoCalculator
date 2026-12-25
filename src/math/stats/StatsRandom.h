// SPDX-License-Identifier: GPL-3.0-or-later
// StatsRandom: seeded random lists, sampling, resampling inference and discrete
// random variables (STATISTICS-REVAMP-01, phase 6).
//
// Everything is reproducible from a seed: the generator is xoshiro128** seeded
// through splitmix32, so the same seed gives the same list on the calculator,
// in the emulator and in the Python reference. Pure C++ (no LVGL, no Arduino).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include "StatsInference.h"   // Tail
#include "../cas/PSRAMAllocator.h"

namespace numos::stats {

// Large buffers (lists, resampling distributions) live in PSRAM on the device.
using PsDoubles = std::vector<double, cas::PSRAMAllocator<double>>;

class Rng {
public:
    explicit Rng(uint32_t seed = 1) { reseed(seed); }
    void reseed(uint32_t seed);
    uint32_t next();
    double uniform();                    // [0, 1), 53 random bits
    int64_t integer(int64_t lo, int64_t hi);   // lo..hi inclusive, unbiased
    double normal(double mean, double sd);     // Marsaglia polar, one value per call
    int binomial(int n, double p);       // n Bernoulli trials (n ≤ MAX_TRIALS)
    static constexpr int MAX_TRIALS = 1000;

private:
    uint32_t _s[4] = {};
};

// What a random list holds.
enum class RandomKind : uint8_t { INTEGER, UNIFORM, NORMAL, BINOMIAL };

// `count` values into out. a, b: low/high (INTEGER, UNIFORM), mean/sd
// (NORMAL), trials/p (BINOMIAL). decimals ≥ 0 rounds UNIFORM and NORMAL
// values (−1 keeps them whole). False on bad parameters (out unchanged).
bool randomList(RandomKind kind, double a, double b, int count, int decimals, uint32_t seed, PsDoubles& out);

// k values drawn from v[0..n) with or without replacement (k ≤ n without).
bool sampleList(const double* v, size_t n, int k, bool replace, uint32_t seed, PsDoubles& out);

// ── Resampling inference ───────────────────────────────────────────────────
enum class BootStat : uint8_t { MEAN, MEDIAN, SD };

double bootStatistic(BootStat stat, double* v, size_t n);   // reorders v (median)

struct BootResult {
    bool ok = false;
    double estimate = 0;   // the statistic of the sample
    double se = 0;         // standard deviation of the bootstrap statistics
    double lo = 0, hi = 0; // percentile interval
    double bias = 0;       // mean of the bootstrap statistics − estimate
};

// Percentile bootstrap interval at `level` (e.g. 0.95). `dist` receives the B
// bootstrap statistics, sorted. Needs n ≥ 2, 10 ≤ B ≤ MAX_RESAMPLES.
BootResult bootstrap(const double* x, size_t n, BootStat stat, int resamples, double level, uint32_t seed,
                     PsDoubles* dist);

struct PermResult {
    bool ok = false;
    double observed = 0;   // mean(x) − mean(y)
    double p = 1;          // (hits + 1) / (B + 1)
    int hits = 0;          // permutations at least as extreme as the observed difference
};

// Two-sample permutation test of the difference in means. `dist` receives
// the B permuted differences, sorted.
PermResult permutationTest(const double* x, size_t n1, const double* y, size_t n2, Tail tail, int resamples,
                           uint32_t seed, PsDoubles* dist);

constexpr int MAX_RESAMPLES = 10000;

// ── Discrete random variable (outcomes x with probabilities p) ─────────────
enum class DiscreteError : uint8_t { NONE, EMPTY, NEGATIVE, ABOVE_ONE, SUM };

struct DiscreteRV {
    DiscreteError error = DiscreteError::EMPTY;
    int badIndex = -1;     // the outcome with a bad probability
    size_t n = 0;          // outcomes
    double sumP = 0;
    double mean = 0, ex2 = 0, var = 0, sd = 0;
    double median = 0, mode = 0, min = 0, max = 0;
};

// Accepts ΣP within SUM_TOLERANCE of 1 (rounded tables) and divides by ΣP.
constexpr double SUM_TOLERANCE = 0.01;
DiscreteRV discreteRV(const double* x, const double* p, size_t n);

}  // namespace numos::stats
