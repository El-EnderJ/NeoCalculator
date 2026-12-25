#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Where a calculation with real numbers has no value (tests/host/real_value_checks.cpp).

    python scripts/test-real-values.py --build <.../emulator_pc> [--out DIR]
"""
import argparse, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from seq_host import ROOT, build

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--build', required=True)
ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'real-values' / 'host')
a = ap.parse_args()
sys.exit(subprocess.run([str(build('real_value_checks', a.build, a.out.resolve()))], timeout=300).returncode)
