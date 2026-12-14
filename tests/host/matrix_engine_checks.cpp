// SPDX-License-Identifier: GPL-3.0-or-later
// MATRICES-APP-REBUILD-01: host checks for the static MatrixEngine.
// Build/run: python scripts/test-matrix-engine.py
// -DMATRIX_TEST_BASELINE skips checks of API added by the rebuild, so the
// same file can be run against the unchanged engine as evidence.
#include "apps/MatrixEngine.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace {
int g_pass = 0, g_fail = 0;
using M = MatrixEngine::Matrix;

void check(bool ok, const char* what) {
    if (ok) ++g_pass; else { ++g_fail; std::printf("FAIL %s\n", what); }
}

M make(int r, int c, std::initializer_list<double> v) {
    M m(r, c);
    int i = 0;
    for (double x : v) { m.data[i / c][i % c] = x; ++i; }
    return m;
}

bool near(double a, double b, double tol = 1e-9) {
    return std::fabs(a - b) <= tol * (1.0 + std::fabs(b));
}

bool same(const M& a, const M& b, double tol = 1e-9) {
    if (a.rows != b.rows || a.cols != b.cols) return false;
    for (int r = 0; r < a.rows; ++r)
        for (int c = 0; c < a.cols; ++c)
            if (!near(a.data[r][c], b.data[r][c], tol)) return false;
    return true;
}

M identity(int n) {
    M m(n, n);
    for (int i = 0; i < n; ++i) m.data[i][i] = 1;
    return m;
}

M hilbert(int n) {
    M m(n, n);
    for (int r = 0; r < n; ++r)
        for (int c = 0; c < n; ++c) m.data[r][c] = 1.0 / (r + c + 1);
    return m;
}

// A * inverse(A) must be the identity (residual test, independent of the
// way the engine computed the inverse).
bool inverseIsRightInverse(const M& a, double tol) {
    auto inv = MatrixEngine::inverse(a);
    if (!inv.ok) return false;
    auto prod = MatrixEngine::multiply(a, inv.mat);
    return prod.ok && same(prod.mat, identity(a.rows), tol);
}

#ifndef MATRIX_TEST_BASELINE
bool status(const MatrixEngine::Result& r, MatrixEngine::Status s) { return !r.ok && r.status == s; }
#endif
}  // namespace

