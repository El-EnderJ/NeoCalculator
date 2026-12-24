// SPDX-License-Identifier: GPL-3.0-or-later
#include "StatsProbability.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "StatsDistributions.h"
#include "StatsQuadrature.h"

namespace numos::stats {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kLn2Pi = 1.83787706640934548356;   // ln 2π
// Two probabilities this close (relative) count as equal in a discrete
// inverse: P(X ≤ 1) for B(2, ½) must satisfy "≥ 0.75" despite rounding.
constexpr double kTie = 4e-14;

bool whole(double x) { return x == std::floor(x); }

// ── Discrete laws ───────────────────────────────────────────────────────────
// ln P(X = k) for B(n, p), q = 1 − p given separately (Loader's saddle point:
// no factorials, nothing to overflow).
double lnBinomial(double k, double n, double p, double q) {
    if (k < 0 || k > n) return -kInf;
    if (p <= 0) return k == 0 ? 0.0 : -kInf;
    if (q <= 0) return k == n ? 0.0 : -kInf;
    if (k == 0) return p < 0.5 ? n * std::log1p(-p) : n * std::log(q);
    if (k == n) return q < 0.5 ? n * std::log1p(-q) : n * std::log(p);
    const double lc = stirlingDelta(n) - stirlingDelta(k) - stirlingDelta(n - k) - bd0(k, n * p) - bd0(n - k, n * q);
    return lc - 0.5 * (kLn2Pi + std::log(k) + std::log1p(-k / n));
}

double poissonMass(double k, double lambda) {
    if (k < 0) return 0.0;
    if (k == 0) return std::exp(-lambda);
    return std::exp(-stirlingDelta(k) - bd0(k, lambda) - 0.5 * (kLn2Pi + std::log(k)));
}

struct Hyper {
    double N, K, n, lo, hi;
    explicit Hyper(const double* par)
        : N(par[0]), K(par[1]), n(par[2]), lo(std::max(0.0, par[2] + par[1] - par[0])), hi(std::min(par[2], par[1])) {}
    double mass(double k) const {
        if (k < lo || k > hi) return 0.0;
        if (lo == hi) return 1.0;
        const double p = n / N, q = (N - n) / N;
        return std::exp(lnBinomial(k, K, p, q) + lnBinomial(n - k, N - K, p, q) - lnBinomial(n, N, p, q));
    }
    double ratioUp(double k) const { return (K - k) * (n - k) / ((k + 1) * (N - K - n + k + 1)); }   // mass(k+1)/mass(k)
    // The sum of the masses from k away from the mean: terms only fall there.
    double sumDown(double k) const {
        double term = mass(k), sum = term;
        for (double j = k; j > lo && term > sum * 1e-18; --j) { term /= ratioUp(j - 1); sum += term; }
        return sum;
    }
    double sumUp(double k) const {
        double term = mass(k), sum = term;
        for (double j = k; j < hi && term > sum * 1e-18; ++j) { term *= ratioUp(j); sum += term; }
        return sum;
    }
    double mean() const { return n * (K / N); }
    double lower(double k) const {
        if (k < lo) return 0.0;
        if (k >= hi) return 1.0;
        return k <= mean() ? sumDown(k) : 1.0 - sumUp(k + 1);
    }
    double upper(double k) const {
        if (k > hi) return 0.0;
        if (k <= lo) return 1.0;
        return k >= mean() ? sumUp(k) : 1.0 - sumDown(k - 1);
    }
};

// P(X ≤ k) and P(X ≥ k) for B(n, p): I_q(n − k, k + 1) and I_p(k, n − k + 1).
double binomialLower(double k, double n, double p) {
    if (k < 0) return 0.0;
    if (k >= n) return 1.0;
    return betaI(n - k, k + 1, 1.0 - p, p);
}
double binomialUpper(double k, double n, double p) {
    if (k <= 0) return 1.0;
    if (k > n) return 0.0;
    return betaI(k, n - k + 1, p, 1.0 - p);
}

// mass(k + 1) / mass(k), for summing a short run of masses.
double massRatio(const ProbModel& m, double k) {
    const double* a = m.par;
    switch (m.kind) {
        case ProbKind::BINOMIAL: return (a[0] - k) / (k + 1) * (a[1] / (1.0 - a[1]));
        case ProbKind::HYPERGEOMETRIC: return Hyper(a).ratioUp(k);
        case ProbKind::POISSON: return a[0] / (k + 1);
        case ProbKind::NEGBINOMIAL: return k / (k + 1 - a[0]) * (1.0 - a[1]);
        default: return 1.0 - a[0];
    }
}

// Σ mass over first..last (inside the support), added up from its largest term.
double sumMass(const ProbModel& m, double first, double last, double mode) {
    const double top = std::min(std::max(first, mode), last);
    const double peak = probMass(m, top);
    double sum = peak, term = peak;
    for (double k = top; k < last && term > sum * 1e-18; ++k) { term *= massRatio(m, k); sum += term; }
    term = peak;
    for (double k = top; k > first && term > sum * 1e-18; --k) { term /= massRatio(m, k - 1); sum += term; }
    return sum;
}

double clamp01(double p) { return p < 0 ? 0.0 : p > 1 ? 1.0 : p; }

// The smallest k whose lower tail reaches p; q = 1 − p, given separately so a
// tiny upper tail keeps its digits. Newton steps on the smaller tail inside a
// whole-number bracket.
double discreteInverse(const ProbModel& m, double p, double q) {
    double lo, hi;
    probSupport(m, lo, hi);
    if (p <= 0) return lo;
    if (q <= 0) return hi;
    const bool left = p <= 0.5;
    // tail(k) and whether k is enough.
    auto tail = [&](double k) { return left ? probLower(m, k) : probUpper(m, k + 1); };
    auto enough = [&](double t) { return left ? t >= p * (1 - kTie) : t <= q * (1 + kTie); };
    const ProbMoments mo = probMoments(m);
    double below = lo - 1, above = hi;   // below: not enough; above: enough (or +infinity)
    // Cornish–Fisher start (skewness of the binomial-like laws from sd and mean).
    const double z = left ? normalQuantile(p) : normalIsf(q);
    double skew = 0;
    switch (m.kind) {
        case ProbKind::BINOMIAL: skew = (1 - 2 * m.par[1]) / std::max(mo.sd, 1e-9); break;
        case ProbKind::POISSON: skew = 1 / mo.sd; break;
        case ProbKind::GEOMETRIC: skew = 2; break;
        case ProbKind::NEGBINOMIAL: skew = (2 - m.par[1]) / std::sqrt(std::max(m.par[0] * (1 - m.par[1]), 1e-18)); break;
        default: break;
    }
    double k = std::floor(mo.mean + mo.sd * (z + skew * (z * z - 1) / 6) + 0.5);
    if (!std::isfinite(k)) k = lo;
    for (int it = 0; it < 400 && above - below > 1; ++it) {
        if (!(k > below)) k = below + 1;
        if (!(k < above)) k = above - 1;
        const double t = tail(k);
        const bool e = enough(t);
        if (e) above = k; else below = k;
        if (above - below <= 1) break;
        // d ln(tail)/dk = ±mass/tail; the step in ln(tail) reaches far tails fast.
        const double d = probMass(m, left ? k : k + 1);
        double next = kNaN;
        if (t > 0 && d > 0) {
            const double step = left ? std::log(p / t) * t / d : std::log(t / q) * t / d;
            next = k + (step > 0 ? std::ceil(step - 1e-9) : std::floor(step + 1e-9));
            if (next == k) next = e ? k - 1 : k + 1;
        }
        if (std::isfinite(next) && next > below && next < above && it < 60) k = next;
        else if (std::isfinite(next) && it < 60) k = next <= below ? below + 1 : above - 1;
        else if (std::isfinite(above)) k = std::floor(0.5 * (below + above));
        else k = below + std::max(1.0, 2 * (std::max(below, mo.mean) - lo + 1));
    }
    return above;
}

double continuousLeft(const ProbModel& m, double p) {
    const double* a = m.par;
    switch (m.kind) {
        case ProbKind::UNIFORM: return p >= 1 ? a[1] : a[0] + p * (a[1] - a[0]);
        case ProbKind::EXPONENTIAL: return -std::log1p(-p) / a[0];
        case ProbKind::NORMAL: return a[0] + a[1] * normalQuantile(p);
        case ProbKind::STUDENT: return tQuantile(p, a[0]);
        case ProbKind::CHI2: return chi2Quantile(p, a[0]);
        case ProbKind::GAMMA: return 0.5 * chi2Quantile(p, 2 * a[0]) / a[1];
        case ProbKind::BETA: return betaQuantile(p, a[0], a[1]);
        case ProbKind::WEIBULL: return a[1] * std::pow(-std::log1p(-p), 1 / a[0]);
        case ProbKind::LOGNORMAL: return std::exp(a[0] + a[1] * normalQuantile(p));
        default: return fQuantile(p, a[0], a[1]);
    }
}
double continuousRight(const ProbModel& m, double q) {
    const double* a = m.par;
    switch (m.kind) {
        case ProbKind::UNIFORM: return q >= 1 ? a[0] : a[1] - q * (a[1] - a[0]);
        case ProbKind::EXPONENTIAL: return -std::log(q) / a[0];
        case ProbKind::NORMAL: return a[0] + a[1] * normalIsf(q);
        case ProbKind::STUDENT: return tIsf(q, a[0]);
        case ProbKind::CHI2: return chi2Isf(q, a[0]);
        case ProbKind::GAMMA: return 0.5 * chi2Isf(q, 2 * a[0]) / a[1];
        case ProbKind::BETA: return betaIsf(q, a[0], a[1]);
        case ProbKind::WEIBULL: return a[1] * std::pow(-std::log(q), 1 / a[0]);
        case ProbKind::LOGNORMAL: return std::exp(a[0] + a[1] * normalIsf(q));
        default: return fIsf(q, a[0], a[1]);
    }
}

// (x/η)^β of the Weibull.
double weibullPower(const double* a, double x) { return std::pow(x / a[1], a[0]); }

// ln Γ(1 + 2e) − 2 ln Γ(1 + e), whose two parts nearly cancel for a small e:
// the series Σ (−1)ⁿ ζ(n)/n (2ⁿ − 2) eⁿ there.
double gammaSpread(double e) {
    if (e > 0.05) return std::lgamma(1 + 2 * e) - 2 * std::lgamma(1 + e);
    constexpr double ZETA[] = {1.6449340668482264, 1.2020569031595943, 1.0823232337111382, 1.0369277551433699, 1.0173430619844491,
                               1.0083492773819228, 1.0040773561979443, 1.0020083928260822, 1.0009945751278181, 1.0004941886041195,
                               1.0002460865533080, 1.0001227133475785, 1.0000612481350587, 1.0000305882363070, 1.0000152822594086};
    double sum = 0, power = e, two = 2;
    for (int n = 2; n < 17; ++n) {
        power *= e;
        two *= 2;
        sum += (n % 2 ? -1 : 1) * ZETA[n - 2] / n * (two - 2) * power;
    }
    return sum;
}

double tidy(double x) { return x == 0 ? 0.0 : x; }   // −0 → 0

}  // namespace

