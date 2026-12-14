/*
 * NeoCalculator - NumOS
 * Copyright (C) 2026 Juan Ramon
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

/**
 * RegressionEngine.cpp — Least-squares and robust regression engine.
 *
 * Polynomials (degree 1..4) work on u = (x − mean x) / spread, so the normal
 * equations stay well conditioned for any scale (x = 2000..2020 or
 * x = 1e-8..4e-8), solve with partial pivoting and map back to x. Every
 * "no fit" test is relative to the data, never an absolute threshold.
 * LN/EXP/POWER fit a straight line on transformed data (the usual calculator
 * definition). SIN and LOGISTIC refine a deterministic starting point with
 * Levenberg–Marquardt on x − mean x.
 */

#include "RegressionEngine.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {
using Point = RegressionEngine::Point;
using Model = RegressionEngine::Model;
using Result = RegressionEngine::Result;
using Status = RegressionEngine::Status;
using Sample = RegressionEngine::Sample;
using Shape = RegressionEngine::Shape;
constexpr int MAX_X = RegressionEngine::MAX_X;
constexpr int MAX_PARAMS = RegressionEngine::MAX_PARAMS;

constexpr double kRelSpread = 1e-10;   // x spread below this × |x| = all x equal
constexpr double kRelPivot  = 1e-12;
constexpr double kPi = 3.14159265358979323846;
constexpr int MAXN = RegressionEngine::MAX_N;

int distinctX(const Point* pts, size_t n) {
    double xs[MAXN];
    const size_t m = std::min<size_t>(n, MAXN);
    for (size_t i = 0; i < m; ++i) xs[i] = pts[i].x;
    std::sort(xs, xs + m);
    double size = 0;
    for (size_t i = 0; i < m; ++i) size = std::max(size, std::fabs(xs[i]));
    int d = m ? 1 : 0;
    for (size_t i = 1; i < m; ++i)
        if (xs[i] - xs[i - 1] > kRelSpread * size) ++d;
    return d;
}

// Solve the k×k system M·sol = rhs (M row-major k×(k+1) augmented), partial pivoting.
bool solve(double M[][6], int k, double* sol) {
    double scale = 0;
    for (int r = 0; r < k; ++r) scale = std::max(scale, std::fabs(M[r][r]));
    if (!(scale > 0)) return false;
    for (int col = 0; col < k; ++col) {
        int pivot = col;
        for (int r = col + 1; r < k; ++r)
            if (std::fabs(M[r][col]) > std::fabs(M[pivot][col])) pivot = r;
        if (std::fabs(M[pivot][col]) <= kRelPivot * scale) return false;
        if (pivot != col)
            for (int c = 0; c <= k; ++c) std::swap(M[col][c], M[pivot][c]);
        for (int r = col + 1; r < k; ++r) {
            const double f = M[r][col] / M[col][col];
            for (int c = col; c <= k; ++c) M[r][c] -= f * M[col][c];
        }
    }
    for (int r = k - 1; r >= 0; --r) {
        double s = M[r][k];
        for (int c = r + 1; c < k; ++c) s -= M[r][c] * sol[c];
        sol[r] = s / M[r][r];
        if (!std::isfinite(sol[r])) return false;
    }
    return true;
}

// Least-squares polynomial of degree d; out[j] = coefficient of x^j.
Status polyFit(const Point* pts, size_t n, int d, double* out) {
    double mean = 0;
    for (size_t i = 0; i < n; ++i) mean += pts[i].x;
    mean /= static_cast<double>(n);
    double spread = 0, size = 0;
    for (size_t i = 0; i < n; ++i) {
        spread = std::max(spread, std::fabs(pts[i].x - mean));
        size = std::max(size, std::fabs(pts[i].x));
    }
    if (spread == 0.0 || spread <= kRelSpread * size) return Status::SameX;
    double ym = 0;   // centring y too keeps tiny slopes on a large offset exact
    for (size_t i = 0; i < n; ++i) ym += pts[i].y;
    ym /= static_cast<double>(n);
    const int k = d + 1;
    double S[9] = {}, T[5] = {};
    for (size_t i = 0; i < n; ++i) {
        const double u = (pts[i].x - mean) / spread;
        double pw = 1.0;
        for (int e = 0; e <= 2 * d; ++e) {
            S[e] += pw;
            if (e <= d) T[e] += (pts[i].y - ym) * pw;
            pw *= u;
        }
    }
    double M[5][6];
    for (int r = 0; r < k; ++r) {
        for (int c = 0; c < k; ++c) M[r][c] = S[r + c];
        M[r][k] = T[r];
    }
    double A[5];
    if (!solve(M, k, A)) return Status::SameX;
    // y = Σ A_e u^e, u = (x − m)/s  →  coefficients of x^j.
    for (int j = 0; j <= d; ++j) out[j] = 0.0;
    static const double C[5][5] = {{1}, {1, 1}, {1, 2, 1}, {1, 3, 3, 1}, {1, 4, 6, 4, 1}};
    for (int e = 0; e <= d; ++e) {
        const double ae = A[e] / std::pow(spread, e);
        for (int j = 0; j <= e; ++j) out[j] += ae * C[e][j] * std::pow(-mean, e - j);
    }
    out[0] += ym;
    for (int j = 0; j <= d; ++j) if (!std::isfinite(out[j])) return Status::Failed;
    return Status::OK;
}

// Straight line on (tx, ty): ty = slope·tx + icpt.
Status line(const double* tx, const double* ty, size_t n, double& slope, double& icpt) {
    Point q[MAXN];
    for (size_t i = 0; i < n; ++i) q[i] = {tx[i], ty[i]};
    double c[2];
    const Status st = polyFit(q, n, 1, c);
    slope = c[1];
    icpt = c[0];
    return st;
}

