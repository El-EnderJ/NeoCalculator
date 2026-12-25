#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and run the RegressionEngine host checks (REGRESSION-APP-REVAMP-01).

    python scripts/test-regression-engine.py [--out DIR] [--source TREE] [--cxx g++]

--source builds the checks against another tree's engine (e.g. the unchanged
engine, for a baseline count).
"""
import argparse, os, shutil, subprocess, sys
from pathlib import Path
from host_check_output import report

ROOT = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'regression-revamp' / 'engine')
ap.add_argument('--source', type=Path, default=ROOT, help='tree that provides src/apps/RegressionEngine.cpp')
ap.add_argument('--cxx', default=shutil.which('g++') or 'C:/mingw64/bin/g++.exe')
a = ap.parse_args()
a.out.mkdir(parents=True, exist_ok=True)
exe = a.out / 'regression_engine_checks.exe'
cmd = [a.cxx, '-std=c++17', '-ffp-contract=off', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(a.source / 'src'),
       str(a.source / 'src/apps/RegressionEngine.cpp'),
       str(a.source / 'src/math/stats/StatsDistributions.cpp'), str(ROOT / 'tests/host/regression_engine_checks.cpp'),
       '-o', str(exe)]
if os.name == 'nt': cmd.insert(1, '-static')
build = subprocess.run(cmd, capture_output=True, text=True)
if build.returncode:
    sys.stdout.write(build.stdout + build.stderr)
    sys.exit('RegressionEngine host build failed')
run = subprocess.run([str(exe)], capture_output=True, text=True)
report(run)
(a.out / (exe.stem + '.log')).write_text(run.stdout)
sys.exit(run.returncode)