int probParams(ProbKind k) {
    switch (k) {
        case ProbKind::HYPERGEOMETRIC: return 3;
        case ProbKind::BINOMIAL: case ProbKind::NEGBINOMIAL: case ProbKind::UNIFORM: case ProbKind::NORMAL:
        case ProbKind::FISHER: case ProbKind::GAMMA: case ProbKind::BETA: case ProbKind::WEIBULL: case ProbKind::LOGNORMAL: return 2;
        default: return 1;
    }
}

// ── Parameters ──────────────────────────────────────────────────────────────

ProbCheck checkModel(const ProbModel& m) {
    const double* a = m.par;
    const int count = probParams(m.kind);
    for (int i = 0; i < count; ++i)
        if (std::isnan(a[i])) return {ProbError::MISSING, i};
    auto wholeIn = [&](int i, double lo, double hi) -> ProbCheck {
        if (a[i] < lo || a[i] > hi) return {ProbError::RANGE, i, lo, hi};
        if (!whole(a[i])) return {ProbError::NOT_WHOLE, i};
        return {};
    };
    auto probability = [&](int i, bool zeroOk) -> ProbCheck {
        if (a[i] < 0 || a[i] > 1) return {ProbError::RANGE, i, 0, 1};
        if (!zeroOk && a[i] == 0) return {ProbError::ZERO_P, i};
        if (!zeroOk && a[i] < PROB_MIN_P) return {ProbError::RANGE, i, PROB_MIN_P, 1};
        return {};
    };
    auto positive = [&](int i, double hi) -> ProbCheck {
        if (a[i] <= 0) return {ProbError::NOT_POSITIVE, i};
        if (a[i] > hi || a[i] < 1 / PROB_MAX_ABS) return {ProbError::TOO_LARGE, i, 0, hi};
        return {};
    };
    auto degrees = [&](int i) -> ProbCheck {
        if (a[i] < 1 || a[i] > PROB_MAX_DF) return {ProbError::RANGE, i, 1, PROB_MAX_DF};
        return {};
    };
    auto within = [&](int i, double lo, double hi) -> ProbCheck {
        if (a[i] < lo || a[i] > hi) return {ProbError::RANGE, i, lo, hi};
        return {};
    };
    ProbCheck c;
    switch (m.kind) {
        case ProbKind::BINOMIAL:
            c = wholeIn(0, 1, PROB_MAX_N);
            return c.ok() ? probability(1, true) : c;
        case ProbKind::GEOMETRIC: return probability(0, false);
        case ProbKind::HYPERGEOMETRIC:
            if (!(c = wholeIn(0, 1, PROB_MAX_N)).ok()) return c;
            for (int i : {1, 2}) {
                if (a[i] > a[0]) return {i == 1 ? ProbError::K_ABOVE_N : ProbError::DRAW_ABOVE_N, i};
                if (!(c = wholeIn(i, 0, a[0])).ok()) return c;
            }
            return c;
        case ProbKind::POISSON:
            c = positive(0, PROB_MAX_LAMBDA);
            return c;
        case ProbKind::NEGBINOMIAL:
            c = wholeIn(0, 1, PROB_MAX_R);
            return c.ok() ? probability(1, false) : c;
        case ProbKind::UNIFORM:
            for (int i : {0, 1})
                if (std::fabs(a[i]) > PROB_MAX_ABS) return {ProbError::TOO_LARGE, i, 0, PROB_MAX_ABS};
            if (!(a[0] < a[1])) return {ProbError::ORDER, 1};
            if (a[1] - a[0] < PROB_MIN_SPREAD * std::max(std::fabs(a[0]), std::fabs(a[1])) ||
                a[1] - a[0] < 1 / PROB_MAX_ABS)
                return {ProbError::TOO_NARROW, 1};
            return {};
        case ProbKind::EXPONENTIAL: return positive(0, PROB_MAX_ABS);
        case ProbKind::NORMAL:
            if (std::fabs(a[0]) > PROB_MAX_ABS) return {ProbError::TOO_LARGE, 0, 0, PROB_MAX_ABS};
            if (!(c = positive(1, PROB_MAX_ABS)).ok()) return c;
            if (a[1] < PROB_MIN_SPREAD * std::fabs(a[0])) return {ProbError::TOO_NARROW, 1};
            return {};
        case ProbKind::STUDENT: case ProbKind::CHI2: return degrees(0);
        case ProbKind::FISHER:
            c = degrees(0);
            return c.ok() ? degrees(1) : c;
        case ProbKind::GAMMA:
            c = within(0, PROB_MIN_SHAPE, PROB_MAX_SHAPE);
            return c.ok() ? positive(1, PROB_MAX_ABS) : c;
        case ProbKind::BETA:
            c = within(0, PROB_MIN_SHAPE, PROB_MAX_SHAPE);
            return c.ok() ? within(1, PROB_MIN_SHAPE, PROB_MAX_SHAPE) : c;
        case ProbKind::WEIBULL:
            c = within(0, PROB_MIN_SHAPE, PROB_MAX_WEIBULL);
            return c.ok() ? positive(1, PROB_MAX_ABS) : c;
        case ProbKind::LOGNORMAL:
            c = within(0, -PROB_MAX_LOG, PROB_MAX_LOG);
            return c.ok() ? within(1, PROB_MIN_LOG_SD, PROB_MAX_LOG_SD) : c;
    }
    return c;
}