double median(double* v, int n) {
    std::sort(v, v + n);
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

// Med-Med line (the TI-83/84 definition): sort by x, three groups sized
// (k,k,k), (k,k+1,k) or (k+1,k,k+1); summary points are the medians of x and
// of y in each group; the slope joins the outer summary points and the line
// is moved a third of the way toward the middle one.
Status medMed(const Point* pts, size_t n, double& a, double& b) {
    Point s[MAXN];
    for (size_t i = 0; i < n; ++i) s[i] = pts[i];
    std::sort(s, s + n, [](const Point& p, const Point& q) { return p.x < q.x; });
    const int k = static_cast<int>(n) / 3, rem = static_cast<int>(n) % 3;
    const int g1 = rem == 2 ? k + 1 : k, g2 = rem == 1 ? k + 1 : k;
    const int start[3] = {0, g1, g1 + g2}, size[3] = {g1, g2, static_cast<int>(n) - g1 - g2};
    double mx[3], my[3];
    for (int g = 0; g < 3; ++g) {
        double xs[MAXN], ys[MAXN];
        for (int i = 0; i < size[g]; ++i) { xs[i] = s[start[g] + i].x; ys[i] = s[start[g] + i].y; }
        mx[g] = median(xs, size[g]);
        my[g] = median(ys, size[g]);
    }
    double span = std::max(std::fabs(mx[0]), std::fabs(mx[2]));
    if (!(mx[2] - mx[0] > kRelSpread * span)) return Status::SameX;
    a = (my[2] - my[0]) / (mx[2] - mx[0]);
    b = ((my[0] - a * mx[0]) + (my[1] - a * mx[1]) + (my[2] - a * mx[2])) / 3.0;
    return std::isfinite(a) && std::isfinite(b) ? Status::OK : Status::Failed;
}

// ── Levenberg–Marquardt on a small parameter vector ─────────────────────────
using ModelFn = double (*)(const double* q, double x);

double sseOf(ModelFn f, const double* q, const Point* pts, size_t n, double xm) {
    double s = 0;
    for (size_t i = 0; i < n; ++i) {
        const double e = pts[i].y - f(q, pts[i].x - xm);
        s += e * e;
    }
    return std::isfinite(s) ? s : INFINITY;
}

bool levenberg(ModelFn f, int k, double* q, const Point* pts, size_t n, double xm) {
    double sse = sseOf(f, q, pts, n, xm);
    if (!std::isfinite(sse)) return false;
    double lambda = 1e-3;
    for (int iter = 0; iter < 200; ++iter) {
        double J[MAXN][4], r[MAXN];
        for (size_t i = 0; i < n; ++i) {
            const double x = pts[i].x - xm;
            r[i] = pts[i].y - f(q, x);
            for (int j = 0; j < k; ++j) {
                const double h = 1e-6 * std::max(std::fabs(q[j]), 1e-3);
                double qp[4], qm[4];
                for (int t = 0; t < k; ++t) qp[t] = qm[t] = q[t];
                qp[j] += h; qm[j] -= h;
                J[i][j] = (f(qp, x) - f(qm, x)) / (2 * h);
            }
        }
        double A[4][4] = {}, g[4] = {};
        for (size_t i = 0; i < n; ++i)
            for (int a = 0; a < k; ++a) {
                g[a] += J[i][a] * r[i];
                for (int b = 0; b < k; ++b) A[a][b] += J[i][a] * J[i][b];
            }
        bool improved = false;
        for (int tries = 0; tries < 12 && !improved; ++tries) {
            double M[5][6];
            for (int a = 0; a < k; ++a) {
                for (int b = 0; b < k; ++b) M[a][b] = A[a][b];
                M[a][a] += lambda * std::max(A[a][a], 1e-12);
                M[a][k] = g[a];
            }
            double d[4];
            if (!solve(M, k, d)) { lambda *= 10; continue; }
            double trial[4];
            for (int a = 0; a < k; ++a) trial[a] = q[a] + d[a];
            const double s2 = sseOf(f, trial, pts, n, xm);
            if (s2 < sse) {
                const double gain = sse - s2;
                for (int a = 0; a < k; ++a) q[a] = trial[a];
                sse = s2;
                lambda = std::max(lambda / 3, 1e-12);
                improved = true;
                if (gain <= 1e-14 * (sse + 1e-300)) return true;
            } else {
                lambda *= 4;
            }
        }
        if (!improved) return true;   // no step lowers the SSE: converged
        if (sse == 0.0) return true;
    }
    return true;
}

// SIN on x' = x − xm: q = {a, b, c', d}
double sinFn(const double* q, double x) { return q[0] * std::sin(q[1] * x + q[2]) + q[3]; }
// LOGISTIC on x' = x − xm: q = {ln a', b, c}: y = c / (1 + e^(ln a' − b x'))
double logisticFn(const double* q, double x) { return q[2] / (1.0 + std::exp(q[0] - q[1] * x)); }

Status sinFit(const Point* pts, size_t n, double* p) {
    Point s[MAXN];
    for (size_t i = 0; i < n; ++i) s[i] = pts[i];
    std::sort(s, s + n, [](const Point& a, const Point& b) { return a.x < b.x; });
    const double xm = 0.5 * (s[0].x + s[n - 1].x);
    const double span = s[n - 1].x - s[0].x;
    double dmin = span;
    for (size_t i = 1; i < n; ++i) {
        const double d = s[i].x - s[i - 1].x;
        if (d > kRelSpread * std::fabs(s[i].x)) dmin = std::min(dmin, d);
    }
    if (!(span > 0) || !(dmin > 0)) return Status::SameX;
    // Scan frequencies from one half period over the data to the sampling
    // limit; for each, y = A·sin(bx) + B·cos(bx) + D is linear in A, B, D.
    const double bLo = kPi / span, bHi = kPi / dmin;
    double best = INFINITY, q[4] = {0, 0, 0, 0};
    constexpr int STEPS = 240;
    for (int t = 0; t <= STEPS; ++t) {
        const double b = bLo + (bHi - bLo) * t / STEPS;
        double M[5][6] = {};
        for (size_t i = 0; i < n; ++i) {
            const double x = pts[i].x - xm;
            const double v[3] = {std::sin(b * x), std::cos(b * x), 1.0};
            for (int r = 0; r < 3; ++r) {
                for (int c = 0; c < 3; ++c) M[r][c] += v[r] * v[c];
                M[r][3] += v[r] * pts[i].y;
            }
        }
        double sol[3];
        if (!solve(M, 3, sol)) continue;
        const double cand[4] = {std::hypot(sol[0], sol[1]), b, std::atan2(sol[1], sol[0]), sol[2]};
        const double e = sseOf(sinFn, cand, pts, n, xm);
        if (e < best) { best = e; for (int j = 0; j < 4; ++j) q[j] = cand[j]; }
    }
    if (!std::isfinite(best)) return Status::NoConvergence;
    levenberg(sinFn, 4, q, pts, n, xm);
    double a = q[0], b = q[1], c = q[2] - q[1] * xm, d = q[3];
    if (b < 0) { b = -b; c = -c; a = -a; }          // sin(−u) = −sin(u)
    if (a < 0) { a = -a; c += kPi; }
    c = std::remainder(c, 2 * kPi);
    p[0] = a; p[1] = b; p[2] = c; p[3] = d;
    for (int j = 0; j < 4; ++j) if (!std::isfinite(p[j])) return Status::NoConvergence;
    return Status::OK;
}

Status logisticFit(const Point* pts, size_t n, double* p, double& lnA) {
    double xm = 0, ymax = -INFINITY, ymin = INFINITY;
    for (size_t i = 0; i < n; ++i) {
        xm += pts[i].x;
        ymax = std::max(ymax, pts[i].y);
        ymin = std::min(ymin, pts[i].y);
    }
    xm /= static_cast<double>(n);
    // Start: c a little above the largest y, then ln(c/y − 1) = ln a − b·x is a line.
    const double c0 = ymax > 0 ? ymax * 1.05 + 1e-9 : 1.0;
    double tx[MAXN], ty[MAXN];
    size_t m = 0;
    for (size_t i = 0; i < n; ++i) {
        if (pts[i].y > 0 && pts[i].y < c0) {
            tx[m] = pts[i].x - xm;
            ty[m] = std::log(c0 / pts[i].y - 1.0);
            ++m;
        }
    }
    double q[3] = {0.0, 1.0, c0};
    double slope = 0, icpt = 0;
    if (m >= 2 && line(tx, ty, m, slope, icpt) == Status::OK) { q[0] = icpt; q[1] = -slope; }
    levenberg(logisticFn, 3, q, pts, n, xm);
    // Back to x: ln a = ln a' + b·xm (a itself may overflow for x in years).
    lnA = q[0] + q[1] * xm;
    p[0] = std::exp(lnA);
    p[1] = q[1];
    p[2] = q[2];
    if (!std::isfinite(lnA) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return Status::Failed;
    (void)ymin;
    return Status::OK;
}

bool usesLogX(Model m) { return m == Model::LN || m == Model::POWER; }
bool hasLnA(Model m) { return m == Model::EXP || m == Model::POWER || m == Model::LOGISTIC; }
int polyDegree(Model m) {
    switch (m) {
        case Model::LINEAR: return 1;
        case Model::QUADRATIC: return 2;
        case Model::CUBIC: return 3;
        case Model::QUARTIC: return 4;
        default: return 0;
    }
}

// Multiple linear least squares on standardised predictors.
Status multiFit(const Sample* s, size_t n, int nx, double* p) {
    double m[MAX_X] = {}, sc[MAX_X] = {}, ym = 0;
    for (size_t i = 0; i < n; ++i) {
        ym += s[i].y;
        for (int j = 0; j < nx; ++j) m[j] += s[i].x[j];
    }
    ym /= static_cast<double>(n);
    for (int j = 0; j < nx; ++j) {
        m[j] /= static_cast<double>(n);
        double size = 0;
        for (size_t i = 0; i < n; ++i) {
            sc[j] = std::max(sc[j], std::fabs(s[i].x[j] - m[j]));
            size = std::max(size, std::fabs(s[i].x[j]));
        }
        if (sc[j] == 0.0 || sc[j] <= kRelSpread * size) return Status::Collinear;
    }
    double M[5][6] = {};
    for (size_t i = 0; i < n; ++i) {
        double u[MAX_X];
        for (int j = 0; j < nx; ++j) u[j] = (s[i].x[j] - m[j]) / sc[j];
        for (int r = 0; r < nx; ++r) {
            for (int c = 0; c < nx; ++c) M[r][c] += u[r] * u[c];
            M[r][nx] += u[r] * (s[i].y - ym);
        }
    }
    double Q[MAX_X];
    double W[5][6];
    for (int r = 0; r < nx; ++r) for (int c = 0; c <= nx; ++c) W[r][c] = M[r][c];
    if (!solve(W, nx, Q)) return Status::Collinear;
    // Near-collinear predictors: the normal matrix's determinant is tiny next
    // to the product of its diagonal (Hadamard ratio of standardised columns).
    {
        double G[5][6];
        for (int r = 0; r < nx; ++r) { for (int c = 0; c < nx; ++c) G[r][c] = M[r][c]; G[r][nx] = 0; }
        double det = 1, prod = 1;
        for (int col = 0; col < nx; ++col) {
            int piv = col;
            for (int r = col + 1; r < nx; ++r) if (std::fabs(G[r][col]) > std::fabs(G[piv][col])) piv = r;
            if (piv != col) for (int c = 0; c < nx; ++c) std::swap(G[col][c], G[piv][c]);
            det *= G[col][col];
            for (int r = col + 1; r < nx; ++r) {
                const double f = G[r][col] / G[col][col];
                for (int c = col; c < nx; ++c) G[r][c] -= f * G[col][c];
            }
        }
        for (int r = 0; r < nx; ++r) prod *= M[r][r];
        if (!(std::fabs(det) > 1e-10 * prod)) return Status::Collinear;
    }
    double cst = ym;
    for (int j = 0; j < nx; ++j) {
        p[j] = Q[j] / sc[j];
        cst -= p[j] * m[j];
    }
    p[nx] = cst;
    for (int j = 0; j <= nx; ++j) if (!std::isfinite(p[j])) return Status::Failed;
    return Status::OK;
}

void finishStats(Result& r, const Sample* s, size_t n) {
    double mean = 0, sumY2 = 0;
    for (size_t i = 0; i < n; ++i) { mean += s[i].y; sumY2 += s[i].y * s[i].y; }
    mean /= static_cast<double>(n);
    double sse = 0, sst = 0;
    for (size_t i = 0; i < n; ++i) {
        const double e = s[i].y - RegressionEngine::evaluate(r, s[i].x);
        const double d = s[i].y - mean;
        sse += e * e;
        sst += d * d;
    }
    if (!std::isfinite(sse)) { r.ok = false; r.status = Status::Failed; return; }
    const double N = static_cast<double>(n);
    const int k = r.params;
    r.n = static_cast<int>(n);
    r.sse = sse;
    r.sst = sst;
    // Every y equal (or nearly): a fit that also reproduces them is exact.
    const bool flat = sst <= kRelSpread * kRelSpread * sumY2 || sst == 0.0;
    r.r2 = flat ? (sse <= kRelSpread * kRelSpread * (sumY2 + DBL_MIN) ? 1.0 : 0.0) : 1.0 - sse / sst;
    if (r.r2 > 1.0) r.r2 = 1.0;
    if (r.model == Model::LINEAR && !flat) {
        // Pearson r = sign(slope)·√R² for the least-squares line.
        r.hasR = true;
        r.r = (r.p[0] < 0 ? -1.0 : 1.0) * std::sqrt(std::max(0.0, r.r2));
    }
    if (n > static_cast<size_t>(k)) {
        r.hasAdjR2 = r.hasS = true;
        r.adjR2 = 1.0 - (1.0 - r.r2) * (N - 1.0) / (N - k);
        r.s = std::sqrt(sse / (N - k));
    }
    // AIC/AICc/BIC with K = k + 1 (the noise variance is estimated too). An
    // exact fit has SSE = 0; a floor relative to the data keeps ln() finite so
    // exact fits tie and the parameter penalty decides.
    const double floorSse = 1e-20 * std::max(sumY2, DBL_MIN);
    const double ll = N * std::log(std::max(sse, floorSse) / N);
    const double K = k + 1.0;
    r.aic = ll + 2.0 * K;
    if (N - K - 1.0 > 0) {
        r.hasAicc = true;
        r.aicc = r.aic + 2.0 * K * (K + 1.0) / (N - K - 1.0);
    }
    r.hasBic = true;
    r.bic = ll + K * std::log(N);
    r.a = r.p[0]; r.b = r.p[1]; r.c = r.p[2];
}

// Shape the data must show before Auto may suggest a curve.
void checkShape(Result& r, const double* x, size_t n) {
    const double span = r.xmax - r.xmin;
    if (r.model == Model::SIN) {
        double xs[MAXN];
        for (size_t i = 0; i < n; ++i) xs[i] = x[i];
        std::sort(xs, xs + n);
        double dmin = span;
        for (size_t i = 1; i < n; ++i) {
            const double d = xs[i] - xs[i - 1];
            if (d > kRelSpread * std::fabs(xs[i])) dmin = std::min(dmin, d);
        }
        const double period = 2 * kPi / r.p[1];
        if (period < 2 * dmin * (1 - 1e-9)) r.shape = Shape::Aliased;
        else if (span < 0.75 * period) r.shape = Shape::UnderOneCycle;
    } else if (r.model == Model::LOGISTIC) {
        // Inflection where a·e^(−bx) = 1, i.e. x = ln a / b.
        const double x0 = r.p[1] != 0.0 ? r.lnA / r.p[1] : INFINITY;
        if (!(x0 >= r.xmin - 0.25 * span && x0 <= r.xmax + 0.25 * span)) r.shape = Shape::NoLevelling;
    }
}

// ── Inference in a centred, scaled parametrisation ──────────────────────────
// u = (t − xm)/xs, t = x (ln x for LN/POWER). Internal model f(q, u); the
// displayed coefficients are functions of q with Jacobian G.
double fInt(const Result& r, const double* q, const double* u) {
    switch (r.model) {
        case Model::LINEAR: case Model::QUADRATIC: case Model::CUBIC: case Model::QUARTIC: {
            const int d = polyDegree(r.model);
            double v = 0;
            for (int e = d; e >= 0; --e) v = v * u[0] + q[e];
            return v;
        }
        case Model::LN: case Model::MEDMED: return q[0] + q[1] * u[0];
        case Model::MULTI: {
            double v = q[0];
            for (int j = 0; j < r.nx; ++j) v += q[j + 1] * u[j];
            return v;
        }
        case Model::EXP: case Model::POWER: return std::exp(q[0] + q[1] * u[0]);
        case Model::SIN: return q[0] * std::sin(q[1] * u[0] + q[2]) + q[3];
        case Model::LOGISTIC: return q[2] / (1.0 + std::exp(q[0] - q[1] * u[0]));
    }
    return NAN;
}

void gradInt(const Result& r, const double* q, const double* u, double* g) {
    const int k = r.params;
    for (int e = 0; e < k; ++e) {
        double qp[RegressionEngine::MAX_PARAMS], qm[RegressionEngine::MAX_PARAMS];
        for (int t = 0; t < k; ++t) qp[t] = qm[t] = q[t];
        const double h = 1e-6 * std::max(1.0, std::fabs(q[e]));
        qp[e] += h; qm[e] -= h;
        g[e] = (fInt(r, qp, u) - fInt(r, qm, u)) / (2 * h);
    }
}

bool toU(const Result& r, const RegressionEngine::Diagnostics& d, const double* xs, double* u) {
    const int nin = r.model == Model::MULTI ? r.nx : 1;
    for (int j = 0; j < nin; ++j) {
        double t = xs[j];
        if (usesLogX(r.model)) {
            if (!(t > 0)) return false;
            t = std::log(t);
        }
        u[j] = (t - d.xm[j]) / d.xs[j];
    }
    for (int j = nin; j < MAX_X; ++j) u[j] = 0;
    return true;
}

bool invert(double A[][RegressionEngine::MAX_PARAMS], int k, double inv[][RegressionEngine::MAX_PARAMS]) {
    double M[RegressionEngine::MAX_PARAMS][2 * RegressionEngine::MAX_PARAMS];
    double scale = 0;
    for (int r = 0; r < k; ++r) {
        for (int c = 0; c < k; ++c) { M[r][c] = A[r][c]; M[r][k + c] = r == c ? 1.0 : 0.0; }
        scale = std::max(scale, std::fabs(A[r][r]));
    }
    if (!(scale > 0)) return false;
    for (int col = 0; col < k; ++col) {
        int piv = col;
        for (int r = col + 1; r < k; ++r) if (std::fabs(M[r][col]) > std::fabs(M[piv][col])) piv = r;
        if (std::fabs(M[piv][col]) <= 1e-13 * scale) return false;
        if (piv != col) for (int c = 0; c < 2 * k; ++c) std::swap(M[col][c], M[piv][c]);
        const double dv = M[col][col];
        for (int c = 0; c < 2 * k; ++c) M[col][c] /= dv;
        for (int r = 0; r < k; ++r) {
            if (r == col) continue;
            const double f = M[r][col];
            if (f == 0.0) continue;
            for (int c = 0; c < 2 * k; ++c) M[r][c] -= f * M[col][c];
        }
    }
    for (int r = 0; r < k; ++r) for (int c = 0; c < k; ++c) inv[r][c] = M[r][k + c];
    return true;
}

// Regularised incomplete beta by Lentz's continued fraction.
double betacf(double a, double b, double x) {
    const double FPMIN = 1e-300;
    const double qab = a + b, qap = a + 1, qam = a - 1;
    double c = 1, d = 1 - qab * x / qap;
    if (std::fabs(d) < FPMIN) d = FPMIN;
    d = 1 / d;
    double h = d;
    for (int m = 1; m <= 300; ++m) {
        const int m2 = 2 * m;
        double aa = m * (b - m) * x / ((qam + m2) * (a + m2));
        d = 1 + aa * d; if (std::fabs(d) < FPMIN) d = FPMIN;
        c = 1 + aa / c; if (std::fabs(c) < FPMIN) c = FPMIN;
        d = 1 / d; h *= d * c;
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2));
        d = 1 + aa * d; if (std::fabs(d) < FPMIN) d = FPMIN;
        c = 1 + aa / c; if (std::fabs(c) < FPMIN) c = FPMIN;
        d = 1 / d;
        const double del = d * c;
        h *= del;
        if (std::fabs(del - 1) < 1e-15) break;
    }
    return h;
}

