// SPDX-License-Identifier: GPL-3.0-or-later
// See StatsNonParam.h.
#include "StatsNonParam.h"
#include "StatsDistributions.h"
#include "../cas/PSRAMAllocator.h"
#include <algorithm>
#include <vector>

namespace numos::stats {

namespace {

using DVec = std::vector<double, cas::PSRAMAllocator<double>>;
using IVec = std::vector<int, cas::PSRAMAllocator<int>>;

// Average ranks (1-based) of v[0..n): equal values share the mean of their
// ranks. Returns Σ(t³ − t) over the groups of t tied values; ties is set when
// any group has t ≥ 2.
double averageRanks(const double* v, int n, double* out, bool& ties) {
    IVec idx(n);
    for (int i = 0; i < n; ++i) idx[i] = i;
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return v[a] < v[b]; });
    double tieTerm = 0;
    ties = false;
    for (int i = 0; i < n;) {
        int j = i;
        while (j < n && v[idx[j]] == v[idx[i]]) ++j;
        const double t = j - i, rank = (i + 1 + j) / 2.0;
        for (int k = i; k < j; ++k) out[idx[k]] = rank;
        if (t > 1) { ties = true; tieTerm += t * t * t - t; }
        i = j;
    }
    return tieTerm;
}

// P(X ≤ k) and P(X ≥ k) for X ~ Binomial(n, ½).
double binomHalfCdf(double k, double n) {
    if (k < 0) return 0.0;
    if (k >= n) return 1.0;
    return betaI(n - k, k + 1, 0.5, 0.5);
}
double binomHalfSf(double k, double n) { return binomHalfCdf(n - k, n); }

// Normal p-value of z for the tail (two-sided: twice the smaller tail).
double normalP(double z, Tail tail) {
    switch (tail) {
        case Tail::LESS: return normalCdf(z);
        case Tail::GREATER: return normalSf(z);
        default: return std::min(1.0, 2.0 * normalSf(std::fabs(z)));
    }
}

bool tailOk(Tail t) { return t == Tail::TWO || t == Tail::LESS || t == Tail::GREATER; }

constexpr int WILCOXON_EXACT_MAX = 50;      // values (zeros included), as scipy
constexpr int WILCOXON_PERMUTE_MAX = 13;    // 2¹³ sign patterns
constexpr int MWU_EXACT_SMALL = 8;
constexpr double MWU_EXACT_CELLS = 2000;    // n1·n2 for the exact table (see the header)

}  // namespace

RankResult signTest(const double* d, int n, Tail tail) {
    RankResult r;
    if (!tailOk(tail) || n < 1) return r;
    int pos = 0, neg = 0;
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(d[i])) return r;
        if (d[i] > 0) ++pos;
        else if (d[i] < 0) ++neg;
        else ++r.zeros;
    }
    const int m = pos + neg;
    if (m < 1) return r;
    r.n = m;
    r.stat = pos;
    r.stat2 = neg;
    r.method = RankMethod::EXACT;
    switch (tail) {
        case Tail::GREATER: r.p = binomHalfSf(pos, m); break;
        case Tail::LESS: r.p = binomHalfCdf(pos, m); break;
        default: r.p = std::min(1.0, 2.0 * std::min(binomHalfCdf(pos, m), binomHalfSf(pos, m))); break;
    }
    r.ok = std::isfinite(r.p);
    return r;
}

RankResult wilcoxonSignedRank(const double* d, int n, Tail tail) {
    RankResult r;
    if (!tailOk(tail) || n < 1) return r;
    DVec a;   // |d| of the differences that are not 0
    std::vector<bool> positive;
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(d[i])) return r;
        if (d[i] == 0) { ++r.zeros; continue; }
        a.push_back(std::fabs(d[i]));
        positive.push_back(d[i] > 0);
    }
    const int m = static_cast<int>(a.size());
    if (m < 1) return r;
    r.n = m;
    DVec rank(m);
    const double tieTerm = averageRanks(a.data(), m, rank.data(), r.ties);
    double wPlus = 0, wMinus = 0;
    for (int i = 0; i < m; ++i) (positive[i] ? wPlus : wMinus) += rank[i];
    r.stat = wPlus;
    r.stat2 = wMinus;

    if (n <= WILCOXON_EXACT_MAX && !r.ties && r.zeros == 0) {
        // Counts of W+ = 0 … m(m+1)/2 over the 2^m sign patterns (exact in a
        // double up to 2⁵³; m ≤ 50).
        const int top = m * (m + 1) / 2;
        DVec c(top + 1, 0.0);
        c[0] = 1;
        for (int i = 1; i <= m; ++i)
            for (int w = top; w >= i; --w) c[w] += c[w - i];
        const double total = std::ldexp(1.0, m);
        const int w = static_cast<int>(wPlus + 0.5);
        double below = 0, above = 0;   // P(W ≤ w), P(W ≥ w)
        for (int k = 0; k <= top; ++k) {
            if (k <= w) below += c[k];
            if (k >= w) above += c[k];
        }
        below /= total;
        above /= total;
        r.method = RankMethod::EXACT;
        r.p = tail == Tail::LESS ? below : tail == Tail::GREATER ? above : std::min(1.0, 2.0 * std::min(below, above));
    } else if (n <= WILCOXON_PERMUTE_MAX) {
        // Every sign pattern of the m differences (ranks fixed). Ranks are
        // multiples of ½: compare 2·W+ as whole numbers.
        IVec twice(m);
        int observed = 0;
        for (int i = 0; i < m; ++i) {
            twice[i] = static_cast<int>(2 * rank[i] + 0.5);
            if (positive[i]) observed += twice[i];
        }
        const unsigned patterns = 1u << m;
        double below = 0, above = 0;
        for (unsigned mask = 0; mask < patterns; ++mask) {
            int w = 0;
            for (int i = 0; i < m; ++i)
                if (mask & (1u << i)) w += twice[i];
            if (w <= observed) below += 1;
            if (w >= observed) above += 1;
        }
        below /= patterns;
        above /= patterns;
        r.method = RankMethod::PERMUTATION;
        r.p = tail == Tail::LESS ? below : tail == Tail::GREATER ? above : std::min(1.0, 2.0 * std::min(below, above));
    } else {
        const double mn = m * (m + 1.0) / 4.0;
        const double var = (m * (m + 1.0) * (2.0 * m + 1.0) - tieTerm / 2.0) / 24.0;
        if (!(var > 0)) return r;
        r.z = (wPlus - mn) / std::sqrt(var);
        r.method = RankMethod::NORMAL;
        r.p = normalP(r.z, tail);
    }
    r.ok = std::isfinite(r.p);
    return r;
}

