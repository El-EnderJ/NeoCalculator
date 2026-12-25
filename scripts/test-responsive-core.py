#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Keys and cancellation during a calculation in the real applications (docs/RESPONSIVE_CORE_01.md).

    python scripts/test-responsive-core.py --bin PROGRAM [--out DIR] [--neo]

--neo adds NeoLanguage, for a binary of the environment emulator_pc_neo_smoke.
"""
import argparse, concurrent.futures, os, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = ROOT / 'tests' / 'emulator' / 'scripts'
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--bin', type=Path, required=True)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'responsive-core')
ap.add_argument('--neo', action='store_true')
a = ap.parse_args()
env = dict(os.environ)
if os.name == 'nt':
    env['PATH'] = os.pathsep.join(['C:/mingw64/bin', 'C:/SDL2/x86_64-w64-mingw32/bin', env['PATH']])
NEO = 'responsive_neolanguage'


def run(script):
    folder = a.out.resolve() / script.stem
    (folder / 'out').mkdir(parents=True, exist_ok=True)
    lines = [l.split() for l in script.read_text(encoding='utf-8').splitlines() if l.strip()]
    frames = 200 + sum(1 + (int(l[1]) if l[0] == 'wait' else 0) for l in lines)
    r = subprocess.run([str(a.bin.resolve()), '--headless', '--deterministic', '--script', str(script), '--frames', str(frames), '--quiet'],
                       cwd=folder, env=env, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=170)
    done = f'{script.stem}: done' in r.stdout
    print(f'{"PASS" if r.returncode == 0 and done else "FAIL"} {script.stem} (exit {r.returncode})')
    if r.returncode or not done:
        print('\n'.join(l for l in (r.stdout + r.stderr).splitlines() if 'FAIL' in l or 'SCRIPT' in l)[-2000:])
    return r.returncode == 0 and done


scripts = [s for s in sorted(SCRIPTS.glob('responsive_*.numos')) if a.neo or s.stem != NEO] + [SCRIPTS / 'calc_real_no_value.numos']
with concurrent.futures.ThreadPoolExecutor(max(2, min(6, (os.cpu_count() or 4) - 2))) as pool:
    results = list(pool.map(run, scripts))
print(f'{sum(results)} of {len(results)} pass')
sys.exit(not all(results))