double ibeta(double a, double b, double x) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    const double bt = std::exp(std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b) +
                               a * std::log(x) + b * std::log1p(-x));
    if (x < (a + 1) / (a + b + 2)) return bt * betacf(a, b, x) / a;
    return 1 - bt * betacf(b, a, 1 - x) / b;
}
}  // namespace

// ════════════════════════════════════════════════════════════════════════════

const char* RegressionEngine::name(Model m) {
    switch (m) {
        case Model::LINEAR:    return "Linear";
        case Model::QUADRATIC: return "Quadratic";
        case Model::CUBIC:     return "Cubic";
        case Model::QUARTIC:   return "Quartic";
        case Model::MEDMED:    return "Med-Med";
        case Model::LN:        return "Logarithmic";
        case Model::EXP:       return "Exponential";
        case Model::POWER:     return "Power";
        case Model::SIN:       return "Sinusoidal";
        case Model::LOGISTIC:  return "Logistic";
        case Model::MULTI:     return "Multiple";
    }
    return "?";
}

int RegressionEngine::paramCount(Model m, int nx) {
    switch (m) {
        case Model::QUADRATIC: case Model::LOGISTIC: return 3;
        case Model::CUBIC: case Model::SIN:          return 4;
        case Model::QUARTIC:                          return 5;
        case Model::MULTI:                            return nx + 1;
        default:                                      return 2;
    }
}