// ── Values ──────────────────────────────────────────────────────────────────

void probSupport(const ProbModel& m, double& lo, double& hi) {
    const double* a = m.par;
    lo = 0;
    hi = kInf;
    switch (m.kind) {
        case ProbKind::BINOMIAL: hi = a[0]; break;
        case ProbKind::GEOMETRIC: lo = 1; if (a[0] == 1) hi = 1; break;
        case ProbKind::HYPERGEOMETRIC: { const Hyper h(a); lo = h.lo; hi = h.hi; break; }
        case ProbKind::NEGBINOMIAL: lo = a[0]; if (a[1] == 1) hi = a[0]; break;
        case ProbKind::UNIFORM: lo = a[0]; hi = a[1]; break;
        case ProbKind::BETA: hi = 1; break;
        case ProbKind::NORMAL: case ProbKind::STUDENT: lo = -kInf; break;
        default: break;
    }
}

double probMass(const ProbModel& m, double x) {
    const double* a = m.par;
    if (std::isnan(x)) return kNaN;
    if (probDiscrete(m.kind) && !(whole(x) && std::isfinite(x))) return 0.0;
    switch (m.kind) {
        case ProbKind::BINOMIAL: return std::exp(lnBinomial(x, a[0], a[1], 1.0 - a[1]));
        case ProbKind::GEOMETRIC:
            if (x < 1) return 0.0;
            return x == 1 ? a[0] : a[0] == 1 ? 0.0 : a[0] * std::exp((x - 1) * std::log1p(-a[0]));
        case ProbKind::HYPERGEOMETRIC: return Hyper(a).mass(x);
        case ProbKind::POISSON: return poissonMass(x, a[0]);
        case ProbKind::NEGBINOMIAL:   // r/k · P(B(k, p) = r)
            return x < a[0] ? 0.0 : a[0] / x * std::exp(lnBinomial(a[0], x, a[1], 1.0 - a[1]));
        case ProbKind::UNIFORM: return x < a[0] || x > a[1] ? 0.0 : 1.0 / (a[1] - a[0]);
        case ProbKind::EXPONENTIAL: return x < 0 ? 0.0 : a[0] * std::exp(-a[0] * x);
        case ProbKind::NORMAL: return normalPdf((x - a[0]) / a[1]) / a[1];
        case ProbKind::STUDENT: return tPdf(x, a[0]);
        case ProbKind::CHI2: return chi2Pdf(x, a[0]);
        case ProbKind::FISHER: return fPdf(x, a[0], a[1]);
        case ProbKind::GAMMA: return 2 * a[1] * chi2Pdf(2 * a[1] * x, 2 * a[0]);
        case ProbKind::BETA: return betaPdf(x, a[0], a[1]);
        case ProbKind::WEIBULL:
            if (x < 0) return 0.0;
            if (x == 0) return a[0] < 1 ? kInf : a[0] == 1 ? 1 / a[1] : 0.0;
            { const double z = weibullPower(a, x); return std::isinf(z) ? 0.0 : a[0] / x * z * std::exp(-z); }
        case ProbKind::LOGNORMAL: return x <= 0 ? 0.0 : normalPdf((std::log(x) - a[0]) / a[1]) / (a[1] * x);
    }
    return kNaN;
}

