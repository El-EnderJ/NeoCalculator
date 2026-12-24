// SPDX-License-Identifier: GPL-3.0-or-later
#include "StatsDistributions.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace numos::stats {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSqrt2 = 1.41421356237309504880;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kEps = 1e-16;
constexpr double kTiny = 1e-300;
constexpr int kMaxIter = 20000;

bool badP(double p) { return !(p >= 0.0 && p <= 1.0); }
bool badDf(double df) { return !(df > 0.0) || !std::isfinite(df); }

constexpr double kLnSqrt2Pi = 0.91893853320467274178;   // ln √(2π)

// e − ln(1 + e), accurate for small e (e ≥ −1).
double rlog1(double e) {
    if (std::fabs(e) > 0.6) return e - std::log1p(e);
    const double t = e / (2.0 + e), t2 = t * t;   // ln(1 + e) = 2 atanh t
    double tk = t * t2, sum = 0.0;
    for (int k = 3; k < 200; k += 2) {
        const double term = tk / k;
        sum += term;
        if (std::fabs(term) <= 1e-18 * std::fabs(sum)) break;
        tk *= t2;
    }
    return e * t - 2.0 * sum;
}

// x^a e^(−x) / Γ(a).
double gammaFront(double a, double x) {
    if (a >= 10.0) return a * std::exp(-stirlingDelta(a) - bd0(a, x)) / std::sqrt(2.0 * kPi * a);
    return std::exp(a * std::log(x) - x - std::lgamma(a));
}

// P(a, x) by its series (x < a + 1).
double gammaSeries(double a, double x) {
    double sum = 1.0 / a, term = sum, ap = a;
    for (int n = 0; n < kMaxIter; ++n) {
        ap += 1.0;
        term *= x / ap;
        sum += term;
        if (std::fabs(term) < std::fabs(sum) * kEps) break;
    }
    return sum * gammaFront(a, x);
}

// Q(a, x) by its continued fraction (x ≥ a + 1), modified Lentz.
double gammaFraction(double a, double x) {
    double b = x + 1.0 - a, c = 1.0 / kTiny, d = 1.0 / b, h = d;
    for (int i = 1; i < kMaxIter; ++i) {
        const double an = -i * (i - a);
        b += 2.0;
        d = an * d + b;
        if (std::fabs(d) < kTiny) d = kTiny;
        c = b + an / c;
        if (std::fabs(c) < kTiny) c = kTiny;
        d = 1.0 / d;
        const double del = d * c;
        h *= del;
        if (std::fabs(del - 1.0) < kEps) break;
    }
    return gammaFront(a, x) * h;
}

// Continued fraction for I_x(a, b), for x < (a + 1) / (a + b + 2), in the form of
// Didonato and Morris (TOMS 708, bfrac): I_x(a, b) = x^a y^b / B(a, b) · result.
// It only uses λ = a − (a + b) x, formed from whichever of x, y keeps its digits.
// The textbook form needs 1 − (a + b) x / (a + 1), which loses 7 digits when a is
// 1e9 and b is 3 (a negative binomial with a tiny p).
double betaFraction(double a, double b, double x, double y) {
    const double lambda = a > b ? (a + b) * y - b : a - (a + b) * x;
    const double c = 1.0 + lambda, c0 = b / a, c1 = 1.0 + 1.0 / a, yp1 = y + 1.0;
    double p = 1.0, s = a + 1.0, an = 0.0, bn = 1.0, anp1 = 1.0, bnp1 = c / c1, r = c1 / c;
    for (int n = 1; n < kMaxIter; ++n) {
        double t = n / a;
        const double w = n * (b - n) * x;
        double e = a / s;
        const double alpha = p * (p + c0) * e * e * (w * x);
        e = (1.0 + t) / (c1 + t + t);
        const double beta = n + w / s + e * (c + n * yp1);
        p = 1.0 + t;
        s += 2.0;
        t = alpha * an + beta * anp1;
        an = anp1;
        anp1 = t;
        t = alpha * bn + beta * bnp1;
        bn = bnp1;
        bnp1 = t;
        const double r0 = r;
        r = anp1 / bnp1;
        if (std::fabs(r - r0) <= 5e-16 * std::fabs(r)) break;
        an /= bnp1;
        bn /= bnp1;
        anp1 = r;
        bnp1 = 1.0;
    }
    return r;
}