int RegressionEngine::minPoints(Model m, int nx) {
    switch (m) {
        case Model::MEDMED: case Model::QUADRATIC: return 3;
        case Model::CUBIC: case Model::SIN: case Model::LOGISTIC: return 4;
        case Model::QUARTIC: return 5;
        case Model::MULTI: return nx + 2;
        default: return 2;
    }
}

bool RegressionEngine::aExtreme(const Result& r) {
    return hasLnA(r.model) && std::fabs(r.lnA) > 230.0;
}

RegressionEngine::Result RegressionEngine::fit(Model m, const Point* pts, size_t n) {
    Sample s[MAXN];
    if (!pts || n > static_cast<size_t>(MAXN)) {
        Result r;
        r.model = m;
        r.params = paramCount(m);
        r.n = static_cast<int>(n);
        return r;
    }
    for (size_t i = 0; i < n; ++i) s[i] = {{pts[i].x, 0, 0}, pts[i].y};
    return fit(m, s, n, 1);
}

RegressionEngine::Result RegressionEngine::fit(Model m, const Sample* smp, size_t n, int nx) {
    Result r;
    r.model = m;
    r.nx = m == Model::MULTI ? nx : 1;
    r.params = paramCount(m, r.nx);
    r.n = static_cast<int>(n);
    if (m == Model::MULTI && (nx < 2 || nx > MAX_X)) { r.status = Status::Failed; return r; }
    if (!smp || n < static_cast<size_t>(minPoints(m, r.nx)) || n > static_cast<size_t>(MAXN)) {
        r.status = Status::FewPoints;
        return r;
    }
    for (size_t i = 0; i < n; ++i) {
        bool fin = std::isfinite(smp[i].y);
        for (int j = 0; j < r.nx; ++j) fin = fin && std::isfinite(smp[i].x[j]);
        if (!fin) { r.status = Status::Failed; return r; }
    }
    Point pts[MAXN];
    double xv[MAXN];
    r.xmin = r.xmax = smp[0].x[0];
    for (size_t i = 0; i < n; ++i) {
        pts[i] = {smp[i].x[0], smp[i].y};
        xv[i] = smp[i].x[0];
        r.xmin = std::min(r.xmin, xv[i]);
        r.xmax = std::max(r.xmax, xv[i]);
    }
    // Domains first: their message is the more useful one.
    for (size_t i = 0; i < n; ++i) {
        const bool xBad = !(pts[i].x > 0), yBad = !(pts[i].y > 0);
        if (m == Model::LN && xBad) { r.status = Status::DomainX; return r; }
        if (m == Model::EXP && yBad) { r.status = Status::DomainY; return r; }
        if (m == Model::POWER && (xBad || yBad)) { r.status = Status::DomainXY; return r; }
    }
    if (m != Model::MULTI) {
        const int need = m == Model::SIN ? 4 : m == Model::MEDMED ? 2 : m == Model::LOGISTIC ? 3 : r.params;
        if (distinctX(pts, n) < need) { r.status = Status::SameX; return r; }
    }

    Status st = Status::OK;
    double tx[MAXN], ty[MAXN];
    switch (m) {
        case Model::LINEAR: case Model::QUADRATIC: case Model::CUBIC: case Model::QUARTIC: {
            const int d = polyDegree(m);
            double c[5];
            st = polyFit(pts, n, d, c);
            for (int j = 0; j <= d; ++j) r.p[j] = c[d - j];   // descending powers
            break;
        }
        case Model::MEDMED:
            st = medMed(pts, n, r.p[0], r.p[1]);
            break;
        case Model::LN:
            for (size_t i = 0; i < n; ++i) { tx[i] = std::log(pts[i].x); ty[i] = pts[i].y; }
            st = line(tx, ty, n, r.p[1], r.p[0]);
            break;
        case Model::EXP: {
            for (size_t i = 0; i < n; ++i) { tx[i] = pts[i].x; ty[i] = std::log(pts[i].y); }
            double slope = 0, icpt = 0;
            st = line(tx, ty, n, slope, icpt);
            r.lnA = icpt;
            r.p[0] = std::exp(icpt);
            r.p[1] = std::exp(slope);
            break;
        }
        case Model::POWER: {
            for (size_t i = 0; i < n; ++i) { tx[i] = std::log(pts[i].x); ty[i] = std::log(pts[i].y); }
            double slope = 0, icpt = 0;
            st = line(tx, ty, n, slope, icpt);
            r.lnA = icpt;
            r.p[0] = std::exp(icpt);
            r.p[1] = slope;
            break;
        }
        case Model::SIN:      st = sinFit(pts, n, r.p); break;
        case Model::LOGISTIC: st = logisticFit(pts, n, r.p, r.lnA); break;
        case Model::MULTI:    st = multiFit(smp, n, r.nx, r.p); break;
    }
    if (st != Status::OK) { r.status = st; return r; }
    for (int j = hasLnA(m) ? 1 : 0; j < r.params; ++j)
        if (!std::isfinite(r.p[j])) { r.status = Status::Failed; return r; }
    if (hasLnA(m) && !std::isfinite(r.lnA)) { r.status = Status::Failed; return r; }
    r.ok = true;
    r.status = Status::OK;
    finishStats(r, smp, n);
    if (r.ok) checkShape(r, xv, n);
    return r;
}

