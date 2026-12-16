// SPDX-License-Identifier: GPL-3.0-or-later
#include "StatsRandom.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace numos::stats {

namespace {

constexpr int MAX_COUNT = 1000;   // ListStore::kMaxRows

inline uint32_t rotl(uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }

double meanOf(const double* v, size_t n) {
    double s = 0;
    for (size_t i = 0; i < n; ++i) s += v[i];
    return s / static_cast<double>(n);
}

double sdOf(const double* v, size_t n) {
    const double m = meanOf(v, n);
    double ss = 0;
    for (size_t i = 0; i < n; ++i) ss += (v[i] - m) * (v[i] - m);
    return std::sqrt(ss / static_cast<double>(n - 1));
}

// Linear interpolation between order statistics (NumPy's default percentile).
double quantileSorted(const PsDoubles& v, double q) {
    const double h = q * static_cast<double>(v.size() - 1);
    const size_t i = static_cast<size_t>(std::floor(h));
    if (i + 1 >= v.size()) return v.back();
    return v[i] + (h - static_cast<double>(i)) * (v[i + 1] - v[i]);
}

bool isWhole(double v) { return std::isfinite(v) && v == std::floor(v); }

}  // namespace

// ── Generator ──────────────────────────────────────────────────────────────

void Rng::reseed(uint32_t seed) {
    uint32_t x = seed;
    for (uint32_t& s : _s) {   // splitmix32
        uint32_t z = (x += 0x9E3779B9u);
        z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13)) * 0xC2B2AE35u;
        s = z ^ (z >> 16);
    }
    if ((_s[0] | _s[1] | _s[2] | _s[3]) == 0) _s[0] = 1;   // never all zero
}

uint32_t Rng::next() {   // xoshiro128**
    const uint32_t result = rotl(_s[1] * 5u, 7) * 9u;
    const uint32_t t = _s[1] << 9;
    _s[2] ^= _s[0];
    _s[3] ^= _s[1];
    _s[1] ^= _s[2];
    _s[0] ^= _s[3];
    _s[2] ^= t;
    _s[3] = rotl(_s[3], 11);
    return result;
}

double Rng::uniform() {
    const uint32_t a = next() >> 5, b = next() >> 6;   // 27 + 26 bits
    return (static_cast<double>(a) * 67108864.0 + static_cast<double>(b)) / 9007199254740992.0;
}

int64_t Rng::integer(int64_t lo, int64_t hi) {
    const uint64_t range = static_cast<uint64_t>(hi - lo) + 1;   // ≤ 2^32 (callers keep |lo|, |hi| ≤ 1e9)
    if (range >= (uint64_t(1) << 32)) return lo + next();
    const uint64_t limit = ((uint64_t(1) << 32) / range) * range;   // reject the uneven top
    uint32_t u;
    do { u = next(); } while (u >= limit);
    return lo + static_cast<int64_t>(u % range);
}

double Rng::normal(double mean, double sd) {
    double u, v, s;
    do {
        u = 2.0 * uniform() - 1.0;
        v = 2.0 * uniform() - 1.0;
        s = u * u + v * v;
    } while (s <= 0.0 || s >= 1.0);
    return mean + sd * u * std::sqrt(-2.0 * std::log(s) / s);
}

int Rng::binomial(int n, double p) {
    int k = 0;
    for (int i = 0; i < n; ++i) k += uniform() < p ? 1 : 0;
    return k;
}

// ── Lists ──────────────────────────────────────────────────────────────────