// x^a y^b / B(a, b) with y = 1 − x. The logarithm of whichever of x, y is near
// 1 comes from log1p of the other, so a·ln x keeps its digits for a = 5e4. Both
// parameters large: the TOMS 708 (brcomp) form, exp(−(a·rlog1(e₁) + b·rlog1(e₂)))
// around the mode, with only Stirling corrections left over.
double powBeta(double a, double b, double x, double y) {
    if (x <= 0 || y <= 0) return 0.0;
    if (std::min(a, b) >= 10.0) {
        const double s = a + b;
        const double lambda = a > b ? s * y - b : a - s * x;
        // e₁ = x/x₀ − 1, e₂ = y/y₀ − 1. Far from the mode 1 + e is tiny or huge, and
        // λ has lost its relative digits: take the logarithm of x/x₀ itself there.
        const double e1 = -lambda / a, e2 = lambda / b;
        const double u = std::fabs(e1) > 0.6 ? e1 - std::log(x * s / a) : rlog1(e1);
        const double v = std::fabs(e2) > 0.6 ? e2 - std::log(y * s / b) : rlog1(e2);
        const double corr = stirlingDelta(a) + stirlingDelta(b) - stirlingDelta(s);
        return std::sqrt(a * b / (2.0 * kPi * s)) * std::exp(-(a * u + b * v) - corr);
    }
    const double lx = x <= 0.5 ? std::log(x) : std::log1p(-y);
    const double ly = y <= 0.5 ? std::log(y) : std::log1p(-x);
    return std::exp(a * lx + b * ly - lnBeta(a, b));
}

// Both tails of I_x(a, b): the small one directly, the other as 1 − small.
void betaTails(double a, double b, double x, double y, double& lower, double& upper) {
    if (x <= 0) { lower = 0; upper = 1; return; }
    if (y <= 0) { lower = 1; upper = 0; return; }
    if (x < (a + 1.0) / (a + b + 2.0)) {
        lower = powBeta(a, b, x, y) * betaFraction(a, b, x, y);
        upper = 1.0 - lower;
    } else {
        upper = powBeta(b, a, y, x) * betaFraction(b, a, y, x);
        lower = 1.0 - upper;
    }
}

// Solve tail(x) = target for x > 0. `tail` is the upper tail (decreasing) or,
// with lower = true, the lower tail (increasing); `pdf` is its slope's size.
// Newton on u = ln x with ln(tail) as the function, kept inside a bracket, so
// roots from 1e-300 to 1e300 and tail areas down to 1e-300 converge in a few
// steps; a last Newton step in x restores the final digits.
template <class Tail, class Pdf>
double invertPositive(double target, double guess, bool lower, Tail tail, Pdf pdf) {
    if (!(target > 0)) return lower ? 0.0 : kInf;
    if (!(target < 1)) return lower ? kInf : 0.0;
    const double lt = std::log(target);
    const double sign = lower ? -1.0 : 1.0;
    // g > 0 left of the root, g < 0 right of it.
    auto g = [&](double x) { return sign * (std::log(std::max(tail(x), 1e-320)) - lt); };
    double x = guess > 0 && std::isfinite(guess) ? guess : 1.0;
    double a, b;   // a left of the root, b right of it
    const double g0 = g(x);
    if (g0 == 0) return x;
    if (g0 > 0) {
        a = x;
        b = x * 2.0;
        for (int k = 0; g(b) > 0; ++k) {
            if (k > 2100 || !std::isfinite(b * 2.0)) return kInf;
            a = b;
            b *= 2.0;
        }
    } else {
        b = x;
        a = x * 0.5;
        for (int k = 0; g(a) < 0; ++k) {
            if (k > 2100 || a == 0) return 0.0;
            b = a;
            a *= 0.5;
        }
    }
    double ua = std::log(a), ub = std::log(b);
    double u = (guess > a && guess < b) ? std::log(guess) : 0.5 * (ua + ub);
    for (int it = 0; it < 200; ++it) {
        const double xi = std::exp(u), gx = g(xi);
        if (gx == 0) return xi;
        if (gx > 0) ua = u; else ub = u;
        const double t = tail(xi), d = pdf(xi);
        // d g / d u = −x · pdf / tail for both tails (sign folded in).
        const double slope = -xi * d / t;
        double next = (t > 0 && d > 0 && std::isfinite(slope) && slope != 0) ? u - gx / slope : 0.5 * (ua + ub);
        if (!(next > ua && next < ub)) next = 0.5 * (ua + ub);
        const bool done = std::fabs(next - u) <= 1e-15 || ub - ua <= 1e-15;
        u = next;
        if (done) break;
    }
    double xr = std::exp(u);
    for (int k = 0; k < 2; ++k) {   // polish in x: tail(x) − target with slope ∓pdf
        const double t = tail(xr), d = pdf(xr);
        if (!(d > 0) || !std::isfinite(t)) break;
        const double step = (t - target) / (lower ? d : -d);
        const double next = xr - step;
        if (!(next > 0) || !std::isfinite(next) || std::fabs(step) > 1e-6 * xr) break;
        xr = next;
    }
    return xr;
}

}  // namespace

