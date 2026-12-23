#!/usr/bin/env python3
"""FILMING-PREP-01: regressions for the defects found by the filming script.

Every flow types through the physical keypad path (`key ...`, SHIFT as its own
press). Checks:

  grapher-square     x² + y² = 4 typed with the x² key is one valid implicit
                     relation (the x² key used to leave the cursor in the
                     exponent: x^(2+y^(2=4)), "Invalid: syntax").
  grapher-intersect  the "Intersect: x=… y=…" readout fits inside its pill
                     (it was clipped at a fixed 200 px).
  grapher-hint       the editing hint fits the 320 px footer.
  grapher-add-focus  the focused "Add expression" label is white on the blue
                     selection (it was grey on blue).
  probability-entry  typing digits on a field replaces its value
                     (σ = 1, typing 1 5 gave 115).
  grapher-circle-cost  drawing, zooming and tracing x² + y² = 4 stays within
                     a Giac sample budget (each step took ~10 000 samples at
                     ~1.4 ms each on the device; now 0-115).

Usage: python scripts/test-filming-regressions.py --bin <emulator program.exe> [--out DIR]
Writes screenshots and logs to --out (default out/filming-regressions).
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def keys(seq):
    """Keycap tokens -> `key` lines. Multi-digit numbers are typed digit by digit."""
    out = []
    for t in seq.split():
        if t.isdigit():
            out.extend('key ' + d for d in t)
        else:
            out.append('key ' + t)
    return '\n'.join(out) + '\n'


GRAPHER = 'wait 200\nopen_app Grapher\nwait 60\n'
TWO_CURVES = keys('down exe sin x exe down exe x square exe down down exe') + 'wait 150\n'

FLOWS = {
    'grapher-square': GRAPHER + keys('down exe x square + shift x square = 4 exe') + 'wait 30\n'
        'assert_graph_slot_valid 0\nassert_graph_slot_kind 0 implicit\n'
        'screenshot @OUT@/grapher-square.ppm\n',
    'grapher-intersect': GRAPHER + TWO_CURVES + keys('+ +') + 'wait 120\n'
        'keydown right\n' + 'keyrepeat right\n' * 20 + 'keyup right\nwait 60\n'
        + keys('exe down down down exe') + 'wait 200\nscreenshot @OUT@/grapher-intersect.ppm\n',
    'grapher-hint': GRAPHER + keys('down exe sin x') + 'wait 10\nscreenshot @OUT@/grapher-hint.ppm\n',
    'grapher-add-focus': GRAPHER + keys('down') + 'wait 10\nscreenshot @OUT@/grapher-add-focus.ppm\n',
    'probability-entry': 'wait 200\nopen_app Probability\nwait 60\n'
        + keys('exe 100 exe') + 'assert_probability param 1 100\n'
        + keys('15 exe') + 'assert_probability param 2 15\n'
        + keys('120 exe') + 'wait 30\nassert_probability bound k 120\n'
        'assert_probability result 0.908788780274132\nassert_probability typing none\n'
        'screenshot @OUT@/probability-entry.ppm\n',
    'grapher-circle-cost': GRAPHER + keys('down exe x square + shift x square = 4 exe') + 'wait 30\n'
        'giac_samples_mark\n' + keys('down down exe') + 'wait 150\nassert_giac_samples_max 400\n'
        'giac_samples_mark\n' + keys('+') + 'wait 120\nassert_giac_samples_max 100\n'
        'giac_samples_mark\n' + keys('right') + 'wait 60\nassert_giac_samples_max 100\n'
        'screenshot @OUT@/grapher-circle-cost.ppm\n',
}


def bounds(log):
    rows = []
    for line in log.splitlines():
        if not line.startswith('UI_BOUNDS|'):
            continue
        f = dict(t.split('=', 1) for t in line.split('|')[1:6])
        text = line.split('|text=', 1)[1]
        rows.append(dict(kind=f['kind'], box=tuple(map(int, f['box'].split(','))),
                         parent=tuple(map(int, f['parent'].split(','))), text=text))
    return rows


def read_ppm(path):
    """Binary P6 reader (no Pillow needed in CI): returns (width, rgb bytes)."""
    raw = path.read_bytes()
    fields, pos = [], 0
    while len(fields) < 4:
        while raw[pos:pos + 1].isspace():
            pos += 1
        if raw[pos:pos + 1] == b'#':
            pos = raw.index(b'\n', pos) + 1
            continue
        end = pos
        while not raw[end:end + 1].isspace():
            end += 1
        fields.append(raw[pos:end])
        pos = end
    assert fields[0] == b'P6' and fields[3] == b'255'
    return int(fields[1]), raw[pos + 1:]


def inside(a, b):
    return a[0] >= b[0] and a[1] >= b[1] and a[2] <= b[2] and a[3] <= b[3]


def label(rows, part):
    hits = [r for r in rows if r['kind'] == 'label' and part in r['text']]
    return hits[-1] if hits else None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--bin', required=True)
    ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'filming-regressions')
    a = ap.parse_args()
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, NUMOS_UI_BOUNDS='1', SDL_VIDEODRIVER='dummy')
    if os.name == 'nt':
        env['PATH'] = 'C:/mingw64/bin;C:/SDL2/x86_64-w64-mingw32/bin;' + env['PATH']
    rel_out = os.path.relpath(out, ROOT).replace(os.sep, '/')
    failures = 0
    for name, body in FLOWS.items():
        script = out / (name + '.numos')
        script.write_text(body.replace('@OUT@', rel_out) + 'log FLOW_DONE\n', encoding='utf-8')
        frames = sum(int(l.split()[1]) if l.startswith('wait ') else 1 for l in body.splitlines()) + 200
        r = subprocess.run([a.bin, '--headless', '--deterministic', '--quiet', '--frames', str(frames),
                            '--script', os.path.relpath(script, ROOT)], cwd=ROOT, env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
        log = r.stdout.decode('utf-8', 'replace')
        (out / (name + '.log')).write_text(log, encoding='utf-8')
        problems = [l for l in log.splitlines() if '[ASSERT]' in l and 'FAIL' in l]
        if r.returncode != 0 or 'FLOW_DONE' not in log:
            problems.append('exit %d, done=%s' % (r.returncode, 'FLOW_DONE' in log))
        rows = bounds(log)
        if name == 'grapher-intersect':
            lab = label(rows, 'Intersect: x=')
            if lab is None:
                problems.append('no "Intersect:" readout')
            elif not inside(lab['box'], lab['parent']):
                problems.append('readout %s clipped by its pill %s' % (lab['box'], lab['parent']))
        if name == 'grapher-hint':
            lab = label(rows, 'EXE=done')
            if lab is None:
                problems.append('no editing hint')
            elif not inside(lab['box'], (0, 0, 319, 239)) or not inside(lab['box'], lab['parent']):
                problems.append('hint %s clipped (parent %s)' % (lab['box'], lab['parent']))
        if name == 'grapher-add-focus':
            lab = label(rows, 'Add expression')
            shot = out / 'grapher-add-focus.ppm'
            if lab is None or not shot.exists():
                problems.append('no Add row / screenshot')
            else:
                w, data = read_ppm(shot)
                x0, y0, x1, y1 = lab['box']
                px = [tuple(data[3 * (y * w + x):3 * (y * w + x) + 3]) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)]
                white = sum(1 for p in px if min(p) >= 235)
                grey = sum(1 for p in px if max(p) - min(p) < 12 and 100 <= p[0] <= 160)
                if white < 40 or grey > 10:
                    problems.append('focused label not white (white px %d, grey px %d)' % (white, grey))
        print(('PASS ' if not problems else 'FAIL ') + name, flush=True)
        for p in problems:
            print('   ', p)
        failures += bool(problems)
    print('ALL PASS' if not failures else 'FAILURES: %d' % failures)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
