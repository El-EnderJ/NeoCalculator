#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and run the MatrixEngine host checks (MATRICES-APP-REBUILD-01).

    python scripts/test-matrix-engine.py [--out DIR] [--baseline] [--cxx g++]

--baseline compiles only the checks that the pre-rebuild API supports.
"""
import argparse, os, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'matrices-rebuild' / 'engine')
ap.add_argument('--baseline', action='store_true')
ap.add_argument('--source', type=Path, default=ROOT, help='tree that provides src/apps/MatrixEngine.cpp')
ap.add_argument('--cxx', default=shutil.which('g++') or 'C:/mingw64/bin/g++.exe')
a = ap.parse_args()
a.out.mkdir(parents=True, exist_ok=True)
exe = a.out / ('matrix_engine_checks' + ('_baseline' if a.baseline else '') + '.exe')
cmd = [a.cxx, '-std=c++17', '-ffp-contract=off', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(a.source / 'src'),
       str(a.source / 'src/apps/MatrixEngine.cpp'), str(ROOT / 'tests/host/matrix_engine_checks.cpp'),
       '-o', str(exe)]
if os.name == 'nt': cmd.insert(1, '-static')
if a.baseline: cmd.insert(1, '-DMATRIX_TEST_BASELINE')
build = subprocess.run(cmd, capture_output=True, text=True)
if build.returncode:
    sys.stdout.write(build.stdout + build.stderr)
    sys.exit('MatrixEngine host build failed')
run = subprocess.run([str(exe)], capture_output=True, text=True)
sys.stdout.write(run.stdout)
(a.out / (exe.stem + '.log')).write_text(run.stdout)
sys.exit(run.returncode)