// Stirling's error δ(x) = lnΓ(x) − [(x − ½) ln x − x + ln √(2π)]. For large x
// the asymptotic series, which keeps the tiny correction exact; lgamma
// differences of size 1e5 would cost ~1e-11 relative in every density.
double stirlingDelta(double x) {
    if (x < 10.0) return std::lgamma(x) - ((x - 0.5) * std::log(x) - x + kLnSqrt2Pi);
    static const double c[] = {1.0 / 12, -1.0 / 360, 1.0 / 1260, -1.0 / 1680, 1.0 / 1188,
                               -691.0 / 360360, 1.0 / 156, -3617.0 / 122400};
    const double z = 1.0 / (x * x);
    double sum = c[7];
    for (int k = 6; k >= 0; --k) sum = sum * z + c[k];
    return sum / x;
}

// x ln(x / m) + m − x without cancellation when x ≈ m (Loader 2000).
double bd0(double x, double m) {
    if (!(m > 0)) return kInf;
    if (std::fabs(x - m) < 0.1 * (x + m)) {
        const double v = (x - m) / (x + m), v2 = v * v;
        double s = (x - m) * v, ej = 2.0 * x * v;
        for (int j = 1; j < 1000; ++j) {
            ej *= v2;
            const double s1 = s + ej / (2 * j + 1);
            if (s1 == s) return s1;
            s = s1;
        }
        return s;
    }
    return x * std::log(x / m) + m - x;
}

double lnBeta(double a, double b) {
    const double p = std::min(a, b), q = std::max(a, b), s = p + q;
    if (p >= 10.0) {   // both large: only Stirling corrections and well-scaled logs
        const double corr = stirlingDelta(p) + stirlingDelta(q) - stirlingDelta(s);
        return -0.5 * std::log(q) + kLnSqrt2Pi + corr + (p - 0.5) * std::log(p / s) + q * std::log1p(-p / s);
    }
    if (q >= 10.0) {   // one large: lnΓ(q) − lnΓ(p + q) without the two huge terms
        const double corr = stirlingDelta(q) - stirlingDelta(s);
        return std::lgamma(p) + corr + p - p * std::log(s) + (q - 0.5) * std::log1p(-p / s);
    }
    return std::lgamma(p) + std::lgamma(q) - std::lgamma(s);
}

double gammaP(double a, double x) {
    if (!(a > 0) || std::isnan(x)) return kNaN;
    if (x <= 0) return 0.0;
    if (std::isinf(x)) return 1.0;
    return x < a + 1.0 ? gammaSeries(a, x) : 1.0 - gammaFraction(a, x);
}

double gammaQ(double a, double x) {
    if (!(a > 0) || std::isnan(x)) return kNaN;
    if (x <= 0) return 1.0;
    if (std::isinf(x)) return 0.0;
    return x < a + 1.0 ? 1.0 - gammaSeries(a, x) : gammaFraction(a, x);
}