double RegressionEngine::evaluate(const Result& r, double x) {
    const double xs[MAX_X] = {x, 0, 0};
    return evaluate(r, xs);
}

double RegressionEngine::evaluate(const Result& r, const double* xs) {
    const double* p = r.p;
    const double x = xs[0];
    switch (r.model) {
        case Model::LINEAR: case Model::MEDMED: return p[0] * x + p[1];
        case Model::QUADRATIC: return (p[0] * x + p[1]) * x + p[2];
        case Model::CUBIC:     return ((p[0] * x + p[1]) * x + p[2]) * x + p[3];
        case Model::QUARTIC:   return (((p[0] * x + p[1]) * x + p[2]) * x + p[3]) * x + p[4];
        case Model::LN:        return x > 0 ? p[0] + p[1] * std::log(x) : NAN;
        case Model::EXP:       return std::exp(r.lnA + x * std::log(p[1]));
        case Model::POWER:
            if (x > 0) return std::exp(r.lnA + p[1] * std::log(x));
            return x == 0.0 && p[1] > 0 ? 0.0 : NAN;
        case Model::SIN:       return p[0] * std::sin(p[1] * x + p[2]) + p[3];
        case Model::LOGISTIC:  return p[2] / (1.0 + std::exp(r.lnA - p[1] * x));
        case Model::MULTI: {
            double v = p[r.nx];
            for (int j = 0; j < r.nx; ++j) v += p[j] * xs[j];
            return v;
        }
    }
    return NAN;
}

