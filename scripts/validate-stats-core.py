#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the Statistics engine against scipy/numpy (STATISTICS-REVAMP-01).

    python scripts/validate-stats-core.py [--out DIR] [--cxx g++]

Needs numpy, scipy and mpmath (e.g. a venv: pip install numpy scipy mpmath).
Builds tests/host/stats_core_dump.cpp with the engine, sends it a grid of
requests (distributions deep into both tails, summaries of random and edge
data sets) and compares every number. References: mpmath at 40 digits for the
distributions (scipy itself loses digits or returns inf deep in some tails)
and exact rational arithmetic for the summaries. Writes a CSV of all
comparisons and prints FAILs.
"""
import argparse, collections, csv, math, os, shutil, subprocess, sys
from fractions import Fraction

import mpmath as mp
from pathlib import Path

import numpy as np
from scipy import stats

ROOT = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'statistics-revamp' / 'validate')
ap.add_argument('--cxx', default=shutil.which('g++') or 'C:/mingw64/bin/g++.exe')
a = ap.parse_args()
a.out.mkdir(parents=True, exist_ok=True)
exe = a.out / 'stats_core_dump.exe'
cmd = [a.cxx, '-std=c++17', '-ffp-contract=off', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT / 'src'),
       str(ROOT / 'src/math/stats/StatsDistributions.cpp'), str(ROOT / 'src/math/stats/StatsDescriptive.cpp'),
       str(ROOT / 'tests/host/stats_core_dump.cpp'), '-o', str(exe)]
if os.name == 'nt': cmd.insert(1, '-static')
b = subprocess.run(cmd, capture_output=True, text=True)
if b.returncode:
    sys.exit(b.stdout + b.stderr)

# Tolerances (relative; absolute floor for values that are ~0).
TOL_DIST = 1e-12     # pdf/cdf/sf: double precision special functions on both sides
TOL_INV = 1e-11      # quantiles: root finding to ~4 ulp, plus the reference's own error
TOL_T_BIG_DF = 1e-11    # t cdf/sf with df >= 1e4: the Lentz continued fraction for I_x(df/2, 1/2) runs at x
                        # just inside its convergence boundary and its 1 + aa·d steps cancel; measured
                        # worst 7e-12 at df = 1e5 (invisible at 10 displayed digits). TOMS 708 bgrat would cure it.
TOL_DESC = 1e-12     # summaries: compensated sums on both sides

mp.mp.dps = 40


def mpf(v):
    return mp.mpf(float(v))


def t_pdf_mp(x, df):
    return mp.exp(mp.loggamma((df + 1) / 2) - mp.loggamma(df / 2) - mp.log(df * mp.pi) / 2
                  - (df + 1) / 2 * mp.log(1 + x * x / df))


def t_sf(t, df):
    t, df = mpf(t), mpf(df)
    if t == 0: return mp.mpf(0.5)
    try:
        two = mp.betainc(df / 2, mp.mpf(0.5), 0, df / (df + t * t), regularized=True)
        one = two / 2
    except Exception:  # mpmath raises NoConvergence (a ValueError subclass in some versions)
        # betainc's hypergeometric series gives up deep in the tail at huge df:
        # integrate the density instead (it is smooth and decays like e^(-t²/2)).
        at = abs(t)
        one = mp.quad(lambda x: t_pdf_mp(x, df), [at, at + mp.mpf(1) / at, at + 1, at + 5, mp.inf])
    return one if t > 0 else 1 - one


MP = {
    'normalPdf': lambda z: mp.npdf(mpf(z)),
    'normalCdf': lambda z: mp.ncdf(mpf(z)),
    'normalSf': lambda z: mp.ncdf(-mpf(z)),
    'tPdf': lambda t, df: mp.exp(mp.loggamma((mpf(df) + 1) / 2) - mp.loggamma(mpf(df) / 2) - mp.log(mpf(df) * mp.pi) / 2
                                 - (mpf(df) + 1) / 2 * mp.log(1 + mpf(t) ** 2 / mpf(df))),
    'tSf': t_sf,
    'tCdf': lambda t, df: t_sf(-t, df),
    'chi2Pdf': lambda x, df: (mp.exp((mpf(df) / 2 - 1) * mp.log(mpf(x)) - mpf(x) / 2 - mpf(df) / 2 * mp.log(2)
                                     - mp.loggamma(mpf(df) / 2)) if x > 0 else mp.mpf(0)),
    'chi2Cdf': lambda x, df: mp.gammainc(mpf(df) / 2, 0, mpf(x) / 2, regularized=True),
    'chi2Sf': lambda x, df: mp.gammainc(mpf(df) / 2, mpf(x) / 2, mp.inf, regularized=True),
    'fPdf': lambda x, a, b: mp.exp((mpf(a) * mp.log(mpf(a) * mpf(x)) + mpf(b) * mp.log(mpf(b))
                                     - (mpf(a) + mpf(b)) * mp.log(mpf(a) * mpf(x) + mpf(b))) / 2 - mp.log(mpf(x))
                                    - (mp.loggamma(mpf(a) / 2) + mp.loggamma(mpf(b) / 2) - mp.loggamma((mpf(a) + mpf(b)) / 2))),
    'fCdf': lambda x, a, b: mp.betainc(mpf(a) / 2, mpf(b) / 2, 0, mpf(a) * mpf(x) / (mpf(a) * mpf(x) + mpf(b)), regularized=True),
    'fSf': lambda x, a, b: mp.betainc(mpf(b) / 2, mpf(a) / 2, 0, mpf(b) / (mpf(a) * mpf(x) + mpf(b)), regularized=True),
}
# Inverses: the root of log(tail(x)) = log(target), solved in mpmath from a
# start point; each tail is the mpmath function above.
INV = {'normalQuantile': ('normalCdf', 1), 'normalIsf': ('normalSf', 1), 'tQuantile': ('tCdf', 2), 'tIsf': ('tSf', 2),
       'chi2Quantile': ('chi2Cdf', 2), 'chi2Isf': ('chi2Sf', 2), 'fQuantile': ('fCdf', 3), 'fIsf': ('fSf', 3)}


COMPLEMENT = {'normalCdf': 'normalSf', 'normalSf': 'normalCdf', 'tCdf': 'tSf', 'tSf': 'tCdf',
              'chi2Cdf': 'chi2Sf', 'chi2Sf': 'chi2Cdf', 'fCdf': 'fSf', 'fSf': 'fCdf'}


def positive_dist(fn):
    return not fn.startswith('normal') and not fn.startswith('t')


def mp_inverse(fn, p, params, start):
    """Root of tail(x) = p, by bisection on the smaller tail.

    For p > 0.5 the complementary tail is solved for 1 - p, which mpmath
    forms exactly from the double p. Positive distributions are solved in
    u = ln x, so tiny and huge quantiles cost the same."""
    tail, _ = INV[fn]
    p = mpf(p)
    if p > 0.5:
        tail, p = COMPLEMENT[tail], 1 - p
    f = MP[tail]
    if p == mp.mpf(0.5) and not positive_dist(fn):
        return 0.0
    increasing = tail.endswith('Cdf')
    target = mp.log(p)
    # Every root is solved in u = ln|x|. For the symmetric laws the smaller
    # tail fixes the sign: lower tail (p < ½) → x = −e^u, whose cdf falls as u grows.
    if positive_dist(fn):
        to_x = mp.exp
    elif increasing:
        to_x = lambda v: -mp.exp(v)
        increasing = False
    else:
        to_x = mp.exp
    v0 = mp.log(abs(mpf(start))) if start != 0 else mp.mpf(0)

    def h(v):
        val = f(to_x(v), *params)
        if val <= 0:
            return mp.mpf('-1e9') if increasing else mp.mpf('1e9')
        d = mp.log(val) - target
        return d if increasing else -d

    lo, hi, step = v0 - 1, v0 + 1, mp.mpf(1)
    for _ in range(80):
        if h(lo) < 0: break
        step *= 2; lo = v0 - step
    else:
        raise ValueError('no lower bracket')
    step = mp.mpf(1)
    for _ in range(80):
        if h(hi) > 0: break
        step *= 2; hi = v0 + step
    else:
        raise ValueError('no upper bracket')
    for _ in range(160):
        mid = (lo + hi) / 2
        if h(mid) < 0: lo = mid
        else: hi = mid
    return float(to_x((lo + hi) / 2))


reqs, refs = [], []


def add(fn, args, scipy_ref, tol, floor=1e-300):
    reqs.append('d %s %s' % (fn, ' '.join(repr(float(v)) for v in (list(args) + [0, 0])[:3])))
    refs.append((fn, args, float(scipy_ref), tol, floor))


ps = sorted(set([1e-300, 1e-200, 1e-100, 1e-50, 1e-20, 1e-12, 1e-8, 1e-5, 1e-3, 0.01, 0.025, 0.05, 0.1, 0.25,
                 0.4, 0.5, 0.6, 0.75, 0.9, 0.95, 0.975, 0.99, 0.999, 1 - 1e-6, 1 - 1e-10]))
# Normal
for z in [-38, -30, -20, -10, -8, -5, -3, -1.96, -1, -0.5, -1e-8, 0, 1e-8, 0.3, 1, 1.645, 2.5, 4, 7, 12, 25, 37.5]:
    add('normalPdf', [z], stats.norm.pdf(z), TOL_DIST)
    add('normalCdf', [z], stats.norm.cdf(z), TOL_DIST)
    add('normalSf', [z], stats.norm.sf(z), TOL_DIST)
for p in ps:
    add('normalQuantile', [p], stats.norm.ppf(p), TOL_INV, 1e-15)
    add('normalIsf', [p], stats.norm.isf(p), TOL_INV, 1e-15)
# t
for df in [0.5, 1, 1.5, 2, 3, 5, 10, 30, 100, 1e3, 1e5]:
    for t in [-1e3, -50, -10, -4, -2, -1, -0.1, 0, 1e-6, 0.5, 1.3, 2.2, 3, 6, 20, 200, 1e4]:
        add('tPdf', [t, df], stats.t.pdf(t, df), TOL_DIST)
        add('tCdf', [t, df], stats.t.cdf(t, df), TOL_T_BIG_DF if df >= 1e4 else TOL_DIST)
        add('tSf', [t, df], stats.t.sf(t, df), TOL_T_BIG_DF if df >= 1e4 else TOL_DIST)
    for p in ps:
        if p < 1e-100 and df < 1: continue   # beyond double range for tiny df
        add('tQuantile', [p, df], stats.t.ppf(p, df), TOL_INV, 1e-15)
        add('tIsf', [p, df], stats.t.isf(p, df), TOL_INV, 1e-15)
# chi-square
for df in [0.5, 1, 2, 3, 5, 10, 50, 100, 1000, 1e4]:
    for f in [1e-6, 0.01, 0.1, 0.5, 0.8, 1, 1.3, 2, 4, 10]:
        x = f * df
        add('chi2Pdf', [x, df], stats.chi2.pdf(x, df), TOL_DIST)
        add('chi2Cdf', [x, df], stats.chi2.cdf(x, df), TOL_DIST)
        add('chi2Sf', [x, df], stats.chi2.sf(x, df), TOL_DIST)
    for p in ps:
        if p < 1e-200 and df < 1: continue
        add('chi2Quantile', [p, df], stats.chi2.ppf(p, df), TOL_INV, 1e-300)
        add('chi2Isf', [p, df], stats.chi2.isf(p, df), TOL_INV, 1e-300)
# F
for d1, d2 in [(1, 1), (1, 10), (5, 2), (10, 20), (3, 100), (100, 3), (50, 50), (1000, 1000), (0.5, 7), (2, 2)]:
    for x in [1e-6, 0.01, 0.2, 0.5, 0.9, 1, 1.5, 3, 8, 30, 500]:
        add('fPdf', [x, d1, d2], stats.f.pdf(x, d1, d2), TOL_DIST)
        add('fCdf', [x, d1, d2], stats.f.cdf(x, d1, d2), TOL_DIST)
        add('fSf', [x, d1, d2], stats.f.sf(x, d1, d2), TOL_DIST)
    for p in ps:
        if p < 1e-100: continue
        add('fQuantile', [p, d1, d2], stats.f.ppf(p, d1, d2), TOL_INV, 1e-300)
        add('fIsf', [p, d1, d2], stats.f.isf(p, d1, d2), TOL_INV, 1e-300)

# Summaries
rng = np.random.default_rng(20261215)
sets = {
    'one value': ([7.0], [1]),
    'two values': ([3.0, 9.0], [1, 1]),
    'odd n': ([12, 15, 11, 19, 13, 14, 17], None),
    'even n': ([2, 4, 4, 4, 5, 5, 7, 9], None),
    'all equal': ([5.5] * 6, None),
    'bimodal': ([1, 1, 2, 3, 3, 4], None),
    'no mode': ([1, 2, 3, 4], None),
    'frequencies': ([10, 20, 30, 40], [3, 5, 2, 6]),
    'zero frequency': ([10, 20, 30], [2, 0, 3]),
    'large offset': (list(1e9 + rng.normal(0, 1, 40)), None),
    'normal 200': (list(rng.normal(50, 12, 200)), None),
    'skewed 150': (list(rng.exponential(3, 150)), None),
    'negative': (list(-rng.gamma(2, 2, 37)), None),
    'ties 60': (list(rng.integers(0, 6, 60).astype(float)), None),
    'grouped big freq': ([1.5, 2.5, 3.5], [100000, 250000, 175000]),
    'n=3': ([1, 4, 10], None),
    'n=4': ([1, 4, 10, 30], None),
    'n=5': ([2, 3, 5, 7, 11], None),
}
desc = []
for name, (xs, ws) in sets.items():
    ws = ws or [1] * len(xs)
    for trim in (10.0, 0.0, 25.0):
        reqs.append('s %r %d %s' % (trim, len(xs), ' '.join('%r %r' % (float(x), float(w)) for x, w in zip(xs, ws))))
        refs.append(None)
        desc.append((name, xs, ws, trim))

out = subprocess.run([str(exe)], input='\n'.join(reqs) + '\n', capture_output=True, text=True, check=True).stdout
lines = out.splitlines()
assert len(lines) == len(reqs), (len(lines), len(reqs))

rows, fails = [], 0


def cmp(group, what, got, ref, tol, floor):
    global fails
    if (isinstance(ref, float) and math.isnan(ref)) or (isinstance(got, float) and math.isnan(got)):
        ok = math.isnan(ref) and math.isnan(got)
        rel = 0.0 if ok else math.inf
    elif math.isinf(ref) or math.isinf(got):
        ok = ref == got
        rel = 0.0 if ok else math.inf
    else:
        diff = abs(got - ref)
        rel = diff / abs(ref) if ref else (0.0 if diff == 0 else math.inf)
        ok = rel <= tol or diff <= floor
    rows.append(dict(group=group, what=what, numos=repr(got), ref=repr(ref), rel=rel, tol=tol, result='PASS' if ok else 'FAIL'))
    if not ok:
        fails += 1
        print('FAIL %-14s %-40s numos=%-24r ref=%-24r rel=%.3g' % (group, what, got, ref, rel))


def ti_median(v):
    n = len(v)
    return float('nan') if n == 0 else (v[n // 2] if n % 2 else 0.5 * (v[n // 2 - 1] + v[n // 2]))


di = 0
for req, line, ref in zip(reqs, lines, refs):
    if ref is not None:
        fn, args, sci, tol, floor = ref
        got = float(line)
        if fn in INV:
            p, params = args[0], args[1:]
            start = got if math.isfinite(got) and got != 0 else (sci if math.isfinite(sci) and sci != 0 else 1.0)
            try:
                r = mp_inverse(fn, p, params, start)
            except (ValueError, ZeroDivisionError) as e:
                print('REFERROR %s(%s): %s' % (fn, args, e))
                r = float('nan')
        else:
            r = float(MP[fn](*args))
        cmp('distribution', '%s(%s)' % (fn, ', '.join('%g' % v for v in args)), got, r, tol, floor)
        continue
    name, xs, ws, trim = desc[di]
    di += 1
    got = dict(kv.split('=', 1) for kv in line.split())
    v = np.repeat(np.array(xs, float), np.array(ws, int))
    v.sort()
    n = len(v)
    half = n // 2
    # Exact rational moments of the stored doubles (grouped by value).
    vals = collections.Counter(v.tolist())
    F = {Fraction(x): Fraction(f) for x, f in vals.items()}
    N = sum(F.values())
    S1 = sum(f * x for x, f in F.items())
    S2 = sum(f * x * x for x, f in F.items())
    mean = S1 / N
    M2 = sum(f * (x - mean) ** 2 for x, f in F.items())
    M3 = sum(f * (x - mean) ** 3 for x, f in F.items())
    M4 = sum(f * (x - mean) ** 4 for x, f in F.items())
    sq = lambda q: float(mp.sqrt(mp.mpf(q.numerator) / q.denominator))
    g = int(math.floor(n * trim / 100.0))
    kept = v[g:n - g]
    expect = {
        'n': float(n), 'mean': float(mean), 'sum': float(S1), 'sumSq': float(S2),
        's': sq(M2 / (N - 1)) if n > 1 else float('nan'), 'sigma': sq(M2 / N),
        'var': float(M2 / (N - 1)) if n > 1 else float('nan'), 'varPop': float(M2 / N),
        'se': sq(M2 / (N - 1) / N) if n > 1 else float('nan'),
        'min': float(v[0]), 'max': float(v[-1]), 'range': float(v[-1] - v[0]), 'median': ti_median(v),
        'q1': ti_median(v[:half]) if n > 1 else float('nan'), 'q3': ti_median(v[n - half:]) if n > 1 else float('nan'),
        'trimmed': float(sum(Fraction(x) for x in kept) / len(kept)) if len(kept) else float('nan'),
    }
    expect['iqr'] = expect['q3'] - expect['q1']
    if n >= 3 and M2 > 0:
        m2, m3 = M2 / N, M3 / N
        g1 = mp.mpf(m3.numerator) / m3.denominator / mp.power(mp.mpf(m2.numerator) / m2.denominator, 1.5)
        expect['skew'] = float(g1 * mp.sqrt(mp.mpf(n * (n - 1))) / (n - 2))
    else:
        expect['skew'] = float('nan')
    if n >= 4 and M2 > 0:
        m2, m4 = M2 / N, M4 / N
        g2 = m4 / (m2 * m2) - 3
        expect['kurt'] = float(Fraction(n - 1, (n - 2) * (n - 3)) * ((n + 1) * g2 + 6))
    else:
        expect['kurt'] = float('nan')
    scale = max(1.0, float(np.max(np.abs(v))))
    for k, r in expect.items():
        floor = 1e-12 * scale if k in ('mean', 'trimmed', 'median', 'q1', 'q3', 'iqr') else 1e-12 * scale * scale if k in ('var', 'varPop') else 1e-13
        cmp('summary', '%s trim=%g: %s' % (name, trim, k), float(got[k]), r, TOL_DESC if k not in ('skew', 'kurt') else 1e-10, floor)
    c = collections.Counter(v.tolist())
    top = max(c.values())
    modes = sorted(x for x, f in c.items() if f == top)
    if len(c) > 1 and len(set(c.values())) == 1: modes = []
    gm = [float(x) for x in got['modes'].split(',')] if got['modes'] else []
    ok = int(got['modeCount']) == len(modes) and gm == modes[:6]
    rows.append(dict(group='summary', what='%s trim=%g: modes' % (name, trim), numos=str(gm), ref=str(modes), rel=0.0 if ok else math.inf,
                     tol='identical', result='PASS' if ok else 'FAIL'))
    if not ok:
        fails += 1
        print('FAIL summary %s modes numos=%s ref=%s' % (name, gm, modes))

with open(a.out / 'validate-stats-core.csv', 'w', newline='', encoding='utf-8') as f:
    w = csv.DictWriter(f, fieldnames=list(rows[0]))
    w.writeheader()
    w.writerows(rows)
worst = collections.defaultdict(float)
for r in rows:
    if r['result'] == 'PASS' and isinstance(r['rel'], float) and math.isfinite(r['rel']):
        key = r['what'].split('(')[0] if r['group'] == 'distribution' else r['what'].split(': ')[-1]
        worst[key] = max(worst[key], r['rel'])
print('worst passing relative error:', ', '.join('%s %.1e' % kv for kv in sorted(worst.items())))
print('SUMMARY comparisons=%d pass=%d fail=%d' % (len(rows), len(rows) - fails, fails))
sys.exit(1 if fails else 0)
