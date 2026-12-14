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
 * RegressionEngine.h — Regression analysis engine for NumOS.
 *
 * Pure C++ (no LVGL). Eleven models, parameters in display order (p[0] = a):
 *   LINEAR     y = ax + b                 least squares
 *   QUADRATIC  y = ax² + bx + c           least squares
 *   CUBIC      y = ax³ + bx² + cx + d     least squares
 *   QUARTIC    y = ax⁴ + bx³ + cx² + dx + e
 *   MEDMED     y = ax + b                 median-median line (resistant)
 *   LN         y = a + b·ln(x)            least squares (x > 0)
 *   EXP        y = a·bˣ                   least squares on ln y (y > 0), the usual calculator fit
 *   POWER      y = a·xᵇ                   least squares on ln x, ln y (x, y > 0)
 *   SIN        y = a·sin(bx + c) + d      frequency scan + Levenberg–Marquardt
 *   LOGISTIC   y = c / (1 + a·e^(−bx))    linearised start + Levenberg–Marquardt
 *   MULTI      y = a·x₁ + b·x₂ (+ c·x₃) + const   multiple linear least squares
 *
 * Every result carries the same goodness-of-fit numbers measured on y itself
 * (not on ln y), so models can be compared: SSE, R², adjusted R², s, AIC,
 * AICc and BIC. autoSelect() suggests "the simplest model with the highest
 * accuracy": the lowest AICc, and among models within 2 of it, the one with
 * the fewest parameters. It skips curves whose shape the data does not show
 * (a logistic that never levels off inside the data, a sinusoid with less
 * than one cycle). It is a suggestion; the user stays the judge.
 *
 * diagnose() adds inference for least-squares fits: standard error, t and
 * two-sided p for every coefficient, 95 % confidence and prediction
 * intervals, leverage, studentised residuals and Cook's distance. For the
 * models that are not linear in their parameters (EXP, POWER, SIN,
 * LOGISTIC) these are the usual linearised (Wald) approximations.
 */

#pragma once

#include <cstddef>
#include <cstdint>

class RegressionEngine {
public:
    static constexpr int MAX_X = 3;        // predictors for MULTI
    static constexpr int MAX_N = 64;       // most points a fit accepts

    struct Point {
        double x;
        double y;
    };
    /** One observation; single-variable models read x[0]. */
    struct Sample {
        double x[MAX_X];
        double y;
    };

    enum class Model : uint8_t {
        LINEAR = 0, QUADRATIC = 1, CUBIC, QUARTIC, MEDMED, LN, EXP, POWER, SIN, LOGISTIC, MULTI
    };
    static constexpr int NUM_MODELS = 11;
    static constexpr int MAX_PARAMS = 5;

    enum class Status : uint8_t {
        OK,
        FewPoints,      // fewer points than the model needs
        SameX,          // not enough different x values
        DomainX,        // needs every x > 0
        DomainY,        // needs every y > 0
        DomainXY,       // needs every x > 0 and y > 0
        NoConvergence,  // iterative fit did not settle
        Collinear,      // MULTI: one predictor is a combination of the others
        Failed          // singular / overflow
    };

    /** Why a fitted curve's shape is not supported by the data (Auto skips these). */
    enum class Shape : uint8_t {
        Ok,
        NoLevelling,    // LOGISTIC: the S bend lies far outside the data
        UnderOneCycle,  // SIN: the data covers less than about one period
        Aliased         // SIN: the period is shorter than twice the x spacing
    };

