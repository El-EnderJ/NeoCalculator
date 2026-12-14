#!/usr/bin/env python3
"""Generate the small STIX Two Math subset for secondary formulas (lv_font_conv 1.5.3).

A secondary formula (the Regression model's general form, y = ax + b) is set
a step below the 18 px text size so it reads as a template, not as a result.
Only what such a formula draws is included: ASCII, the binary operators and
relations, the centred dot and the math-italic letters the renderer maps
variables to. Scripts inside it use the existing 12 px and 8 px fonts.

Usage: python scripts/generate-stix-math-secondary.py [--size 14]
"""
import argparse
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
RANGES = ','.join([
    '0x21-0x7E',          # ASCII: digits, Latin, + - = ( ) / and friends
    '0xB1', '0xB7', '0xD7', '0xF7',   # ± · × ÷
    '0x2212', '0x22C5',   # − ⋅
    '0x2260', '0x2264', '0x2265',     # ≠ ≤ ≥
    '0x210E',             # ℎ (math-italic h)
    '0x1D434-0x1D467',    # math-italic A-Z, a-z (no U+1D455: h is U+210E)
])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--size', type=int, default=14)
    args = parser.parse_args()
    converter = shutil.which('lv_font_conv.cmd') or shutil.which('lv_font_conv')
    assert converter, 'Install the existing lv_font_conv 1.5.3 tool'
    version = subprocess.check_output([converter, '--version'], text=True).strip()
    assert version == '1.5.3', version
    name = f'stix_math_{args.size}'
    output = ROOT / f'src/fonts/{name}.c'
    subprocess.run([converter, '--font', 'assets/fonts/STIXTwoMath-Regular.ttf', '--size', str(args.size),
                    '--bpp', '4', '--format', 'lvgl', '--range', RANGES, '--no-compress',
                    '--lv-font-name', name, '-o', output.relative_to(ROOT).as_posix()], cwd=ROOT, check=True)
    text = output.read_text(encoding='utf-8').replace('#include "lvgl/lvgl.h"', '#include "lvgl.h"')
    header = f'''/*
 * Generated from assets/fonts/STIXTwoMath-Regular.ttf (SIL OFL 1.1).
 * License: assets/fonts/LICENSES/STIXTwoMath-OFL-1.1.txt
 * Regenerate: python scripts/generate-stix-math-secondary.py --size {args.size}
 * Secondary-formula subset: ASCII, operators, math-italic letters only.
 */
'''
    output.write_text((header + text).rstrip() + '\n', encoding='utf-8', newline='\n')
    print(output)


if __name__ == '__main__':
    main()
