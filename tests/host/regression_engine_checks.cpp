// SPDX-License-Identifier: GPL-3.0-or-later
// RegressionEngine host checks (REGRESSION-APP-REVAMP-01).
// Build/run: python scripts/test-regression-engine.py
#include "apps/RegressionEngine.h"
#include <cmath>
#include <cstdio>
#include <string>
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

    // ── Other models (REGRESSION models extension) ──────────────────────────
    using M = RegressionEngine::Model;
    auto fitOf = [](M m, const std::vector<P>& p) { return RegressionEngine::fit(m, p.data(), p.size()); };
    auto params = [&](const char* name, const R& r, std::initializer_list<double> want,
                      double rel = 1e-7, double abs = 1e-7) {
        char d[240];
        int k = 0;
        bool ok = r.ok;
        for (double w : want) { ok = ok && near(r.p[k], w, rel, abs); ++k; }
        std::snprintf(d, sizeof d, "ok=%d p=[%.10g %.10g %.10g %.10g %.10g] r2=%.10g", r.ok,
                      r.p[0], r.p[1], r.p[2], r.p[3], r.p[4], r.r2);
        check(ok, name, d);
    };
    auto sample = [](double x0, double x1, int n, double (*f)(double), double noise = 0) {
        std::vector<P> v;
        for (int i = 0; i < n; ++i) {
            const double x = x0 + (x1 - x0) * i / (n - 1);
            v.push_back({x, f(x) + noise * std::sin(7.31 * i + 0.4)});   // deterministic "noise"
        }
        return v;
    };

    params("cubic exact", fitOf(M::CUBIC, sample(-2, 3, 6, [](double x) { return x * x * x - 2 * x + 1; })),
           {1, 0, -2, 1});
    params("quartic exact", fitOf(M::QUARTIC, sample(-2, 2, 5, [](double x) { return x * x * x * x; })),
           {1, 0, 0, 0, 0});
    {
        const R r = fitOf(M::QUARTIC, sample(2000, 2008, 9, [](double x) {
            const double u = x - 2004; return 0.01 * u * u * u * u - u + 3; }));
        char d[80];
        std::snprintf(d, sizeof d, "fit(2006)=%.10g r2=%.10g", RegressionEngine::evaluate(r, 2006), r.r2);
        check(r.ok && near(RegressionEngine::evaluate(r, 2006), 0.16 - 2 + 3, 1e-6, 1e-4) && near(r.r2, 1, 1e-9),
              "quartic years evaluate", d);
    }
    check(!fitOf(M::QUARTIC, {{1, 1}, {2, 2}, {3, 3}, {4, 4}}).ok, "quartic four points refused");

    const std::vector<P> mm = {{1, 2}, {2, 3}, {3, 5}, {4, 4}, {5, 6}, {6, 8}, {7, 7}, {8, 9}, {9, 11}};
    params("med-med 9 points", fitOf(M::MEDMED, mm), {1, 1});
    std::vector<P> mmOut = mm;
    mmOut[8].y = 100;   // one wild outlier
    params("med-med resists an outlier", fitOf(M::MEDMED, mmOut), {1, 1});
    params("med-med 10 points (3,4,3)", fitOf(M::MEDMED, {{1, 1}, {2, 2}, {3, 3}, {4, 4}, {5, 5},
                                                         {6, 6}, {7, 7}, {8, 8}, {9, 9}, {10, 10}}), {1, 0});

    params("ln exact", fitOf(M::LN, sample(1, 5, 5, [](double x) { return 2 + 3 * std::log(x); })), {2, 3});
    params("exp exact", fitOf(M::EXP, sample(0, 5, 6, [](double x) { return 2 * std::pow(1.5, x); })), {2, 1.5});
    params("power exact", fitOf(M::POWER, sample(1, 5, 5, [](double x) { return 3 * std::pow(x, 1.5); })), {3, 1.5});
    check(fitOf(M::LN, {{0, 1}, {1, 2}, {2, 3}}).status == RegressionEngine::Status::DomainX, "ln x<=0 refused");
    check(fitOf(M::EXP, {{0, 1}, {1, -2}, {2, 3}}).status == RegressionEngine::Status::DomainY, "exp y<=0 refused");
    check(fitOf(M::POWER, {{1, 1}, {-1, 2}, {2, 3}}).status == RegressionEngine::Status::DomainXY, "power x<=0 refused");

    params("sin exact", fitOf(M::SIN, sample(0, 12, 13, [](double x) { return 2 * std::sin(0.5 * x + 1) + 3; })),
           {2, 0.5, 1, 3}, 1e-6, 1e-6);
    params("sin monthly temperatures",
           fitOf(M::SIN, sample(1, 12, 12, [](double x) { return 15 + 10 * std::sin(0.5235987756 * x - 2); })),
           {10, 0.5235987756, -2, 15}, 1e-6, 1e-6);
    params("sin years", fitOf(M::SIN, sample(2000, 2011, 12, [](double x) { return 4 * std::sin(1.1 * x) - 1; })),
           {4, 1.1, 0, -1}, 1e-6, 1e-6);
    params("logistic exact", fitOf(M::LOGISTIC, sample(0, 10, 11, [](double x) { return 100 / (1 + 5 * std::exp(-0.8 * x)); })),
           {5, 0.8, 100}, 1e-6, 1e-6);
    {
        const R r = fitOf(M::LOGISTIC, sample(1990, 2030, 11, [](double x) {
            return 300 / (1 + 2 * std::exp(-0.05 * (x - 2000))); }));
        char d[120];
        std::snprintf(d, sizeof d, "ok=%d a=%.6g b=%.10g c=%.10g fit(2010)=%.10g", r.ok, r.p[0], r.p[1], r.p[2],
                      RegressionEngine::evaluate(r, 2010));
        check(r.ok && near(r.p[1], 0.05, 1e-6) && near(r.p[2], 300, 1e-6) &&
              near(RegressionEngine::evaluate(r, 2010), 300 / (1 + 2 * std::exp(-0.5)), 1e-6),
              "logistic years", d);
    }

    // Statistics: adjusted R², s, AICc/BIC availability.
    {
        const R r = lin({{1, 1}, {2, 4}, {3, 9}, {4, 16}});
        char d[160];
        std::snprintf(d, sizeof d, "adj=%.10g s=%.10g hasAicc=%d bic=%.6g", r.adjR2, r.s, r.hasAicc, r.bic);
        // adj = 1 − (1 − 0.9689922)·3/2; s = sqrt(SSE/2), SSE = 4 (residuals 1,−1,−1,1)
        check(r.hasAdjR2 && near(r.adjR2, 1 - (1 - 0.968992248062) * 1.5, 1e-9) && near(r.s, std::sqrt(4.0 / 2), 1e-9) &&
              !r.hasAicc, "linear adjusted R2 and s", d);
    }

    // ── Inference (references: numpy/scipy, exact fractions for the years case) ──
    using S = RegressionEngine::Sample;
    using D = RegressionEngine::Diagnostics;
    using PI = RegressionEngine::PointInfo;
    auto toS = [](const std::vector<P>& p) {
        std::vector<S> v;
        for (const P& q : p) v.push_back({{q.x, 0, 0}, q.y});
        return v;
    };
    auto val = [&](const char* name, double got, double want, double rel = 1e-9, double abs = 1e-12) {
        char d[120];
        std::snprintf(d, sizeof d, "got=%.15g want=%.15g", got, want);
        check(near(got, want, rel, abs), name, d);
    };
    val("t crit df=1", RegressionEngine::tCrit95(1), 12.706204736174694, 1e-9);
    val("t crit df=2", RegressionEngine::tCrit95(2), 4.302652729749462, 1e-9);
    val("t crit df=5", RegressionEngine::tCrit95(5), 2.570581835636315, 1e-9);
    val("t crit df=30", RegressionEngine::tCrit95(30), 2.0422724563012378, 1e-9);
    val("t p(2.5, 7)", RegressionEngine::tTwoSidedP(2.5, 7), 0.04099221858575289, 1e-9);

    {   // D1: line with one outlier at x = 8.
        const std::vector<P> d1 = {{1, 3.3}, {2, 4.8}, {3, 7.1}, {4, 8.6}, {5, 11.2},
                                   {6, 13.1}, {7, 14.7}, {8, 21.0}, {9, 19.2}, {10, 20.9}};
        const auto s1 = toS(d1);
        const R r = RegressionEngine::fit(M::LINEAR, s1.data(), s1.size());
        D d;
        check(RegressionEngine::diagnose(r, s1.data(), s1.size(), d) && !d.approximate && d.df == 8, "D1 diagnose");
        val("D1 slope", d.est[0], 2.114545454545454);
        val("D1 se slope", d.se[0], 0.145052474593421, 1e-9);
        val("D1 se intercept", d.se[1], 0.900026935623865, 1e-9);
        val("D1 t slope", d.t[0], 14.577796486909213, 1e-9);
        val("D1 p slope", d.pval[0], 4.807170893996229e-07, 1e-7, 1e-20);
        val("D1 p intercept", d.pval[1], 0.4229666066418388, 1e-8);
        val("D1 s", r.s, 1.317504528196462);
        double f, hc, hp;
        const double x55[3] = {5.5, 0, 0}, x12[3] = {12, 0, 0};
        check(RegressionEngine::interval(r, d, x55, f, hc, hp), "D1 interval 5.5");
        val("D1 conf 5.5", hc, 0.9607539933762436, 1e-8);
        val("D1 pred 5.5", hp, 3.1864605118645972, 1e-8);
        RegressionEngine::interval(r, d, x12, f, hc, hp);
        val("D1 fit 12", f, 26.134545454545453);
        val("D1 conf 12", hc, 2.377009476079432, 1e-8);
        val("D1 pred 12", hp, 3.857545386285871, 1e-8);
        PI info[10];
        RegressionEngine::pointInfo(r, d, s1.data(), s1.size(), info);
        val("D1 leverage 0", info[0].leverage, 0.345454545454545, 1e-9);
        val("D1 stud 7", info[7].stud, 2.778650364661184, 1e-9);
        val("D1 cook 7", info[7].cook, 0.8231839618452949, 1e-9);
        int outl = 0, lev = 0, infl = 0;
        for (const PI& q : info) { outl += q.outlier; lev += q.highLeverage; infl += q.influential; }
        check(info[7].outlier && info[7].influential && outl == 1 && infl == 1 && lev == 0, "D1 flags: only x=8");
    }
    {   // D2: quadratic on years; raw-x standard errors from exact rational arithmetic.
        std::vector<S> s2;
        const int e[10] = {3, -2, 1, -4, 2, 1, -3, 4, 2, -1};
        for (int i = 0; i < 10; ++i) s2.push_back({{2000.0 + i, 0, 0}, 0.5 * i * i + 3 * i + 7 + e[i] / 10.0});
        const R r = RegressionEngine::fit(M::QUADRATIC, s2.data(), s2.size());
        D d;
        RegressionEngine::diagnose(r, s2.data(), s2.size(), d);
        val("D2 a", r.p[0], 0.5060606060606061, 1e-8);
        val("D2 se a", d.se[0], 0.012942926614082735, 1e-7);
        val("D2 se b", d.se[1], 51.88820312695298, 1e-7);
        val("D2 se c", d.se[2], 52004.87586802255, 1e-7);
    }
    {   // D3: multiple regression on two predictors.
        const double x1[8] = {1, 2, 3, 4, 5, 6, 7, 8}, x2[8] = {2, 1, 4, 3, 6, 5, 8, 9};
        const double y[8] = {3.1, 3.9, 7.2, 7.8, 11.1, 11.9, 15.2, 16.8};
        std::vector<S> s3;
        for (int i = 0; i < 8; ++i) s3.push_back({{x1[i], x2[i], 0}, y[i]});
        const R r = RegressionEngine::fit(M::MULTI, s3.data(), s3.size(), 2);
        params("D3 multi coefficients", r, {1.361764705882353, 0.615686274509804, 0.572549019607844}, 1e-9, 1e-12);
        D d;
        check(RegressionEngine::diagnose(r, s3.data(), s3.size(), d) && d.df == 5, "D3 diagnose");
        val("D3 se x1", d.se[0], 0.058369160195913, 1e-9);
        val("D3 se x2", d.se[1], 0.05077636397767, 1e-9);
        val("D3 se const", d.se[2], 0.106854649810302, 1e-9);
        val("D3 p const", d.pval[2], 3.043776743752239e-03, 1e-7);
        double f, hc, hp;
        const double at[3] = {4.5, 4.5, 0};
        RegressionEngine::interval(r, d, at, f, hc, hp);
        val("D3 fit", f, 9.47107843137255);
        val("D3 conf", hc, 0.12876483345643985, 1e-8);
        val("D3 pred", hp, 0.37510675740240174, 1e-8);
        PI info[8];
        RegressionEngine::pointInfo(r, d, s3.data(), s3.size(), info);
        val("D3 stud 7", info[7].stud, -2.046652428148551, 1e-8);
        check(info[7].outlier && info[7].influential && !info[0].outlier, "D3 flags");
        std::vector<S> col = s3;
        for (S& q : col) q.x[1] = 2 * q.x[0] + 1;
        check(RegressionEngine::fit(M::MULTI, col.data(), col.size(), 2).status == RegressionEngine::Status::Collinear,
              "multi collinear refused");
        check(RegressionEngine::fit(M::MULTI, s3.data(), 3, 2).status == RegressionEngine::Status::FewPoints,
              "multi three points refused");
    }
    {   // D4: exponential fitted on ln y; no inference for it yet.
        const std::vector<P> d4 = {{0, 3.153813289128072}, {1, 4.075871240903734}, {2, 5.998783879357323},
                                   {3, 7.909218663101922}, {4, 11.875782412907489}, {5, 16.29687663185626},
                                   {6, 22.14132359344635}, {7, 32.91465321257171}};
        const auto s4 = toS(d4);
        const R r = RegressionEngine::fit(M::EXP, s4.data(), s4.size());
        D d;
        check(!RegressionEngine::diagnose(r, s4.data(), s4.size(), d), "D4 exp has no SE/t/p");
        val("D4 a", r.p[0], 3.0200668150620573, 1e-10);
        val("D4 b", r.p[1], 1.4003333730190224, 1e-10);
        const R rp = RegressionEngine::fit(M::POWER, s4.data() + 1, s4.size() - 1);
        check(rp.ok && !RegressionEngine::diagnose(rp, s4.data() + 1, s4.size() - 1, d), "D4 power has no SE/t/p");
        PI info[8];
        RegressionEngine::pointInfo(r, d, s4.data(), s4.size(), info);
        int lev = 0;
        for (int i = 0; i < 8; ++i) lev += info[i].highLeverage + info[i].influential;
        check(lev == 0 && info[0].leverage == 0.0, "D4 exp: residual flags only");
    }
    {   // Med-Med has no inference; its outlier is still flagged from s.
        const auto s5 = toS(mmOut);
        const R r = RegressionEngine::fit(M::MEDMED, s5.data(), s5.size());
        D d;
        PI info[9];
        check(!RegressionEngine::diagnose(r, s5.data(), s5.size(), d), "med-med has no SE/t/p");
        RegressionEngine::pointInfo(r, d, s5.data(), s5.size(), info);
        check(info[8].outlier && !info[0].outlier, "med-med outlier flagged");
    }
    {   // Exact fit: rounding residuals never raise flags.
        const auto s6 = toS(sample(0, 10, 11, [](double x) { return 0.1 * x + 0.7; }));
        const R r = RegressionEngine::fit(M::LINEAR, s6.data(), s6.size());
        D d;
        PI info[11];
        RegressionEngine::diagnose(r, s6.data(), s6.size(), d);
        RegressionEngine::pointInfo(r, d, s6.data(), s6.size(), info);
        int flags = 0;
        for (const PI& q : info) flags += q.outlier + q.influential;
        check(flags == 0, "exact fit raises no residual flags");
    }

    // ── Years: a·bˣ and the logistic's a do not fit in a double ────────────
    {
        const auto ey = sample(2000, 2010, 11, [](double x) { return 5 * std::pow(1.6, x - 2000); });
        const R r = fitOf(M::EXP, ey);
        char d[120];
        std::snprintf(d, sizeof d, "ok=%d lnA=%.10g b=%.10g fit(2005)=%.10g", r.ok, r.lnA, r.p[1],
                      RegressionEngine::evaluate(r, 2005));
        check(r.ok && RegressionEngine::aExtreme(r) && near(r.p[1], 1.6, 1e-9) &&
              near(RegressionEngine::evaluate(r, 2005), 5 * std::pow(1.6, 5), 1e-9), "exp years, a below 1e-99", d);
        const auto ss = toS(ey);
        D dg;
        check(!RegressionEngine::diagnose(r, ss.data(), ss.size(), dg) && RegressionEngine::aExtreme(r) &&
              std::isfinite(r.lnA), "exp years keeps ln a");
    }
    {
        const auto ly = sample(1995, 2025, 16, [](double x) { return 1000 / (1 + 50 * std::exp(-0.5 * (x - 2000))); });
        const R r = fitOf(M::LOGISTIC, ly);
        char d[120];
        std::snprintf(d, sizeof d, "ok=%d lnA=%.10g b=%.10g c=%.10g", r.ok, r.lnA, r.p[1], r.p[2]);
        check(r.ok && RegressionEngine::aExtreme(r) && near(r.p[1], 0.5, 1e-6) && near(r.p[2], 1000, 1e-6) &&
              near(RegressionEngine::evaluate(r, 2010), 1000 / (1 + 50 * std::exp(-5.0)), 1e-6) &&
              r.shape == RegressionEngine::Shape::Ok, "logistic years, a above 1e99", d);
    }

    // ── Shapes the data does not show ──────────────────────────────────────
    {
        const auto ex = sample(0, 6, 12, [](double x) { return 2 * std::pow(1.7, x); }, 0.05);
        check(fitOf(M::LOGISTIC, ex).shape == RegressionEngine::Shape::NoLevelling, "logistic on growth: no levelling");
        check(fitOf(M::SIN, ex).shape == RegressionEngine::Shape::UnderOneCycle, "sinusoid on growth: under one cycle");
        check(fitOf(M::SIN, sample(0, 12, 16, [](double x) { return 2 * std::sin(1.3 * x) + 5; }, 0.05)).shape ==
              RegressionEngine::Shape::Ok, "sinusoid with cycles: shape ok");
    }

    // Auto: the simplest model with the highest accuracy.
    auto autoPick = [&](const std::vector<P>& p) {
        R fits[RegressionEngine::NUM_MODELS];
        for (int m = 0; m < RegressionEngine::NUM_MODELS; ++m) fits[m] = fitOf(static_cast<M>(m), p);
        const int k = RegressionEngine::autoSelect(fits);
        return k < 0 ? "none" : RegressionEngine::name(static_cast<M>(k));
    };
    auto expectAuto = [&](const char* name, const std::vector<P>& p, const char* want) {
        const char* got = autoPick(p);
        char d[80];
        std::snprintf(d, sizeof d, "picked %s", got);
        check(std::string(got) == want, name, d);
    };
    expectAuto("auto line", sample(0, 10, 12, [](double x) { return 3 * x - 2; }, 0.05), "Linear");
    expectAuto("auto parabola", sample(-5, 5, 12, [](double x) { return x * x - 3; }, 0.05), "Quadratic");
    expectAuto("auto exponential", sample(0, 6, 12, [](double x) { return 2 * std::pow(1.7, x); }, 0.05), "Exponential");
    expectAuto("auto sinusoid", sample(0, 12, 16, [](double x) { return 2 * std::sin(1.3 * x) + 5; }, 0.05), "Sinusoidal");
    expectAuto("auto logistic", sample(0, 12, 14, [](double x) { return 50 / (1 + 30 * std::exp(-0.9 * x)); }, 0.05), "Logistic");
    expectAuto("auto exact line", sample(0, 10, 8, [](double x) { return 2 * x + 1; }), "Linear");
    expectAuto("auto power", sample(1, 8, 12, [](double x) { return 3 * std::pow(x, 0.6); }, 0.02), "Power");
    expectAuto("auto logarithmic", sample(1, 30, 12, [](double x) { return 4 + 2 * std::log(x); }, 0.02), "Logarithmic");
    expectAuto("auto cubic", sample(-3, 3, 14, [](double x) { return x * x * x - 4 * x + 1; }, 0.05), "Cubic");
    expectAuto("auto exact parabola", sample(-3, 3, 9, [](double x) { return 2 * x * x - x; }), "Quadratic");
    {
        R fits[RegressionEngine::NUM_MODELS];
        std::vector<S> mv;
        for (int i = 0; i < 12; ++i) {
            const double a = i, b = (i * 7) % 5;
            mv.push_back({{a, b, 0}, 2 * a - 3 * b + 1 + 0.05 * std::sin(3.1 * i)});
        }
        for (int m = 0; m < RegressionEngine::NUM_MODELS; ++m)
            fits[m] = RegressionEngine::fit(static_cast<M>(m), mv.data(), mv.size(), 2);
        const int k = RegressionEngine::autoSelect(fits);
        check(k == static_cast<int>(M::MULTI), "auto multiple", k >= 0 ? RegressionEngine::name(static_cast<M>(k)) : "none");
    }
    expectAuto("auto few points: y = x^2 is a 2-parameter power", {{1, 1}, {2, 4}, {3, 9}}, "Power");

    std::printf("SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
