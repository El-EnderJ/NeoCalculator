// SPDX-License-Identifier: GPL-3.0-or-later
// Continuous distributions for the Statistics app (STATISTICS-REVAMP-01).
// Pure C++, checked on the PC against scipy.stats (scripts/validate-stats-core.py).
//
// Every distribution has pdf, cdf (lower tail), sf (upper tail, computed
// directly so tiny tail areas keep their digits), quantile (inverse of cdf) and
// isf (inverse of sf). Bad parameters or probabilities outside [0, 1] give NaN.
#pragma once

namespace numos::stats {

// Special functions.
// Stirling's error: ln Γ(x) − [(x − ½) ln x − x + ln √(2π)].
double stirlingDelta(double x);
// x ln(x / m) + m − x without cancellation when x ≈ m (Loader 2000).
double bd0(double x, double m);
double lnBeta(double a, double b);
// Regularized incomplete gamma: P(a, x) and Q(a, x) = 1 − P, each computed
// directly on the side where it is small.
double gammaP(double a, double x);
double gammaQ(double a, double x);
// Regularized incomplete beta I_x(a, b) and its complement 1 − I_x(a, b);
// pass y = 1 − x exactly when it is known (avoids cancellation near x = 1).
double betaI(double a, double b, double x, double y);
double betaIc(double a, double b, double x, double y);

// Beta(a, b) on [0, 1].
double betaPdf(double x, double a, double b);
double betaCdf(double x, double a, double b);
double betaSf(double x, double a, double b);
double betaQuantile(double p, double a, double b);
double betaIsf(double q, double a, double b);

double normalPdf(double z);
double normalCdf(double z);
double normalSf(double z);
double normalQuantile(double p);
double normalIsf(double q);

double tPdf(double t, double df);
double tCdf(double t, double df);
double tSf(double t, double df);
double tQuantile(double p, double df);
double tIsf(double q, double df);

double chi2Pdf(double x, double df);
double chi2Cdf(double x, double df);
double chi2Sf(double x, double df);
double chi2Quantile(double p, double df);
double chi2Isf(double q, double df);

double fPdf(double x, double df1, double df2);
double fCdf(double x, double df1, double df2);
double fSf(double x, double df1, double df2);
double fQuantile(double p, double df1, double df2);
double fIsf(double q, double df1, double df2);

}  // namespace numos::stats