int main() {
    using E = MatrixEngine;
    const M a2 = make(2, 2, {2, 1, 1, 3});
    const M b2 = make(2, 2, {5, -1, 0, 4});
    const M a3 = make(3, 3, {2, -3, 1, 2, 0, -1, 1, 4, 5});
    const M b3 = make(3, 3, {1, 0, 2, -1, 3, 1, 0, 0, 1});
    const M a23 = make(2, 3, {1, 2, 3, 4, 5, 6});
    const M a32 = make(3, 2, {7, 8, 9, 10, 11, 12});

    // ── add / subtract ──────────────────────────────────────────────────
    {
        auto r = E::add(a2, b2);
        check(r.ok && same(r.mat, make(2, 2, {7, 0, 1, 7})), "add 2x2");
        r = E::subtract(a2, b2);
        check(r.ok && same(r.mat, make(2, 2, {-3, 2, 1, -1})), "sub 2x2");
        r = E::add(a3, b3);
        check(r.ok && same(r.mat, make(3, 3, {3, -3, 3, 1, 3, 0, 1, 4, 6})), "add 3x3");
        r = E::add(a23, a23);
        check(r.ok && same(r.mat, make(2, 3, {2, 4, 6, 8, 10, 12})), "add 2x3");
        M big(5, 5), one(5, 5);
        for (int i = 0; i < 25; ++i) { big.data[i / 5][i % 5] = i - 12.5; one.data[i / 5][i % 5] = 1; }
        r = E::subtract(big, one);
        check(r.ok && near(r.mat.data[0][0], -13.5) && near(r.mat.data[4][4], 10.5), "sub 5x5");
        check(!E::add(a2, a3).ok, "add mismatch 2x2+3x3 refused");
        check(!E::add(a23, a32).ok, "add mismatch 2x3+3x2 refused");
        check(!E::subtract(a2, a23).ok, "sub mismatch 2x2-2x3 refused");
#ifndef MATRIX_TEST_BASELINE
        check(status(E::add(a2, a3), E::Status::SizeMismatch), "add mismatch status");
        check(status(E::subtract(a23, a32), E::Status::SizeMismatch), "sub mismatch status");
#endif
    }

    // ── multiply ────────────────────────────────────────────────────────
    {
        auto r = E::multiply(a23, a32);
        check(r.ok && same(r.mat, make(2, 2, {58, 64, 139, 154})), "mul 2x3 * 3x2");
        r = E::multiply(a32, a23);
        check(r.ok && r.mat.rows == 3 && r.mat.cols == 3 && near(r.mat.data[2][2], 105), "mul 3x2 * 2x3");
        r = E::multiply(a3, identity(3));
        check(r.ok && same(r.mat, a3), "mul by identity");
        r = E::multiply(a2, b2);
        check(r.ok && same(r.mat, make(2, 2, {10, 2, 5, 11})), "mul 2x2");
        check(!E::multiply(a23, a23).ok, "mul mismatch 2x3 * 2x3 refused");
        check(!E::multiply(a23, a2).ok, "mul mismatch 2x3 * 2x2 refused");
#ifndef MATRIX_TEST_BASELINE
        check(status(E::multiply(a23, a2), E::Status::InnerMismatch), "mul mismatch status");
#endif
    }

    // ── determinant ─────────────────────────────────────────────────────
    {
        check(near(E::determinant(make(1, 1, {-7})).scalar, -7), "det 1x1");
        check(near(E::determinant(a2).scalar, 5), "det 2x2 = 5");
        check(near(E::determinant(a3).scalar, 49), "det 3x3 = 49");
        const M a4 = make(4, 4, {1, 0, 2, -1, 3, 0, 0, 5, 2, 1, 4, -3, 1, 0, 5, 0});
        check(near(E::determinant(a4).scalar, 30), "det 4x4 = 30");
        // Upper triangular 5x5: det is the diagonal product.
        M t5(5, 5);
        for (int r = 0; r < 5; ++r) for (int c = r; c < 5; ++c) t5.data[r][c] = (r == c) ? r + 2 : c - r + 0.5;
        check(near(E::determinant(t5).scalar, 2 * 3 * 4 * 5 * 6), "det 5x5 triangular = 720");
        // Hilbert 5x5: det = 1/266716800000.
        check(near(E::determinant(hilbert(5)).scalar, 1.0 / 266716800000.0, 1e-6), "det hilbert 5");
        check(!E::determinant(a23).ok, "det non-square refused");
        auto singular = E::determinant(make(3, 3, {1, 2, 3, 4, 5, 6, 7, 8, 9}));
        check(singular.ok && singular.scalar == 0.0 && !std::signbit(singular.scalar), "det singular integer = +0");
        auto decimals = E::determinant(make(2, 2, {0.1, 0.2, 0.3, 0.6}));
        check(decimals.ok && decimals.scalar == 0.0, "det singular decimals snaps to exactly 0");
        auto decimals3 = E::determinant(make(3, 3, {0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9}));
        check(decimals3.ok && decimals3.scalar == 0.0, "det singular 3x3 decimals snaps to exactly 0");
        auto small = E::determinant(make(2, 2, {1e-8, 0, 0, 1e-8}));
        check(small.ok && near(small.scalar, 1e-16), "det of a small but regular matrix is not snapped");
        auto negzero = E::determinant(make(2, 2, {0, 1, 0, 1}));
        check(negzero.ok && negzero.scalar == 0.0 && !std::signbit(negzero.scalar), "det never -0");
#ifndef MATRIX_TEST_BASELINE
        check(status(E::determinant(a23), E::Status::NotSquare), "det non-square status");
#endif
    }

    // ── inverse ─────────────────────────────────────────────────────────
    {
        auto r = E::inverse(a2);
        check(r.ok && same(r.mat, make(2, 2, {0.6, -0.2, -0.2, 0.4})), "inverse 2x2");
        // det = 1, integer inverse.
        r = E::inverse(make(3, 3, {1, 2, 3, 0, 1, 4, 5, 6, 0}));
        check(r.ok && same(r.mat, make(3, 3, {-24, 18, 5, 20, -15, -4, -5, 4, 1}), 1e-9), "inverse 3x3 integer");
        check(inverseIsRightInverse(a3, 1e-12), "inverse 3x3 residual");
        const M a4 = make(4, 4, {1, 0, 2, -1, 3, 0, 0, 5, 2, 1, 4, -3, 1, 0, 5, 0});
        check(inverseIsRightInverse(a4, 1e-12), "inverse 4x4 residual");
        check(inverseIsRightInverse(hilbert(5), 1e-6), "inverse hilbert 5 residual");
        check(!E::inverse(make(2, 2, {1, 2, 2, 4})).ok, "singular 2x2 detected");
        check(!E::inverse(make(3, 3, {1, 2, 3, 4, 5, 6, 7, 8, 9})).ok, "singular 3x3 detected");
        check(!E::inverse(make(3, 3, {1e6, 2e6, 3e6, 4e6, 5e6, 6e6, 7e6, 8e6, 9e6})).ok,
              "scaled singular 3x3 (x1e6) detected");
        check(!E::inverse(make(2, 2, {0.1, 0.2, 0.3, 0.6})).ok, "singular decimals detected");
        check(!E::inverse(M(3, 3)).ok, "zero matrix singular");
        check(E::inverse(make(2, 2, {1e-13, 0, 0, 1e-13})).ok, "tiny but regular matrix is invertible");
        check(inverseIsRightInverse(make(2, 2, {1e11, 0, 0, 1}), 1e-12), "badly scaled but regular matrix invertible");
        check(!E::inverse(a23).ok, "inverse non-square refused");
        // det == 0 exactly when the inverse is refused.
        const M cases[] = {a2, a3, make(2, 2, {1, 2, 2, 4}), make(2, 2, {0.1, 0.2, 0.3, 0.6}),
                           make(3, 3, {1, 2, 3, 4, 5, 6, 7, 8, 9}), hilbert(4)};
        bool consistent = true;
        for (const auto& m : cases)
            consistent &= (E::determinant(m).scalar == 0.0) == !E::inverse(m).ok;
        check(consistent, "det = 0 exactly when inverse is refused");
#ifndef MATRIX_TEST_BASELINE
        check(status(E::inverse(make(2, 2, {1, 2, 2, 4})), E::Status::Singular), "singular status");
        check(status(E::inverse(a23), E::Status::NotSquare), "inverse non-square status");
#endif
    }

    {
        // Overflow must never come back as a successful matrix of infinities.
        const M huge = make(2, 2, {1e200, 0, 0, 1e200});
        auto r = E::multiply(huge, huge);
        check(!(r.ok && !std::isfinite(r.mat.data[0][0])), "overflow never returned as ok");
    }

#ifndef MATRIX_TEST_BASELINE
    // ── transpose / non-finite ──────────────────────────────────────────
    {
        auto r = E::transpose(a23);
        check(r.ok && same(r.mat, make(3, 2, {1, 4, 2, 5, 3, 6})), "transpose 2x3");
        M t(5, 5);
        t.data[0][4] = 9;
        r = E::transpose(t);
        check(r.ok && r.mat.data[4][0] == 9 && r.mat.data[0][4] == 0, "transpose 5x5");
        const M huge = make(2, 2, {1e200, 0, 0, 1e200});
        check(status(E::multiply(huge, huge), E::Status::NotFinite), "overflow reported, not inf");
        check(status(E::add(make(1, 1, {1.7e308}), make(1, 1, {1.7e308})), E::Status::NotFinite), "add overflow reported");
        check(status(E::determinant(huge), E::Status::NotFinite), "det overflow reported");
        check(status(E::add(M(0, 0), M(0, 0)), E::Status::InvalidSize), "empty matrix refused");
        check(status(E::multiply(M(6, 1), M(1, 6)), E::Status::InvalidSize), "oversized matrix refused");
    }
#endif

    std::printf("MATRIX_ENGINE|pass=%d|fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
