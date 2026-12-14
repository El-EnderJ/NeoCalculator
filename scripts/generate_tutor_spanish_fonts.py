#!/usr/bin/env python3
"""Reproduce the compact Montserrat regional fallback subset (lv_font_conv 1.5.3)."""
from pathlib import Path
import subprocess,shutil,tempfile
ROOT=Path(__file__).resolve().parents[1]
converter=shutil.which('lv_font_conv.cmd') or shutil.which('lv_font_conv')
assert converter, 'Install the existing lv_font_conv 1.5.3 tool'
version=subprocess.check_output([converter,'--version'],text=True).strip()
assert version=='1.5.3',version
# U+0177 (y-hat, the fitted-value symbol in Regression) is rendered without
# autohinting: hinted at 10-12 px its circumflex flattens into a bar and reads
# as y-bar (the mean). lv_font_conv merges --font entries that name the same
# file, so the unhinted glyph is read from a byte copy of the same TTF; every
# other glyph stays exactly as before.
UNHINTED='\u0177'
tmp=Path(tempfile.mkdtemp())
copy=tmp/'Montserrat-Regular-copy.ttf'
shutil.copyfile(ROOT/'assets/fonts/Montserrat-Regular.ttf',copy)
for size in [10,12,14]:
    output=ROOT/f'src/fonts/montserrat_es_{size}.c'
    subprocess.run([converter,'--font','assets/fonts/Montserrat-Regular.ttf','--symbols','áéíóúüñÁÉÍÓÚÜÑ¿¡è²·','--font',str(copy),'--symbols',UNHINTED,'--autohint-off','--size',str(size),'--bpp','4','--format','lvgl','--no-compress','--no-kerning','-o',output.relative_to(ROOT).as_posix()],cwd=ROOT,check=True)
    text=output.read_text(encoding='utf-8').replace('#include "lvgl/lvgl.h"','#include "lvgl.h"').replace(str(copy),'<copy of assets/fonts/Montserrat-Regular.ttf>')
    header='''/*
 * Generated from assets/fonts/Montserrat-Regular.ttf.
 * Copyright 2011 The Montserrat Project Authors.
 * SPDX-License-Identifier: OFL-1.1
 * License: assets/fonts/LICENSES/Montserrat-OFL-1.1.txt
 * Regenerate: python scripts/generate_tutor_spanish_fonts.py
 * Generator: lv_font_conv 1.5.3. Regional glyphs only; ASCII uses LVGL's font.
 * U+0177 (y-hat) is unhinted so its circumflex stays pointed at small sizes.
 */
'''
    output.write_text((header+text).rstrip()+'\n',encoding='utf-8',newline='\n')
shutil.rmtree(tmp,ignore_errors=True)