double RegressionEngine::tTwoSidedP(double t, int df) {
    if (df <= 0 || std::isnan(t)) return NAN;
    if (!std::isfinite(t)) return 0.0;
    const double v = df;
    return ibeta(0.5 * v, 0.5, v / (v + t * t));
}

double RegressionEngine::tCrit95(int df) {
    if (df <= 0) return NAN;
    double lo = 0, hi = 1000;
    for (int i = 0; i < 100; ++i) {
        const double mid = 0.5 * (lo + hi);
        (tTwoSidedP(mid, df) > 0.05 ? lo : hi) = mid;
    }
    return 0.5 * (lo + hi);
}

bool RegressionEngine::diagnose(const Result& r, const Sample* s, size_t n, Diagnostics& d) {
    d = Diagnostics();
    if (!r.ok || !s || n != static_cast<size_t>(r.n) || r.model == Model::MEDMED) return false;
    // EXP and POWER are fitted by least squares on ln y. The y-space Wald
    // recipe below does not describe that estimator: against ln-y OLS (delta
    // method) and against least squares in y it gave SE, p and bands off by
    // up to 1000x (2026-12 validation). Until ln-y inference exists, they get
    // none, like Med-Med.
    if (r.model == Model::EXP || r.model == Model::POWER) return false;
    const int k = r.params;
    if (!r.hasS || n <= static_cast<size_t>(k)) return false;
    // Frame: centre and scale every predictor (ln x for LN/POWER).
    const int nin = r.model == Model::MULTI ? r.nx : 1;
    for (int j = 0; j < nin; ++j) {
        double m = 0, sc = 0;
        for (size_t i = 0; i < n; ++i) m += usesLogX(r.model) ? std::log(s[i].x[j]) : s[i].x[j];
        m /= static_cast<double>(n);
        for (size_t i = 0; i < n; ++i) {
            const double t = usesLogX(r.model) ? std::log(s[i].x[j]) : s[i].x[j];
            sc = std::max(sc, std::fabs(t - m));
        }
        if (!(sc > 0) || !std::isfinite(m)) return false;
        d.xm[j] = m;
        d.xs[j] = sc;
    }
    for (int j = nin; j < MAX_X; ++j) d.xs[j] = 1;
    const double xm = d.xm[0], xs = d.xs[0];
    const double* p = r.p;
    // Internal parameters (linear models: the gradient does not depend on q).
    switch (r.model) {
        case Model::EXP: { const double lb = std::log(p[1]); d.q[0] = r.lnA + lb * xm; d.q[1] = lb * xs; break; }
        case Model::POWER: d.q[0] = r.lnA + p[1] * xm; d.q[1] = p[1] * xs; break;
        case Model::SIN: d.q[0] = p[0]; d.q[1] = p[1] * xs; d.q[2] = p[2] + p[1] * xm; d.q[3] = p[3]; break;
        case Model::LOGISTIC: d.q[0] = r.lnA - p[1] * xm; d.q[1] = p[1] * xs; d.q[2] = p[2]; break;
        default: break;
    }
    double JtJ[MAX_PARAMS][MAX_PARAMS] = {};
    for (size_t i = 0; i < n; ++i) {
        double u[MAX_X], g[MAX_PARAMS];
        if (!toU(r, d, s[i].x, u)) return false;
        gradInt(r, d.q, u, g);
        for (int a = 0; a < k; ++a)
            for (int b = 0; b < k; ++b) JtJ[a][b] += g[a] * g[b];
    }
    if (!invert(JtJ, k, d.inv)) return false;
    // Display = G · internal.
    double G[MAX_PARAMS][MAX_PARAMS] = {};
    d.lnRow0 = aExtreme(r);
    const double a0 = d.lnRow0 ? 1.0 : p[0];
    switch (r.model) {
        case Model::LINEAR: case Model::QUADRATIC: case Model::CUBIC: case Model::QUARTIC: {
            static const double C[5][5] = {{1}, {1, 1}, {1, 2, 1}, {1, 3, 3, 1}, {1, 4, 6, 4, 1}};
            const int deg = polyDegree(r.model);
            for (int j = 0; j <= deg; ++j) {
                const int pw = deg - j;
                for (int e = pw; e <= deg; ++e) G[j][e] = C[e][pw] * std::pow(-xm, e - pw) / std::pow(xs, e);
            }
            break;
        }
        case Model::LN:
            G[0][0] = 1; G[0][1] = -xm / xs; G[1][1] = 1 / xs;
            break;
        case Model::MULTI:
            G[r.nx][0] = 1;
            for (int j = 0; j < r.nx; ++j) {
                G[j][j + 1] = 1 / d.xs[j];
                G[r.nx][j + 1] = -d.xm[j] / d.xs[j];
            }
            break;
        case Model::EXP:
            G[0][0] = a0; G[0][1] = -a0 * xm / xs; G[1][1] = p[1] / xs;
            break;
        case Model::POWER:
            G[0][0] = a0; G[0][1] = -a0 * xm / xs; G[1][1] = 1 / xs;
            break;
        case Model::SIN:
            G[0][0] = 1; G[1][1] = 1 / xs; G[2][1] = -xm / xs; G[2][2] = 1; G[3][3] = 1;
            break;
        case Model::LOGISTIC:
            G[0][0] = a0; G[0][1] = a0 * xm / xs; G[1][1] = 1 / xs; G[2][2] = 1;
            break;
        case Model::MEDMED: return false;
    }
    const double s2 = r.s * r.s;
    d.df = static_cast<int>(n) - k;
    d.tcrit = tCrit95(d.df);
    d.approximate = r.model == Model::SIN || r.model == Model::LOGISTIC;
    for (int j = 0; j < k; ++j) {
        double v = 0;
        for (int a = 0; a < k; ++a)
            for (int b = 0; b < k; ++b) v += G[j][a] * d.inv[a][b] * G[j][b];
        d.est[j] = (j == 0 && d.lnRow0) ? r.lnA : p[j];
        d.se[j] = std::sqrt(std::max(0.0, v * s2));
        if (d.se[j] > 0) d.t[j] = d.est[j] / d.se[j];
        else d.t[j] = d.est[j] == 0.0 ? 0.0 : (d.est[j] > 0 ? INFINITY : -INFINITY);
        d.pval[j] = tTwoSidedP(d.t[j], d.df);
    }
    d.ok = true;
    return true;
}

