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
 * MatrixEngine.h — Matrix algebra engine for NumOS.
 *
 * Static-allocation matrix operations for small matrices (up to 5×5):
 *   - Add, Subtract, Multiply
 *   - Determinant (cofactor expansion)
 *   - Inverse (Gauss-Jordan elimination)
 *   - Transpose
 *
 * All operations guard against division by zero and dimension mismatches.
 * Singularity uses one relative tolerance for det and inverse, so det = 0
 * exactly when the inverse is refused. Results that overflow are refused.
 *
 * Part of: NumOS — Linear Algebra Suite
 */

#pragma once

#include <cstdint>
#include <cstddef>

class MatrixEngine {
public:
    // ── Constants ────────────────────────────────────────────────────────
    static constexpr int MAX_DIM = 5;

    // ── Matrix data structure (static allocation) ────────────────────────
    struct Matrix {
        double data[MAX_DIM][MAX_DIM];
        int rows;
        int cols;

        Matrix() : rows(0), cols(0) {
            for (int r = 0; r < MAX_DIM; ++r)
                for (int c = 0; c < MAX_DIM; ++c)
                    data[r][c] = 0.0;
        }

        Matrix(int r, int c) : rows(r), cols(c) {
            for (int i = 0; i < MAX_DIM; ++i)
                for (int j = 0; j < MAX_DIM; ++j)
                    data[i][j] = 0.0;
        }

        double& at(int r, int c) { return data[r][c]; }
        double  at(int r, int c) const { return data[r][c]; }
    };

    /** Relative singularity tolerance: |det| <= kSingularTolerance times the
     *  Hadamard bound (product of the row lengths) counts as det = 0. */
    static constexpr double kSingularTolerance = 1e-12;

    // ── Result wrapper ───────────────────────────────────────────────────
    enum class Status : uint8_t {
        Ok,
        SizeMismatch,    // add/subtract: dimensions differ
        InnerMismatch,   // multiply: A.cols != B.rows
        NotSquare,       // det/inverse of a non-square matrix
        Singular,        // inverse of a matrix with det = 0
        InvalidSize,     // rows/cols outside 1..MAX_DIM
        NotFinite        // the result overflowed the double range
    };

    struct Result {
        bool   ok;
        Matrix mat;
        double scalar;       // Used for determinant
        const char* error;   // Error message (nullptr if ok)
        Status status;

        Result() : ok(false), scalar(0), error(nullptr), status(Status::InvalidSize) {}
    };

    // ── Operations ───────────────────────────────────────────────────────

    /** C = A + B (dimensions must match) */
    static Result add(const Matrix& A, const Matrix& B);

    /** C = A - B (dimensions must match) */
    static Result subtract(const Matrix& A, const Matrix& B);

    /** C = A × B (A.cols must equal B.rows) */
    static Result multiply(const Matrix& A, const Matrix& B);

    /** det(A) — square matrix only */
    static Result determinant(const Matrix& A);

    /** A^-1 via Gauss-Jordan — square matrix, non-singular */
    static Result inverse(const Matrix& A);

    /** A^T — any valid size */
    static Result transpose(const Matrix& A);

    static bool validSize(const Matrix& A) {
        return A.rows >= 1 && A.rows <= MAX_DIM && A.cols >= 1 && A.cols <= MAX_DIM;
    }

private:
    /**
     * Recursive determinant via cofactor expansion.
     * @param m   Matrix data (flat view)
     * @param n   Current sub-matrix size
     */
    static double det(double m[MAX_DIM][MAX_DIM], int n);

    /** Extract minor (remove row r, col c) */
    static void getMinor(const double src[MAX_DIM][MAX_DIM], double dst[MAX_DIM][MAX_DIM],
                         int r, int c, int n);

    /** det with the relative singularity snap applied (+0.0 when singular). */
    static double snappedDet(const Matrix& A);
    static Result fail(Status status, const char* message);
    static Result finish(Result res);
};
