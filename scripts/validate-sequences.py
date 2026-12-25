#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the Sequences engine against an independent implementation (SEQUENCES-REVAMP-01).

    python scripts/validate-sequences.py --build <.../emulator_pc> [--out DIR]

The reference values are computed here with Fraction and mpmath (50 digits):
no code is shared with the calculator. Exact results must be identical;
decimal ones must agree to 1e-12, or to the tolerance written in the case.
"""
import argparse, math, random, subprocess, sys
from fractions import Fraction as Q
from pathlib import Path
import mpmath as mp

sys.path.insert(0, str(Path(__file__).parent))
from seq_host import ROOT, build

mp.mp.dps = 50
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--build', required=True)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'sequences-revamp' / 'validation')
a = ap.parse_args()

UNDEF = 'undefined'
WHY = ['none', 'irrational', 'limit', 'div0', 'notreal', 'domain', 'notinteger', 'index', 'before', 'depends', 'nocase', 'circular', 'far', 'work', 'large', 'parity', 'engine', 'ask']
ERR = ['none', 'empty', 'incomplete', 'unsupported', 'letter', 'needsindex', 'sumindex', 'badsum', 'inside', 'long', 'relation', 'other', 'circular', 'selfexplicit', 'selfahead', 'initial']
cases = []            # (group, name, lines, [(ask, expected, tolerance)])


def seq(name, kind, first, rules, init=()):
    out = [f'seq {name} {kind} {first}']
    for r in rules if isinstance(rules, list) else [rules]:
        if isinstance(r, tuple):
            out += ['rule ' + r[0], 'when ' + r[1]]
        else:
            out.append('rule ' + r)
    return out + ['init ' + str(i) for i in init]


def case(group, name, lines, asks):
    cases.append((group, name, lines, [(x if len(x) == 3 else (*x, 1e-12)) for x in asks]))


def terms(f, ns, name='u', tol=1e-12):
    return [(f'term {name} {n}', f(n), tol) for n in ns]


# ── explicit ────────────────────────────────────────────────────────────────
E = lambda name, text, f, ns, first=0, tol=1e-12, extra=(): case('explicit', name, [*extra, *seq('u', 'explicit', first, text)], terms(f, ns, tol=tol))
E('2^n', '2^n', lambda n: Q(2) ** n, [0, 1, 2, 3, 40, 64, 200, 999])
E('3n-2 from 1', '3n-2', lambda n: Q(3 * n - 2), [1, 2, 3, 1000, 10 ** 9], 1)
E('n^3', 'n^3', lambda n: Q(n) ** 3, [0, 1, 2, 3, 10 ** 6, 10 ** 9])
E('(1/2)^n', '(1/2)^n', lambda n: Q(1, 2) ** n, [0, 1, 10, 63, 64, 500, 998])
E('decimals stay exact', '0.1n+0.25', lambda n: Q(n, 10) + Q(1, 4), [0, 1, 2, 3, 7, 12345])
E('fraction bar', '(n+1)/(n+2)', lambda n: Q(n + 1, n + 2), [0, 1, 5, 99999])
E('minus before a power', '-2^2+n', lambda n: Q(n - 4), [0, 1, 4])
E('minus after a sign', '3*-n', lambda n: Q(-3 * n), [0, 1, 4])
E('dividing by a negative', '6:-2n', lambda n: Q(-3 * n), [1, 2, 5], 1)
E('division left to right', '12:2*3+n', lambda n: Q(18 + n), [0, 1])
E('implicit product', '2n(n+1)', lambda n: Q(2 * n * (n + 1)), [0, 1, 7])
E('powers of powers', '(2^n)^2', lambda n: Q(4) ** n, [0, 3, 100])
E('negative exponent', 'n^(-2)', lambda n: Q(1, n * n) if n else UNDEF, [0, 1, 2, 10])
E('fractional exponent', 'n^(2/3)', lambda n: Q(round(n ** (1 / 3))) ** 2 if round(n ** (1 / 3)) ** 3 == n else mp.mpf(n) ** (mp.mpf(2) / 3), [0, 1, 2, 8, 27, 28])
E('square root', 'sqrt(n)', lambda n: Q(math.isqrt(n)) if math.isqrt(n) ** 2 == n else mp.sqrt(n), [0, 1, 2, 4, 144, 145, 10 ** 8])
E('square root of a fraction', 'sqrt(n/4)', lambda n: Q(math.isqrt(n), 2) if math.isqrt(n) ** 2 == n else mp.sqrt(n) / 2, [1, 2, 9])
E('cube root of a negative', 'root(3,-n)', lambda n: Q(-round(n ** (1 / 3))) if round(n ** (1 / 3)) ** 3 == n else -mp.cbrt(n), [0, 1, 2, 8, 1000])
E('n-th root', 'root(n,2)', lambda n: Q(2) if n == 1 else mp.root(2, n), [1, 2, 3, 10], 1)
E('factorial', 'n!', lambda n: Q(math.factorial(n)), [0, 1, 5, 20, 21, 100, 160])
E('factorial past the exact limit', 'n!', lambda n: mp.factorial(n), [168, 170], tol=1e-11)
E('sin in radians', 'sin(n)', lambda n: mp.sin(n) if n else Q(0), [0, 1, 2, 1000, 123456], tol=1e-11)
E('sin(n*pi) is 0', 'sin(n*pi)', lambda n: Q(0), [0, 1, 7, 10 ** 6, 10 ** 9])
E('cos(n*pi) alternates', 'cos(pi*n)', lambda n: Q((-1) ** n), [0, 1, 7, 10 ** 6, 10 ** 9 - 1])
E('sin(n*pi/6)', 'sin(n*pi/6)', lambda n: {0: Q(0), 1: Q(1, 2), 2: mp.sqrt(3) / 2, 3: Q(1), 7: Q(-1, 2)}[n], [0, 1, 2, 3, 7])
E('tan(n*pi/4)', 'tan(n*pi/4)', lambda n: {0: Q(0), 1: Q(1), 2: UNDEF, 3: Q(-1), 5: Q(1)}[n], [0, 1, 2, 3, 5])
E('degrees', 'cos(60n)', lambda n: {0: Q(1), 1: Q(1, 2), 2: Q(-1, 2), 3: Q(-1)}[n], [0, 1, 2, 3], extra=['deg'])
E('degrees, not special', 'sin(n)', lambda n: mp.sin(mp.radians(n)) if n % 30 else Q({0: 0, 30: 1}[n], 2), [0, 1, 30, 77], extra=['deg'])
E('inverse in degrees', 'atan(n)', lambda n: {0: Q(0), 1: Q(45), 2: mp.degrees(mp.atan(2))}[n], [0, 1, 2], extra=['deg'])
E('inverse in radians', 'asin(n/2)', lambda n: {0: Q(0), 1: mp.pi / 6, 2: mp.pi / 2, 3: UNDEF}[n], [0, 1, 2, 3])
E('ln', 'ln(n)', lambda n: UNDEF if n == 0 else Q(0) if n == 1 else mp.log(n), [0, 1, 2, 10 ** 6])
E('log', 'log(n)', lambda n: UNDEF if n == 0 else Q(len(str(n)) - 1) if str(n).strip('0') == '1' else mp.log10(n), [0, 1, 10, 50, 1000, 10 ** 9])
E('log in base 2', 'logb(2,n)', lambda n: Q(n.bit_length() - 1) if n & (n - 1) == 0 else mp.log(n, 2), [1, 2, 3, 1024], 1)
E('e^(-n)', 'e^(-n)', lambda n: mp.exp(-n) if n else Q(1), [0, 1, 20, 700])
E('(1+1/n)^n', '(1+1/n)^n', lambda n: (1 + Q(1, n)) ** n if n < 100 else (1 + mp.mpf(1) / n) ** n, [1, 2, 50, 1000, 10 ** 6], 1, 1e-9)
E('absolute value', '|3-n|', lambda n: Q(abs(3 - n)), [0, 3, 9])
E('floor, ceil, round', 'floor(n/2)+10ceil(n/3)+100round(n/2)', lambda n: Q(n // 2 + 10 * -(-n // 3) + 100 * ((n + 1) // 2)), [0, 1, 2, 3, 7, 9])
E('rounding negatives', 'round(-n/2)+100floor(-n/2)', lambda n: Q((1 - n) // 2 + 100 * (-n // 2)), [0, 1, 2, 3])
E('floor of an irrational', 'floor(n*sqrt(2))', lambda n: Q(math.isqrt(2 * n * n)), [0, 1, 2, 5, 100000], tol=0)
E('gcd and lcm', 'gcd(n,12)+1000lcm(n,12)', lambda n: Q(math.gcd(n, 12) + 1000 * math.lcm(n, 12)), [0, 1, 8, 18])
E('remainder', 'irem(n,3)+10irem(-n,3)', lambda n: Q(n % 3 + 10 * (-n % 3)), [0, 1, 2, 3, 4, 5])
E('remainder by a negative, by 0', 'irem(7,2-n)', lambda n: UNDEF if n == 2 else Q(7 % abs(2 - n)), [0, 1, 2, 3, 7])
E('binomials', 'binomial(n,3)', lambda n: Q(math.comb(n, 3)), [3, 4, 10, 60, 1000], 3)
E('permutations', 'perm(n,2)', lambda n: Q(n * (n - 1)), [2, 5, 100], 2)
E('middle binomial', 'binomial(2n,n)', lambda n: Q(math.comb(2 * n, n)), [0, 1, 10, 100, 400])
E('hyperbolic', 'sinh(n)-tanh(n)+cosh(n)', lambda n: Q(1) if n == 0 else mp.sinh(n) - mp.tanh(n) + mp.cosh(n), [0, 1, 5])
E('sum up to n', 'sum(k,1,n,k^2)', lambda n: Q(n * (n + 1) * (2 * n + 1), 6), [0, 1, 5, 100, 2000])
E('sum with n inside', 'sum(k,0,n,k*n)', lambda n: Q(n * n * (n + 1), 2), [0, 1, 6, 50])
E('nested sums', 'sum(k,1,n,sum(j,1,k,j))', lambda n: Q(n * (n + 1) * (n + 2), 6), [0, 1, 5, 40])
E('harmonic', 'sum(k,1,n,1/k)', lambda n: sum((Q(1, k) for k in range(1, n + 1)), Q(0)), [0, 1, 10, 100, 500])
E('integral (Calculation)', 'int(x,0,n,x^2)', lambda n: Q(n ** 3, 3), [0, 1, 2, 5])
E('integral with n inside', 'int(x,0,1,x^n)', lambda n: Q(1, n + 1), [0, 1, 4])
E('letter n in capitals', '2N+1', lambda n: Q(2 * n + 1), [0, 1, 9])
E('stored variables', 'A*n+B', lambda n: Q(5, 2) * n - 7, [0, 1, 9], extra=['var A 5 2', 'var B -7 1'])
E('long decimal literal', '1.234567890123456789n', lambda n: Q(1234567890123456789, 10 ** 18) * n, [1, 10 ** 9])

# ── first and second order ──────────────────────────────────────────────────
def first(f, start, first_index=0):
    memo = [start]
    def u(n):
        while len(memo) <= n - first_index:
            m = first_index + len(memo) - 1
            memo.append(f(memo[-1], m))
        return memo[n - first_index]
    return u
def second(f, a, b, first_index=0):
    memo = [a, b]
    def u(n):
        while len(memo) <= n - first_index:
            memo.append(f(memo[-1], memo[-2], first_index + len(memo) - 2))
        return memo[n - first_index]
    return u
R = lambda name, kind, text, u, ns, init, fst=0, tol=1e-12: case('recursive', name, seq('u', kind, fst, text, init), terms(u, ns, tol=tol))
R('1.5u-2', 'first', '1.5u[n]-2', first(lambda u, n: Q(3, 2) * u - 2, Q(1)), [0, 1, 2, 10, 100, 600], [1])
R('u/2+1 from 1', 'first', 'u[n]/2+1', first(lambda u, n: u / 2 + 1, Q(3), 1), [1, 2, 3, 4, 5, 300], [3], 1)
R('uses n', 'first', 'u[n]+n', first(lambda u, n: u + n, Q(0)), [0, 1, 5, 5000, 100000], [0])
R('n*u', 'first', '(n+1)*u[n]', first(lambda u, n: (n + 1) * u, Q(1)), [0, 5, 30, 160], [1])
R('u(n) with brackets', 'first', '2u(n)+1', first(lambda u, n: 2 * u + 1, Q(1)), [0, 5, 100], [1])
R('Fibonacci', 'second', 'u[n+1]+u[n]', second(lambda b, c, n: b + c, Q(0), Q(1)), [0, 1, 2, 10, 90, 100, 1000, 1400], [0, 1])
R('Pell', 'second', '2u[n+1]+u[n]', second(lambda b, c, n: 2 * b + c, Q(0), Q(1), 1), [1, 2, 3, 50], [0, 1], 1)
R('second order with n', 'second', 'n*u[n+1]-u[n]/2', second(lambda b, c, n: n * b - c / 2, Q(1), Q(3)), [0, 1, 2, 3, 20], [1, 3])
R('Muller', 'second', '111-1130/u[n+1]+3000/(u[n+1]*u[n])', second(lambda b, c, n: 111 - Q(1130) / b + Q(3000) / (b * c), Q(2), Q(-4)), [2, 5, 20], [2, -4])
R('Newton for sqrt 2', 'first', '(u[n]+2/u[n])/2', first(lambda u, n: (u + 2 / u) / 2, Q(1)), [0, 1, 4, 8], [1])
R('Newton, past the exact limit', 'first', '(u[n]+2/u[n])/2', lambda n: mp.sqrt(2), [12, 50], [1])
R('irrational start', 'first', 'sqrt(1+u[n])', first(lambda u, n: mp.sqrt(1 + u), mp.sqrt(2)), [0, 1, 40], ['sqrt(2)'])
R('logistic 2.5', 'first', '2.5u[n](1-u[n])', first(lambda u, n: Q(5, 2) * u * (1 - u), Q(1, 5)), [0, 1, 5, 7], ['0.2'])
R('logistic 2.5 from 0.3', 'first', '2.5u[n](1-u[n])', lambda n: mp.mpf('0.6'), [200], ['0.3'])
R('fraction start', 'first', 'u[n]^2', first(lambda u, n: u * u, Q(2, 3)), [0, 1, 5, 9], ['2/3'])
R('constant', 'first', 'u[n]', lambda n: Q(7), [0, 5, 100000], [7])
R('first index 3', 'first', 'u[n]+2n', first(lambda u, n: u + 2 * n, Q(1), 3), [3, 4, 10], [1], 3)

# ── links ───────────────────────────────────────────────────────────────────
sq = seq('u', 'explicit', 0, 'n^2')
case('linked', 'difference', sq + seq('v', 'explicit', 0, 'u[n+1]-u[n]'), terms(lambda n: Q(2 * n + 1), [0, 1, 50, 10 ** 6], 'v'))
case('linked', 'partial sum as a sequence', sq + seq('v', 'explicit', 0, 'S_u(n)'), terms(lambda n: Q(n * (n + 1) * (2 * n + 1), 6), [0, 1, 15, 16, 17, 1000, 3], 'v'))
case('linked', 'mean of the terms', sq + seq('v', 'explicit', 0, 'S_u(n)/(n+1)'), terms(lambda n: Q(n * (2 * n + 1), 6), [0, 1, 40], 'v'))
case('linked', 'subsequence u(2n)', sq + seq('v', 'explicit', 0, 'u(2n)'), terms(lambda n: Q(4 * n * n), [0, 1, 50], 'v'))
case('linked', 'index out of a sequence', sq + seq('v', 'explicit', 0, 'u(u(n))'), terms(lambda n: Q(n ** 4), [0, 1, 9], 'v'))
fib = second(lambda b, c, n: b + c, Q(0), Q(1))
F_ = seq('u', 'second', 0, 'u[n+1]+u[n]', [0, 1])
case('linked', 'ratio of Fibonacci terms', F_ + seq('v', 'explicit', 1, 'u[n+1]/u[n]'), terms(lambda n: fib(n + 1) / fib(n), [1, 2, 60], 'v'))
case('linked', 'three in a row', F_ + seq('v', 'explicit', 0, 'u[n]^2') + seq('w', 'explicit', 0, 'S_v(n)-u[n]*u[n+1]'), terms(lambda n: Q(0), [0, 1, 30, 200], 'w'))
case('linked', 'recursion fed by another', sq + seq('v', 'first', 0, 'v[n]+u[n]', [0]), terms(lambda n: Q((n - 1) * n * (2 * n - 1), 6), [0, 1, 2, 500], 'v'))
case('linked', 'recursion on its own sum', seq('u', 'first', 0, 'S_u(n)+1', [1]), terms(lambda n: Q(2) ** n, [0, 1, 2, 40, 300]))
case('linked', 'different first indices', seq('u', 'explicit', 3, 'n') + seq('v', 'first', 1, 'v[n]+u[n+3]', [0]), terms(first(lambda v, n: v + n + 3, Q(0), 1), [1, 2, 30], 'v'))
case('linked', 'sum of terms inside sigma', sq + seq('v', 'explicit', 0, 'sum(k,0,n,u(k))'), terms(lambda n: Q(n * (n + 1) * (2 * n + 1), 6), [0, 1, 60], 'v'))
case('linked', 'integral up to a term', sq + seq('v', 'explicit', 0, 'int(x,0,u[n],2x)'), terms(lambda n: Q(n ** 4), [0, 1, 3], 'v'))

# ── coupled ─────────────────────────────────────────────────────────────────
def couple(f, g, a, b):
    m = [(a, b)]
    def at(n, k):
        while len(m) <= n: m.append((f(*m[-1]), g(*m[-1])))
        return m[n][k]
    return at
lv = couple(lambda r, x: r * (Q('1.05') - Q('0.001') * x), lambda r, x: x * (Q('0.97') + Q('0.0002') * r), Q(200), Q(20))
prey = seq('u', 'first', 0, 'u[n]*(1.05-0.001v[n])', [200]) + seq('v', 'first', 0, 'v[n]*(0.97+0.0002u[n])', [20])
case('coupled', 'predator and prey', prey, terms(lambda n: lv(n, 0), [1, 2, 5]) + terms(lambda n: lv(n, 1), [1, 2, 5], 'v'))
lvm = couple(lambda r, x: r * (mp.mpf('1.05') - mp.mpf('0.001') * x), lambda r, x: x * (mp.mpf('0.97') + mp.mpf('0.0002') * r), mp.mpf(200), mp.mpf(20))
case('coupled', 'predator and prey, n = 400', prey, terms(lambda n: lvm(n, 0), [400], tol=1e-10) + terms(lambda n: lvm(n, 1), [400], 'v', 1e-10))
mk = couple(lambda p, q: Q('0.9') * p + Q('0.5') * q, lambda p, q: Q('0.1') * p + Q('0.5') * q, Q(1), Q(0))
case('coupled', 'Markov chain', seq('u', 'first', 0, '0.9u[n]+0.5v[n]', [1]) + seq('v', 'first', 0, '0.1u[n]+0.5v[n]', [0]),
     terms(lambda n: mk(n, 0), [1, 2, 50, 200]) + terms(lambda n: mk(n, 1), [1, 2, 50, 200], 'v'))
def three():
    m = [(Q(1), Q(0), Q(0))]
    def at(n, k):
        while len(m) <= n:
            x, y, z = m[-1]
            m.append((x / 2 + y / 3, x / 2 + z / 4, 2 * y / 3 + 3 * z / 4))
        return m[n][k]
    return at
m3 = three()
case('coupled', 'three states', seq('u', 'first', 0, 'u[n]/2+v[n]/3', [1]) + seq('v', 'first', 0, 'u[n]/2+w[n]/4', [0]) + seq('w', 'first', 0, '2v[n]/3+3w[n]/4', [0]),
     sum((terms(lambda n, k=k: m3(n, k), [1, 2, 3, 40], s) for k, s in enumerate('uvw')), []))
sw = couple(lambda p, q: q, lambda p, q: p, Q(1), Q(2))
case('coupled', 'swap: old values', seq('u', 'first', 0, 'v[n]', [1]) + seq('v', 'first', 0, 'u[n]', [2]), terms(lambda n: sw(n, 0), [0, 1, 2, 3]) + terms(lambda n: sw(n, 1), [0, 1, 2, 3], 'v'))

# ── by cases ────────────────────────────────────────────────────────────────
collatz = lambda u, n: u / 2 if u % 2 == 0 else 3 * u + 1
C = [('u[n]/2', 'even u[n]'), ('3u[n]+1', 'odd u[n]')]
case('cases', 'Collatz from 6', seq('u', 'first', 0, C, [6]), [(f'term u {n}', Q(v)) for n, v in enumerate([6, 3, 10, 5, 16, 8, 4, 2, 1, 4, 2, 1])])
c27 = first(collatz, Q(27))
case('cases', 'Collatz from 27', seq('u', 'first', 0, C, [27]), terms(c27, range(0, 113)))
case('cases', 'on n, even and odd', seq('u', 'explicit', 0, [('n', 'even n'), ('-n', 'odd n')]), terms(lambda n: Q(n if n % 2 == 0 else -n), [0, 1, 2, 7, 10 ** 9]))
case('cases', 'chained condition', seq('u', 'explicit', 0, [('1', 'rel n<3'), ('n', 'rel 3<=n<=6'), ('0', 'otherwise')]), terms(lambda n: Q(1 if n < 3 else n if n <= 6 else 0), range(0, 9)))
case('cases', 'four branches', seq('u', 'explicit', 0, [('10', 'rel n=0'), ('20', 'rel n!=1'), ('30', 'rel n>=1'), ('40', 'otherwise')]), terms(lambda n: Q({0: 10, 1: 30}.get(n, 20)), [0, 1, 2, 9]))
case('cases', 'condition on the previous term', seq('u', 'first', 0, [('u[n]+5', 'rel u[n]<20'), ('u[n]-17', 'rel u[n]>=20')], [0]), terms(first(lambda u, n: u + 5 if u < 20 else u - 17, Q(0)), [0, 1, 4, 5, 6, 200]))
case('cases', 'condition with a decimal bound', seq('u', 'first', 0, [('1.1u[n]', 'rel u[n]<=1.5'), ('u[n]/2', 'otherwise')], [1]), terms(first(lambda u, n: Q(11, 10) * u if u <= Q(3, 2) else u / 2, Q(1)), [1, 4, 5, 6, 60]))
case('cases', 'no case applies', seq('u', 'explicit', 0, [('1', 'rel n<2'), ('2', 'rel n>2')]), [('term u 1', Q(1)), ('term u 2', 'nocase'), ('term u 3', Q(2))])
case('cases', 'even and odd of a fraction', seq('u', 'first', 0, C, ['1/2']), [('term u 0', Q(1, 2)), ('term u 1', 'nocase'), ('term u 2', 'depends')])
case('cases', 'otherwise with a fraction', seq('u', 'first', 0, [('u[n]/2', 'even u[n]'), ('u[n]+1', 'otherwise')], ['1/2']), terms(first(lambda u, n: u / 2 if u.denominator == 1 and u % 2 == 0 else u + 1, Q(1, 2)), [1, 2, 3]))
case('cases', 'the first case that holds wins', seq('u', 'explicit', 0, [('1', 'rel n<5'), ('2', 'rel n<9'), ('3', 'otherwise')]), terms(lambda n: Q(1 if n < 5 else 2 if n < 9 else 3), [4, 5, 9]))
case('cases', 'second order by cases', seq('u', 'second', 0, [('u[n+1]-u[n]', 'rel u[n+1]>u[n]'), ('u[n+1]+u[n]', 'otherwise')], [1, 2]), terms(second(lambda b, c, n: b - c if b > c else b + c, Q(1), Q(2)), range(2, 12)))
case('cases', 'halving by cases, computed index', seq('u', 'explicit', 0, [('0', 'rel n=0'), ('u(floor(n/2))+1', 'otherwise')]), terms(lambda n: Q(n.bit_length()), [0, 1, 1000, 10 ** 9]))
case('cases', 'only the chosen case is computed', seq('u', 'explicit', 0, [('0', 'rel n=0'), ('1/n', 'otherwise')]), terms(lambda n: Q(1, n) if n else Q(0), [0, 1, 4]))

# ── sums ────────────────────────────────────────────────────────────────────
H = lambda n: sum((Q(1, k) for k in range(1, n + 1)), Q(0))
case('sums', '(1/2)^n', seq('u', 'explicit', 0, '(1/2)^n'), [('sum u 10', Q(2047, 1024)), ('range u 0 10', Q(2047, 1024)), ('sum u 0', Q(1)), ('sum u 500', 2 - Q(1, 2 ** 500))])
case('sums', 'n^2', sq, [('range u 5 10', Q(355)), ('range u 7 7', Q(49)), ('range u 999999000 1000000000', sum(Q(k * k) for k in range(999999000, 10 ** 9 + 1))), ('sum u 100000', Q(100000 * 100001 * 200001, 6))])
case('sums', '1/n', seq('u', 'explicit', 1, '1/n'), [('sum u 1', Q(1)), ('sum u 200', H(200)), ('sum u 12366', mp.harmonic(12366)), ('sum u 12367', mp.harmonic(12367)), ('sum u 100000', mp.harmonic(100000)), ('range u 100 300', H(300) - H(99)), ('sum u 31', H(31)), ('sum u 32', H(32)), ('sum u 33', H(33))])
case('sums', 'Fibonacci', F_, [('sum u 50', fib(52) - 1), ('sum u 300', fib(302) - 1), ('range u 10 20', fib(22) - fib(11))])
case('sums', 'alternating decimals', seq('u', 'explicit', 1, '(-1)^n*sqrt(n)'), [('sum u 50', sum((-1) ** n * mp.sqrt(n) for n in range(1, 51))), ('sum u 3000', sum((-1) ** n * mp.sqrt(n) for n in range(1, 3001)), 1e-10)])
case('sums', 'an undefined term stops the sum', seq('u', 'explicit', 0, '1/(n-3)'), [('sum u 2', -Q(1, 3) - Q(1, 2) - 1), ('sum u 3', 'depends'), ('sum u 50', 'depends'), ('range u 4 6', 1 + Q(1, 2) + Q(1, 3)), ('range u 2 4', 'depends')])
case('sums', 'outside the sequence', seq('u', 'explicit', 2, 'n'), [('range u 0 5', 'before'), ('sum u 1', 'before'), ('range u 2 5', Q(14))])

# ── undefined terms ─────────────────────────────────────────────────────────
case('undefined', '1/(n-2)', seq('u', 'explicit', 0, '1/(n-2)'), [('term u 1', Q(-1)), ('term u 2', 'div0'), ('term u 3', Q(1))])
case('undefined', 'combinations and permutations of a negative total', seq('u', 'explicit', 0, 'binomial(n-1,n-1)') + seq('v', 'explicit', 0, 'perm(n-1,2)') + seq('w', 'explicit', 0, 'binomial(n,-1)'),
     [('term u 0', 'domain'), ('term u 1', Q(1)), ('term u 9', Q(1)), ('term v 0', 'domain'), ('term v 5', Q(12)), ('term w 3', 'domain')])
case('undefined', 'sqrt(3-n)', seq('u', 'explicit', 0, 'sqrt(3-n)'), [('term u 2', Q(1)), ('term u 3', Q(0)), ('term u 4', 'notreal')])
case('undefined', 'complex on, real result', ['complex'] + seq('u', 'explicit', 0, 'sqrt(-n)^2'), [('term u 0', Q(0)), ('term u 4', Q(-4))])
case('undefined', 'complex on, complex result', ['complex'] + seq('u', 'explicit', 0, 'sqrt(-n)'), [('term u 4', 'notreal')])
case('undefined', 'recursion through 0', seq('u', 'first', 0, '1/(u[n]-1)', [2]), [('term u 1', Q(1)), ('term u 2', 'div0'), ('term u 3', 'depends 2'), ('term u 90', 'depends 2')])
case('undefined', 'recursion leaves the reals', seq('u', 'first', 0, 'sqrt(u[n]-1)', [5]), [('term u 1', Q(2)), ('term u 2', Q(1)), ('term u 3', Q(0)), ('term u 4', 'notreal'), ('term u 5', 'depends 4')])
case('undefined', 'depends on another sequence', seq('u', 'explicit', 0, '1/(n-2)') + seq('v', 'explicit', 0, 'u[n]+1'), [('term v 1', Q(0)), ('term v 2', 'depends 2'), ('term v 3', Q(2))])
case('undefined', 'before the first term', seq('u', 'explicit', 1, 'n') + seq('v', 'explicit', 0, 'u[n-1]'), [('term v 0', 'before'), ('term v 1', 'before'), ('term v 2', Q(1))])
case('undefined', 'index not whole', sq + seq('v', 'explicit', 0, 'u(n/2)'), [('term v 2', Q(1)), ('term v 3', 'index'), ('term v 4', Q(4))])
case('undefined', '0^0', seq('u', 'explicit', 0, 'n^n'), [('term u 0', 'domain'), ('term u 1', Q(1)), ('term u 5', Q(3125))])
case('undefined', 'tan 90 degrees', ['deg'] + seq('u', 'explicit', 0, 'tan(90n)'), [('term u 0', Q(0)), ('term u 1', 'domain'), ('term u 2', Q(0))])
case('undefined', 'negative base, fractional power', seq('u', 'explicit', 0, '(1-n)^(1/2)'), [('term u 1', Q(0)), ('term u 2', 'notreal')])

# ── large n and limits ──────────────────────────────────────────────────────
case('large n', 'first index 1000000', seq('u', 'explicit', 10 ** 6, 'n+1'), [('term u 1000000', Q(10 ** 6 + 1)), ('term u 999999', 'before')])
case('large n', 'recursion from 1000000', seq('u', 'first', 10 ** 6, 'u[n]+1', [0]), [('term u 1000100', Q(100)), ('term u 1100000', Q(100000)), ('term u 1100001', 'far')])
case('large n', 'recursion past the last step', seq('u', 'first', 0, 'u[n]+1', [0]), [('term u 100000', Q(100000)), ('term u 100001', 'far')])
case('large n', 'explicit past the last index', seq('u', 'explicit', 0, 'n'), [('term u 1000000000', Q(10 ** 9)), ('term u 1000000001', 'far')])
case('large n', 'where the decimals start', seq('u', 'explicit', 0, '2^n'), [('term u 1005', mp.mpf(2) ** 1005), ('from u', '1000'), ('term u 1024', 'large')])
case('large n', 'where the decimals start, recursion', seq('u', 'first', 0, '1.5u[n]-2', [1]), [('term u 700', 4 - 3 * mp.mpf(1.5) ** 700), ('from u', '630')])
case('large n', 'a sum that is too long', seq('u', 'explicit', 0, 'sum(k,1,n,1/k)'), [('term u 900000', 'work')])
case('large n', 'growth past a double', seq('u', 'first', 0, 'u[n]^2', [3]), [('term u 9', Q(3) ** 512), ('term u 10', 'large'), ('term u 11', 'depends 10')])

# ── problems in the text ────────────────────────────────────────────────────
P = lambda name, lines, want, s='u': case('messages', name, lines, [(f'diag {s}', want)])
P('u = v, v = u', seq('u', 'explicit', 0, 'v[n]') + seq('v', 'explicit', 0, 'u[n]'), 'circular u cycle 0 1 0')
P('through a sum', seq('u', 'explicit', 0, 'S_v(n)') + seq('v', 'explicit', 0, 'u[n]+1'), 'circular u cycle 0 4 1 0')
P('explicit chain without a start', seq('u', 'explicit', 0, 'v[n-1]') + seq('v', 'explicit', 0, 'u[n-1]'), 'circular v cycle 1 0 1', 'v')
P('recursion that starts it is fine', seq('u', 'first', 0, 'v[n]+1', [0]) + seq('v', 'explicit', 0, '2u[n]'), 'none')
P('coupled through the same index', seq('u', 'first', 0, 'v[n+1]', [0]) + seq('v', 'first', 0, 'u[n+1]', [0]), 'circular u cycle 0 1 0')
P('explicit using itself', seq('u', 'explicit', 0, 'u[n-1]+1'), 'selfexplicit u')
P('u(n+1) uses u(n+1)', seq('u', 'first', 0, 'u[n+1]+1', [0]), 'selfahead u')
P('missing sequence', seq('u', 'explicit', 0, 'w[n]'), 'other w')
P('unknown letter', seq('u', 'explicit', 0, 'k*n'), 'letter k')
P('u without index', seq('u', 'first', 0, '2u', [1]), 'needsindex u')
P('S_u without index', sq + seq('v', 'explicit', 0, 'S_u+1'), 'sumindex u', 'v')
P('incomplete', seq('u', 'explicit', 0, '2^_'), 'incomplete')
P('dangling operator', seq('u', 'explicit', 0, '2n+'), 'incomplete')
P('condition without relation', seq('u', 'explicit', 0, [('1', 'rel n'), ('2', 'otherwise')]), 'relation')
P('initial term with n', seq('u', 'first', 0, 'u[n]', ['n']), 'initial')

# ── generated: the same random recursion in both implementations ───────────
rng = random.Random(20261225)
for i in range(60):
    p, q = Q(rng.randint(-9, 9), rng.randint(1, 6)), Q(rng.randint(-20, 20), rng.randint(1, 8))
    s = Q(rng.randint(-9, 9), rng.randint(1, 4))
    t = lambda x: f'({x.numerator}/{x.denominator})'
    fst = rng.randint(0, 5)
    k = rng.randint(-3, 3)
    u = first(lambda u, n: p * u + q + k * n, s, fst)
    text = f'{t(p)}*u[n]+{t(q)}+({k})*n'
    tot = lambda n: sum((u(j) for j in range(fst, n + 1)), Q(0))
    case('generated', f'#{i}: {text}', seq('u', 'first', fst, text, [t(s)]), terms(u, [fst, fst + 1, fst + 17, fst + 60]) + [(f'sum u {fst + 37}', tot(fst + 37)), (f'range u {fst + 9} {fst + 30}', tot(fst + 30) - tot(fst + 8))])

# ── the same expression through Calculation (Giac), term by term ────────────
EXTRA = ['n^n', '0^n', '(-8)^(1/3)+n', '(-2)^n', '(-n)^3', 'n^(1/2)', '(n/2)!', '(-n)!', 'round(n/2)', 'round(-n/2)', 'round(n/3)', 'ceil(-n/2)', 
         'gcd(n,0)', 'lcm(-n,6)', 'lcm(-n,-6)', 'lcm(n,-4)', 'gcd(-n,6)', 'gcd(n/2,3)', 'binomial(5,n)', 'binomial(n,-1)', 'perm(5,n)', 'perm(n,5)', 'log(n/100)', 'logb(n,8)', 'logb(1/2,n)', 'ln(-n)',
         'asin(n)', 'acos(n)', 'acos(-n/2)', 'atan(-n)', 'tan(n*pi/2)', 'tan(n*pi/3)', 'sin(-n*pi/3)', 'cos(n*pi/12)', 'sin(n/7)', 'sinh(n)', 'acosh(n)', 'atanh(n)', 'asinh(-n)', 'root(3,n-3)',
         'root(4,n-3)', 'root(n,-8)', '|n-3|/(n-3)', 'e^n', 'e^(-n/2)', 'ln(e^n)', 'sqrt(n)*sqrt(n)', 'sum(k,n,3,k)', 'sum(k,3,n,k)', 'sum(k,0,n,(-1)^k/(2k+1))', '1:2n', '1/2n', '-n^2', '(-n)^2',
         '2^(3^(n/2))', 'n-3*-n', '2-(-n)', '(1/3)^n', '0.1^n', '1/(n^2-4)', 'sqrt(n^2-9)', 're(n)', 'im(n)+n', 'conj(n)', 'arg(-n)', 'floor(-n/3)', 'n*pi', 'pi/n', 'pi^n', 'A^n', 'e*n', '(n+1)/(n-2)*(n-2)']
for deg in (False, True):
    for text in EXTRA:
        name = ('deg ' if deg else '') + text
        qs = [(f'{kind} u {n}', None) for n in range(0, 7) for kind in ('term', 'calc')]
        case('Calculation', name, (['deg'] if deg else []) + ['var A -3 2'] + seq('u', 'explicit', 0, text), qs)

exe = build('sequences_dump', a.build, a.out)
feed, asks = [], []
for g, name, lines, qs in cases:
    feed += ['case ' + name, *lines]
    for q, want, tol in qs:
        feed.append('ask ' + q)
        asks.append((g, name, q, want, tol))
(a.out / 'cases.txt').write_text('\n'.join(feed) + '\n', encoding='utf-8')
r = subprocess.run([str(exe), str(a.out / 'cases.txt')], capture_output=True, text=True, timeout=600)
if r.returncode:
    sys.exit(f'the engine stopped: exit {r.returncode}\n{r.stdout[-500:]}{r.stderr[-500:]}')
got = [l for l in r.stdout.splitlines() if not l.startswith(('case ', 'calls '))]
assert len(got) == len(asks), (len(got), len(asks))


def check(want, tol, text):
    k, *rest = text.split()
    if k == 'problem':
        name, letter = ERR[int(rest[0])], rest[1]
        full = name + ('' if letter == '-' else ' ' + letter) + ('' if rest[-1] == 'cycle' else ' ' + text[text.index('cycle'):])
        return full == want
    if isinstance(want, str):
        if k != 'undefined': return text == want
        why = WHY[int(rest[0])]
        return want == UNDEF and why not in ('work', 'engine', 'ask') or want == why or want == f'{why} {rest[2]}'
    if k == 'exact': return isinstance(want, Q) and Q(rest[0]) == want
    if k != 'approx': return False
    v = mp.mpf(float(rest[0]))
    if isinstance(want, Q): return False                 # it had to stay exact
    return abs(v - want) <= tol * max(1, abs(want))


def same(x, y):
    # Undefined in both, or the same number. "Exact here, decimal there" is fine when they agree.
    a, b = x.split(), y.split()
    if a[0] == 'undefined' or b[0] == 'undefined': return a[0] == b[0]
    f = lambda t: mp.mpf(Q(t[1]).numerator) / Q(t[1]).denominator if t[0] == 'exact' else mp.mpf(float(t[1]))
    if a[0] == b[0] == 'exact': return a[1] == b[1]
    return abs(f(a) - f(b)) <= mp.mpf('1e-11') * max(1, abs(f(b)))


table, failed = {}, []
previous = ''
for (g, name, q, want, tol), text in zip(asks, got):
    if want is None and q.startswith('term'):
        previous = text
        continue
    ok = same(previous, text) if want is None else check(want, tol, text)
    if want is None: want = 'Calculation gives ' + text; text = previous
    p, f = table.get(g, (0, 0))
    table[g] = (p + ok, f + (not ok))
    if not ok: failed.append(f'FAIL {g} | {name} | {q} | expected {str(want)[:80]} | got {text[:120]}')
lines = [f'{"group":<12}{"cases":>7}{"checks":>8}{"PASS":>7}{"FAIL":>6}']
for g, (p, f) in table.items():
    lines.append(f'{g:<12}{sum(c[0] == g for c in cases):>7}{p + f:>8}{p:>7}{f:>6}')
lines.append(f'{"total":<12}{len(cases):>7}{sum(p + f for p, f in table.values()):>8}{sum(p for p, _ in table.values()):>7}{len(failed):>6}')
print('\n'.join(lines + failed))
(a.out / 'validation.txt').write_text('\n'.join(lines + failed) + '\n', encoding='utf-8')
sys.exit(1 if failed else 0)
