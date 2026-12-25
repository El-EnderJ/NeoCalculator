#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Host checks of Sequences: engine, stored file and ready-made sequences, and the values against Python.

    python scripts/test-sequences-engine.py --build <.../emulator_pc> [--out DIR]
"""
import argparse, concurrent.futures, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from seq_host import ROOT, build

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--build', required=True)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'sequences-revamp' / 'host')
a = ap.parse_args()
a.out = a.out.resolve()

programs = [build('sequences_checks', a.build, a.out), build('sequences_limit_checks', a.build, a.out, [ROOT / 'src/hal/NativeAllocation.cpp']), build('sequences_model_checks', a.build, a.out, [ROOT / 'src/apps/SequencesModel.cpp'])]
commands = [[str(p)] for p in programs] + [[sys.executable, str(ROOT / 'scripts/validate-sequences.py'), '--build', a.build, '--out', str(a.out / 'validation')]]
with concurrent.futures.ThreadPoolExecutor(3) as pool:
    results = list(pool.map(lambda c: subprocess.run(c, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=600), commands))
bad = 0
for c, r in zip(commands, results):
    bad += r.returncode != 0
    print(f'{"PASS" if r.returncode == 0 else "FAIL"} {Path(c[-1] if len(c) == 1 else c[1]).stem} (exit {r.returncode})')
    print(r.stdout[-6000:] + r.stderr[-2000:])
sys.exit(bad != 0)