double betaI(double a, double b, double x, double y) {
    if (!(a > 0) || !(b > 0) || std::isnan(x) || std::isnan(y)) return kNaN;
    double lo, up;
    betaTails(a, b, x, y, lo, up);
    return lo;
}

double betaIc(double a, double b, double x, double y) {
    if (!(a > 0) || !(b > 0) || std::isnan(x) || std::isnan(y)) return kNaN;
    double lo, up;
    betaTails(a, b, x, y, lo, up);
    return up;
}

// ── Normal ──────────────────────────────────────────────────────────────────
double normalPdf(double z) { return std::exp(-0.5 * z * z) / std::sqrt(2.0 * kPi); }
double normalCdf(double z) { return 0.5 * std::erfc(-z / kSqrt2); }
double normalSf(double z) { return 0.5 * std::erfc(z / kSqrt2); }

// Wichura, AS 241 (PPND16): about 1e-16 relative accuracy.
double normalQuantile(double p) {
    if (badP(p)) return kNaN;
    if (p == 0) return -kInf;
    if (p == 1) return kInf;
    const double q = p - 0.5;
    if (std::fabs(q) <= 0.425) {
        const double r = 0.180625 - q * q;
        return q * (((((((2509.0809287301226727 * r + 33430.575583588128105) * r + 67265.770927008700853) * r +
                        45921.953931549871457) * r + 13731.693765509461125) * r + 1971.5909503065514427) * r +
                     133.14166789178437745) * r + 3.387132872796366608) /
               (((((((5226.495278852545925 * r + 28729.085735721942674) * r + 39307.89580009271061) * r +
                    21213.794301586595867) * r + 5394.1960214247511077) * r + 687.1870074920579083) * r +
                 42.313330701600911252) * r + 1.0);
    }
    // Tails: AS 241 coefficients.
    double r = q < 0 ? p : 1.0 - p;
    r = std::sqrt(-std::log(r));
    double val;
    if (r <= 5.0) {
        r -= 1.6;
        val = (((((((7.7454501427834140764e-4 * r + 0.0227238449892691845833) * r + 0.24178072517745061177) * r +
                  1.27045825245236838258) * r + 3.64784832476320460504) * r + 5.7694972214606914055) * r +
                4.6303378461565452959) * r + 1.42343711074968357734) /
              (((((((1.05075007164441684324e-9 * r + 5.475938084995344946e-4) * r + 0.0151986665636164571966) * r +
                   0.14810397642748007459) * r + 0.68976733498510000455) * r + 1.6763848301838038494) * r +
                2.05319162663775882187) * r + 1.0);
    } else {
        r -= 5.0;
        val = (((((((2.01033439929228813265e-7 * r + 2.71155556874348757815e-5) * r + 0.0012426609473880784386) * r +
                  0.026532189526576123093) * r + 0.29656057182850489123) * r + 1.7848265399172913358) * r +
                5.4637849111641143699) * r + 6.6579046435011037772) /
              (((((((2.04426310338993978564e-15 * r + 1.4215117583164458887e-7) * r + 1.8463183175100546818e-5) * r +
                   7.868691311456132591e-4) * r + 0.0148753612908506148525) * r + 0.13692988092273580531) * r +
                0.59983220655588793769) * r + 1.0);
    }
    return q < 0 ? -val : val;
}

double normalIsf(double q) { return badP(q) ? kNaN : -normalQuantile(q); }

// ── Student's t ─────────────────────────────────────────────────────────────
// ln(1 + t²/df), without forming t² (it overflows from |t| ≈ 1.3e154).
static double log1pT2(double t, double df) {
    const double at = std::fabs(t);
    if (at > std::sqrt(df) * 1e8) return 2.0 * std::log(at) - std::log(df) + std::log1p(df / at / at);
    return std::log1p(at / df * at);
}

double tPdf(double t, double df) {
    if (badDf(df) || std::isnan(t)) return kNaN;
    if (std::isinf(t)) return 0.0;
    // 1 / (√df · B(df/2, ½)) · (1 + t²/df)^(−(df+1)/2)
    return std::exp(-0.5 * (df + 1) * log1pT2(t, df) - 0.5 * std::log(df) - lnBeta(0.5 * df, 0.5));
}