double probLower(const ProbModel& m, double x) {
    const double* a = m.par;
    if (std::isnan(x)) return kNaN;
    if (probDiscrete(m.kind)) x = std::floor(x);
    if (std::isinf(x)) return x > 0 ? 1.0 : 0.0;
    switch (m.kind) {
        case ProbKind::BINOMIAL: return binomialLower(x, a[0], a[1]);
        case ProbKind::GEOMETRIC: return x < 1 ? 0.0 : a[0] == 1 ? 1.0 : -std::expm1(x * std::log1p(-a[0]));
        case ProbKind::HYPERGEOMETRIC: return Hyper(a).lower(x);
        case ProbKind::POISSON: return x < 0 ? 0.0 : gammaQ(x + 1, a[0]);
        case ProbKind::NEGBINOMIAL: return x < a[0] ? 0.0 : binomialUpper(a[0], x, a[1]);
        case ProbKind::UNIFORM: return clamp01((x - a[0]) / (a[1] - a[0]));
        case ProbKind::EXPONENTIAL: return x <= 0 ? 0.0 : -std::expm1(-a[0] * x);
        case ProbKind::NORMAL: return normalCdf((x - a[0]) / a[1]);
        case ProbKind::STUDENT: return tCdf(x, a[0]);
        case ProbKind::CHI2: return chi2Cdf(x, a[0]);
        case ProbKind::FISHER: return fCdf(x, a[0], a[1]);
        case ProbKind::GAMMA: return x <= 0 ? 0.0 : gammaP(a[0], a[1] * x);
        case ProbKind::BETA: return betaCdf(x, a[0], a[1]);
        case ProbKind::WEIBULL: return x <= 0 ? 0.0 : -std::expm1(-weibullPower(a, x));
        case ProbKind::LOGNORMAL: return x <= 0 ? 0.0 : normalCdf((std::log(x) - a[0]) / a[1]);
    }
    return kNaN;
}

