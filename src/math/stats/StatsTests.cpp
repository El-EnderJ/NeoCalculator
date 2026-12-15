// SPDX-License-Identifier: GPL-3.0-or-later
// See StatsTests.h.
#include "StatsTests.h"

#include <algorithm>
#include <vector>

#include "../cas/PSRAMAllocator.h"
#include "StatsDistributions.h"

namespace numos::stats {

namespace {
using DVec = std::vector<double, cas::PSRAMAllocator<double>>;

// Every copy of every value (frequencies whole); false when there are too many.
bool expand(const Weighted* data, size_t count, DVec& out) {
    double total = 0;
    for (size_t i = 0; i < count; ++i)
        if (data[i].w > 0) total += data[i].w;
    if (total > static_cast<double>(kMaxTestValues)) return false;
    out.clear();
    out.reserve(static_cast<size_t>(total));
    for (size_t i = 0; i < count; ++i)
        for (long c = data[i].w > 0 ? std::lround(data[i].w) : 0; c > 0; --c) out.push_back(data[i].x);
    return true;
}

// c[0] + c[1]·x + … + c[n−1]·x^(n−1)
double poly(const double* c, int n, double x) {
    double r = 0;
    for (int i = n - 1; i >= 0; --i) r = r * x + c[i];
    return r;
}

double median(DVec& v) {   // reorders v
    const size_t n = v.size();
    std::sort(v.begin(), v.end());
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

// Royston (1995), AS R94: W from the approximate coefficients, then its p-value.
void shapiroWilk(const DVec& x, Normality& r) {
    const size_t n = x.size();
    if (n < 3) return;
    const double range = x.back() - x.front();
    if (!(range > 0)) return;   // all equal: W undefined
    const size_t half = n / 2;
    DVec a(half);
    const double an = static_cast<double>(n);
    if (n == 3) {
        a[0] = std::sqrt(0.5);
    } else {
        static const double c1[] = {0.0, 0.221157, -0.147981, -2.07119, 4.434685, -2.706056};
        static const double c2[] = {0.0, 0.042981, -0.293762, -1.752461, 5.682633, -3.582633};
        double summ2 = 0;
        for (size_t i = 0; i < half; ++i) {
            a[i] = normalQuantile((static_cast<double>(i + 1) - 0.375) / (an + 0.25));   // negative
            summ2 += a[i] * a[i];
        }
        summ2 *= 2.0;
        const double ssumm2 = std::sqrt(summ2);
        const double rsn = 1.0 / std::sqrt(an);
        const double a1 = poly(c1, 6, rsn) - a[0] / ssumm2;
        size_t i1;
        double fac;
        if (n > 5) {
            i1 = 2;
            const double a2 = -a[1] / ssumm2 + poly(c2, 6, rsn);
            fac = std::sqrt((summ2 - 2.0 * a[0] * a[0] - 2.0 * a[1] * a[1]) / (1.0 - 2.0 * a1 * a1 - 2.0 * a2 * a2));
            a[1] = a2;
        } else {
            i1 = 1;
            fac = std::sqrt((summ2 - 2.0 * a[0] * a[0]) / (1.0 - 2.0 * a1 * a1));
        }
        a[0] = a1;
        for (size_t i = i1; i < half; ++i) a[i] = -a[i] / fac;
    }
    // W = (Σ aᵢ (x₍ₙ₊₁₋ᵢ₎ − x₍ᵢ₎))² / Σ (x − x̄)², the coefficients having unit length.
    double mean = 0;
    for (double v : x) mean += v;
    mean /= an;
    double ss = 0;
    for (double v : x) ss += (v - mean) * (v - mean);
    double num = 0;
    for (size_t i = 0; i < half; ++i) num += a[i] * (x[n - 1 - i] - x[i]);
    double w = num * num / ss;
    w = std::min(1.0, std::max(0.0, w));
    r.w = w;
    r.swOk = true;
    if (n == 3) {   // exact
        const double pi6 = 1.90985931710274, stqr = 1.04719755119660;   // 6/π, π/3
        r.pW = std::max(0.0, pi6 * (std::asin(std::sqrt(w)) - stqr));
        return;
    }
    const double w1 = 1.0 - w;
    if (!(w1 > 0)) { r.pW = 1.0; return; }
    double y = std::log(w1), m, s;
    if (n <= 11) {
        static const double g[] = {-2.273, 0.459};
        static const double c3[] = {0.544, -0.39978, 0.025054, -6.714e-4};
        static const double c4[] = {1.3822, -0.77857, 0.062767, -0.0020322};
        const double gamma = poly(g, 2, an);
        if (y >= gamma) { r.pW = 1e-99; return; }
        y = -std::log(gamma - y);
        m = poly(c3, 4, an);
        s = std::exp(poly(c4, 4, an));
    } else {
        static const double c5[] = {-1.5861, -0.31082, -0.083751, 0.0038915};
        static const double c6[] = {-0.4803, -0.082676, 0.0030302};
        const double xx = std::log(an);
        m = poly(c5, 4, xx);
        s = std::exp(poly(c6, 3, xx));
    }
    r.pW = normalSf((y - m) / s);
}

void lilliefors(const DVec& x, Normality& r) {
    const size_t n = x.size();
    if (n < 5) return;
    const double an = static_cast<double>(n);
    double mean = 0;
    for (double v : x) mean += v;
    mean /= an;
    double ss = 0;
    for (double v : x) ss += (v - mean) * (v - mean);
    const double sd = std::sqrt(ss / (an - 1));
    if (!(sd > 0)) return;
    double d = 0;
    for (size_t i = 0; i < n; ++i) {
        const double f = normalCdf((x[i] - mean) / sd);
        d = std::max({d, (i + 1) / an - f, f - i / an});
    }
    r.d = d;
    r.lfOk = true;
    // Dallal & Wilkinson (1986); beyond n = 100 D is rescaled to n = 100.
    double dd = d, nn = an;
    if (nn > 100) { dd *= std::pow(nn / 100.0, 0.49); nn = 100; }
    const double p = std::exp(-7.01256 * dd * dd * (nn + 2.78019) + 2.99587 * dd * std::sqrt(nn + 2.78019) - 0.122119 +
                              0.974598 / std::sqrt(nn) + 1.67997 / nn);
    if (p > 0.1) { r.pDAbove = true; r.pD = 0.1; }
    else r.pD = p;
}
}  // namespace

Normality normality(const Weighted* sorted, size_t count) {
    Normality r;
    DVec x;
    if (!expand(sorted, count, x)) return r;
    std::sort(x.begin(), x.end());   // already sorted; cheap, and safe
    shapiroWilk(x, r);
    lilliefors(x, r);
    return r;
}

Homogeneity homogeneity(const Weighted* const* groups, const size_t* sizes, int k) {
    Homogeneity h;
    std::vector<DVec, cas::PSRAMAllocator<DVec>> g;
    double total = 0;
    for (int i = 0; i < k; ++i) {
        DVec v;
        if (!expand(groups[i], sizes[i], v)) return h;
        total += static_cast<double>(v.size());
        if (total > static_cast<double>(kMaxTestValues)) return h;
        if (v.size() >= 2) g.push_back(std::move(v));
    }
    const int kk = static_cast<int>(g.size());
    if (kk < 2) return h;
    double N = 0;
    for (const DVec& v : g) N += static_cast<double>(v.size());
    h.k = kk;
    h.n = N;
    h.df1 = kk - 1;
    h.df2 = N - kk;

    // Levene (Brown–Forsythe): one-way ANOVA on |x − median of its group|.
    std::vector<double, cas::PSRAMAllocator<double>> zMean(kk);
    double zAll = 0;
    std::vector<DVec, cas::PSRAMAllocator<DVec>> z(kk);
    for (int i = 0; i < kk; ++i) {
        DVec tmp = g[i];
        const double med = median(tmp);
        z[i].reserve(g[i].size());
        double sum = 0;
        for (double v : g[i]) { z[i].push_back(std::fabs(v - med)); sum += z[i].back(); }
        zMean[i] = sum / static_cast<double>(g[i].size());
        zAll += sum;
    }
    zAll /= N;
    double between = 0, within = 0;
    for (int i = 0; i < kk; ++i) {
        between += static_cast<double>(g[i].size()) * (zMean[i] - zAll) * (zMean[i] - zAll);
        for (double v : z[i]) within += (v - zMean[i]) * (v - zMean[i]);
    }
    if (within > 0) {
        h.levene = (N - kk) / (kk - 1.0) * between / within;
        h.leveneP = fSf(h.levene, h.df1, h.df2);
        h.ok = true;
    }

    // Bartlett: needs every group's variance above 0.
    double sumLog = 0, sumInv = 0, pooled = 0;
    bool positive = true;
    for (const DVec& v : g) {
        const double ni = static_cast<double>(v.size());
        double m = 0;
        for (double x : v) m += x;
        m /= ni;
        double ss = 0;
        for (double x : v) ss += (x - m) * (x - m);
        const double var = ss / (ni - 1);
        if (!(var > 0)) { positive = false; break; }
        sumLog += (ni - 1) * std::log(var);
        sumInv += 1.0 / (ni - 1);
        pooled += ss;
    }
    if (positive) {
        pooled /= N - kk;
        const double num = (N - kk) * std::log(pooled) - sumLog;
        const double den = 1.0 + (sumInv - 1.0 / (N - kk)) / (3.0 * (kk - 1));
        h.bartlett = num / den;
        h.bartlettP = chi2Sf(h.bartlett, h.df1);
        h.bartlettOk = true;
    }
    if (!h.ok && !h.bartlettOk) h.k = 0;
    return h;
}

}  // namespace numos::stats