double tSf(double t, double df) {
    if (badDf(df) || std::isnan(t)) return kNaN;
    if (std::isinf(t)) return t > 0 ? 0.0 : 1.0;
    // Two-sided tail = I_x(df/2, 1/2) with x = df / (df + t²), y = t² / (df + t²),
    // both formed from a ratio below 1 so nothing overflows.
    const double at = std::fabs(t);
    // Far tail, x = df/t² below 1e-20: the continued fraction and y^½ are 1 to
    // double precision, so the tail is x^(df/2) / ((df/2) B(df/2, ½)), taken in
    // logs because df/t² itself underflows once |t| passes ~1e154 (df = 1:
    // quantiles out to 3e299 for p = 1e-300).
    const double lr = std::log(df) - 2.0 * std::log(at);
    if (lr < -46.0) {
        const double a = 0.5 * df;
        const double half = 0.5 * std::exp(a * lr - std::log(a) - lnBeta(a, 0.5));
        return t > 0 ? half : 1.0 - half;
    }
    double x, y;
    if (at * at > df) {
        const double r = df / at / at;   // df / t²
        x = r / (1.0 + r);
        y = 1.0 / (1.0 + r);
    } else {
        const double r = at / df * at;   // t² / df
        x = 1.0 / (1.0 + r);
        y = r / (1.0 + r);
    }
    const double two = betaI(0.5 * df, 0.5, x, y);
    return t > 0 ? 0.5 * two : 1.0 - 0.5 * two;
}

double tCdf(double t, double df) { return std::isnan(t) ? kNaN : tSf(-t, df); }

double tIsf(double q, double df) {
    if (badP(q) || badDf(df)) return kNaN;
    if (q > 0.5) return -tIsf(1.0 - q, df);
    if (q == 0.5) return 0.0;
    const double guess = std::fabs(normalIsf(q));
    return invertPositive(q, guess > 0 ? guess : 1.0, false, [&](double x) { return tSf(x, df); },
                  [&](double x) { return tPdf(x, df); });
}

double tQuantile(double p, double df) {
    if (badP(p) || badDf(df)) return kNaN;
    return p < 0.5 ? -tIsf(p, df) : tIsf(1.0 - p, df);
}

// ── Chi-square ──────────────────────────────────────────────────────────────
double chi2Pdf(double x, double df) {
    if (badDf(df) || std::isnan(x)) return kNaN;
    if (x < 0) return 0.0;
    const double k = 0.5 * df;
    if (x == 0) return df < 2 ? kInf : df == 2 ? 0.5 : 0.0;
    return gammaFront(k, 0.5 * x) / x;   // (x/2)^(k−1) e^(−x/2) / (2 Γ(k))
}

double chi2Cdf(double x, double df) { return badDf(df) ? kNaN : gammaP(0.5 * df, 0.5 * std::max(x, 0.0)); }
double chi2Sf(double x, double df) { return badDf(df) ? kNaN : gammaQ(0.5 * df, 0.5 * std::max(x, 0.0)); }

namespace {
double chi2Guess(double p, double df) {   // Wilson–Hilferty
    const double z = normalQuantile(p), h = 2.0 / (9.0 * df);
    const double g = df * std::pow(std::max(1.0 - h + z * std::sqrt(h), 0.01), 3.0);
    return g > 0 && std::isfinite(g) ? g : df;
}
}  // namespace

double chi2Quantile(double p, double df) {
    if (badP(p) || badDf(df)) return kNaN;
    if (p > 0.5) return chi2Isf(1.0 - p, df);
    return invertPositive(p, chi2Guess(p, df), true, [&](double x) { return chi2Cdf(x, df); },
                  [&](double x) { return chi2Pdf(x, df); });
}

double chi2Isf(double q, double df) {
    if (badP(q) || badDf(df)) return kNaN;
    if (q > 0.5) return chi2Quantile(1.0 - q, df);
    return invertPositive(q, chi2Guess(1.0 - q, df), false, [&](double x) { return chi2Sf(x, df); },
                  [&](double x) { return chi2Pdf(x, df); });
}

