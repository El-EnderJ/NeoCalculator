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
 * RegressionEngine.cpp — Least-Squares regression engine.
 *
 * Both fits work on u = (x − mean x) / spread, so the normal equations stay
 * well conditioned for any scale (x = 2000..2020 or x = 1e-8..4e-8), and
 * every "no fit" test is relative to the data, never an absolute 1e-15.
 *
 * Linear:    slope = Sxy / Sxx on centred sums.
 * Quadratic: 3×3 normal equations in u, Gaussian elimination with partial
 *            pivoting, then the coefficients are mapped back to x.
 * R^2:       1 − SS_res / SS_tot (1 when every y is equal and fits exactly).
 */

#include "RegressionEngine.h"
#include <cmath>

namespace {
// A spread below this fraction of the values' size is rounding noise: every
// x is the same number, so no line (or parabola) is determined.
constexpr double kRelSpread = 1e-10;
constexpr double kRelPivot  = 1e-12;

double rSquared(const RegressionEngine::Point* pts, size_t n,
                const RegressionEngine::Result& fit) {
    double meanY = 0, sumY2 = 0;
    for (size_t i = 0; i < n; ++i) { meanY += pts[i].y; sumY2 += pts[i].y * pts[i].y; }
    meanY /= static_cast<double>(n);
    double ssTot = 0, ssRes = 0;
    for (size_t i = 0; i < n; ++i) {
        const double d = pts[i].y - meanY;
        const double e = pts[i].y - RegressionEngine::evaluate(fit, pts[i].x);
        ssTot += d * d;
        ssRes += e * e;
    }
    // Every y equal: the horizontal line through them fits exactly.
    if (ssTot <= kRelSpread * kRelSpread * sumY2 || ssTot == 0.0) return 1.0;
    const double r2 = 1.0 - ssRes / ssTot;
    return r2 < 0.0 ? 0.0 : (r2 > 1.0 ? 1.0 : r2);
}
}  // namespace

// ════════════════════════════════════════════════════════════════════════════
// fitLinear — y = mx + b
// ════════════════════════════════════════════════════════════════════════════

RegressionEngine::Result RegressionEngine::fitLinear(const Point* pts, size_t n) {
    Result res = { false, Model::LINEAR, 0, 0, 0, 0 };
    if (!pts || n < 2) return res;

    const double N = static_cast<double>(n);
    double meanX = 0, meanY = 0, sumX2 = 0;
    for (size_t i = 0; i < n; ++i) {
        if (!std::isfinite(pts[i].x) || !std::isfinite(pts[i].y)) return res;
        meanX += pts[i].x;
        meanY += pts[i].y;
        sumX2 += pts[i].x * pts[i].x;
    }
    meanX /= N;
    meanY /= N;

    double sxx = 0, sxy = 0;
    for (size_t i = 0; i < n; ++i) {
        const double dx = pts[i].x - meanX;
        sxx += dx * dx;
        sxy += dx * (pts[i].y - meanY);
    }
    if (sxx == 0.0 || sxx <= kRelSpread * kRelSpread * sumX2) return res;

    res.a  = sxy / sxx;
    res.b  = meanY - res.a * meanX;
    if (!std::isfinite(res.a) || !std::isfinite(res.b)) return res;
    res.ok = true;
    res.r2 = rSquared(pts, n, res);
    return res;
}

// ════════════════════════════════════════════════════════════════════════════
// fitQuadratic — y = ax² + bx + c
// ════════════════════════════════════════════════════════════════════════════

RegressionEngine::Result RegressionEngine::fitQuadratic(const Point* pts, size_t n) {
    Result res = { false, Model::QUADRATIC, 0, 0, 0, 0 };
    if (!pts || n < 3) return res;

    const double N = static_cast<double>(n);
    double meanX = 0;
    for (size_t i = 0; i < n; ++i) {
        if (!std::isfinite(pts[i].x) || !std::isfinite(pts[i].y)) return res;
        meanX += pts[i].x;
    }
    meanX /= N;
    double spread = 0, size = 0;
    for (size_t i = 0; i < n; ++i) {
        spread = std::fmax(spread, std::fabs(pts[i].x - meanX));
        size   = std::fmax(size, std::fabs(pts[i].x));
    }
    if (spread == 0.0 || spread <= kRelSpread * size) return res;

    // Normal equations M·[A B C]ᵀ = v for y ≈ A·u² + B·u + C.
    double S[5] = {0, 0, 0, 0, 0};   // Σuᵏ, k = 0..4
    double T[3] = {0, 0, 0};         // Σy·uᵏ, k = 0..2
    for (size_t i = 0; i < n; ++i) {
        const double u = (pts[i].x - meanX) / spread;
        double p = 1.0;
        for (int k = 0; k <= 4; ++k) {
            S[k] += p;
            if (k <= 2) T[k] += pts[i].y * p;
            p *= u;
        }
    }
    double M[3][4] = {
        {S[4], S[3], S[2], T[2]},
        {S[3], S[2], S[1], T[1]},
        {S[2], S[1], S[0], T[0]},
    };
    const double scale = S[0];   // largest entry: |u| ≤ 1, so every Σuᵏ ≤ n
    for (int col = 0; col < 3; ++col) {
        int pivot = col;
        for (int r = col + 1; r < 3; ++r)
            if (std::fabs(M[r][col]) > std::fabs(M[pivot][col])) pivot = r;
        // Fewer than 3 distinct x: the matrix is singular up to rounding.
        if (std::fabs(M[pivot][col]) <= kRelPivot * scale) return res;
        if (pivot != col)
            for (int k = 0; k < 4; ++k) { const double t = M[col][k]; M[col][k] = M[pivot][k]; M[pivot][k] = t; }
        for (int r = col + 1; r < 3; ++r) {
            const double f = M[r][col] / M[col][col];
            for (int k = col; k < 4; ++k) M[r][k] -= f * M[col][k];
        }
    }
    double sol[3];
    for (int r = 2; r >= 0; --r) {
        double s = M[r][3];
        for (int k = r + 1; k < 3; ++k) s -= M[r][k] * sol[k];
        sol[r] = s / M[r][r];
    }
    const double A = sol[0], B = sol[1], C = sol[2];

    // Back to x: u = (x − m)/s.
    const double s2 = spread * spread;
    res.a = A / s2;
    res.b = B / spread - 2.0 * A * meanX / s2;
    res.c = A * meanX * meanX / s2 - B * meanX / spread + C;
    if (!std::isfinite(res.a) || !std::isfinite(res.b) || !std::isfinite(res.c)) return res;
    res.ok = true;
    res.r2 = rSquared(pts, n, res);
    return res;
}

// ════════════════════════════════════════════════════════════════════════════
// evaluate
// ════════════════════════════════════════════════════════════════════════════

double RegressionEngine::evaluate(const Result& r, double x) {
    if (r.model == Model::LINEAR) {
        return r.a * x + r.b;
    }
    return (r.a * x + r.b) * x + r.c;
}