double probUpper(const ProbModel& m, double x) {
    const double* a = m.par;
    if (std::isnan(x)) return kNaN;
    if (probDiscrete(m.kind)) x = std::ceil(x);
    if (std::isinf(x)) return x > 0 ? 0.0 : 1.0;
    switch (m.kind) {
        case ProbKind::BINOMIAL: return binomialUpper(x, a[0], a[1]);
        case ProbKind::GEOMETRIC: return x <= 1 ? 1.0 : a[0] == 1 ? 0.0 : std::exp((x - 1) * std::log1p(-a[0]));
        case ProbKind::HYPERGEOMETRIC: return Hyper(a).upper(x);
        case ProbKind::POISSON: return x <= 0 ? 1.0 : gammaP(x, a[0]);
        case ProbKind::NEGBINOMIAL: return x <= a[0] ? 1.0 : binomialLower(a[0] - 1, x - 1, a[1]);
        case ProbKind::UNIFORM: return clamp01((a[1] - x) / (a[1] - a[0]));
        case ProbKind::EXPONENTIAL: return x <= 0 ? 1.0 : std::exp(-a[0] * x);
        case ProbKind::NORMAL: return normalSf((x - a[0]) / a[1]);
        case ProbKind::STUDENT: return tSf(x, a[0]);
        case ProbKind::CHI2: return chi2Sf(x, a[0]);
        case ProbKind::FISHER: return fSf(x, a[0], a[1]);
        case ProbKind::GAMMA: return x <= 0 ? 1.0 : gammaQ(a[0], a[1] * x);
        case ProbKind::BETA: return betaSf(x, a[0], a[1]);
        case ProbKind::WEIBULL: return x <= 0 ? 1.0 : std::exp(-weibullPower(a, x));
        case ProbKind::LOGNORMAL: return x <= 0 ? 1.0 : normalSf((std::log(x) - a[0]) / a[1]);
    }
    return kNaN;
}

double probBetween(const ProbModel& m, double a, double b) {
    if (std::isnan(a) || std::isnan(b)) return kNaN;
    double lo, hi;
    probSupport(m, lo, hi);
    if (probDiscrete(m.kind)) { a = std::ceil(a); b = std::floor(b); }
    a = std::max(a, lo);
    b = std::min(b, hi);
    if (a > b) return 0.0;
    if (a <= lo) return probLower(m, b);
    if (b >= hi) return probUpper(m, a);
    if (m.kind == ProbKind::UNIFORM) return (b - a) / (m.par[1] - m.par[0]);
    if (m.kind == ProbKind::EXPONENTIAL) return std::exp(-m.par[0] * a) * -std::expm1(-m.par[0] * (b - a));
    if (m.kind == ProbKind::GEOMETRIC) {
        const double lq = std::log1p(-m.par[0]);
        return std::exp((a - 1) * lq) * -std::expm1((b - a + 1) * lq);
    }
    // The difference of the two tails on the smaller side. When that would
    // cancel (a narrow interval), add the masses or integrate the density.
    const bool discrete = probDiscrete(m.kind);
    if (discrete && b - a < 64) return clamp01(sumMass(m, a, b, std::floor(probMoments(m).mean)));
    const double la = discrete ? probLower(m, a - 1) : probLower(m, a);
    double value, scale;
    if (la > 0.5) {
        scale = probUpper(m, a);
        value = scale - (discrete ? probUpper(m, b + 1) : probUpper(m, b));
    } else {
        const double lb = probLower(m, b);
        if (lb <= 0.5) { scale = lb; value = lb - la; }
        else { scale = 1; value = 1.0 - la - (discrete ? probUpper(m, b + 1) : probUpper(m, b)); }
    }
    if (value < 0.3 * scale) {
        if (!discrete) return glq::integrate(a, b, 2, [&](double x) { return probMass(m, x); });
        if (b - a < 4096) return sumMass(m, a, b, std::floor(probMoments(m).mean));
        // Over 4096 values and still a small part of the tail: only a negative
        // binomial spreads that far (sd > 1e5). Its masses vary so slowly that the
        // integral from a − ½ to b + ½ is their sum, to about 1 / (24 sd²).
        if (value < 1e-3 * scale && m.kind == ProbKind::NEGBINOMIAL)
            return glq::integrate(a - 0.5, b + 0.5, 2, [&](double x) {
                return m.par[0] / x * std::exp(lnBinomial(m.par[0], x, m.par[1], 1.0 - m.par[1])); });
    }
    return clamp01(value);
}

ProbMoments probMoments(const ProbModel& m) {
    const double* a = m.par;
    double mean = kNaN, var = kNaN;
    switch (m.kind) {
        case ProbKind::BINOMIAL: mean = a[0] * a[1]; var = mean * (1 - a[1]); break;
        case ProbKind::GEOMETRIC: mean = 1 / a[0]; var = (1 - a[0]) / (a[0] * a[0]); break;
        case ProbKind::HYPERGEOMETRIC:
            mean = a[2] * a[1] / a[0];
            var = a[0] > 1 ? mean * ((a[0] - a[1]) / a[0]) * ((a[0] - a[2]) / (a[0] - 1)) : 0.0;
            break;
        case ProbKind::POISSON: mean = var = a[0]; break;
        case ProbKind::NEGBINOMIAL: mean = a[0] / a[1]; var = a[0] * (1 - a[1]) / (a[1] * a[1]); break;
        case ProbKind::UNIFORM: {
            const double w = a[1] - a[0];
            mean = a[0] + 0.5 * w;
            var = w * w / 12;
            return {tidy(mean), var, w / std::sqrt(12.0)};
        }
        case ProbKind::EXPONENTIAL: mean = 1 / a[0]; return {mean, mean * mean, mean};
        case ProbKind::NORMAL: return {tidy(a[0]), a[1] * a[1], a[1]};
        case ProbKind::STUDENT:
            if (a[0] > 1) mean = 0;
            if (a[0] > 2) var = a[0] / (a[0] - 2);
            break;
        case ProbKind::CHI2: mean = a[0]; var = 2 * a[0]; break;
        case ProbKind::FISHER: {
            const double d1 = a[0], d2 = a[1];
            if (d2 > 2) mean = d2 / (d2 - 2);
            if (d2 > 4) var = 2 * d2 * d2 * (d1 + d2 - 2) / (d1 * (d2 - 2) * (d2 - 2) * (d2 - 4));
            break;
        }
        case ProbKind::GAMMA: mean = a[0] / a[1]; return {mean, mean / a[1], std::sqrt(a[0]) / a[1]};
        case ProbKind::BETA: {
            const double s = a[0] + a[1];
            mean = a[0] / s;
            var = mean * (a[1] / s) / (s + 1);
            break;
        }
        case ProbKind::WEIBULL: {
            mean = a[1] * std::exp(std::lgamma(1 + 1 / a[0]));
            const double spread = std::expm1(gammaSpread(1 / a[0]));
            return {mean, mean * mean * spread, mean * std::sqrt(spread)};
        }
        case ProbKind::LOGNORMAL: {
            mean = std::exp(a[0] + 0.5 * a[1] * a[1]);
            const double spread = std::expm1(a[1] * a[1]);
            return {mean, mean * mean * spread, mean * std::sqrt(spread)};
        }
    }
    return {tidy(mean), var, std::sqrt(var)};
}

