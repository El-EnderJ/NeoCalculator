// SPDX-License-Identifier: GPL-3.0-or-later
// Reads requests on stdin, prints the stats engine's answers at full precision
// (STATISTICS-REVAMP-01). Driven by scripts/validate-stats-core.py.
//   d <fn> <a> [<b> [<c>]]        one distribution value
//   s <trim%> <n> x1 w1 ... xn wn  one summary
#include "math/stats/StatsDescriptive.h"
#include "math/stats/StatsDistributions.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace numos::stats;

static double call(const char* f, double a, double b, double c) {
    struct Entry { const char* name; int arity; double (*f1)(double); double (*f2)(double, double);
                   double (*f3)(double, double, double); };
    static const Entry table[] = {
        {"normalPdf", 1, normalPdf, nullptr, nullptr},    {"normalCdf", 1, normalCdf, nullptr, nullptr},
        {"normalSf", 1, normalSf, nullptr, nullptr},      {"normalQuantile", 1, normalQuantile, nullptr, nullptr},
        {"normalIsf", 1, normalIsf, nullptr, nullptr},
        {"tPdf", 2, nullptr, tPdf, nullptr},              {"tCdf", 2, nullptr, tCdf, nullptr},
        {"tSf", 2, nullptr, tSf, nullptr},                {"tQuantile", 2, nullptr, tQuantile, nullptr},
        {"tIsf", 2, nullptr, tIsf, nullptr},
        {"chi2Pdf", 2, nullptr, chi2Pdf, nullptr},        {"chi2Cdf", 2, nullptr, chi2Cdf, nullptr},
        {"chi2Sf", 2, nullptr, chi2Sf, nullptr},          {"chi2Quantile", 2, nullptr, chi2Quantile, nullptr},
        {"chi2Isf", 2, nullptr, chi2Isf, nullptr},
        {"fPdf", 3, nullptr, nullptr, fPdf},              {"fCdf", 3, nullptr, nullptr, fCdf},
        {"fSf", 3, nullptr, nullptr, fSf},                {"fQuantile", 3, nullptr, nullptr, fQuantile},
        {"fIsf", 3, nullptr, nullptr, fIsf},
    };
    for (const Entry& e : table) {
        if (std::strcmp(e.name, f) != 0) continue;
        return e.arity == 1 ? e.f1(a) : e.arity == 2 ? e.f2(a, b) : e.f3(a, b, c);
    }
    return -999;
}

int main() {
    char kind[4], fn[32];
    while (std::scanf("%3s", kind) == 1) {
        if (kind[0] == 'd') {
            double a = 0, b = 0, c = 0;
            std::scanf("%31s %lf %lf %lf", fn, &a, &b, &c);
            std::printf("%.17g\n", call(fn, a, b, c));
        } else if (kind[0] == 's') {
            double trim = 0;
            int n = 0;
            std::scanf("%lf %d", &trim, &n);
            std::vector<Weighted> v(n);
            for (auto& w : v) std::scanf("%lf %lf", &w.x, &w.w);
            const Summary r = summarize(v.data(), v.size(), trim);
            std::printf("ok=%d bad=%d n=%.17g mean=%.17g sum=%.17g sumSq=%.17g s=%.17g sigma=%.17g var=%.17g "
                        "varPop=%.17g se=%.17g min=%.17g q1=%.17g median=%.17g q3=%.17g max=%.17g iqr=%.17g "
                        "range=%.17g trimmed=%.17g skew=%.17g kurt=%.17g modeCount=%d modeFreq=%.17g modes=",
                        r.ok, r.badFrequency, r.n, r.mean, r.sum, r.sumSq, r.s, r.sigma, r.var, r.varPop, r.se,
                        r.min, r.q1, r.median, r.q3, r.max, r.iqr, r.range, r.trimmedMean, r.skew, r.kurt,
                        r.modeCount, r.modeFrequency);
            for (int i = 0; i < r.modeCount && i < Summary::kMaxModes; ++i) std::printf("%s%.17g", i ? "," : "", r.modes[i]);
            std::printf("\n");
        }
        std::fflush(stdout);
    }
    return 0;
}
