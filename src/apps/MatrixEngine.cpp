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
 * MatrixEngine.cpp — Matrix algebra engine.
 *
 * Implements: Add, Subtract, Multiply, Determinant, Inverse, Transpose.
 * All operations use static allocation (no dynamic memory).
 * Division-by-zero guards are included for determinant/inverse.
 */

#include "MatrixEngine.h"
#include <cmath>
#include <cstring>

// ════════════════════════════════════════════════════════════════════════════
// Shared helpers
// ════════════════════════════════════════════════════════════════════════════

MatrixEngine::Result MatrixEngine::fail(Status status, const char* message) {
    Result res;
    res.status = status;
    res.error = message;
    return res;
}

// WHY: an overflowing product used to come back as ok with inf/nan entries,
// which the UI then printed as "inf". Refuse it as a result instead.
MatrixEngine::Result MatrixEngine::finish(Result res) {
    bool finite = std::isfinite(res.scalar);
    for (int r = 0; r < res.mat.rows; ++r)
        for (int c = 0; c < res.mat.cols; ++c)
            finite = finite && std::isfinite(res.mat.data[r][c]);
    if (!finite) return fail(Status::NotFinite, "Result Too Large");
    res.ok = true;
    res.status = Status::Ok;
    res.error = nullptr;
    return res;
}

// ════════════════════════════════════════════════════════════════════════════
// Add — C = A + B
// ════════════════════════════════════════════════════════════════════════════

MatrixEngine::Result MatrixEngine::add(const Matrix& A, const Matrix& B) {
    if (!validSize(A) || !validSize(B)) return fail(Status::InvalidSize, "Invalid Size");
    if (A.rows != B.rows || A.cols != B.cols) return fail(Status::SizeMismatch, "Dimension Error");
    Result res;
    res.mat = Matrix(A.rows, A.cols);
    for (int r = 0; r < A.rows; ++r)
        for (int c = 0; c < A.cols; ++c)
            res.mat.data[r][c] = A.data[r][c] + B.data[r][c];
    return finish(res);
}

// ════════════════════════════════════════════════════════════════════════════
// Subtract — C = A - B
// ════════════════════════════════════════════════════════════════════════════

MatrixEngine::Result MatrixEngine::subtract(const Matrix& A, const Matrix& B) {
    if (!validSize(A) || !validSize(B)) return fail(Status::InvalidSize, "Invalid Size");
    if (A.rows != B.rows || A.cols != B.cols) return fail(Status::SizeMismatch, "Dimension Error");
    Result res;
    res.mat = Matrix(A.rows, A.cols);
    for (int r = 0; r < A.rows; ++r)
        for (int c = 0; c < A.cols; ++c)
            res.mat.data[r][c] = A.data[r][c] - B.data[r][c];
    return finish(res);
}

// ════════════════════════════════════════════════════════════════════════════
// Multiply — C = A × B
// ════════════════════════════════════════════════════════════════════════════

MatrixEngine::Result MatrixEngine::multiply(const Matrix& A, const Matrix& B) {
    if (!validSize(A) || !validSize(B)) return fail(Status::InvalidSize, "Matrix Too Large");
    if (A.cols != B.rows) return fail(Status::InnerMismatch, "Dimension Error");
    Result res;
    res.mat = Matrix(A.rows, B.cols);
    for (int r = 0; r < A.rows; ++r)
        for (int c = 0; c < B.cols; ++c) {
            double sum = 0;
            for (int k = 0; k < A.cols; ++k)
                sum += A.data[r][k] * B.data[k][c];
            res.mat.data[r][c] = sum;
        }
    return finish(res);
}

// ════════════════════════════════════════════════════════════════════════════
// Transpose — C = A^T
// ════════════════════════════════════════════════════════════════════════════

MatrixEngine::Result MatrixEngine::transpose(const Matrix& A) {
    if (!validSize(A)) return fail(Status::InvalidSize, "Invalid Size");
    Result res;
    res.mat = Matrix(A.cols, A.rows);
    for (int r = 0; r < A.rows; ++r)
        for (int c = 0; c < A.cols; ++c)
            res.mat.data[c][r] = A.data[r][c];
    return finish(res);
}

// ════════════════════════════════════════════════════════════════════════════
// Determinant — cofactor expansion
// ════════════════════════════════════════════════════════════════════════════

MatrixEngine::Result MatrixEngine::determinant(const Matrix& A) {
    if (!validSize(A)) return fail(Status::InvalidSize, "Invalid Size");
    if (A.rows != A.cols) return fail(Status::NotSquare, "Not Square");
    Result res;
    res.scalar = snappedDet(A);
    return finish(res);
}