void probCovered(const ProbModel& m, ProbQuestion q, double a, double b, double& first, double& last) {
    double lo, hi;
    probSupport(m, lo, hi);
    first = lo;
    last = hi;
    switch (q) {
        case ProbQuestion::LE: last = std::floor(a); break;
        case ProbQuestion::LT: last = std::ceil(a) - 1; break;
        case ProbQuestion::GE: first = std::ceil(a); break;
        case ProbQuestion::GT: first = std::floor(a) + 1; break;
        case ProbQuestion::BETWEEN: first = std::ceil(a); last = std::floor(b); break;
        case ProbQuestion::BETWEEN_OPEN: first = std::floor(a) + 1; last = std::ceil(b) - 1; break;
        case ProbQuestion::EQUAL: first = std::ceil(a); last = std::floor(a); break;
    }
    first = std::max(first, lo);
    last = std::min(last, hi);
}

ProbAnswer probAsk(const ProbModel& m, ProbQuestion q, double a, double b) {
    const bool discrete = probDiscrete(m.kind);
    double first = 0, last = 0;
    if (discrete) probCovered(m, q, a, b, first, last);
    switch (q) {
        case ProbQuestion::LE: case ProbQuestion::LT:
            if (!discrete) return {probLower(m, a), probUpper(m, a)};
            return {probLower(m, last), probUpper(m, last + 1)};
        case ProbQuestion::GE: case ProbQuestion::GT:
            if (!discrete) return {probUpper(m, a), probLower(m, a)};
            return {probUpper(m, first), probLower(m, first - 1)};
        case ProbQuestion::BETWEEN: case ProbQuestion::BETWEEN_OPEN:
            if (discrete) { a = first; b = last; }
            if (a > b) return {0, 1};
            return {probBetween(m, a, b),
                    clamp01(discrete ? probLower(m, a - 1) + probUpper(m, b + 1) : probLower(m, a) + probUpper(m, b))};
        case ProbQuestion::EQUAL: {
            const double v = discrete ? probMass(m, a) : 0.0;
            return {v, 1 - v};
        }
    }
    return {kNaN, kNaN};
}

// ── Inverses ────────────────────────────────────────────────────────────────

ProbInverse probInverseLeft(const ProbModel& m, double p) {
    if (!(p >= 0 && p <= 1)) return {kNaN, kNaN, kNaN};
    double lo, hi;
    probSupport(m, lo, hi);
    if (probDiscrete(m.kind)) {
        const double k = discreteInverse(m, p, 1 - p);
        return {lo, k, probLower(m, k), k > lo ? probLower(m, k - 1) : 0.0};
    }
    const double x = p == 0 ? lo : p == 1 ? hi : tidy(continuousLeft(m, p));
    return {lo, x, p};
}

ProbInverse probInverseRight(const ProbModel& m, double q) {
    if (!(q >= 0 && q <= 1)) return {kNaN, kNaN, kNaN};
    double lo, hi;
    probSupport(m, lo, hi);
    if (probDiscrete(m.kind)) {   // P(X ≥ k) ≤ q ⇔ P(X ≤ k − 1) ≥ 1 − q
        if (q >= 1) return {lo, hi, 1.0, 1.0};
        const double k = discreteInverse(m, 1 - q, q) + 1;
        return {k, hi, probUpper(m, k), probUpper(m, k - 1)};
    }
    const double x = q == 0 ? hi : q == 1 ? lo : tidy(continuousRight(m, q));
    return {x, hi, q};
}

ProbInverse probInverseCentral(const ProbModel& m, double p) {
    if (!(p >= 0 && p <= 1)) return {kNaN, kNaN, kNaN};
    const double tail = 0.5 * (1 - p);
    double lo, hi;
    probSupport(m, lo, hi);
    if (probDiscrete(m.kind)) {
        const double a = discreteInverse(m, tail, 1 - tail), b = discreteInverse(m, 1 - tail, tail);
        return {a, b, probBetween(m, a, b)};
    }
    if (tail == 0) return {lo, hi, 1.0};
    return {tidy(continuousLeft(m, tail)), tidy(continuousRight(m, tail)), p};
}

ProbInverse probInverseOuter(const ProbModel& m, double alpha) {
    if (!(alpha >= 0 && alpha <= 1)) return {kNaN, kNaN, kNaN};
    const double tail = 0.5 * alpha;
    double lo, hi;
    probSupport(m, lo, hi);
    if (probDiscrete(m.kind)) {
        double a = discreteInverse(m, tail, 1 - tail);   // the first k with P(X ≤ k) ≥ α/2: itself only when equal
        if (tail <= 0 || probLower(m, a) > tail * (1 + kTie)) a -= 1;
        double b = probInverseRight(m, tail).lo;
        if (a < lo) a = -kInf;
        if (b > hi || tail <= 0) b = kInf;
        return {a, b, clamp01(probLower(m, a) + probUpper(m, b))};
    }
    if (tail == 0) return {lo, hi, 0.0};
    return {tidy(continuousLeft(m, tail)), tidy(continuousRight(m, tail)), alpha};
}