bool randomList(RandomKind kind, double a, double b, int count, int decimals, uint32_t seed, PsDoubles& out) {
    if (count < 1 || count > MAX_COUNT || !std::isfinite(a) || !std::isfinite(b)) return false;
    switch (kind) {
        case RandomKind::INTEGER:
            if (!isWhole(a) || !isWhole(b) || a > b || std::fabs(a) > 1e9 || std::fabs(b) > 1e9) return false;
            break;
        case RandomKind::UNIFORM: if (!(a < b)) return false; break;
        case RandomKind::NORMAL: if (!(b > 0)) return false; break;
        case RandomKind::BINOMIAL:
            if (!isWhole(a) || a < 1 || a > Rng::MAX_TRIALS || b < 0 || b > 1) return false;
            break;
    }
    Rng rng(seed);
    const double scale = decimals >= 0 ? std::pow(10.0, decimals) : 0.0;
    out.resize(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        double v = 0;
        switch (kind) {
            case RandomKind::INTEGER:
                v = static_cast<double>(rng.integer(static_cast<int64_t>(a), static_cast<int64_t>(b)));
                break;
            case RandomKind::UNIFORM: v = a + (b - a) * rng.uniform(); break;
            case RandomKind::NORMAL: v = rng.normal(a, b); break;
            case RandomKind::BINOMIAL: v = rng.binomial(static_cast<int>(a), b); break;
        }
        if (scale > 0 && (kind == RandomKind::UNIFORM || kind == RandomKind::NORMAL)) {
            v = std::round(v * scale) / scale;
            if (v == 0) v = 0;   // no −0
        }
        out[static_cast<size_t>(i)] = v;
    }
    return true;
}

bool sampleList(const double* v, size_t n, int k, bool replace, uint32_t seed, PsDoubles& out) {
    if (n == 0 || k < 1 || k > MAX_COUNT || (!replace && static_cast<size_t>(k) > n)) return false;
    Rng rng(seed);
    out.resize(static_cast<size_t>(k));
    if (replace) {
        for (int i = 0; i < k; ++i) out[static_cast<size_t>(i)] = v[rng.integer(0, static_cast<int64_t>(n) - 1)];
        return true;
    }
    std::vector<uint16_t, cas::PSRAMAllocator<uint16_t>> idx(n);   // n ≤ 1000 rows
    std::iota(idx.begin(), idx.end(), uint16_t(0));
    for (int i = 0; i < k; ++i) {   // partial Fisher–Yates
        const auto j = static_cast<size_t>(rng.integer(i, static_cast<int64_t>(n) - 1));
        std::swap(idx[static_cast<size_t>(i)], idx[j]);
        out[static_cast<size_t>(i)] = v[idx[static_cast<size_t>(i)]];
    }
    return true;
}

// ── Resampling ─────────────────────────────────────────────────────────────

double bootStatistic(BootStat stat, double* v, size_t n) {
    switch (stat) {
        case BootStat::MEAN: return meanOf(v, n);
        case BootStat::SD: return sdOf(v, n);
        case BootStat::MEDIAN: {
            const size_t mid = n / 2;
            std::nth_element(v, v + mid, v + n);
            const double upper = v[mid];
            if (n % 2) return upper;
            const double lower = *std::max_element(v, v + mid);
            return (lower + upper) / 2.0;
        }
    }
    return NAN;
}

BootResult bootstrap(const double* x, size_t n, BootStat stat, int resamples, double level, uint32_t seed,
                     PsDoubles* dist) {
    BootResult r;
    if (n < 2 || resamples < 10 || resamples > MAX_RESAMPLES || !(level > 0 && level < 1)) return r;
    PsDoubles buf(x, x + n);
    r.estimate = bootStatistic(stat, buf.data(), n);
    PsDoubles stats(static_cast<size_t>(resamples));
    Rng rng(seed);
    const auto last = static_cast<int64_t>(n) - 1;
    for (int b = 0; b < resamples; ++b) {
        for (size_t i = 0; i < n; ++i) buf[i] = x[rng.integer(0, last)];
        stats[static_cast<size_t>(b)] = bootStatistic(stat, buf.data(), n);
    }
    std::sort(stats.begin(), stats.end());
    const double tail = (1.0 - level) / 2.0;
    r.lo = quantileSorted(stats, tail);
    r.hi = quantileSorted(stats, 1.0 - tail);
    r.se = sdOf(stats.data(), stats.size());
    r.bias = meanOf(stats.data(), stats.size()) - r.estimate;
    r.ok = std::isfinite(r.lo) && std::isfinite(r.hi) && std::isfinite(r.se);
    if (dist) *dist = std::move(stats);
    return r;
}

