#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Stops every kind of engine call at many of its allocations (tests/host/long_task_checks.cpp).

    python scripts/test-long-task.py --build <.../emulator_pc> [--out DIR] [--points N]

No block of memory may be lost, and the same calls must give the same results afterwards.
"""
import argparse, concurrent.futures, os, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from seq_host import ROOT, build

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--build', required=True)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'long-task' / 'host')
ap.add_argument('--points', type=int, default=160)
a = ap.parse_args()
exe = build('long_task_checks', a.build, a.out.resolve(), link=['-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free'])
run = lambda i: subprocess.run([str(exe), str(i), str(a.points)], capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=900)
bad = cases = 0
with concurrent.futures.ThreadPoolExecutor(max(2, min(8, (os.cpu_count() or 4) - 2))) as pool:
    for i, r in enumerate(pool.map(run, range(40))):
        if r.returncode == 99:
            continue
        cases += 1
        bad += r.returncode != 0
        print(f'{"PASS" if r.returncode == 0 else "FAIL"} case {i} (exit {r.returncode})\n{r.stdout[-3000:]}{r.stderr[-1500:]}')
print(f'{cases} cases, {bad} bad')
sys.exit(bad != 0 or cases < 10)