// ── A missing parameter ─────────────────────────────────────────────────────

SolveResult1 solveNormalSigma(double mu, double x, double p, bool right) {
    if (!(p > 0 && p < 1)) return {SolveStatus::BAD_P, 0};
    if (!std::isfinite(mu) || !std::isfinite(x)) return {SolveStatus::BAD_INPUT, 0};
    const double z = right ? normalIsf(p) : normalQuantile(p), d = x - mu;
    if (d == 0) return {SolveStatus::AT_MEAN, 0};
    if (z == 0) return {SolveStatus::NEEDS_MEAN, 0};
    if ((d > 0) != (z > 0)) return {SolveStatus::WRONG_SIDE, 0};
    return {SolveStatus::OK, d / z};
}

SolveResult1 solveNormalMu(double sigma, double x, double p, bool right) {
    if (!(p > 0 && p < 1)) return {SolveStatus::BAD_P, 0};
    if (!(sigma > 0) || !std::isfinite(sigma) || !std::isfinite(x)) return {SolveStatus::BAD_INPUT, 0};
    return {SolveStatus::OK, tidy(x - sigma * (right ? normalIsf(p) : normalQuantile(p)))};
}

SolveResult1 solveParameter(ProbKind kind, double known, double x, double target, bool right) {
    auto bad = [](int which, ProbError e, double lo = 0, double hi = 0) {
        return SolveResult1{SolveStatus::BAD_INPUT, 0, {e, which, lo, hi}};
    };
    double lo = 0, hi = PROB_MAX_N;   // the x for which the probability depends on the parameter
    switch (kind) {
        case ProbKind::BINOMIAL: case ProbKind::NEGBINOMIAL: {
            const double most = kind == ProbKind::BINOMIAL ? PROB_MAX_N : PROB_MAX_R;
            if (!(known >= 1 && known <= most)) return bad(0, ProbError::RANGE, 1, most);
            if (!whole(known)) return bad(0, ProbError::NOT_WHOLE);
            if (kind == ProbKind::BINOMIAL) { lo = right ? 1 : 0; hi = right ? known : known - 1; }
            else lo = right ? known + 1 : known;
            break;
        }
        case ProbKind::GEOMETRIC: lo = right ? 2 : 1; break;
        case ProbKind::POISSON: lo = right ? 1 : 0; break;
        case ProbKind::EXPONENTIAL:
            if (!(x > 0)) return bad(1, ProbError::NOT_POSITIVE);
            break;
        default: return {};
    }
    if (kind != ProbKind::EXPONENTIAL) {
        if (!(x >= lo && x <= hi)) return bad(1, ProbError::RANGE, lo, hi);
        if (!whole(x)) return bad(1, ProbError::NOT_WHOLE);
    }
    if (!(target > 0 && target < 1)) return {SolveStatus::BAD_P, 0};
    // Tails of a binomial are tails of an F: P(B(n, p) ≥ k) = P(F(2k, 2(n − k + 1))
    // ≤ odds·(n − k + 1)/k). Those of a Poisson are tails of a χ² at 2λ.
    auto atLeast = [](double n, double k, double t) {
        const double odds = fQuantile(t, 2 * k, 2 * (n - k + 1)) * k / (n - k + 1);
        return std::isinf(odds) ? 1.0 : odds / (1 + odds);
    };
    auto atMost = [](double n, double k, double t) {
        const double odds = fIsf(t, 2 * (k + 1), 2 * (n - k)) * (k + 1) / (n - k);
        return std::isinf(odds) ? 1.0 : odds / (1 + odds);
    };
    double v = kNaN;
    switch (kind) {
        case ProbKind::BINOMIAL: v = right ? atLeast(known, x, target) : atMost(known, x, target); break;
        // The r-th success comes by trial k ⇔ k trials hold at least r.
        case ProbKind::NEGBINOMIAL: v = right ? atMost(x - 1, known - 1, target) : atLeast(x, known, target); break;
        case ProbKind::GEOMETRIC: v = -std::expm1(right ? std::log(target) / (x - 1) : std::log1p(-target) / x); break;
        case ProbKind::POISSON: v = 0.5 * (right ? chi2Quantile(target, 2 * x) : chi2Isf(target, 2 * (x + 1))); break;
        default: v = -(right ? std::log(target) : std::log1p(-target)) / x;
    }
    const bool second = kind == ProbKind::BINOMIAL || kind == ProbKind::NEGBINOMIAL;
    const ProbModel found{kind, {second ? known : v, v, 0}};
    return {checkModel(found).ok() ? SolveStatus::OK : SolveStatus::OUTSIDE, v};
}

SolveTrials solveBinomialN(double k, double p, double target) {
    SolveTrials r;
    if (!(target > 0 && target <= 1)) { r.status = SolveStatus::BAD_P; return r; }
    if (!(k >= 1) || !whole(k) || !(p >= 0 && p <= 1)) return r;
    if (p == 0 || (target == 1 && p < 1)) { r.status = SolveStatus::NEVER; return r; }
    // P(B(n, p) ≥ k) ≥ target ⇔ the k-th success comes by trial n: the inverse
    // of the negative binomial law.
    if (k > PROB_MAX_R || p < PROB_MIN_P) { r.status = SolveStatus::TOO_MANY; return r; }
    const ProbModel nb{ProbKind::NEGBINOMIAL, {k, p, 0}};
    r.n = discreteInverse(nb, target, 1 - target);
    if (!(r.n <= PROB_MAX_N)) { r.status = SolveStatus::TOO_MANY; return r; }
    r.reached = probLower(nb, r.n);
    r.before = probLower(nb, r.n - 1);
    r.status = SolveStatus::OK;
    return r;
}

