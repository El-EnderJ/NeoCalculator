// SPDX-License-Identifier: GPL-3.0-or-later
// Host checks of the random samples of the Probability app
// (PROBABILITY-REVAMP-01, 5D): every law against its own distribution function.
#include "math/stats/StatsSample.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace numos::stats;

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    if (ok) ++g_pass; else { ++g_fail; std::printf("FAIL %s\n", what); }
}

int main() {
    using K = ProbKind;
    const struct { ProbModel m; const char* name; } laws[] = {
        {{K::BINOMIAL, {20, .5}}, "B(20, .5)"}, {{K::BINOMIAL, {10, .03}}, "B(10, .03)"}, {{K::BINOMIAL, {1e6, .5}}, "B(1e6, .5)"}, {{K::BINOMIAL, {1e6, 1e-6}}, "B(1e6, 1e-6)"},
        {{K::GEOMETRIC, {.2}}, "G(.2)"}, {{K::GEOMETRIC, {1e-9}}, "G(1e-9)"}, {{K::HYPERGEOMETRIC, {50, 5, 10}}, "H(50, 5, 10)"}, {{K::HYPERGEOMETRIC, {1e6, 5e5, 5e5}}, "H(1e6, ...)"},
        {{K::HYPERGEOMETRIC, {10, 7, 6}}, "H(10, 7, 6)"}, {{K::POISSON, {4}}, "Po(4)"}, {{K::POISSON, {9.9}}, "Po(9.9)"}, {{K::POISSON, {10.1}}, "Po(10.1)"}, {{K::POISSON, {1e6}}, "Po(1e6)"}, {{K::POISSON, {.01}}, "Po(.01)"},
        {{K::NEGBINOMIAL, {3, .4}}, "NB(3, .4)"}, {{K::NEGBINOMIAL, {1e5, .5}}, "NB(1e5, .5)"}, {{K::NEGBINOMIAL, {200, 1e-6}}, "NB(200, 1e-6)"},
        {{K::UNIFORM, {-3, 7.5}}, "U(-3, 7.5)"}, {{K::EXPONENTIAL, {.5}}, "Exp(.5)"}, {{K::NORMAL, {100, 15}}, "N(100, 15)"}, {{K::NORMAL, {1e9, 1}}, "N(1e9, 1)"},
        {{K::STUDENT, {1}}, "t(1)"}, {{K::STUDENT, {9}}, "t(9)"}, {{K::CHI2, {1}}, "chi2(1)"}, {{K::CHI2, {10}}, "chi2(10)"}, {{K::CHI2, {1e5}}, "chi2(1e5)"},
        {{K::FISHER, {5, 10}}, "F(5, 10)"}, {{K::FISHER, {1, 1}}, "F(1, 1)"}, {{K::GAMMA, {2, 1}}, "Ga(2, 1)"}, {{K::GAMMA, {.1, 1}}, "Ga(.1, 1)"}, {{K::GAMMA, {1e5, 3}}, "Ga(1e5, 3)"},
        {{K::BETA, {2, 3}}, "Be(2, 3)"}, {{K::BETA, {.5, .5}}, "Be(.5, .5)"}, {{K::BETA, {.1, 5}}, "Be(.1, 5)"}, {{K::WEIBULL, {2, 10}}, "W(2, 10)"}, {{K::WEIBULL, {.1, 1}}, "W(.1, 1)"},
        {{K::LOGNORMAL, {0, 1}}, "LN(0, 1)"}, {{K::LOGNORMAL, {3, .25}}, "LN(3, .25)"}};
    PsDoubles v, all;
    double slowest = 0;
    int samples = 0, above = 0;
    for (const auto& l : laws) {
        check(checkModel(l.m).ok(), l.name);
        double lo, hi;
        probSupport(l.m, lo, hi);
        all.clear();
        const uint32_t own = 1000 * static_cast<uint32_t>(samples);   // its own seeds, or the laws would deviate together
        for (uint32_t seed = own + 1; seed <= own + 20; ++seed) {
            const auto t0 = std::chrono::steady_clock::now();
            drawSample(l.m, 1000, seed, v);
            slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            all.insert(all.end(), v.begin(), v.end());
        }
        bool inside = true;
        for (double x : all) inside = inside && x >= lo && x <= hi && std::isfinite(x) && !(x == 0 && std::signbit(x)) && (!probDiscrete(l.m.kind) || x == std::floor(x));
        check(inside, l.name);
        // Kolmogorov–Smirnov with 20 000 values: 1.95/√n is passed by chance once in a thousand.
        std::sort(all.begin(), all.end());
        const double n = static_cast<double>(all.size());
        double worst = 0;
        for (size_t i = 0; i < all.size();) {
            size_t j = i;
            while (j < all.size() && all[j] == all[i]) ++j;
            // The rounding of a continuous value moves it by up to half a unit: both sides are compared at the value itself.
            const double below = probDiscrete(l.m.kind) ? probLower(l.m, all[i] - 1) : probLower(l.m, all[i]);
            worst = std::max({worst, std::fabs(static_cast<double>(j) / n - probLower(l.m, all[i])), std::fabs(static_cast<double>(i) / n - below)});
            i = j;
        }
        const double limit = 1.95 / std::sqrt(n);
        if (worst > limit) std::printf("%s: D = %.5f, limit %.5f\n", l.name, worst, limit);
        ++samples;
        above += worst > 1.36 / std::sqrt(n);   // expected in 5 % of the laws
        check(worst <= limit, "the sample follows its distribution");
    }
    check(above <= 6, "not too many laws near the limit");
    PsDoubles again;
    drawSample(laws[0].m, 50, 7, v);
    drawSample(laws[0].m, 50, 7, again);
    check(v == again, "the same seed, the same sample");
    drawSample(laws[0].m, 50, 8, again);
    check(!(v == again), "another seed, another sample");
    const auto only = [&](const ProbModel& m, double x, const char* what) { drawSample(m, 5, 1, v); check(std::all_of(v.begin(), v.end(), [&](double y) { return y == x; }), what); };
    only({K::BINOMIAL, {20, 0}}, 0, "B(20, 0)");
    only({K::BINOMIAL, {20, 1}}, 20, "B(20, 1)");
    only({K::GEOMETRIC, {1}}, 1, "G(1)");
    only({K::NEGBINOMIAL, {4, 1}}, 4, "NB(4, 1)");
    only({K::HYPERGEOMETRIC, {10, 4, 10}}, 4, "H(10, 4, 10)");
    // The ends of what the app accepts.
    for (const ProbModel& m : {ProbModel{K::NEGBINOMIAL, {1e5, 1e-9}}, ProbModel{K::NEGBINOMIAL, {1, 1e-9}}, ProbModel{K::POISSON, {1e-9}}, ProbModel{K::BINOMIAL, {1e6, 1 - 1e-9}}, ProbModel{K::HYPERGEOMETRIC, {1e6, 1, 1}},
                               ProbModel{K::WEIBULL, {.1, 1e100}}, ProbModel{K::WEIBULL, {1000, 1}}, ProbModel{K::LOGNORMAL, {100, 10}}, ProbModel{K::GAMMA, {.1, 1e90}}, ProbModel{K::BETA, {1e5, 1e5}}, ProbModel{K::BETA, {.1, .1}},
                               ProbModel{K::NORMAL, {1e99, 1e90}}, ProbModel{K::UNIFORM, {-1e100, 1e100}}, ProbModel{K::EXPONENTIAL, {1e100}}, ProbModel{K::FISHER, {1, 1e5}}}) {
        double lo, hi;
        probSupport(m, lo, hi);
        const auto t0 = std::chrono::steady_clock::now();
        drawSample(m, 1000, 3, v);
        slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        if (!checkModel(m).ok()) std::printf("refused: law %d\n", static_cast<int>(m.kind));
        check(checkModel(m).ok() && std::all_of(v.begin(), v.end(), [&](double x) { return std::isfinite(x) && x >= lo && x <= hi; }), "an extreme law");
    }
    std::printf("slowest sample of 1000: %.2f ms; %d of %d laws beyond the 5 %% line\n%d checks, %d failed\n", slowest, above, samples, g_pass + g_fail, g_fail);
    return g_fail ? 1 : 0;
}
