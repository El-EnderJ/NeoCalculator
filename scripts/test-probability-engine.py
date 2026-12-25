#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and run the Probability host checks (engine, typed expressions, events and tree, counting, random samples) (PROBABILITY-REVAMP-01).

    python scripts/test-probability-engine.py [--out DIR] [--cxx g++]

The accuracy table against mpmath/scipy is scripts/validate-probability.py.
"""
import argparse, os, shutil, subprocess, sys
from pathlib import Path
from host_check_output import report

ROOT = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'probability-revamp' / 'engine')
ap.add_argument('--cxx', default=shutil.which('g++') or 'C:/mingw64/bin/g++.exe')
a = ap.parse_args()
a.out.mkdir(parents=True, exist_ok=True)
stats = ['src/math/stats/StatsDistributions.cpp', 'src/math/stats/StatsProbability.cpp']
counting = 'src/math/stats/StatsCounting.cpp'
failed = False
for name, sources in (('probability_checks', stats), ('probability_entry_checks', ['src/apps/ProbabilityEntry.cpp', counting]),
                      ('probability_events_checks', ['src/math/stats/StatsEvents.cpp']), ('probability_counting_checks', [counting]),
                      ('probability_sample_checks', stats + ['src/math/stats/StatsRandom.cpp', 'src/math/stats/StatsSample.cpp'])):
    exe = a.out / (name + '.exe')
    cmd = [a.cxx, '-std=c++17', '-ffp-contract=off', '-O2', '-Wall', '-Wextra', '-Werror', '-D_USE_MATH_DEFINES', '-I', str(ROOT / 'src'),
           *(str(ROOT / f) for f in sources), str(ROOT / 'tests' / 'host' / (name + '.cpp')), '-o', str(exe)]
    if os.name == 'nt': cmd.insert(1, '-static')
    build = subprocess.run(cmd, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if build.returncode:
        sys.stdout.write(build.stdout + build.stderr)
        sys.exit(name + ': host build failed')
    run = subprocess.run([str(exe)], capture_output=True, text=True, encoding='utf-8', errors='replace')
    report(run, name)
    (a.out / (name + '.log')).write_text(run.stdout, encoding='utf-8')
    failed |= run.returncode != 0
sys.exit(1 if failed else 0)