PermResult permutationTest(const double* x, size_t n1, const double* y, size_t n2, Tail tail, int resamples,
                           uint32_t seed, PsDoubles* dist) {
    PermResult r;
    if (n1 < 2 || n2 < 2 || resamples < 10 || resamples > MAX_RESAMPLES) return r;
    const size_t total = n1 + n2;
    PsDoubles pool(total);
    std::copy(x, x + n1, pool.begin());
    std::copy(y, y + n2, pool.begin() + static_cast<ptrdiff_t>(n1));
    r.observed = meanOf(x, n1) - meanOf(y, n2);
    // Ties (discrete data) must count as "as extreme": compare with a small slack.
    const double eps = 1e-10 * std::max(1.0, std::fabs(r.observed));
    PsDoubles diffs(static_cast<size_t>(resamples));
    Rng rng(seed);
    for (int b = 0; b < resamples; ++b) {
        for (size_t i = total - 1; i > 0; --i) {   // Fisher–Yates
            const auto j = static_cast<size_t>(rng.integer(0, static_cast<int64_t>(i)));
            std::swap(pool[i], pool[j]);
        }
        const double d = meanOf(pool.data(), n1) - meanOf(pool.data() + n1, n2);
        diffs[static_cast<size_t>(b)] = d;
        bool hit = false;
        switch (tail) {
            case Tail::TWO: hit = std::fabs(d) >= std::fabs(r.observed) - eps; break;
            case Tail::GREATER: hit = d >= r.observed - eps; break;
            case Tail::LESS: hit = d <= r.observed + eps; break;
        }
        r.hits += hit ? 1 : 0;
    }
    r.p = (r.hits + 1.0) / (resamples + 1.0);
    r.ok = std::isfinite(r.observed);
    if (dist) {
        std::sort(diffs.begin(), diffs.end());
        *dist = std::move(diffs);
    }
    return r;
}

// ── Discrete random variable ───────────────────────────────────────────────

DiscreteRV discreteRV(const double* x, const double* p, size_t n) {
    DiscreteRV r;
    r.n = n;
    if (n == 0) return r;
    for (size_t i = 0; i < n; ++i) {
        if (p[i] < 0) { r.error = DiscreteError::NEGATIVE; r.badIndex = static_cast<int>(i); return r; }
        if (p[i] > 1) { r.error = DiscreteError::ABOVE_ONE; r.badIndex = static_cast<int>(i); return r; }
        r.sumP += p[i];
    }
    if (!(std::fabs(r.sumP - 1.0) <= SUM_TOLERANCE)) { r.error = DiscreteError::SUM; return r; }
    std::vector<size_t, cas::PSRAMAllocator<size_t>> order(n);
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return x[a] < x[b]; });
    for (size_t i = 0; i < n; ++i) r.mean += x[i] * p[i];
    r.mean /= r.sumP;
    double best = -1, cum = 0;
    bool haveMedian = false, haveRange = false;
    for (size_t k : order) {
        const double w = p[k] / r.sumP;
        r.ex2 += x[k] * x[k] * w;
        r.var += (x[k] - r.mean) * (x[k] - r.mean) * w;
        if (p[k] > best) { best = p[k]; r.mode = x[k]; }
        if (p[k] > 0) {
            if (!haveRange) { r.min = x[k]; haveRange = true; }
            r.max = x[k];
        }
        cum += w;
        if (!haveMedian && cum >= 0.5 - 1e-12) { r.median = x[k]; haveMedian = true; }
    }
    r.sd = std::sqrt(r.var);
    r.error = DiscreteError::NONE;
    return r;
}

}  // namespace numos::stats
