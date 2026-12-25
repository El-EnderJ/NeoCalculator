#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Integer functions and large numbers through Calculation, against Python.

    python scripts/test-integer-functions.py --build <.../emulator_pc> [--out DIR]
"""
import argparse, math, random, re, subprocess, sys
from decimal import Decimal, getcontext
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from seq_host import ROOT, build

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--build', required=True)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'integer-functions')
a = ap.parse_args()
if hasattr(sys, 'set_int_max_str_digits'):
    sys.set_int_max_str_digits(0)
getcontext().prec = 40
getcontext().Emax = 10**12

LARGE, SMALL, NUMBERS, NEGATIVE, ONLY = ('integer: too large', 'integer: too small', 'integer: large numbers', 'integer: negative argument', 'integer: integers only')
UNDEFINED = 'undefined'
binomial = lambda n, k: NEGATIVE if n < 0 or k < 0 else math.comb(n, k)
perm = lambda n, k: NEGATIVE if n < 0 or k < 0 else LARGE if math.perm(n, k) >= 10**2000 else math.perm(n, k)

random.seed(20261225)
cases = []
edge = [-(2**40), -(2**31), -1000, -3, -2, -1, 0, 1, 2, 3, 7, 20, 41, 999, 1000]
for n in edge:
    for k in edge:
        cases += [(f'binomial({n},{k})', binomial(n, k)), (f'perm({n},{k})', perm(n, k)), (f'lcm({n},{k})', math.lcm(n, k)), (f'gcd({n},{k})', math.gcd(n, k))]
for _ in range(400):
    n = random.randrange(0, random.choice((50, 2000, 10**6, 10**12, 10**30)))
    k = random.randrange(0, 60)
    if random.random() < .4: k = max(0, n - k)
    if k > 10**6 or n - k > 10**6: cases.append((f'binomial({n},{k})', math.comb(n, min(k, n - k)) if k <= n and min(k, n - k) < 100 else (0 if k > n else LARGE)))
    else: cases.append((f'binomial({n},{k})', math.comb(n, k)))
    x, y = (random.choice((-1, 1)) * random.getrandbits(random.choice((8, 31, 64, 200))) for _ in 'ab')
    cases.append((f'lcm({x},{y})', math.lcm(x, y)))
cases += [(f'{n}!', math.factorial(n)) for n in [*range(0, 30), 170, 171, 700, 800]]
cases += [(f'({n})!', UNDEFINED) for n in (-1, -2, -1000, -(2**31), -(2**40))]
# The size is known before computing.
cases += [('binomial(1000000,999999)', 10**6), ('binomial(1000000,2)', math.comb(10**6, 2)), ('perm(1000000,3)', math.perm(10**6, 3)), ('perm(5,1000000)', 0), ('perm(5,2^70)', 0)]
cases += [(t, LARGE) for t in ('2^1000000', '2^200000', '(-2)^1000001', '(3/2)^100000', '(2^3000)^60', 'sqrt(2)^1000000', '9^(9^9)', '1000000!', '(10^10)!', '900!', '1000!', '1200!', '1500!', '2^6700', '2^13000', '(3/2)^5000', 'binomial(1000000,500000)', 'perm(100000,50000)', '10^5000')]
cases += [(t, SMALL) for t in ('1/2^1000000', '2^(-1000000)', '10^(-5000)')]
cases += [(t, NUMBERS) for t in ('9^(9^(9^9))', '2^1000000*sin(1)-2^1000000*sin(1)', 'sum(k,1,1000000,2^k)')]
cases += [('2^1000000/2^999999', 2), ('2^1000000/2^1000003', Decimal('0.125')), ('(1+1/1000000)^1000000', Decimal('2.71828046932')), ('(1-1/1000)^100000', Decimal(999)**100000 / Decimal(1000)**100000)]
cases += [('(-1)^1000001', -1), ('1^1000000', 1), ('0^1000000', 0), ('2^6600', 2**6600), ('(2^100)^3', 2**300)]
# An error inside something else.
for inner, error in (('binomial(-1,1)', NEGATIVE), ('perm(2-3,1)', NEGATIVE), ('irem(15/2,2)', ONLY), ('2^1000000*sin(1)', LARGE), ('(2-3)!', UNDEFINED)):
    cases += [(o.format(inner), error) for o in ('gcd({},5)', 'lcm(5,{})', '1/({})', '1+{}', 'sum(k,1,3,k*{})', '|{}|', 'sqrt({})', 'floor({})') if not (error == LARGE and o in ('1/({})', 'gcd({},5)', 'lcm(5,{})'))]
cases += [(t, ONLY) for t in ('irem(7.5,2)', 'irem(7,2.5)', 'irem(pi,2)', 'irem(sqrt(2),2)', 'irem(x,5)')] + [('irem(7.0,4.0)', 3)]
# Every term of a sum has its rules checked.
cases += [('sum(k,0,5,binomial(k-2,1))', NEGATIVE), ('sum(k,1,3,(k-2)!)', UNDEFINED), ('sum(k,1,5,irem(k,3))', 6), ('sum(k,1,3001,lcm(k,2))', sum(math.lcm(k, 2) for k in range(1, 3002))),
          ('sum(k,0,60,binomial(60,k))', 2**60), ('sum(k,0,8,k!)', sum(math.factorial(k) for k in range(9))), ('sum(k,1,5,sum(q,1,k,q!))', 199), ('sum(k,3,6,perm(6,k))', sum(math.perm(6, k) for k in range(3, 7)))]
# As before.
cases += [('binomial(11/2,2)', Decimal('12.375')), ('binomial(-3/2,2)', NEGATIVE), ('1.5!', Decimal('1.32934038818')), ('lcm(1/2,1/3)', 1), ('1/3+1/6', Decimal('0.5')), ('7^2.5', Decimal('129.641814242'))]
# The decimal form of a finite number is never infinity.
decimals = {t: v for t, v in (('2^2000', Decimal(2)**2000), ('10^400', Decimal(10)**400), ('-(3^900)', -Decimal(3)**900), ('800!', Decimal(math.factorial(800))), ('(3/2)^2500', Decimal(1.5)**2500), ('e^1000', Decimal(1000).exp()), ('sqrt(10^700)', Decimal(10)**350))}
cases += [(t, None) for t in decimals]

exe = build('calculation_probe', a.build, a.out)
r = subprocess.run([str(exe)], input='\n'.join(t for t, _ in cases) + '\n', capture_output=True, text=True, encoding='utf8', errors='replace', timeout=300)
got = {}
for line in r.stdout.splitlines():
    f = line.split('\t')
    if len(f) >= 5: got[f[0]] = f[1:]
bad = 0
for text, want in cases:
    f = got.get(text)
    if f is None: ok = False
    elif want is None:
        v = Decimal(f[2]) if re.fullmatch(r'-?\d+(\.\d+)?(e[+-]\d+)?', f[2]) else None
        ok = v is not None and abs(v / decimals[text] - 1) < Decimal('2e-11')
    elif want == UNDEFINED: ok = f[0] == '1' and f[1] == 'undefined'
    elif isinstance(want, str): ok = f[0] == '3' and (want in f[3] or (want == LARGE and NUMBERS in f[3] and 'sin' in text))
    elif isinstance(want, Decimal): ok = f[0] == '0' and abs(Decimal(f[2] or f[1]) / want - 1) < Decimal('2e-11')
    else: ok = f[0] == '0' and (f[1] == str(want) or f[1] == f'{want}.0')
    if not ok:
        bad += 1
        if bad < 30: print('FAIL', text, '| wanted', str(want)[:60], '| got', [x[:80] for x in f] if f else 'nothing')
print(f'{len(cases)} cases, {bad} failed, exit code {r.returncode}')
sys.exit(bool(bad or r.returncode))
