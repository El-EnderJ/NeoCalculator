# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds a Sequences host program against the objects of an emulator build (Calculation and Giac included)."""
import os, re, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def build(name, build_dir, out, extra=(), link=()):
    """tests/host/NAME.cpp -> OUT/NAME.exe"""
    cxx = shutil.which('g++') or 'C:/mingw64/bin/g++.exe'
    env = dict(os.environ, PATH=str(Path(cxx).parent) + os.pathsep + os.environ['PATH'])
    out.mkdir(parents=True, exist_ok=True)
    flags = ['-std=gnu++17', '-ffp-contract=off', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-variable', '-Wno-misleading-indentation', '-DNATIVE_SIM', '-D_USE_MATH_DEFINES', '-DHAVE_CONFIG_H', '-DDOUBLEVAL', *(['-D__MINGW_H'] if os.name == 'nt' else []),
             '-Isrc', '-Isrc/hal', '-Ilib/libtommath', '-Ilib/giac', '-Ilib/giac/src', '-Itests/host', '-IC:/SDL2/x86_64-w64-mingw32/include', '-DSDL_MAIN_HANDLED']
    settings = out / 'settings.cpp'
    settings.write_text('bool setting_complex_enabled = false;\n')
    objects = []
    for unit in [settings, ROOT / 'tests/host' / (name + '.cpp'), *sorted((ROOT / 'src/math/seq').glob('*.cpp')), *extra]:
        obj = out / (Path(unit).stem + '.o')
        newest = max(p.stat().st_mtime for p in [Path(unit), *(ROOT / 'src/math/seq').glob('*.h'), *(ROOT / 'src/apps').glob('SequencesModel.h'), *(ROOT / 'tests/host').glob('seq_*.h')])
        if not obj.exists() or obj.stat().st_mtime < newest:
            r = subprocess.run([cxx, *flags, '-c', str(unit), '-o', str(obj)], cwd=ROOT, env=env, capture_output=True, text=True)
            if r.returncode:
                sys.exit(f'{unit}: compile failed\n{r.stderr[-6000:]}')
        objects.append(obj)
    build_dir = Path(build_dir)
    shared = [x for x in (build_dir / 'src').rglob('*.o') if ('math' in x.parts and 'seq' not in x.parts and x.name != 'MathStressExpressions.o') or 'fonts' in x.parts or x.name == 'FileSystem.o']
    libs = [*build_dir.rglob('liblvgl.a'), *build_dir.rglob('libgiac.a'), *build_dir.rglob('libtommath.a')]
    if len(libs) != 3:
        sys.exit(f'{build_dir}: build the emulator_pc environment first')
    rsp = out / (name + '.rsp')
    rsp.write_text('\n'.join('"' + Path(x).as_posix() + '"' for x in [*objects, *shared, *libs]))
    exe = out / (name + '.exe')
    r = subprocess.run([cxx, *(['-static'] if os.name == 'nt' else []), '@' + str(rsp), '-Wl,--gc-sections', *link, '-o', str(exe)], cwd=ROOT, env=env, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f'{name}: link failed\n{r.stderr[-4000:]}')
    return exe
