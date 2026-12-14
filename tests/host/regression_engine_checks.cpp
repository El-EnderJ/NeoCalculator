// SPDX-License-Identifier: GPL-3.0-or-later
// RegressionEngine host checks (REGRESSION-APP-REVAMP-01).
// Build/run: python scripts/test-regression-engine.py
#include "apps/RegressionEngine.h"
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int g_pass = 0, g_fail = 0;
using P = RegressionEngine::Point;
using R = RegressionEngine::Result;

void check(bool ok, const char* name, const char* detail = "") {
    std::printf("%s %s %s\n", ok ? "PASS" : "FAIL", name, detail);
    (ok ? g_pass : g_fail)++;
}
bool near(double a, double b, double rel = 1e-9, double abs = 1e-9) {
    return std::fabs(a - b) <= abs + rel * std::fabs(b);
}
void coef(const char* name, const R& r, double a, double b, double c, double r2,
          double rel = 1e-9, double abs = 1e-9) {
    char d[200];
    std::snprintf(d, sizeof d, "ok=%d a=%.12g b=%.12g c=%.12g r2=%.12g", r.ok, r.a, r.b, r.c, r.r2);
    check(r.ok && near(r.a, a, rel, abs) && near(r.b, b, rel, abs) && near(r.c, c, rel, abs) &&
          near(r.r2, r2, 1e-6, 1e-6), name, d);
}
R lin(const std::vector<P>& p) { return RegressionEngine::fitLinear(p.data(), p.size()); }
R quad(const std::vector<P>& p) { return RegressionEngine::fitQuadratic(p.data(), p.size()); }
}  // namespace

int main() {
    // Exact and textbook fits.
    coef("linear exact y=2x+1", lin({{1, 3}, {2, 5}, {3, 7}}), 2, 1, 0, 1);
    coef("linear on y=x^2 data", lin({{1, 1}, {2, 4}, {3, 9}, {4, 16}}), 5, -5, 0, 0.968992248);
    coef("linear negative slope", lin({{0, 4}, {1, 2}, {2, 0}}), -2, 4, 0, 1);
    coef("linear horizontal", lin({{1, 3}, {2, 3}, {5, 3}}), 0, 3, 0, 1);
    coef("quadratic exact y=x^2", quad({{1, 1}, {2, 4}, {3, 9}, {4, 16}}), 1, 0, 0, 1);
    coef("quadratic exact y=-x^2+2x-3",
         quad({{-2, -11}, {0, -3}, {1, -2}, {3, -6}}), -1, 2, -3, 1);
    coef("quadratic noisy", quad({{0, 1.1}, {1, 1.9}, {2, 5.2}, {3, 9.8}, {4, 17.1}}),
         1.02142857142857, -0.0957142857142857, 1.08285714285714, 0.999421697515, 1e-9, 1e-9);  // numpy.polyfit

    // Scale: years and tiny x.
    std::vector<P> years;
    for (int k = 0; k <= 5; ++k) years.push_back({2000.0 + k, 0.5 * k * k + 3 * k + 7});
    coef("quadratic years 2000..2005", quad(years), 0.5, -1997, 1994007, 1, 1e-7, 1e-6);
    {
        const R r = quad(years);
        char d[80];
        std::snprintf(d, sizeof d, "fit(2003)=%.12g", RegressionEngine::evaluate(r, 2003));
        check(near(RegressionEngine::evaluate(r, 2003), 20.5, 1e-9, 1e-6), "quadratic years evaluate", d);
    }
    coef("linear tiny x 1e-8", lin({{1e-8, 1 + 2e-8}, {2e-8, 1 + 4e-8}, {3e-8, 1 + 6e-8}}), 2, 1, 0, 1);
    coef("linear large x 1e6", lin({{1e6, 3}, {2e6, 5}, {3e6, 7}}), 2e-6, 1, 0, 1, 1e-9, 1e-12);
    coef("quadratic tiny x 1e-4",
         quad({{1e-4, 1e-8}, {2e-4, 4e-8}, {3e-4, 9e-8}}), 1, 0, 0, 1, 1e-6, 1e-12);

    // No fit.
    check(!lin({{1, 1}}).ok, "linear one point refused");
    check(!lin({{2, 1}, {2, 5}, {2, 7}}).ok, "linear same x refused");
    check(!lin({{1e6, 1}, {1e6, 5}}).ok, "linear same large x refused");
    check(!quad({{1, 1}, {2, 4}}).ok, "quadratic two points refused");
    check(!quad({{1, 1}, {2, 4}, {1, 2}, {2, 3}}).ok, "quadratic two distinct x refused");
    check(!quad({{2000, 1}, {2001, 4}, {2000, 2}}).ok, "quadratic two distinct large x refused");
    check(!lin({{1, NAN}, {2, 3}}).ok, "linear NaN refused");

    std::printf("SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