bool RegressionEngine::interval(const Result& r, const Diagnostics& d, const double* xs,
                                double& fitted, double& halfConf, double& halfPred) {
    fitted = evaluate(r, xs);
    halfConf = halfPred = NAN;
    if (!d.ok || !std::isfinite(fitted)) return false;
    double u[MAX_X], g[MAX_PARAMS];
    if (!toU(r, d, xs, u)) return false;
    gradInt(r, d.q, u, g);
    double v = 0;
    for (int a = 0; a < r.params; ++a)
        for (int b = 0; b < r.params; ++b) v += g[a] * d.inv[a][b] * g[b];
    v = std::max(0.0, v);
    halfConf = d.tcrit * r.s * std::sqrt(v);
    halfPred = d.tcrit * r.s * std::sqrt(1.0 + v);
    return std::isfinite(halfConf) && std::isfinite(halfPred);
}

void RegressionEngine::pointInfo(const Result& r, const Diagnostics& d, const Sample* s, size_t n,
                                 PointInfo* out) {
    const int k = r.params;
    // An exact fit leaves only rounding in the residuals: no residual flags.
    const bool exact = !(r.r2 < 1.0 - 1e-12);
    for (size_t i = 0; i < n; ++i) {
        PointInfo& pi = out[i];
        pi = PointInfo();
        if (!r.ok) continue;
        pi.fitted = evaluate(r, s[i].x);
        pi.resid = s[i].y - pi.fitted;
        if (d.ok) {
            double u[MAX_X], g[MAX_PARAMS];
            if (toU(r, d, s[i].x, u)) {
                gradInt(r, d.q, u, g);
                double h = 0;
                for (int a = 0; a < k; ++a)
                    for (int b = 0; b < k; ++b) h += g[a] * d.inv[a][b] * g[b];
                pi.leverage = std::min(1.0, std::max(0.0, h));
            }
            const double lim = 2.0 * k / static_cast<double>(n);
            pi.highLeverage = lim < 1.0 && pi.leverage > lim;
            if (!exact && r.s > 0 && pi.leverage < 1.0 - 1e-9) {
                pi.stud = pi.resid / (r.s * std::sqrt(1.0 - pi.leverage));
                pi.cook = pi.stud * pi.stud * pi.leverage / (k * (1.0 - pi.leverage));
                pi.outlier = std::fabs(pi.stud) > 2.0;
                pi.influential = pi.cook > 4.0 / static_cast<double>(n);
            }
        } else if (!exact && r.hasS && r.s > 0) {
            pi.stud = pi.resid / r.s;   // MEDMED: plain standardised residual
            pi.outlier = std::fabs(pi.stud) > 2.0;
        }
    }
}

