// SPDX-License-Identifier: GPL-3.0-or-later
// See StatsAnova.h.
#include "StatsAnova.h"
#include "StatsDistributions.h"
#include "../cas/PSRAMAllocator.h"
#include <algorithm>
#include <vector>

namespace numos::stats {

namespace {

bool finite(double v) { return std::isfinite(v); }

// The tables below live in PSRAM, built the first time they are needed (no
// internal RAM until Tukey is used, and then only the vectors' headers).
using DVec = std::vector<double, cas::PSRAMAllocator<double>>;

// 16-point Gauss–Legendre on [−1, 1]: the positive nodes and their weights.
constexpr double GL_X[8] = {0.09501250983763744, 0.2816035507792589, 0.45801677765722737, 0.6178762444026438,
                            0.755404408355003,   0.8656312023878318, 0.9445750230732326,  0.9894009349916499};
constexpr double GL_W[8] = {0.18945061045506864, 0.18260341504492364, 0.16915651939500265, 0.1495959888165767,
                            0.12462897125553407, 0.0951585116824926,  0.062253523938647456, 0.027152459411754176};
constexpr int GL_N = 16;

// ∫ f over [a, b] in `panels` equal panels of 16 nodes.
template <typename F>
double integrate(double a, double b, int panels, F f) {
    const double h = (b - a) / panels;
    double sum = 0.0;
    for (int p = 0; p < panels; ++p) {
        const double mid = a + (p + 0.5) * h, half = 0.5 * h;
        for (int i = 0; i < GL_N / 2; ++i) sum += half * GL_W[i] * (f(mid - half * GL_X[i]) + f(mid + half * GL_X[i]));
    }
    return sum;
}

// The range of k standard normals: P(R ≤ w) = k ∫ φ(z) [Φ(z) − Φ(z − w)]^(k−1) dz.
// φ(z) and Φ(z) at the fixed nodes are computed once.
constexpr int Z_PANELS = 10;
constexpr int Z_NODES = Z_PANELS * GL_N;
constexpr double Z_LO = -8.5, Z_HI = 8.5;
struct ZNodes {
    DVec z, wphi, cdf;
    void build() {
        z.assign(Z_NODES, 0.0);
        wphi.assign(Z_NODES, 0.0);
        cdf.assign(Z_NODES, 0.0);
        const double h = (Z_HI - Z_LO) / Z_PANELS;
        int n = 0;
        for (int p = 0; p < Z_PANELS; ++p) {
            const double mid = Z_LO + (p + 0.5) * h, half = 0.5 * h;
            for (int i = 0; i < GL_N / 2; ++i)
                for (int sgn = -1; sgn <= 1; sgn += 2) {
                    const double x = mid + sgn * half * GL_X[i];
                    z[n] = x;
                    wphi[n] = half * GL_W[i] * normalPdf(x);
                    cdf[n] = normalCdf(x);
                    ++n;
                }
        }
    }
};
const ZNodes& zNodes() {
    static ZNodes nodes;
    if (nodes.z.empty()) nodes.build();
    return nodes;
}

double rangeOfNormals(double w, double k) {
    if (!(w > 0.0)) return 0.0;
    const ZNodes& zn = zNodes();
    double sum = 0.0;
    for (int j = 0; j < Z_NODES; ++j) {
        const double d = zn.cdf[j] - normalCdf(zn.z[j] - w);
        if (d > 0.0) sum += zn.wphi[j] * std::pow(d, k - 1.0);
    }
    return std::min(1.0, std::max(0.0, k * sum));
}

// W(t) = P(range ≤ t) for one k as a Chebyshev series on [0, T_MAX]: built
// once per k (CHEB_N range integrals), then cheap to evaluate anywhere.
// Beyond T_MAX, 1 − W < C(k, 2)·2Φ(−T_MAX/√2) < 1e-16 for k ≤ 100.
constexpr int CHEB_N = 96;
constexpr double T_MAX = 13.0;
struct RangeCheb {
    double k = -1;
    DVec c;
};
const RangeCheb& rangeCheb(double k) {
    static RangeCheb rc;
    if (rc.k != k) {
        const double pi = 3.14159265358979323846;
        DVec f(CHEB_N, 0.0);
        rc.c.assign(CHEB_N, 0.0);
        for (int i = 0; i < CHEB_N; ++i) {
            const double x = std::cos(pi * (i + 0.5) / CHEB_N);
            f[i] = rangeOfNormals(0.5 * (x + 1.0) * T_MAX, k);
        }
        for (int j = 0; j < CHEB_N; ++j) {
            double sum = 0.0;
            for (int i = 0; i < CHEB_N; ++i) sum += f[i] * std::cos(pi * j * (i + 0.5) / CHEB_N);
            rc.c[j] = 2.0 * sum / CHEB_N;
        }
        rc.k = k;
    }
    return rc;
}
double rangeW(double t, const RangeCheb& rc) {
    if (!(t > 0.0)) return 0.0;
    if (t >= T_MAX) return 1.0;
    const double x = 2.0 * t / T_MAX - 1.0;
    double b1 = 0.0, b2 = 0.0;
    for (int j = CHEB_N - 1; j >= 1; --j) {
        const double b0 = 2.0 * x * b1 - b2 + rc.c[j];
        b2 = b1;
        b1 = b0;
    }
    return std::min(1.0, std::max(0.0, x * b1 - b2 + 0.5 * rc.c[0]));
}

// The error SD's scale S = √(χ²_df / df): log of its density's constant and
// breakpoints at quantiles of S (the first and last hold all but ~1e-15).
constexpr int S_BREAKS = 13;
struct ScaleDist {
    double df = -1, logC = 0;
    double at[S_BREAKS] = {};
};
const ScaleDist& scaleDist(double df) {
    static ScaleDist sd;
    if (sd.df != df) {
        static const double U[S_BREAKS] = {1e-15, 1e-9, 1e-5, 1e-3, 0.02, 0.2, 0.5, 0.8, 0.98, 1e-3, 1e-5, 1e-9, 1e-15};
        sd.df = df;
        sd.logC = std::log(2.0) + 0.5 * df * std::log(df) - 0.5 * df * std::log(2.0) - std::lgamma(0.5 * df);
        for (int i = 0; i < S_BREAKS; ++i) {
            const double x = i < 9 ? chi2Quantile(U[i], df) : chi2Isf(U[i], df);   // the last four: upper tail
            sd.at[i] = std::sqrt(std::max(0.0, x) / df);
        }
        sd.df = df;
    }
    return sd;
}
constexpr double DF_INFINITE = 1e5;

// P(Q ≤ q) = ∫ g(s) W(q·s) ds: Gauss–Legendre between the breakpoints of S
// and the points where q·s crosses 1, 2, … 12 (W changes fastest there);
// above s = T_MAX/q, W = 1 and the rest of S's mass is added exactly.
double rangeCdfFinite(double q, double k, double df) {
    const RangeCheb& rc = rangeCheb(k);
    const ScaleDist& sd = scaleDist(df);
    const double top = T_MAX / q;
    double pts[S_BREAKS + 14];
    int n = 0;
    for (int i = 0; i < S_BREAKS; ++i) pts[n++] = sd.at[i];
    for (int w = 1; w <= 12; ++w) pts[n++] = w / q;
    pts[n++] = top;
    std::sort(pts, pts + n);
    const double lo = sd.at[0], hi = std::min(sd.at[S_BREAKS - 1], top);
    auto f = [&](double s) {
        if (!(s > 0)) return 0.0;
        return std::exp(sd.logC + (df - 1.0) * std::log(s) - 0.5 * df * s * s) * rangeW(q * s, rc);
    };
    double sum = 0.0, prev = lo;
    for (int i = 0; i < n && prev < hi; ++i) {
        const double next = std::min(pts[i], hi);
        if (next <= prev) continue;
        sum += integrate(prev, next, 1, f);
        prev = next;
    }
    if (top < sd.at[S_BREAKS - 1]) sum += chi2Sf(df * top * top, df);   // W = 1 above
    return sum;
}

}  // namespace

// ═══════════════════════════════════════════════════════════════════════════
// Studentized range
// ═══════════════════════════════════════════════════════════════════════════

double rangeCdf(double q, double k, double df) {
    if (!finite(k) || k < 2 || !(df > 0)) return NAN;
    if (std::isnan(q)) return NAN;
    if (q <= 0) return 0.0;
    if (!finite(q)) return 1.0;
    if (df >= DF_INFINITE) return rangeW(q, rangeCheb(k));
    return std::min(1.0, std::max(0.0, rangeCdfFinite(q, k, df)));
}

double rangeSf(double q, double k, double df) {
    const double c = rangeCdf(q, k, df);
    return std::isnan(c) ? NAN : std::max(0.0, 1.0 - c);
}

double rangeQuantile(double p, double k, double df) {
    if (!(p > 0 && p < 1) || !finite(k) || k < 2 || !(df > 0)) return NAN;
    // Bracket, then regula falsi (Illinois) on P(q) − p.
    double lo = 0.0, flo = -p, hi = 4.0, fhi = rangeCdf(hi, k, df) - p;
    while (fhi < 0 && hi < 1e4) { lo = hi; flo = fhi; hi *= 2; fhi = rangeCdf(hi, k, df) - p; }
    if (fhi < 0) return NAN;
    int side = 0;
    double x = hi;
    for (int it = 0; it < 100; ++it) {
        x = (lo * fhi - hi * flo) / (fhi - flo);
        const double fx = rangeCdf(x, k, df) - p;
        if (fx == 0 || hi - lo < 1e-12 * std::max(1.0, x)) break;
        if ((fx < 0) == (flo < 0)) {
            lo = x; flo = fx;
            if (side == -1) fhi *= 0.5;
            side = -1;
        } else {
            hi = x; fhi = fx;
            if (side == 1) flo *= 0.5;
            side = 1;
        }
        if (std::fabs(fx) < 1e-14) break;
    }
    return x;
}

// ═══════════════════════════════════════════════════════════════════════════
// One-way ANOVA and comparisons
// ═══════════════════════════════════════════════════════════════════════════

Inference anova1(const GroupStat* g, int k, double alpha, AnovaRow rows[3]) {
    Inference r;
    for (int i = 0; i < 3; ++i) rows[i] = AnovaRow();
    if (!g || k < 2 || !(alpha > 0 && alpha < 1)) return r;
    double n = 0, sum = 0, ssw = 0;
    for (int i = 0; i < k; ++i) {
        if (!(g[i].n >= 1) || !finite(g[i].mean)) return r;
        n += g[i].n;
        sum += g[i].n * g[i].mean;
        if (g[i].n > 1) {
            if (!finite(g[i].s) || g[i].s < 0) return r;
            ssw += (g[i].n - 1) * g[i].s * g[i].s;
        }
    }
    const double grand = sum / n;
    double ssb = 0;
    for (int i = 0; i < k; ++i) ssb += g[i].n * (g[i].mean - grand) * (g[i].mean - grand);
    const double dfb = k - 1, dfw = n - k;
    if (dfw < 1 || !(ssw > 0)) return r;
    rows[0] = {ssb, dfb, ssb / dfb, NAN, NAN};
    rows[1] = {ssw, dfw, ssw / dfw, NAN, NAN};
    rows[2] = {ssb + ssw, n - 1, NAN, NAN, NAN};
    rows[0].f = rows[0].ms / rows[1].ms;
    rows[0].p = fSf(rows[0].f, dfb, dfw);
    r.ok = true;
    r.dist = Dist::F;
    r.df1 = dfb;
    r.df2 = dfw;
    r.stat = rows[0].f;
    r.p = rows[0].p;
    r.critHi = fIsf(alpha, dfb, dfw);
    return r;
}

int comparePairs(PostHoc kind, const GroupStat* g, int k, double mse, double dfe, double alpha, Comparison* out,
                 int max) {
    if (kind == PostHoc::NONE || !g || !out || k < 2 || !(mse > 0) || !(dfe >= 1) || !(alpha > 0 && alpha < 1)) return 0;
    const double m = 0.5 * k * (k - 1);
    double crit = NAN;
    if (kind == PostHoc::TUKEY) crit = rangeQuantile(1.0 - alpha, k, dfe);
    else crit = tIsf(alpha / (2.0 * m), dfe);
    int n = 0;
    for (int i = 0; i < k && n < max; ++i)
        for (int j = i + 1; j < k && n < max; ++j) {
            Comparison c;
            c.i = i;
            c.j = j;
            c.diff = g[i].mean - g[j].mean;
            const double inv = 1.0 / g[i].n + 1.0 / g[j].n;
            if (kind == PostHoc::TUKEY) {
                c.se = std::sqrt(0.5 * mse * inv);
                c.stat = std::fabs(c.diff) / c.se;
                c.p = rangeSf(c.stat, k, dfe);
            } else {
                c.se = std::sqrt(mse * inv);
                c.stat = std::fabs(c.diff) / c.se;
                c.p = std::min(1.0, m * 2.0 * tSf(c.stat, dfe));
            }
            c.lo = c.diff - crit * c.se;
            c.hi = c.diff + crit * c.se;
            out[n++] = c;
        }
    return n;
}

// ═══════════════════════════════════════════════════════════════════════════
// Two-way ANOVA (balanced)
// ═══════════════════════════════════════════════════════════════════════════

Anova2 anova2(const double* y, const int* ia, const int* ib, int n, int la, int lb) {
    Anova2 r;
    if (!y || !ia || !ib || la < 2 || lb < 2 || n < 1) return r;
    const int cells = la * lb;
    std::vector<double> cellSum(cells, 0.0);
    std::vector<int> cellN(cells, 0);
    double total = 0;
    for (int i = 0; i < n; ++i) {
        if (ia[i] < 0 || ia[i] >= la || ib[i] < 0 || ib[i] >= lb || !finite(y[i])) return r;
        cellSum[ia[i] * lb + ib[i]] += y[i];
        ++cellN[ia[i] * lb + ib[i]];
        total += y[i];
    }
    for (int c = 0; c < cells; ++c)   // an empty cell first: the more useful message
        if (cellN[c] == 0) { r.status = Anova2::EMPTY_CELL; return r; }
    const int rep = cellN[0];
    for (int c = 0; c < cells; ++c)
        if (cellN[c] != rep) { r.status = Anova2::UNBALANCED; return r; }
    const double grand = total / n;
    std::vector<double> cellMean(cells), aMean(la, 0.0), bMean(lb, 0.0);
    for (int c = 0; c < cells; ++c) cellMean[c] = cellSum[c] / rep;
    for (int i = 0; i < la; ++i)
        for (int j = 0; j < lb; ++j) {
            aMean[i] += cellMean[i * lb + j] / lb;
            bMean[j] += cellMean[i * lb + j] / la;
        }
    double ssa = 0, ssb = 0, ssab = 0, sse = 0, sst = 0;
    for (int i = 0; i < la; ++i) ssa += (aMean[i] - grand) * (aMean[i] - grand);
    ssa *= static_cast<double>(lb) * rep;
    for (int j = 0; j < lb; ++j) ssb += (bMean[j] - grand) * (bMean[j] - grand);
    ssb *= static_cast<double>(la) * rep;
    for (int i = 0; i < la; ++i)
        for (int j = 0; j < lb; ++j) {
            const double d = cellMean[i * lb + j] - aMean[i] - bMean[j] + grand;
            ssab += d * d;
        }
    ssab *= rep;
    for (int i = 0; i < n; ++i) {
        const double d = y[i] - cellMean[ia[i] * lb + ib[i]];
        sse += d * d;
        sst += (y[i] - grand) * (y[i] - grand);
    }
    r.r = rep;
    r.interaction = rep >= 2;
    const double dfa = la - 1, dfb = lb - 1, dfab = (la - 1.0) * (lb - 1.0);
    double errSS = sse, errDf = static_cast<double>(cells) * (rep - 1);
    if (!r.interaction) { errSS = ssab; errDf = dfab; }
    if (!(errSS > 0)) { r.status = Anova2::NO_SPREAD; return r; }
    const double mse = errSS / errDf;
    auto effect = [&](double ss, double df) {
        AnovaRow row{ss, df, ss / df, NAN, NAN};
        row.f = row.ms / mse;
        row.p = fSf(row.f, df, errDf);
        return row;
    };
    r.a = effect(ssa, dfa);
    r.b = effect(ssb, dfb);
    if (r.interaction) r.ab = effect(ssab, dfab);
    r.error = {errSS, errDf, mse, NAN, NAN};
    r.total = {sst, n - 1.0, NAN, NAN, NAN};
    r.status = Anova2::OK;
    return r;
}

}  // namespace numos::stats
