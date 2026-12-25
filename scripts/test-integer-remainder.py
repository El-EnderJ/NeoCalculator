#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""irem(a, b) through Calculation against Python: 0 <= r < |b| and a = b*q + r (IREM-01).

    python scripts/test-integer-remainder.py --build <.../emulator_pc> [--out DIR]
"""
import argparse, random, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from seq_host import ROOT, build

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--build', required=True)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'integer-remainder')
a = ap.parse_args()

random.seed(20261225)
edge = [0, 1, 2, 3, 5, 7, 255, 2**23 - 1, 2**23, 2**23 + 1, 10**7, 2 * 10**7, 12345678, 23456789,
        2**31 - 1, 2**31, 2**32 + 1, 2**63 - 1, 2**63, 10**20, 3**100, 2**1000 + 1]
edge += [-x for x in edge if x]
pairs = [(x, y) for x in edge for y in edge]
bits = lambda: random.choice((-1, 1)) * random.getrandbits(random.choice((8, 24, 31, 33, 64, 200)))
pairs += [(bits(), bits()) for _ in range(1500)]
cases = [(f'irem({x},{y})', x % abs(y) if y else None) for x, y in pairs]
# The 0 is only known after evaluating, or the error is inside something else.
cases += [(t, None) for t in ('irem(7,5-5)', 'irem(7,0.0)', 'irem(1/2,0)', 'irem(sqrt(2),0)', 'irem(pi,0)', 'irem(x,0)', 'irem(7,x-x)',
                              'irem(7,sin(pi))', 'irem(2^100,3-3)', 'irem(irem(7,0),5)', 'irem(5,irem(7,0))', 'gcd(irem(7,0),5)',
                              'lcm(irem(7,0),5)', '1+irem(7,0)', 'floor(irem(7,0))', 'sum(k,-2,2,irem(7,k))')]
cases += [('sum(k,1,5,irem(-7,k))', 7), ('sum(k,-5,-1,irem(7,k))', 7), ('irem(-7,5)+irem(7,0-5)', 5), ('gcd(12,8)', 4)]   # still fine after an error

exe = build('calculation_probe', a.build, a.out)
r = subprocess.run([str(exe)], input='\n'.join(t for t, _ in cases) + '\n', capture_output=True, text=True, encoding='utf8', errors='replace', timeout=300)
got = {}
for line in r.stdout.splitlines():
    f = line.split('\t')
    if len(f) >= 5:
        got[f[0]] = f[1:]
bad = 0
for text, want in cases:
    g = got.get(text)
    ok = g is not None and (g[0] == '3' if want is None else g[0] == '0' and g[1] == str(want))
    if not ok:
        bad += 1
        if bad <= 20: print('FAIL', text, 'expected', 'an error' if want is None else want, 'got', g or 'nothing: the program stopped')
print(f'{len(cases)} cases, {bad} failed, exit code {r.returncode}')
sys.exit(bool(bad or r.returncode))