// ── A simpler law in place of the exact one ─────────────────────────────────

Approximation approximate(const ProbModel& m, ApproxMethod method, ProbQuestion q, double a, double b) {
    Approximation r;
    r.method = method;
    const bool fromHyper = method == ApproxMethod::BINOMIAL;
    if (m.kind != (fromHyper ? ProbKind::HYPERGEOMETRIC : ProbKind::BINOMIAL)) return r;
    const ProbMoments mo = probMoments(m);
    r.exact = probAsk(m, q, a, b).value;
    if (fromHyper) {
        r.model = {ProbKind::BINOMIAL, {m.par[2], m.par[1] / m.par[0], 0}};
        r.rule[0] = m.par[2] / m.par[0];
        r.reliable = r.rule[0] <= 0.05 * (1 + 1e-12);
    } else if (method == ApproxMethod::POISSON) {
        r.model = {ProbKind::POISSON, {mo.mean, 0, 0}};
        r.rule[0] = m.par[0];
        r.rule[1] = m.par[1];
        r.reliable = m.par[0] >= 20 && m.par[1] <= 0.05 * (1 + 1e-12);
    } else {
        r.model = {ProbKind::NORMAL, {mo.mean, mo.sd, 0}};
        r.rule[0] = mo.mean;
        r.rule[1] = m.par[0] * (1 - m.par[1]);
        r.reliable = r.rule[0] >= 5 && r.rule[1] >= 5;
    }
    if (!checkModel(r.model).ok()) return r;
    const bool openLeft = q == ProbQuestion::LE || q == ProbQuestion::LT;
    const bool openRight = q == ProbQuestion::GE || q == ProbQuestion::GT;
    double first, last;
    probCovered(m, q, a, b, first, last);
    const bool none = first > last;
    if (method == ApproxMethod::NORMAL_PLAIN) {   // the bounds as they were asked
        first = a;
        last = openLeft || q == ProbQuestion::EQUAL ? a : b;
    } else if (method == ApproxMethod::NORMAL) {
        first -= 0.5;
        last += 0.5;
    }
    r.from = openLeft ? -kInf : first;
    r.to = openRight ? kInf : last;
    r.approx = none ? 0.0 : probBetween(r.model, r.from, r.to);
    r.ok = true;
    return r;
}

// ── aX + bY ─────────────────────────────────────────────────────────────────

SumOfTwo sumOfTwo(const ProbModel& x, const ProbModel& y, double a, double b) {
    SumOfTwo s;
    const ProbMoments mx = probMoments(x), my = probMoments(y);
    s.mean = a * mx.mean + b * my.mean;
    s.sd = std::hypot(a * mx.sd, b * my.sd);
    s.variance = a * a * mx.variance + b * b * my.variance;
    if (a == 0 && b == 0) return s;
    const bool onlyX = a == 1 && b == 0, onlyY = a == 0 && b == 1;
    s.model.kind = x.kind;
    if (x.kind == ProbKind::NORMAL) {
        s.model.par[0] = s.mean;
        s.model.par[1] = s.sd;
    } else if (onlyX || onlyY) {
        s.model = onlyX ? x : y;
    } else if (a != 1 || b != 1) {
        s.law = SumLaw::ONLY_SUM;
        return s;
    } else if (x.kind == ProbKind::BINOMIAL) {
        if (x.par[1] != y.par[1]) { s.law = SumLaw::OTHER_P; return s; }
        s.model.par[0] = x.par[0] + y.par[0];
        s.model.par[1] = x.par[1];
    } else {
        s.model.par[0] = x.par[0] + y.par[0];
    }
    s.law = checkModel(s.model).ok() ? SumLaw::KNOWN : SumLaw::TOO_LARGE;
    return s;
}

// ── Multinomial ─────────────────────────────────────────────────────────────

Multinomial solveMultinomial(int categories, const double* p, const double* x) {
    using Error = Multinomial::Error;
    Multinomial m;
    auto fail = [&](Error e, int field) { m.error = e; m.field = field; return m; };
    double sum = 0;
    for (int i = 0; i < categories - 1; ++i) {
        if (!(p[i] >= 0 && p[i] <= 1)) return fail(Error::P_RANGE, 2 * i);
        sum += m.p[i] = p[i];
        if (sum > 1 + 1e-12) return fail(Error::SUM_ABOVE_ONE, 2 * i);
    }
    double last = 1 - sum;
    if (last < 1e-15) last = 0;   // 1/3 + 1/3 + 1/3 leaves nothing, not 1e-16
    m.p[categories - 1] = last;
    for (int i = 0; i < categories; ++i) {
        if (!(x[i] >= 0 && x[i] <= PROB_MAX_N)) return fail(Error::X_RANGE, 2 * i + 1);
        if (!whole(x[i])) return fail(Error::NOT_WHOLE, 2 * i + 1);
        m.n += m.x[i] = x[i];
        if (m.n > PROB_MAX_N) return fail(Error::TOO_MANY, 2 * i + 1);
    }
    // One outcome after another: each count is binomial among the trials left.
    double ln = 0, trials = m.n;
    for (int i = 0; i < categories - 1 && trials > 0; ++i) {
        double after = 0;
        for (int j = i + 1; j < categories; ++j) after += m.p[j];
        const double left = m.p[i] + after;
        if (left <= 0) { ln = -kInf; break; }   // trials remain, but no outcome is possible
        ln += lnBinomial(m.x[i], trials, m.p[i] / left, after / left);
        trials -= m.x[i];
    }
    m.probability = std::exp(ln);
    return m;
}

}  // namespace numos::stats
