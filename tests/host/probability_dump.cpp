// SPDX-License-Identifier: GPL-3.0-or-later
// Reads requests on stdin and prints the probability engine's answers at full
// precision (PROBABILITY-REVAMP-01). Driven by scripts/validate-probability.py.
//   <fn> <kind> <par0> <par1> <par2> <x> <y>
// With "--time" each request is repeated and the time per call is added.
#include "math/stats/StatsProbability.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

using namespace numos::stats;

static ProbModel model;
static double x, y;

static double call(const std::string& fn) {
    if (fn == "mass") return probMass(model, x);
    if (fn == "lower") return probLower(model, x);
    if (fn == "upper") return probUpper(model, x);
    if (fn == "between") return probBetween(model, x, y);
    if (fn == "invLeft") return probInverseLeft(model, x).hi;
    if (fn == "invLeftReached") return probInverseLeft(model, x).reached;
    if (fn == "invRight") return probInverseRight(model, x).lo;
    if (fn == "invRightReached") return probInverseRight(model, x).reached;
    if (fn == "centralLo") return probInverseCentral(model, x).lo;
    if (fn == "centralHi") return probInverseCentral(model, x).hi;
    if (fn == "centralReached") return probInverseCentral(model, x).reached;
    if (fn == "mean") return probMoments(model).mean;
    if (fn == "var") return probMoments(model).variance;
    if (fn == "sd") return probMoments(model).sd;
    if (fn == "error") return static_cast<double>(checkModel(model).error);
    if (fn == "errorParam") return checkModel(model).param;
    if (fn == "sigma") return solveNormalSigma(model.par[0], x, y, false).value;
    if (fn == "sigmaRight") return solveNormalSigma(model.par[0], x, y, true).value;
    if (fn == "mu") return solveNormalMu(model.par[1], x, y, false).value;
    if (fn == "trials") return solveBinomialN(x, model.par[1], y).n;
    if (fn == "trialsReached") return solveBinomialN(x, model.par[1], y).reached;
    if (fn == "approxLE") return approximate(model, ApproxMethod::NORMAL, ProbQuestion::LE, x, y).approx;
    if (fn == "approxBetween") return approximate(model, ApproxMethod::NORMAL, ProbQuestion::BETWEEN, x, y).approx;
    if (fn == "approxEQ") return approximate(model, ApproxMethod::NORMAL, ProbQuestion::EQUAL, x, y).approx;
    if (fn == "approxPlain") return approximate(model, ApproxMethod::NORMAL_PLAIN, ProbQuestion::LE, x, y).approx;
    if (fn == "approxPoisson") return approximate(model, ApproxMethod::POISSON, ProbQuestion::LE, x, y).approx;
    if (fn == "approxHyper") return approximate(model, ApproxMethod::BINOMIAL, ProbQuestion::LE, x, y).approx;
    if (fn == "solveLE") return solveParameter(model.kind, model.par[0], x, y, false).value;
    if (fn == "solveGE") return solveParameter(model.kind, model.par[0], x, y, true).value;
    if (fn == "outerLo") return probInverseOuter(model, x).lo;
    if (fn == "outerHi") return probInverseOuter(model, x).hi;
    if (fn == "askLT") return probAsk(model, ProbQuestion::LT, x, y).value;
    if (fn == "askGT") return probAsk(model, ProbQuestion::GT, x, y).value;
    if (fn == "askOpen") return probAsk(model, ProbQuestion::BETWEEN_OPEN, x, y).value;
    if (fn == "askLEc") return probAsk(model, ProbQuestion::LE, x, y).complement;
    return -999;
}

int main(int argc, char** argv) {
    const bool timed = argc > 1 && std::strcmp(argv[1], "--time") == 0;
    char fn[32];
    int kind = 0;
    while (std::scanf("%31s %d %lf %lf %lf %lf %lf", fn, &kind, &model.par[0], &model.par[1], &model.par[2], &x, &y) == 7) {
        model.kind = static_cast<ProbKind>(kind);
        const double v = call(fn);
        if (!timed) { std::printf("%.17g\n", v); continue; }
        using clock = std::chrono::steady_clock;
        int n = 0;
        volatile double sink = 0;
        const auto t0 = clock::now();
        double us = 0;
        do { sink = sink + call(fn); ++n; us = std::chrono::duration<double, std::micro>(clock::now() - t0).count(); } while (us < 3000);
        std::printf("%.17g %.4f\n", v, us / n);
    }
}
