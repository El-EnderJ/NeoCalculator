#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the Probability engine against mpmath and scipy (PROBABILITY-REVAMP-01).

    python scripts/validate-probability.py [--out DIR] [--cxx g++]

Needs scipy and mpmath. Every reference is computed by mpmath with 34 digits
from the exact value of the same doubles, by a method the engine does not use:
the discrete tails are sums of exact masses (the engine uses incomplete beta and
gamma functions) and each inverse is checked with a Newton step at 34 digits.
scipy is a second opinion in the ordinary range. Writes table.csv (one row per
comparison) and summary.md, prints every FAIL and exits 1 if there is one.

Classes and targets (relative error): anchor and typical 1e-10, boundary 1e-10,
large parameters 1e-10, narrow intervals 1e-10, tails down to 1e-15 1e-8,
tails beyond (down to ~1e-300) 1e-8.
"""
import argparse, collections, csv, math, multiprocessing, os, shutil, subprocess, sys, time
from pathlib import Path

import mpmath as mp

ROOT = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'probability-revamp' / 'validate')
ap.add_argument('--only', help='one distribution, e.g. Binomial')
ap.add_argument('--limit', type=float, default=100, help='seconds before a stuck reference is reported')
ap.add_argument('--cxx', default=shutil.which('g++') or 'C:/mingw64/bin/g++.exe')
mp.mp.dps = 34
M = mp.mpf
TINY = M(10) ** -22   # a term this small no longer matters
KINDS = ['Binomial', 'Geometric', 'Hypergeometric', 'Poisson', 'NegBinomial', 'Uniform', 'Exponential', 'Normal',
         'Student', 'Chi2', 'F', 'Gamma', 'Beta', 'Weibull', 'Lognormal']
BIN, GEO, HYP, POI, NB, UNI, EXP, NOR, STU, CHI, FIS, GAM, BET, WEI, LOG = range(15)
PARAMS = {BIN: ('n', 'p'), GEO: ('p',), HYP: ('N', 'K', 'n'), POI: ('λ',), NB: ('r', 'p'), UNI: ('a', 'b'),
          EXP: ('λ',), NOR: ('μ', 'σ'), STU: ('ν',), CHI: ('ν',), FIS: ('d1', 'd2'), GAM: ('α', 'λ'), BET: ('α', 'β'), WEI: ('β', 'η'), LOG: ('μ', 'σ')}
TARGET = {'anchor': 1e-10, 'typical': 1e-10, 'boundary': 1e-10, 'large': 1e-10, 'narrow': 1e-10,
          'tail': 1e-8, 'deep': 1e-8}


# ── References ──────────────────────────────────────────────────────────────
def support(k, q):
    if k == BIN: return 0, int(q[0])
    if k == GEO: return 1, (1 if q[0] == 1 else None)
    if k == HYP: return max(0, int(q[2] + q[1] - q[0])), int(min(q[1], q[2]))
    if k == POI: return 0, None
    return int(q[0]), (int(q[0]) if q[1] == 1 else None)


def lnfact(n): return mp.loggamma(M(n) + 1)
def lnchoose(n, k): return lnfact(n) - lnfact(k) - lnfact(n - k)


def mass(kind, q, x):
    lo, hi = support(kind, q)
    if x != int(x) or x < lo or (hi is not None and x > hi): return M(0)
    x = int(x)
    p = [M(v) for v in q]
    if kind == BIN:
        if q[1] in (0, 1): return M(1 if x == q[0] * q[1] else 0)
        return mp.exp(lnchoose(int(q[0]), x) + x * mp.log(p[1]) + (p[0] - x) * mp.log(1 - p[1]))
    if kind == GEO: return p[0] * (1 - p[0]) ** (x - 1)
    if kind == HYP:
        N, K, n = (int(v) for v in q)
        return mp.exp(lnchoose(K, x) + lnchoose(N - K, n - x) - lnchoose(N, n))
    if kind == POI: return mp.exp(x * mp.log(p[0]) - p[0] - lnfact(x))
    if q[1] == 1: return M(1)
    return mp.exp(lnchoose(x - 1, int(q[0]) - 1) + p[0] * mp.log(p[1]) + (x - p[0]) * mp.log(1 - p[1]))


def ratio(kind, q, k):   # mass(k + 1) / mass(k)
    p = [M(v) for v in q]
    if kind == BIN: return (p[0] - k) / (k + 1) * p[1] / (1 - p[1])
    if kind == GEO: return 1 - p[0]
    if kind == HYP: return (p[1] - k) * (p[2] - k) / ((k + 1) * (p[0] - p[1] - p[2] + k + 1))
    if kind == POI: return p[0] / (k + 1)
    return M(k) / (k + 1 - p[0]) * (1 - p[1])


def mean(kind, q):
    p = [M(v) for v in q]
    return {BIN: lambda: p[0] * p[1], GEO: lambda: 1 / p[0], HYP: lambda: p[2] * p[1] / p[0], POI: lambda: p[0],
            NB: lambda: p[0] / p[1], UNI: lambda: (p[0] + p[1]) / 2, EXP: lambda: 1 / p[0], NOR: lambda: p[0],
            STU: lambda: M(0) if q[0] > 1 else mp.nan, CHI: lambda: p[0],
            FIS: lambda: p[1] / (p[1] - 2) if q[1] > 2 else mp.nan,
            GAM: lambda: p[0] / p[1], BET: lambda: p[0] / (p[0] + p[1]), WEI: lambda: p[1] * mp.gamma(1 + 1 / p[0]),
            LOG: lambda: mp.exp(p[0] + p[1] ** 2 / 2)}[kind]()


def variance(kind, q):
    p = [M(v) for v in q]
    return {BIN: lambda: p[0] * p[1] * (1 - p[1]), GEO: lambda: (1 - p[0]) / p[0] ** 2,
            HYP: lambda: (p[2] * p[1] / p[0] * (p[0] - p[1]) / p[0] * (p[0] - p[2]) / (p[0] - 1)) if q[0] > 1 else M(0),
            POI: lambda: p[0], NB: lambda: p[0] * (1 - p[1]) / p[1] ** 2, UNI: lambda: (p[1] - p[0]) ** 2 / 12,
            EXP: lambda: 1 / p[0] ** 2, NOR: lambda: p[1] ** 2,
            STU: lambda: p[0] / (p[0] - 2) if q[0] > 2 else mp.nan, CHI: lambda: 2 * p[0],
            FIS: lambda: (2 * p[1] ** 2 * (p[0] + p[1] - 2) / (p[0] * (p[1] - 2) ** 2 * (p[1] - 4))
                          if q[1] > 4 else mp.nan), GAM: lambda: p[0] / p[1] ** 2,
            BET: lambda: p[0] * p[1] / ((p[0] + p[1]) ** 2 * (p[0] + p[1] + 1)),
            WEI: lambda: p[1] ** 2 * (mp.gamma(1 + 2 / p[0]) - mp.gamma(1 + 1 / p[0]) ** 2),
            LOG: lambda: mp.expm1(p[1] ** 2) * mp.exp(2 * p[0] + p[1] ** 2)}[kind]()


def tail_integral(f, u, spread, sign):
    """∫ f from u towards sign·∞ over panels that double in width."""
    total, w, at = M(0), M(spread) / 2, M(u)
    for i in range(60):
        to = at + sign * w
        part = abs(mp.quad(f, [at, to], method='gauss-legendre'))
        total += part
        if i > 3 and part < total * TINY: break
        at = to
        if i > 5: w *= 2
    return total


def quad_beta(al, be, x, y=None):
    """I_x(al, be), integrating the density in u = ln(x/(1 − x)): smooth for any parameters."""
    al, be, x = M(al), M(be), M(x)
    y = 1 - x if y is None else M(y)
    lnB = mp.loggamma(al) + mp.loggamma(be) - mp.loggamma(al + be)
    f = lambda u: mp.exp(-al * mp.log1p(mp.exp(-u)) - be * mp.log1p(mp.exp(u)) - lnB)
    u, spread = mp.log(x / y), mp.sqrt(1 / al + 1 / be)
    slope = abs(al * y - be * x)   # d ln f / du: far out the density falls much faster than its spread
    spread = min(spread, 2 / slope) if slope else spread
    if u <= mp.log(al / be): return tail_integral(f, u, spread, -1)
    return 1 - tail_integral(f, u, spread, 1)


def tail_sum(kind, q, k, down):
    """Σ mass from k away: exact terms, until they no longer matter."""
    lo, hi = support(kind, q)
    if down and k < lo: return M(0)
    if not down and hi is not None and k > hi: return M(0)
    if down and hi is not None and k > hi: k = hi
    if not down and k < lo: k = lo
    t = mass(kind, q, k); s = t; j = k
    while t != 0:
        if down:
            if j == lo: break
            t = t / ratio(kind, q, j - 1); j -= 1
        else:
            if j == hi: break
            t = t * ratio(kind, q, j); j += 1
        s += t
        if t < s * TINY: break
    return s


def discrete_tail(kind, q, k, down):
    m = mean(kind, q)
    if kind == GEO:
        if down: return M(0) if k < 1 else -mp.expm1(k * mp.log1p(-M(q[0]))) if q[0] < 1 else M(1)
        return M(1) if k <= 1 else (1 - M(q[0])) ** (k - 1)
    if kind == BIN and q[1] in (0, 1):
        at = q[0] * q[1]
        return M(1 if (at <= k if down else at >= k) else 0)
    if kind == NB and mp.sqrt(variance(kind, q)) > 20000:   # P(NB ≤ k) = P(Bin(k, p) ≥ r)
        if down: return M(0) if k < q[0] else discrete_tail(BIN, (float(k), q[1]), int(q[0]), False)
        return M(1) if k <= q[0] else discrete_tail(BIN, (float(k - 1), q[1]), int(q[0]) - 1, True)
    small_down = k <= m
    if down: return tail_sum(kind, q, k, True) if small_down else 1 - tail_sum(kind, q, k + 1, False)
    return tail_sum(kind, q, k, False) if not small_down else 1 - tail_sum(kind, q, k - 1, True)


def cbeta(al, be, x, y):
    """(I_x, 1 − I_x) with y = 1 − x."""
    al, be = M(al), M(be)
    if x == 0: return M(0), M(1)
    if y == 0: return M(1), M(0)
    if mp.log(x / y) <= mp.log(al / be):
        lo = quad_beta(al, be, x, y); return lo, 1 - lo
    up = quad_beta(be, al, y, x); return 1 - up, up


def cgamma(k, x):
    """(P(k, x), Q(k, x))."""
    if k <= 120: return mp.gammainc(k, 0, x, regularized=True), mp.gammainc(k, x, mp.inf, regularized=True)
    lg = mp.loggamma(k)
    f = lambda u: mp.exp(k * u - mp.exp(u) - lg)   # u = ln x
    spread = min(1 / mp.sqrt(k), 2 / abs(k - x)) if x != k else 1 / mp.sqrt(k)
    if x <= k:
        lo = tail_integral(f, mp.log(x), spread, -1); return lo, 1 - lo
    up = tail_integral(f, mp.log(x), spread, 1); return 1 - up, up


def cont(kind, q, x):
    """(density, lower, upper) at x."""
    p, x = [M(v) for v in q], M(x)
    if kind == UNI:
        w = p[1] - p[0]
        lo = min(max((x - p[0]) / w, 0), 1)
        return (1 / w if p[0] <= x <= p[1] else M(0)), M(lo), M(min(max((p[1] - x) / w, 0), 1))
    if kind == EXP:
        if x < 0: return M(0), M(0), M(1)
        return p[0] * mp.exp(-p[0] * x), -mp.expm1(-p[0] * x), mp.exp(-p[0] * x)
    if kind == NOR:
        z = (x - p[0]) / p[1]
        return mp.npdf(z) / p[1], mp.erfc(-z / mp.sqrt(2)) / 2, mp.erfc(z / mp.sqrt(2)) / 2
    if kind == STU:
        v = p[0]
        d = mp.exp(mp.loggamma((v + 1) / 2) - mp.loggamma(v / 2) - mp.log(v * mp.pi) / 2 - (v + 1) / 2 * mp.log1p(x * x / v))
        two, _ = cbeta(v / 2, M(1) / 2, v / (v + x * x), x * x / (v + x * x))
        return (d, 1 - two / 2, two / 2) if x > 0 else (d, two / 2, 1 - two / 2)
    if kind == CHI:
        v = p[0]
        if x <= 0: return M(0), M(0), M(1)
        d = mp.exp((v / 2 - 1) * mp.log(x) - x / 2 - v / 2 * mp.log(2) - mp.loggamma(v / 2))
        return (d,) + cgamma(v / 2, x / 2)
    if kind >= GAM:
        a, b = p
        if x <= 0: return M(0), M(0), M(1)
        if kind == GAM: return (mp.exp(a * mp.log(b) + (a - 1) * mp.log(x) - b * x - mp.loggamma(a)),) + cgamma(a, b * x)
        if kind == BET:
            if x >= 1: return M(0), M(1), M(0)
            d = mp.exp((a - 1) * mp.log(x) + (b - 1) * mp.log1p(-x) - mp.loggamma(a) - mp.loggamma(b) + mp.loggamma(a + b))
            return (d,) + cbeta(a, b, x, 1 - x)
        if kind == WEI:
            z = (x / b) ** a
            return a / x * z * mp.exp(-z), -mp.expm1(-z), mp.exp(-z)
        z = (mp.log(x) - a) / b
        return mp.npdf(z) / (b * x), mp.erfc(-z / mp.sqrt(2)) / 2, mp.erfc(z / mp.sqrt(2)) / 2
    d1, d2 = p
    if x <= 0: return M(0), M(0), M(1)
    d = mp.exp((d1 * mp.log(d1 * x) + d2 * mp.log(d2) - (d1 + d2) * mp.log(d1 * x + d2)) / 2 - mp.log(x)
               - (mp.loggamma(d1 / 2) + mp.loggamma(d2 / 2) - mp.loggamma((d1 + d2) / 2)))
    s = d1 * x + d2
    lo, up = cbeta(d1 / 2, d2 / 2, d1 * x / s, d2 / s)
    return d, lo, up


def ref(fn, kind, q, x, y=0.0):
    disc = kind <= NB
    if fn == 'mass': return mass(kind, q, x) if disc else cont(kind, q, x)[0]
    if fn == 'lower': return discrete_tail(kind, q, int(math.floor(x)), True) if disc else cont(kind, q, x)[1]
    if fn == 'upper': return discrete_tail(kind, q, int(math.ceil(x)), False) if disc else cont(kind, q, x)[2]
    if fn == 'between':
        if disc:
            if kind == GEO: return discrete_tail(kind, q, int(x), False) - discrete_tail(kind, q, int(y) + 1, False)
            if y - x < 20000:
                t = s = mass(kind, q, x)
                for k in range(int(x), int(y)): t = t * ratio(kind, q, k); s += t
                return s
            la, lb = discrete_tail(kind, q, int(x) - 1, True), discrete_tail(kind, q, int(y), True)
            return lb - la
        ca, cb = cont(kind, q, x), cont(kind, q, y)
        return cb[1] - ca[1] if ca[1] < 0.5 else ca[2] - cb[2]
    raise KeyError(fn)


SCIPY = {BIN: lambda q: stats.binom(q[0], q[1]), GEO: lambda q: stats.geom(q[0]), HYP: lambda q: stats.hypergeom(q[0], q[1], q[2]),
         POI: lambda q: stats.poisson(q[0]), NB: lambda q: stats.nbinom(q[0], q[1], loc=q[0]), UNI: lambda q: stats.uniform(q[0], q[1] - q[0]),
         EXP: lambda q: stats.expon(scale=1 / q[0]), NOR: lambda q: stats.norm(q[0], q[1]), STU: lambda q: stats.t(q[0]),
         CHI: lambda q: stats.chi2(q[0]), FIS: lambda q: stats.f(q[0], q[1]),
         GAM: lambda q: stats.gamma(q[0], scale=1 / q[1]), BET: lambda q: stats.beta(q[0], q[1]),
         WEI: lambda q: stats.weibull_min(q[0], scale=q[1]), LOG: lambda q: stats.lognorm(q[1], scale=math.exp(q[0]))}


def scipy_value(fn, kind, q, x):
    global stats
    from scipy import stats   # imported on first use: 6 workers loading it at once is slow
    d = SCIPY[kind](q)
    if fn == 'mass': return d.pmf(x) if kind <= NB else d.pdf(x)
    if fn == 'lower': return d.cdf(x)
    if fn == 'upper': return d.sf(x - 1) if kind <= NB else d.sf(x)
    return None


def scipy_ppf(kind, q, p):
    from scipy import stats as s
    global stats
    stats = s
    return SCIPY[kind](q).ppf(p)


def name(kind, q): return '%s(%s)' % (KINDS[kind], ', '.join('%s=%.12g' % z for z in zip(PARAMS[kind], q)))


def relerr(got, want):
    want = M(want)
    if want == 0: return 0.0 if got == 0 else math.inf
    if not math.isfinite(got): return math.inf
    return float(abs((M(got) - want) / want))


def check(job):
    """All comparisons of one engine value (runs in a worker process)."""
    (cls, fn, kind, q, x, y), got = job
    t0 = time.perf_counter()
    print('begin', job[0], file=sys.stderr) if os.environ.get('PROB_TRACE') else None
    out = check_value(cls, fn, kind, q, x, y, got)
    if time.perf_counter() - t0 > 5: print('slow', job[0], '%.1f s' % (time.perf_counter() - t0), flush=True)
    return out, time.perf_counter() - t0, job[0]


def check_value(cls, fn, kind, q, x, y, got):
    out = []
    rec = lambda *v: out.append(v)
    label = name(kind, q)
    case = {'mass': 'P(X=%.12g)' if kind <= NB else 'f(%.12g)', 'lower': 'P(X≤%.12g)', 'upper': 'P(X≥%.12g)', 'mean': 'mean', 'var': 'variance',
            'sd': 'sd'}.get(fn, fn + '(%.12g)')
    case = 'P(%.15g≤X≤%.15g)' % (x, y) if fn == 'between' else case % x if '%' in case else case
    if fn in ('mean', 'var', 'sd'):
        want = mean(kind, q) if fn == 'mean' else variance(kind, q)
        if fn == 'sd' and not mp.isnan(want): want = mp.sqrt(want)
        if mp.isnan(want): rec(cls, label, case, got, 'undefined', None, math.isnan(got)); return out
        r = relerr(got, want); rec(cls, label, case, got, want, r, r <= TARGET[cls]); return out
    if fn.startswith(('inv', 'central')):
        right = fn in ('invRight', 'centralHi')
        p = M(x)
        if fn.startswith('central'): p = (1 - p) / 2
        if kind <= NB:   # smallest k with P(X ≤ k) ≥ p, or P(X ≥ k) ≤ q
            # centralHi: the smallest k with P(X > k) ≤ tail
            lo, hi = support(kind, q)
            if math.isinf(got): rec(cls, label, case, got, 'finite', None, False); return out
            k = int(got)
            slack = 1 + M(10) ** -13
            if fn in ('invLeft', 'centralLo'):
                good = discrete_tail(kind, q, k, True) * slack >= p and (k == lo or discrete_tail(kind, q, k - 1, True) < p)
            else:
                j = k if fn == 'invRight' else k + 1
                good = discrete_tail(kind, q, j, False) <= p * slack and (j <= lo + 1 or discrete_tail(kind, q, j - 1, False) > p)
                if fn == 'invRight' and k == lo: good = False
            rec(cls, label, case, got, 'smallest k', None, bool(good)); return out
        # One Newton step from the engine's value, at 34 digits.
        if kind == UNI:
            want = M(q[1]) - p * (M(q[1]) - M(q[0])) if right else M(q[0]) + p * (M(q[1]) - M(q[0]))
            r = relerr(got, want)
            rec(cls, label, case, got, want, r, r <= TARGET[cls]); return out
        if kind == BET and got == 1:   # the root is closer to 1 than any double
            rec(cls, label, case, got, 'rounds to 1', None, cont(kind, q, 1 - 2.0 ** -53)[2 if right else 1] > p if right else cont(kind, q, 1 - 2.0 ** -53)[1] < p); return out
        if got in (0.0, math.inf) and kind >= FIS:
            # beyond the range of a double: right if the tail there is still larger than p
            edge = cont(kind, q, 1e300 if right else 1e-300)[2 if right else 1]
            rec(cls, label, case, got, 'out of range', None, edge > p); return out
        d, lo, up = cont(kind, q, got)
        t = up if right else lo
        x0 = M(got)
        if d == 0 or t <= 0: rec(cls, label, case, got, 'no density', None, False); return out
        step = (t - p) / d if right else -(t - p) / d
        want = x0 + step
        # near a root at 0 the error is measured against the spread
        base = max(abs(want), M(10) ** -3 * mp.sqrt(variance(kind, q)) if kind == NOR else 0, M(10) ** -300)
        if kind == STU and x == .5: base = M(1)
        r = float(abs(step) / base)
        rec(cls, label, case, got, want, r, r <= TARGET[cls]); return out
    want = ref(fn, kind, q, x, y)
    r = relerr(got, want)
    if want != 0 and want < M(10) ** -305: return out   # below the range of a double
    c = cls
    sci = ''
    if cls == 'typical' and fn != 'between':
        s = scipy_value(fn, kind, q, x)
        if s is not None: sci = '%.1e' % relerr(float(s), want)
    rec(c, label, case, got, want, r, r <= TARGET[c], sci)
    return out


def main():
    a = ap.parse_args()
    started = time.perf_counter()
    a.out.mkdir(parents=True, exist_ok=True)
    exe = a.out / 'probability_dump.exe'
    cmd = [a.cxx, '-std=c++17', '-ffp-contract=off', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT / 'src'),
           str(ROOT / 'src/math/stats/StatsDistributions.cpp'), str(ROOT / 'src/math/stats/StatsProbability.cpp'),
           str(ROOT / 'tests/host/probability_dump.cpp'), '-o', str(exe)]
    if os.name == 'nt': cmd.insert(1, '-static')
    b = subprocess.run(cmd, capture_output=True, text=True)
    if b.returncode: sys.exit(b.stdout + b.stderr)

    # ── Cases ───────────────────────────────────────────────────────────────────
    cases = []   # (class, fn, kind, params, x, y)


    def add(cls, fn, kind, q, x=0.0, y=0.0): cases.append((cls, fn, kind, tuple(float(v) for v in q), float(x), float(y)))


    MODELS = {
        'typical': [(BIN, (20, .5)), (BIN, (10, .3)), (BIN, (50, .1)), (BIN, (100, .5)), (BIN, (12, 1 / 6)),
                    (GEO, (.2,)), (GEO, (1 / 6,)), (GEO, (.9,)), (HYP, (50, 5, 10)), (HYP, (52, 13, 5)), (HYP, (49, 6, 6)),
                    (POI, (4,)), (POI, (.5,)), (POI, (20,)), (NB, (3, .4)), (NB, (5, 1 / 6)), (NB, (1, .25)),
                    (UNI, (0, 1)), (UNI, (-3, 7.5)), (UNI, (2, 6)), (EXP, (.5,)), (EXP, (2,)), (EXP, (.01,)),
                    (NOR, (0, 1)), (NOR, (100, 15)), (NOR, (-2.5, .4)), (NOR, (170, 7)),
                    (STU, (1,)), (STU, (2,)), (STU, (9,)), (STU, (4.5,)), (STU, (30,)), (STU, (200,)),
                    (CHI, (1,)), (CHI, (2,)), (CHI, (4,)), (CHI, (10,)), (CHI, (100,)),
                    (FIS, (5, 5)), (FIS, (1, 10)), (FIS, (3, 20)), (FIS, (10, 2)), (FIS, (30, 60)), (FIS, (1, 1)),
                    (GAM, (2, 1)), (GAM, (.5, 3)), (GAM, (7.5, .2)), (GAM, (1, 2)), (BET, (2, 3)), (BET, (.5, .5)), (BET, (1, 1)), (BET, (8, 1.5)),
                    (WEI, (2, 10)), (WEI, (.7, 3)), (WEI, (1, 5)), (WEI, (3.6, 100)), (LOG, (0, 1)), (LOG, (0, .5)), (LOG, (3, .25)), (LOG, (-1, 2))],
        'large': [(BIN, (1e6, .5)), (BIN, (1e6, .001)), (BIN, (1e6, 1e-6)), (BIN, (1e6, .999)), (BIN, (12345, .37)),
                  (GEO, (1e-6,)), (GEO, (1 / 13983816,)), (GEO, (1e-9,)),
                  (HYP, (1e6, 5e5, 5e5)), (HYP, (1e6, 1000, 2000)), (HYP, (1e5, 300, 99000)),
                  (POI, (1e6,)), (POI, (1e4,)), (POI, (1234.5,)), (NB, (1e5, .5)), (NB, (1e5, 1e-3)), (NB, (200, 1e-6)), (NB, (3, 1e-9)),
                  (UNI, (1e6, 1e6 + 1)), (EXP, (1e-9,)), (EXP, (1e9,)), (NOR, (1e9, 1)), (NOR, (0, 1e50)),
                  (STU, (1e4,)), (STU, (1e5,)), (CHI, (1e4,)), (CHI, (1e5,)), (FIS, (1e5, 1e5)), (FIS, (1, 1e5)),
                  (FIS, (1e5, 1)), (FIS, (1e4, 50)), (FIS, (7, 1e5)),
                  (GAM, (1e5, 1)), (GAM, (.1, 1)), (GAM, (3, 1e50)), (BET, (1e5, 1e5)), (BET, (.1, .1)), (BET, (.1, 1e5)), (BET, (1e5, 2)),
                  (WEI, (1000, 5)), (WEI, (.1, 1)), (WEI, (25, 1e-50)), (LOG, (100, 10)), (LOG, (-100, .001)), (LOG, (2, 1e-3))]}


    def points(kind, q):
        """x values around the centre: mean/median plus a few spreads."""
        if kind == UNI: return [q[0] + f * (q[1] - q[0]) for f in (.1, .25, .5, .9)]
        if kind >= GAM:   # quantiles of the reference itself, from scipy: only where to look
            return [float(v) for v in (scipy_ppf(kind, q, z) for z in (.01, .1, .3, .5, .7, .9, .99)) if v > 0 and (kind != BET or v < 1)]
        if kind in (NOR, EXP) or kind <= NB:
            m, s = float(mean(kind, q)), float(mp.sqrt(variance(kind, q)))
        elif kind == STU: m, s = 0.0, 1.0
        elif kind == CHI: m, s = q[0], math.sqrt(2 * q[0])
        else: m, s = 1.0, (math.sqrt(2 / q[0] + 2 / q[1]) if min(q) > 20 else 0.6)
        xs = [m + z * s for z in (-2, -1, -.4, 0, .3, 1, 2, 3)]
        if kind <= NB:
            lo, hi = support(kind, q)
            xs = sorted({min(max(round(x), lo), hi if hi is not None else 1e18) for x in xs})
        elif kind in (EXP, CHI, FIS): xs = [x for x in xs if x > 0] + [m * .05]
        return xs


    for cls, models in MODELS.items():
        for kind, q in models:
            for x in points(kind, q):
                for fn in ('mass', 'lower', 'upper'): add(cls, fn, kind, q, x)
            xs = points(kind, q)
            for i in range(0, len(xs) - 1, 2): add(cls, 'between', kind, q, xs[i], xs[-1 - i // 2] if xs[-1 - i // 2] > xs[i] else xs[i])
            for fn in ('mean', 'var', 'sd'): add(cls, fn, kind, q)
            for p in (.001, .025, .05, .3, .5, .75, .9, .95, .975, .999):
                add(cls, 'invLeft', kind, q, p); add(cls, 'invRight', kind, q, p)
            for p in (.5, .9, .95, .99): add(cls, 'centralLo', kind, q, p); add(cls, 'centralHi', kind, q, p)

    # Far tails: the points where a tail is about 1e-6 … 1e-15 (tail) and beyond (deep).
    for cls, ps in (('tail', (1e-6, 1e-9, 1e-12, 1.0001e-15)), ('deep', (1e-20, 1e-50, 1e-150, 1e-290))):
        for kind, q in MODELS['typical'] + MODELS['large']:
            for p in ps:
                add(cls, 'invLeft', kind, q, p); add(cls, 'invRight', kind, q, p)
                add(cls, 'atLeft', kind, q, p); add(cls, 'atRight', kind, q, p)

    # Boundaries.
    for kind, q, xs in ((BIN, (20, 0), (0, 1, 20)), (BIN, (20, 1), (0, 19, 20)), (BIN, (1, .5), (0, 1)), (BIN, (20, .5), (-1, 0, 20, 21)),
                        (GEO, (1,), (0, 1, 2)), (HYP, (10, 0, 5), (0, 1)), (HYP, (10, 10, 5), (4, 5, 6)), (HYP, (10, 7, 6), (2, 3, 6, 7)),
                        (HYP, (1, 1, 1), (0, 1)), (HYP, (10, 4, 10), (3, 4)), (POI, (1e-6,), (0, 1, 2)), (NB, (4, 1), (3, 4, 5)), (NB, (1, .3), (0, 1, 2)),
                        (UNI, (2, 6), (1, 2, 6, 7)), (EXP, (.5,), (-1, 0)), (CHI, (4,), (-1, 0)), (FIS, (5, 5), (-1, 0)), (STU, (9,), (0,)),
                        (GAM, (2, 1), (-1, 0)), (BET, (2, 3), (-1, 0, 1, 2)), (WEI, (2, 10), (-1, 0)), (LOG, (0, 1), (-1, 0))):
        for x in xs:
            for fn in ('mass', 'lower', 'upper'): add('boundary', fn, kind, q, x)

    # Narrow intervals, where a difference of two tails would cancel.
    for kind, q, x in ((NOR, (0, 1), 1.0), (NOR, (100, 15), 120.0), (NOR, (0, 1), -1e-9), (NOR, (0, 1), 6.0), (STU, (9,), 2.0), (STU, (1,), 0.0),
                       (CHI, (4,), 3.0), (CHI, (1,), .01), (FIS, (5, 5), 2.0), (EXP, (.5,), 3.0), (UNI, (0, 1), .3), (CHI, (1e5,), 1e5),
                       (GAM, (2, 1), 3.0), (BET, (2, 3), .4), (WEI, (2, 10), 9.0), (LOG, (0, 1), 2.0), (LOG, (0, 1), 9.0)):
        for w in (1e-9, 1e-6, 1e-3, .05): add('narrow', 'between', kind, q, x, x + w)
    for kind, q, x in ((BIN, (1e6, .5), 500100), (POI, (1e6,), 1e6), (HYP, (1e6, 5e5, 5e5), 250010), (NB, (1e5, 1e-3), 1e8), (NB, (3, 1e-9), 3e9),
                       (GEO, (1e-9,), 1e9), (BIN, (100, .5), 70)):
        for w in (0, 3, 100, 5000): add('narrow', 'between', kind, q, x, min(x + w, support(kind, q)[1] or 1e18))

    ANCHORS = [('N(100,15) P(X≤120)', 'lower', NOR, (100, 15), 120, 0, .9087887802741),
               ('N(100,15) P(90≤X≤110)', 'between', NOR, (100, 15), 90, 110, .4950149249062),
               ('N(100,15) 95 %', 'invLeft', NOR, (100, 15), .95, 0, 124.6728044043),
               ('N(0,1) P(X≥6)', 'upper', NOR, (0, 1), 6, 0, 9.865876450377e-10),
               ('B(20,0.5) P(X=6)', 'mass', BIN, (20, .5), 6, 0, .03696441650390625),
               ('B(20,0.5) P(X≤6)', 'lower', BIN, (20, .5), 6, 0, .05765914916992188),
               ('B(20,0.5) P(X≥12)', 'upper', BIN, (20, .5), 12, 0, .2517223358154),
               ('B(20,0.5) inverse 0.95', 'invLeft', BIN, (20, .5), .95, 0, 14),
               ('B(20,0.5) reached', 'invLeftReached', BIN, (20, .5), .95, 0, .9793052673),
               ('Poisson(4) P(X≤2)', 'lower', POI, (4,), 2, 0, .2381033055536),
               ('Geometric(0.2) P(X=3)', 'mass', GEO, (.2,), 3, 0, .128),
               ('Geometric(0.2) P(X≤3)', 'lower', GEO, (.2,), 3, 0, .488),
               ('H(50,5,10) P(X=2)', 'mass', HYP, (50, 5, 10), 2, 0, .2098397175707),
               ('t(9) 97.5 %', 'invLeft', STU, (9,), .975, 0, 2.262157162798),
               ('χ²(4) 95 %', 'invLeft', CHI, (4,), .95, 0, 9.487729036781),
               ('F(5,5) P(X≤2)', 'lower', FIS, (5, 5), 2, 0, .7674886808696),
               ('Exp(0.5) P(X≤3)', 'lower', EXP, (.5,), 3, 0, .7768698398516),
               ('σ from μ=100, P(X≤120)=0.9', 'sigma', NOR, (100, 1), 120, .9, 15.6060829214),
               ('B(100,0.5) P(X≤55) exact', 'lower', BIN, (100, .5), 55, 0, .8643734880),
               ('B(100,0.5) P(X≤55) approx.', 'approxLE', BIN, (100, .5), 55, 0, .8643339391)]


    def engine(reqs):
        text = ''.join('%s %d %s %r %r\n' % (fn, k, ' '.join(repr(float(v)) for v in (tuple(q) + (0, 0, 0))[:3]), x, y)
                       for fn, k, q, x, y in reqs)
        out = subprocess.run([str(exe)], input=text, capture_output=True, text=True)
        if out.returncode: sys.exit('engine crashed: %d' % out.returncode)
        return [float(v) for v in out.stdout.split()]


    # atLeft / atRight: evaluate a tail exactly where the engine's inverse puts it.
    resolved = []
    inv = engine([('invLeft' if c[1] == 'atLeft' else 'invRight', c[2], c[3], c[4], 0) for c in cases if c[1] in ('atLeft', 'atRight')])
    it = iter(inv)
    for cls, fn, kind, q, x, y in cases:
        if fn in ('atLeft', 'atRight'):
            at = next(it)
            if not math.isfinite(at) or abs(at) < 1e-300 and kind >= FIS: continue
            resolved.append((cls, 'lower' if fn == 'atLeft' else 'upper', kind, q, at, 0.0))
            # The density at the very end of the beta is a limit (0, finite or infinite): probability_checks.cpp.
            if kind > NB and not (kind == BET and at == 1): resolved.append((cls, 'mass', kind, q, at, 0.0))
        else: resolved.append((cls, fn, kind, q, x, y))
    cases = list(dict.fromkeys(resolved))
    if a.only: cases = [c for c in cases if KINDS[c[2]] == a.only]
    print('%d cases, %.1f s to prepare them' % (len(cases), time.perf_counter() - started), flush=True)
    values = engine([c[1:] for c in cases])

    rows, worst, fails = [], {}, []


    def record(cls, label, case, got, want, rel, good, sci=''):
        rows.append((cls, label, case, repr(got), mp.nstr(M(want), 17) if not isinstance(want, str) else want,
                     '%.2e' % rel if rel is not None else '', 'PASS' if good else 'FAIL', sci))
        if not good: fails.append(rows[-1])
        if rel is not None:
            key = (label.split('(')[0], cls)
            if key not in worst or rel > worst[key][0]: worst[key] = (rel, label, case)


    for (label, fn, kind, q, x, y, want), got in zip(ANCHORS, engine([c[1:6] for c in ANCHORS])):
        # The anchors are printed to 10-13 digits: agree to half a unit of the last one.
        digits = len(repr(want).split('e')[0].replace('.', '').lstrip('0').rstrip('0'))
        tol = max(5.1 * 10.0 ** -digits, 1e-13)
        record('anchor', name(kind, q), label, got, want, relerr(got, want), relerr(got, want) <= tol)
    with multiprocessing.Pool(min(6, os.cpu_count() or 1)) as pool:
        jobs = [(c, pool.apply_async(check, (j,))) for c, j in zip(cases, zip(cases, values))]
        pool.close()
        done, stuck = [], []
        for c, job in jobs:   # a reference that does not finish is a failure, not a hang
            try: done.append(job.get(max(.01, a.limit - (time.perf_counter() - started))))
            except Exception as e: stuck.append(c); print('no reference:', c, type(e).__name__, e)
        pool.terminate()
    for c in stuck: record(c[0], name(c[2], c[3]), '%s(%.17g, %.17g)' % (c[1], c[4], c[5]), math.nan, 'no reference', None, False)
    for out, _, _ in done:
        for args in out: record(*args)
    slow = sorted(done, key=lambda d: -d[1])[:5]
    print('slowest references:', ['%.1f s %s %s' % (d[1], KINDS[d[2][2]], d[2][1:]) for d in slow])
    with open(a.out / 'table.csv', 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['class', 'distribution', 'case', 'value', 'reference', 'relative error', 'result', 'scipy relative error'])
        w.writerows(rows)
    order = ['anchor', 'typical', 'boundary', 'large', 'narrow', 'tail', 'deep']
    with open(a.out / 'summary.md', 'w', encoding='utf-8') as f:
        f.write('| Distribution | ' + ' | '.join(order) + ' |\n|---' * 1 + '|---' * len(order) + '|\n')
        for k in KINDS:
            f.write('| ' + k + ' | ' + ' | '.join('%.1e' % worst[(k, c)][0] if (k, c) in worst else '—' for c in order) + ' |\n')
    for row in fails[:80]: print('FAIL', *row)
    print((a.out / 'summary.md').read_text(encoding='utf-8'))
    count = collections.Counter((r[0], r[6]) for r in rows)
    print({c: '%d/%d' % (count[(c, 'PASS')], count[(c, 'PASS')] + count[(c, 'FAIL')]) for c in order})
    print('%d comparisons, %d FAIL' % (len(rows), len(fails)))
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