RankResult mannWhitney(const double* x, int n1, const double* y, int n2, Tail tail) {
    RankResult r;
    if (!tailOk(tail) || n1 < 1 || n2 < 1) return r;
    const int n = n1 + n2;
    DVec v(n), rank(n);
    for (int i = 0; i < n1; ++i) v[i] = x[i];
    for (int i = 0; i < n2; ++i) v[n1 + i] = y[i];
    for (double e : v)
        if (!std::isfinite(e)) return r;
    const double tieTerm = averageRanks(v.data(), n, rank.data(), r.ties);
    double r1 = 0;
    for (int i = 0; i < n1; ++i) r1 += rank[i];
    const double prod = static_cast<double>(n1) * n2;
    const double u1 = r1 - n1 * (n1 + 1.0) / 2.0, u2 = prod - u1;
    r.n = n;
    r.stat = u1;
    r.stat2 = u2;
    // The U used for the p-value: P(U ≥ u) (two-sided: twice, from the larger U).
    const double u = tail == Tail::GREATER ? u1 : tail == Tail::LESS ? u2 : std::max(u1, u2);
    const double f = tail == Tail::TWO ? 2.0 : 1.0;
    const bool small = n1 <= MWU_EXACT_SMALL || n2 <= MWU_EXACT_SMALL;
    if (small && !r.ties && prod <= MWU_EXACT_CELLS) {
        // Frequencies of U for samples of sizes (i, j), built by adding the
        // values one at a time: f(i, j; u) = f(i − 1, j; u − j) + f(i, j − 1; u),
        // i over the smaller sample. Divided by C(n, small) at the end.
        const int s = std::min(n1, n2), big = std::max(n1, n2);
        const int top = s * big;
        std::vector<DVec, cas::PSRAMAllocator<DVec>> fr(s + 1, DVec(top + 1, 0.0));
        fr[0][0] = 1;   // j = 0: only U = 0, any i
        for (int i = 1; i <= s; ++i) fr[i][0] = 1;
        for (int j = 1; j <= big; ++j)
            for (int i = 1; i <= s; ++i)
                for (int w = i * j; w >= j; --w) fr[i][w] += fr[i - 1][w - j];
        double total = 0, tail1 = 0;
        const int uw = static_cast<int>(u + 0.5);
        for (int w = 0; w <= top; ++w) {
            total += fr[s][w];
            if (w >= uw) tail1 += fr[s][w];
        }
        r.method = RankMethod::EXACT;
        r.p = std::min(1.0, f * tail1 / total);
    } else {
        const double var = prod / 12.0 * ((n + 1.0) - (n > 1 ? tieTerm / (n * (n - 1.0)) : 0.0));
        if (!(var > 0)) return r;
        const double sd = std::sqrt(var), mu = prod / 2.0;
        const double zUsed = (u - mu - 0.5) / sd;   // continuity correction
        r.p = std::min(1.0, std::max(0.0, f * normalSf(zUsed)));
        // Shown oriented like U1, so the curve's shading matches p.
        if (tail == Tail::GREATER) r.z = zUsed;
        else if (tail == Tail::LESS) r.z = -zUsed;
        else r.z = (u1 >= mu ? 1.0 : -1.0) * std::max(0.0, zUsed);
        r.method = RankMethod::NORMAL;
    }
    r.ok = std::isfinite(r.p);
    return r;
}

RankResult kruskalWallis(const double* y, const int* group, int n, int k, double* meanRank) {
    RankResult r;
    if (n < 2 || k < 2) return r;
    for (int i = 0; i < n; ++i)
        if (!std::isfinite(y[i]) || group[i] < 0 || group[i] >= k) return r;
    DVec rank(n), sum(k, 0.0), count(k, 0.0);
    const double tieTerm = averageRanks(y, n, rank.data(), r.ties);
    for (int i = 0; i < n; ++i) {
        sum[group[i]] += rank[i];
        count[group[i]] += 1;
    }
    double h = 0;
    for (int g = 0; g < k; ++g) {
        if (!(count[g] > 0)) return r;
        h += sum[g] * sum[g] / count[g];
        if (meanRank) meanRank[g] = sum[g] / count[g];
    }
    const double N = n;
    h = 12.0 / (N * (N + 1.0)) * h - 3.0 * (N + 1.0);
    const double corr = 1.0 - tieTerm / (N * N * N - N);
    if (!(corr > 0)) return r;   // every value equal
    h /= corr;
    r.n = n;
    r.stat = h;
    r.df = k - 1;
    r.method = RankMethod::CHI2;
    r.p = chi2Sf(std::max(0.0, h), r.df);
    r.ok = std::isfinite(r.p);
    return r;
}

}  // namespace numos::stats