    struct Result {
        bool   ok = false;
        Model  model = Model::LINEAR;
        Status status = Status::FewPoints;
        Shape  shape = Shape::Ok;
        int    params = 0;                 // number of fitted parameters
        int    nx = 1;                     // predictors (MULTI: 2 or 3)
        double p[MAX_PARAMS] = {};         // a, b, c, d, e (MULTI: x₁.., then the constant)
        double lnA = 0;                    // EXP, POWER, LOGISTIC: ln a (a may not fit in a double)
        int    n = 0;
        double sse = 0, sst = 0;
        double r2 = 0;                     // 1 − SSE/SST on y (may be < 0 for a poor nonlinear fit)
        double r = 0;  bool hasR = false;  // LINEAR / MEDMED: correlation coefficient
        double adjR2 = 0;  bool hasAdjR2 = false;   // needs n > params
        double s = 0;      bool hasS = false;       // residual standard error
        double aic = 0, aicc = 0;  bool hasAicc = false;  // AICc needs n > params + 2
        double bic = 0;    bool hasBic = false;
        double xmin = 0, xmax = 0;
        // Legacy names (linear: a = slope, b = intercept; quadratic: a, b, c).
        double a = 0, b = 0, c = 0;
    };

    struct Diagnostics {
        bool   ok = false;           // inference available (least squares, n > params)
        bool   approximate = false;  // linearised (Wald) inference
        bool   lnRow0 = false;       // row 0 reports ln a, because a itself is too large/small
        int    df = 0;
        double tcrit = 0;            // t(0.975, df)
        double est[MAX_PARAMS] = {}, se[MAX_PARAMS] = {}, t[MAX_PARAMS] = {}, pval[MAX_PARAMS] = {};
        // Internal (centred, scaled) parametrisation, for intervals and leverage.
        double q[MAX_PARAMS] = {};
        double inv[MAX_PARAMS][MAX_PARAMS] = {};   // (JᵀJ)⁻¹ in that parametrisation
        double xm[MAX_X] = {}, xs[MAX_X] = {};
    };

    struct PointInfo {
        double fitted = 0, resid = 0;
        double stud = 0;          // studentised residual (resid / s, MEDMED)
        double leverage = 0;      // hat value (0 when not available)
        double cook = 0;          // Cook's distance (0 when not available)
        bool   outlier = false;   // |stud| > 2
        bool   highLeverage = false;   // leverage > 2k/n
        bool   influential = false;    // Cook's distance > 4/n
    };

    static Result fit(Model m, const Sample* s, size_t n, int nx = 1);
    static Result fit(Model m, const Point* pts, size_t n);
    static Result fitLinear(const Point* pts, size_t n) { return fit(Model::LINEAR, pts, n); }
    static Result fitQuadratic(const Point* pts, size_t n) { return fit(Model::QUADRATIC, pts, n); }

    /** Value of the fitted curve at x (NaN outside the model's domain). MULTI: x₁ only, others 0. */
    static double evaluate(const Result& r, double x);
    static double evaluate(const Result& r, const double* xs);

    /** True when a is too large or small to print (|ln a| > 230, beyond 1e±99). */
    static bool aExtreme(const Result& r);

    static const char* name(Model m);        // "Linear", "Med-Med", ...
    static int  paramCount(Model m, int nx = 1);
    static int  minPoints(Model m, int nx = 1);

    /** Inference for a fitted result on the same samples. False if not available. */
    static bool diagnose(const Result& r, const Sample* s, size_t n, Diagnostics& d);
    /** 95 % half-widths at xs: mean response (confidence) and a new observation (prediction). */
    static bool interval(const Result& r, const Diagnostics& d, const double* xs,
                         double& fitted, double& halfConf, double& halfPred);
    /** Residual checks for every sample (out has n entries). */
    static void pointInfo(const Result& r, const Diagnostics& d, const Sample* s, size_t n, PointInfo* out);

    /** Two-sided p-value of Student's t with df degrees of freedom. */
    static double tTwoSidedP(double t, int df);
    /** t such that the two-sided p is 0.05. */
    static double tCrit95(int df);

    /** Index into `fits` (NUM_MODELS entries, indexed by Model) of the
     *  suggested model, or -1 if none fits. MEDMED is never suggested. */
    static int autoSelect(const Result* fits);
};