int RegressionEngine::autoSelect(const Result* fits) {
    // Simplicity order for ties: fewer parameters first, then this order.
    static const Model order[] = {Model::LINEAR, Model::LN, Model::EXP, Model::POWER, Model::QUADRATIC,
                                  Model::LOGISTIC, Model::MULTI, Model::CUBIC, Model::SIN, Model::QUARTIC};
    auto usable = [&](const Result& r) { return r.ok && r.shape == Shape::Ok; };
    double best = INFINITY;
    for (Model m : order) {
        const Result& r = fits[static_cast<int>(m)];
        if (usable(r) && r.hasAicc) best = std::min(best, r.aicc);
    }
    if (std::isfinite(best)) {
        int pick = -1;
        for (Model m : order) {
            const Result& r = fits[static_cast<int>(m)];
            if (!usable(r) || !r.hasAicc || r.aicc > best + 2.0) continue;
            if (pick < 0 || r.params < fits[pick].params ||
                (r.params == fits[pick].params && r.aicc < fits[pick].aicc))
                pick = static_cast<int>(m);
        }
        return pick;
    }
    // Too few points for AICc: the highest adjusted R², the simplest on a tie.
    int pick = -1;
    for (Model m : order) {
        const Result& r = fits[static_cast<int>(m)];
        if (!usable(r) || !r.hasAdjR2) continue;
        if (pick < 0 || r.adjR2 > fits[pick].adjR2 + 1e-3) pick = static_cast<int>(m);
    }
    if (pick < 0 && fits[0].ok) pick = 0;
    return pick;
}