// ── F ───────────────────────────────────────────────────────────────────────
// u = d1·x / (d1·x + d2) and v = 1 − u, without overflow for a huge x.
static void fSplit(double x, double d1, double d2, double& u, double& v) {
    if (x > d2 / d1) { const double w = d2 / d1 / x; v = w / (1.0 + w); u = 1.0 / (1.0 + w); }
    else { const double w = d1 / d2 * x; u = w / (1.0 + w); v = 1.0 / (1.0 + w); }
}

double fPdf(double x, double d1, double d2) {
    if (badDf(d1) || badDf(d2) || std::isnan(x)) return kNaN;
    if (x < 0) return 0.0;
    if (x == 0) return d1 < 2 ? kInf : d1 == 2 ? 1.0 : 0.0;
    if (std::isinf(x)) return 0.0;
    double u, v;
    fSplit(x, d1, d2, u, v);
    return powBeta(0.5 * d1, 0.5 * d2, u, v) / x;
}

double fCdf(double x, double d1, double d2) {
    if (badDf(d1) || badDf(d2) || std::isnan(x)) return kNaN;
    if (x <= 0) return 0.0;
    if (std::isinf(x)) return 1.0;
    double u, v;
    fSplit(x, d1, d2, u, v);
    return betaI(0.5 * d1, 0.5 * d2, u, v);
}

double fSf(double x, double d1, double d2) {
    if (badDf(d1) || badDf(d2) || std::isnan(x)) return kNaN;
    if (x <= 0) return 1.0;
    if (std::isinf(x)) return 0.0;
    double u, v;
    fSplit(x, d1, d2, u, v);
    return betaIc(0.5 * d1, 0.5 * d2, u, v);
}

double fQuantile(double p, double d1, double d2) {
    if (badP(p) || badDf(d1) || badDf(d2)) return kNaN;
    if (p > 0.5) return fIsf(1.0 - p, d1, d2);
    return invertPositive(p, 1.0, true, [&](double x) { return fCdf(x, d1, d2); },
                  [&](double x) { return fPdf(x, d1, d2); });
}

double fIsf(double q, double d1, double d2) {
    if (badP(q) || badDf(d1) || badDf(d2)) return kNaN;
    if (q > 0.5) return fQuantile(1.0 - q, d1, d2);
    return invertPositive(q, 1.0, false, [&](double x) { return fSf(x, d1, d2); },
                  [&](double x) { return fPdf(x, d1, d2); });
}

// ── Beta ────────────────────────────────────────────────────────────────────
double betaPdf(double x, double a, double b) {
    if (badDf(a) || badDf(b) || std::isnan(x)) return kNaN;
    if (x < 0 || x > 1) return 0.0;
    if (x == 0) return a < 1 ? kInf : a == 1 ? b : 0.0;
    if (x == 1) return b < 1 ? kInf : b == 1 ? a : 0.0;
    return powBeta(a, b, x, 1.0 - x) / x / (1.0 - x);
}

double betaCdf(double x, double a, double b) { return badDf(a) || badDf(b) || std::isnan(x) ? kNaN : x <= 0 ? 0.0 : x >= 1 ? 1.0 : betaI(a, b, x, 1.0 - x); }
double betaSf(double x, double a, double b) { return badDf(a) || badDf(b) || std::isnan(x) ? kNaN : x <= 0 ? 1.0 : x >= 1 ? 0.0 : betaIc(a, b, x, 1.0 - x); }

// X = aF / (aF + b) with F the quantile of F(2a, 2b).
static double betaFromF(double f, double a, double b) {
    if (std::isnan(f)) return kNaN;
    if (std::isinf(f)) return 1.0;
    double u, v;
    fSplit(f, 2.0 * a, 2.0 * b, u, v);
    return u;
}
double betaQuantile(double p, double a, double b) { return betaFromF(fQuantile(p, 2.0 * a, 2.0 * b), a, b); }
double betaIsf(double q, double a, double b) { return betaFromF(fIsf(q, 2.0 * a, 2.0 * b), a, b); }

}  // namespace numos::stats