// WHY: cofactor expansion is exact for small integer entries (no division),
// but rounding leaves values such as 6.7e-17 for singular decimal matrices.
// |det| is bounded by the product of the row lengths (Hadamard); a value
// within kSingularTolerance of that bound means the rows are dependent to
// 12 significant digits. The bound scales with the matrix, so 1e-13*I is
// regular while 1e6 * [[1,2,3],[4,5,6],[7,8,9]] is singular.
double MatrixEngine::snappedDet(const Matrix& A) {
    const int n = A.rows;
    double temp[MAX_DIM][MAX_DIM];
    double bound = 1.0;
    for (int r = 0; r < n; ++r) {
        double length = 0.0;
        for (int c = 0; c < n; ++c) {
            temp[r][c] = A.data[r][c];
            length = std::hypot(length, A.data[r][c]);
        }
        bound *= length;
    }
    const double value = det(temp, n);
    if (!std::isfinite(value)) return value;
    if (value == 0.0 || std::fabs(value) <= kSingularTolerance * bound) return 0.0;  // never -0
    return value;
}

double MatrixEngine::det(double m[MAX_DIM][MAX_DIM], int n) {
    if (n == 1) return m[0][0];
    if (n == 2) return m[0][0] * m[1][1] - m[0][1] * m[1][0];

    double result = 0;
    double minor[MAX_DIM][MAX_DIM];
    double sign = 1.0;

    for (int c = 0; c < n; ++c) {
        getMinor(m, minor, 0, c, n);
        result += sign * m[0][c] * det(minor, n - 1);
        sign = -sign;
    }
    return result;
}

void MatrixEngine::getMinor(const double src[MAX_DIM][MAX_DIM],
                             double dst[MAX_DIM][MAX_DIM],
                             int row, int col, int n) {
    int dr = 0;
    for (int r = 0; r < n; ++r) {
        if (r == row) continue;
        int dc = 0;
        for (int c = 0; c < n; ++c) {
            if (c == col) continue;
            dst[dr][dc] = src[r][c];
            ++dc;
        }
        ++dr;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Inverse — Gauss-Jordan elimination
// ════════════════════════════════════════════════════════════════════════════

MatrixEngine::Result MatrixEngine::inverse(const Matrix& A) {
    if (!validSize(A)) return fail(Status::InvalidSize, "Invalid Size");
    if (A.rows != A.cols) return fail(Status::NotSquare, "Not Square");
    const int n = A.rows;

    // WHY: the old absolute pivot threshold (1e-12) inverted scaled singular
    // matrices into garbage and refused tiny regular ones. Singularity is now
    // the same relative test that determinant() reports.
    const double d = snappedDet(A);
    if (!std::isfinite(d)) return fail(Status::NotFinite, "Result Too Large");
    if (d == 0.0) return fail(Status::Singular, "Singular Matrix");

    // Build augmented matrix [A | I]
    double aug[MAX_DIM][MAX_DIM * 2];
    memset(aug, 0, sizeof(aug));

    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c)
            aug[r][c] = A.data[r][c];
        aug[r][n + r] = 1.0;  // Identity
    }

    // Forward elimination with partial pivoting
    for (int col = 0; col < n; ++col) {
        // Find pivot row (largest absolute value in column)
        int pivotRow = col;
        double maxVal = std::fabs(aug[col][col]);
        for (int r = col + 1; r < n; ++r) {
            double v = std::fabs(aug[r][col]);
            if (v > maxVal) {
                maxVal = v;
                pivotRow = r;
            }
        }

        if (maxVal == 0.0) return fail(Status::Singular, "Singular Matrix");

        // Swap rows if needed
        if (pivotRow != col) {
            for (int c = 0; c < 2 * n; ++c) {
                double tmp = aug[col][c];
                aug[col][c] = aug[pivotRow][c];
                aug[pivotRow][c] = tmp;
            }
        }

        // Scale pivot row
        double pivot = aug[col][col];
        for (int c = 0; c < 2 * n; ++c)
            aug[col][c] /= pivot;

        // Eliminate column in all other rows
        for (int r = 0; r < n; ++r) {
            if (r == col) continue;
            double factor = aug[r][col];
            for (int c = 0; c < 2 * n; ++c)
                aug[r][c] -= factor * aug[col][c];
        }
    }

    // Extract inverse from augmented matrix
    Result res;
    res.mat = Matrix(n, n);
    for (int r = 0; r < n; ++r)
        for (int c = 0; c < n; ++c)
            res.mat.data[r][c] = aug[r][n + c];

    return finish(res);
}
