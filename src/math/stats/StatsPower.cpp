// SPDX-License-Identifier: GPL-3.0-or-later
// See StatsPower.h.
#include "StatsPower.h"
#include "StatsDistributions.h"
#include "StatsQuadrature.h"
#include <algorithm>

namespace numos::stats {

namespace {

constexpr double DF_INFINITE = 1e5;
constexpr double N_MAX = 1e7;

// T = (Z + λ)/S with S = √(χ²_df/df): P(T ≤ t) = ∫ Φ(t s − λ) g(s) ds and
// P(T > t) = ∫ Φ(λ − t s) g(s) ds. Gauss–Legendre between the quantiles of S
// and the points where t s − λ crosses −8 … 8 (Φ changes there).
double nctSide(double t, double df, double nc, bool upper) {
    static glq::ScaleDist sd;   // the last df's (solving for an effect keeps df)
    if (sd.df != df) glq::buildScaleDist(df, sd);
    double pts[glq::S_BREAKS + 17];
    int n = 0;
    for (int i = 0; i < glq::S_BREAKS; ++i) pts[n++] = sd.at[i];
    const double lo = sd.at[0], hi = sd.at[glq::S_BREAKS - 1];
    if (t != 0)
        for (int j = -8; j <= 8; ++j) {
            const double s = (nc + j) / t;
            if (s > lo && s < hi) pts[n++] = s;
        }
    std::sort(pts, pts + n);
    auto f = [&](double s) {
        const double x = t * s - nc;
        return glq::scaleDensity(sd, s) * (upper ? normalSf(x) : normalCdf(x));
    };
    double sum = 0.0;
    for (int i = 1; i < n; ++i)
        if (pts[i] > pts[i - 1]) sum += glq::integrate(pts[i - 1], pts[i], 1, f);
    return std::min(1.0, std::max(0.0, sum));
}

bool okDf(double df) { return df > 0 && std::isfinite(df); }
bool okP(double p) { return p > 0 && p < 1; }
bool okAlpha(double a) { return a > 0 && a < 1; }
bool okTail(Tail t) { return t == Tail::TWO || t == Tail::LESS || t == Tail::GREATER; }

// The sign the effect must have for power to grow with n: +1, −1, or 0 (any
// but none: two-sided).
int wantedSign(Tail t) { return t == Tail::GREATER ? 1 : t == Tail::LESS ? -1 : 0; }

// The effect of a spec: δ, p − p0 or p1 − p2.
double effectOf(const PowerSpec& s) {
    switch (s.kind) {
        case PowerKind::T1: case PowerKind::T2: return s.delta;
        case PowerKind::PROP1: return s.pb - s.pa;
        default: return s.pa - s.pb;
    }
}

double minN(const PowerSpec& s) { return s.kind == PowerKind::T1 || s.kind == PowerKind::T2 ? 2.0 : 1.0; }

}  // namespace

double nctCdf(double t, double df, double nc) {
    if (std::isnan(t) || !okDf(df) || !std::isfinite(nc)) return NAN;
    if (t == INFINITY) return 1.0;
    if (t == -INFINITY) return 0.0;
    if (df >= DF_INFINITE) return normalCdf(t - nc);
    if (t == 0) return normalCdf(-nc);
    return nctSide(t, df, nc, false);
}

double nctSf(double t, double df, double nc) {
    if (std::isnan(t) || !okDf(df) || !std::isfinite(nc)) return NAN;
    if (t == INFINITY) return 0.0;
    if (t == -INFINITY) return 1.0;
    if (df >= DF_INFINITE) return normalSf(t - nc);
    if (t == 0) return normalSf(-nc);
    return nctSide(t, df, nc, true);
}

PowerResult power(const PowerSpec& s) {
    PowerResult r;
    if (!okAlpha(s.alpha) || !okTail(s.tail)) return r;
    const double nmin = minN(s);
    if (!(s.n >= nmin) || !std::isfinite(s.n)) return r;
    const double n = s.n;
    const double a = s.tail == Tail::TWO ? s.alpha / 2 : s.alpha;
    switch (s.kind) {
        case PowerKind::T1: case PowerKind::T2: {
            if (!(s.sigma > 0) || !std::isfinite(s.delta)) return r;
            const double d = s.delta / s.sigma;
            r.df = s.kind == PowerKind::T1 ? n - 1 : 2 * n - 2;
            r.nc = s.kind == PowerKind::T1 ? d * std::sqrt(n) : d * std::sqrt(n / 2);
            r.crit = tIsf(a, r.df);
            switch (s.tail) {
                case Tail::GREATER: r.power = nctSf(r.crit, r.df, r.nc); break;
                case Tail::LESS: r.power = nctCdf(-r.crit, r.df, r.nc); break;
                default: r.power = nctSf(r.crit, r.df, r.nc) + nctCdf(-r.crit, r.df, r.nc); break;
            }
            break;
        }
        default: {
            if (!okP(s.pa) || !okP(s.pb)) return r;
            double diff, s0, s1;
            if (s.kind == PowerKind::PROP1) {
                diff = s.pb - s.pa;
                s0 = std::sqrt(s.pa * (1 - s.pa) / n);
                s1 = std::sqrt(s.pb * (1 - s.pb) / n);
            } else {
                diff = s.pa - s.pb;
                const double bar = (s.pa + s.pb) / 2;
                s0 = std::sqrt(2 * bar * (1 - bar) / n);
                s1 = std::sqrt((s.pa * (1 - s.pa) + s.pb * (1 - s.pb)) / n);
            }
            r.crit = normalIsf(a);
            const double up = normalSf((r.crit * s0 - diff) / s1), down = normalCdf((-r.crit * s0 - diff) / s1);
            r.power = s.tail == Tail::GREATER ? up : s.tail == Tail::LESS ? down : up + down;
            break;
        }
    }
    r.power = std::min(1.0, std::max(0.0, r.power));
    r.ok = std::isfinite(r.power);
    return r;
}

double solveN(const PowerSpec& spec, double target) {
    if (!(target > 0 && target < 1)) return NAN;
    PowerSpec s = spec;
    const double nmin = minN(s);
    const double e = effectOf(s);
    const int want = wantedSign(s.tail);
    if (!std::isfinite(e) || e == 0 || (want != 0 && (e > 0 ? 1 : -1) != want)) return NAN;
    auto ok = [&](double n) {
        s.n = n;
        const PowerResult r = power(s);
        return r.ok && r.power >= target;
    };
    s.n = nmin;
    if (!power(s).ok) return NAN;
    if (ok(nmin)) return nmin;
    // A first guess from the normal approximation, then gallop and bisect.
    const double za = normalIsf(s.tail == Tail::TWO ? s.alpha / 2 : s.alpha), zb = normalQuantile(target);
    double guess;
    switch (s.kind) {
        case PowerKind::T1: guess = std::pow((za + zb) * s.sigma / e, 2); break;
        case PowerKind::T2: guess = 2 * std::pow((za + zb) * s.sigma / e, 2); break;
        case PowerKind::PROP1:
            guess = std::pow((za * std::sqrt(s.pa * (1 - s.pa)) + zb * std::sqrt(s.pb * (1 - s.pb))) / e, 2);
            break;
        default: {
            const double bar = (s.pa + s.pb) / 2;
            guess = std::pow((za * std::sqrt(2 * bar * (1 - bar)) +
                              zb * std::sqrt(s.pa * (1 - s.pa) + s.pb * (1 - s.pb))) / e, 2);
            break;
        }
    }
    if (!std::isfinite(guess)) guess = nmin + 1;
    double lo = nmin, hi = std::min(N_MAX, std::max(nmin + 1, std::ceil(guess)));
    if (!ok(hi)) {
        double step = 1;
        while (true) {
            lo = hi;
            if (hi >= N_MAX) return NAN;
            hi = std::min(N_MAX, lo + step);
            step *= 2;
            if (ok(hi)) break;
        }
    } else {
        double step = 1;
        while (true) {
            const double t = hi - step;
            if (t <= lo) break;
            if (ok(t)) { hi = t; step *= 2; }
            else { lo = t; break; }
        }
    }
    while (hi - lo > 1) {
        const double mid = std::floor((lo + hi) / 2);
        if (ok(mid)) hi = mid;
        else lo = mid;
    }
    return hi;
}

double solveEffect(const PowerSpec& spec, double target) {
    if (!okAlpha(spec.alpha) || !(target > spec.alpha && target < 1)) return NAN;
    PowerSpec s = spec;
    const bool t = s.kind == PowerKind::T1 || s.kind == PowerKind::T2;
    const int sign = s.tail == Tail::LESS ? -1 : 1;
    // x: |δ| (t) or the proportion being solved. At x = lo there is no
    // effect (power = α < target); hi reaches the target.
    double lo, hi;
    if (t) {
        if (!(s.sigma > 0)) return NAN;
        lo = 0;
        hi = s.sigma;
    } else {
        if (!okP(s.pa)) return NAN;
        const bool down = s.kind == PowerKind::PROP1 ? s.tail == Tail::LESS
                                                     : s.tail == Tail::GREATER || (s.tail == Tail::TWO && s.pa > 0.5);
        lo = s.pa;
        hi = down ? 1e-12 : 1 - 1e-12;
    }
    auto f = [&](double x) {
        if (t) s.delta = sign * x;
        else s.pb = x;
        const PowerResult r = power(s);
        return r.ok ? r.power - target : NAN;
    };
    double flo = f(lo), fhi = f(hi);
    if (!(flo < 0)) return NAN;
    if (t) {
        for (int guard = 0; !(fhi >= 0) && guard < 60; ++guard) {
            lo = hi;
            flo = fhi;
            hi *= 2;
            fhi = f(hi);
        }
    }
    if (!(fhi >= 0) || !(flo < 0)) return NAN;
    // Illinois regula falsi: f(lo) < 0 ≤ f(hi) (lo, hi in either order).
    int side = 0;
    double x = hi;
    for (int it = 0; it < 100; ++it) {
        x = (lo * fhi - hi * flo) / (fhi - flo);
        if (!(x > std::min(lo, hi) && x < std::max(lo, hi))) x = 0.5 * (lo + hi);
        const double fx = f(x);
        if (!std::isfinite(fx)) return NAN;
        if (fx >= 0) {
            hi = x; fhi = fx;
            if (side == 1) flo *= 0.5;
            side = 1;
        } else {
            lo = x; flo = fx;
            if (side == -1) fhi *= 0.5;
            side = -1;
        }
        if (std::fabs(fx) < 1e-13 || std::fabs(hi - lo) <= 1e-13 * std::max(1.0, std::fabs(x))) break;
    }
    return t ? sign * x : x;
}

}  // namespace numos::stats
