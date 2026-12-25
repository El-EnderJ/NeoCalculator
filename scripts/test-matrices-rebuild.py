#!/usr/bin/env python3
"""MATRICES-APP-REBUILD-01: scripted emulator flows, layout and glyph walk.

Drives the Matrices app through the physical keypad path (`key ...`), checks
the app's state after every step (`assert_matrices ...`), screenshots every
screen and walks every LVGL object of each screenshot (NUMOS_UI_BOUNDS):
zero text overlaps, zero objects outside 320x240, zero missing glyphs.

Writes review candidates only (out/matrices-rebuild/candidate by default).
Never promotes or edits accepted goldens.

Usage: python scripts/test-matrices-rebuild.py --bin <emulator program.exe>
       [--out DIR] [--only FLOW] [--png]
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]

# Home focus grid: 0..2 = cards A, B, C; 3..5 = Add, Subtract, Multiply;
# 6..8 = Determinant, Inverse, Transpose.
HOME = {'A': 0, 'B': 1, 'C': 2, 'add': 3, 'sub': 4, 'mul': 5, 'det': 6, 'inv': 7, 'trn': 8}
NAMES = 'ABC'


class Flow:
    """Builds one .numos script and tracks the Home focus like the app does."""

    def __init__(self):
        self.lines = ['wait 200', 'open_app matrices', 'wait 30', 'assert_matrices view home']
        self.focus = 0
        self.shots = []

    def key(self, *keys):
        for k in keys:
            for token in str(k).split():
                self.lines.append('key ' + token)

    def check(self, *queries):
        for q in queries:
            self.lines.append('assert_matrices ' + q)

    def shot(self, name):
        self.shots.append(name)
        self.lines += ['wait 4', 'pool_probe ' + name, 'log SHOT ' + name, 'screenshot @SHOT@' + name + '.ppm']

    def home(self, target):
        """Move the Home focus to a card or an operation (arrow keys only)."""
        to = HOME[target]
        r0, c0, r1, c1 = self.focus // 3, self.focus % 3, to // 3, to % 3
        self.key(*(['down'] * (r1 - r0) + ['up'] * (r0 - r1) + ['right'] * (c1 - c0) + ['left'] * (c0 - c1)))
        self.focus = to
        self.check('focus %d' % to)

    def size(self, rows, cols, current=(2, 2)):
        """TOOLS opens the size picker; digits 1-5 set the focused field."""
        self.key('tools')
        self.check('size_open 1')
        self.key(str(rows), 'right', str(cols), 'exe')
        self.check('size_open 0', 'view editor')

    def edit(self, name, rows, matrix, shots=()):
        """Opens matrix NAME from Home, resizes it and types every value."""
        self.home(name)
        self.key('exe')
        self.check('view editor', 'editcell 0 0')
        if 'open' in shots:
            self.shot(shots['open'])
        self.size(rows, len(matrix[0]))
        self.check('dims %s %d %d' % (name, rows, len(matrix[0])))
        for r, row in enumerate(matrix):
            for c, value in enumerate(row):
                for ch in value:
                    self.key('-' if ch == '-' else ch)
                if 'typing' in shots and (r, c) == (0, 0):
                    self.check('typing 1')
                    self.shot(shots['typing'])
                self.key('exe')
                self.check('cell %s %d %d %s' % (name, r, c, value))
        self.check('set %s 1' % name)
        if 'filled' in shots:
            self.shot(shots['filled'])
        self.key('back')
        self.check('view home', 'focus %d' % HOME[name])

    def operate(self, op, first, second=None, shots=None):
        """Home → operation → operand(s) → result, through the guided flow."""
        shots = shots or {}
        self.home(op)
        self.key('exe')
        self.check('view pick', 'step 0')
        # The pick focus starts on the last operand used; walk to the target.
        self.lines.append('assert_matrices view pick')
        self._pick(first)
        if 'first' in shots:
            self.shot(shots['first'])
        self.key('exe')
        if second is not None:
            self.check('view pick', 'step 1')
            self._pick(second)
            if 'second' in shots:
                self.shot(shots['second'])
            self.key('exe')
        self.check('view result')

    def _pick(self, name):
        # Go to the far left, then right N times: independent of history.
        self.key('left', 'left', *(['right'] * NAMES.index(name)))
        self.check('pickfocus %d' % NAMES.index(name))

    def done(self):
        self.key('exe')
        self.check('view home')

    def script(self, shot_prefix):
        text = '\n'.join(self.lines).replace('@SHOT@', shot_prefix) + '\nwait 4\nlog FLOW_DONE\n'
        return text


def matrix_check(flow, name_or_result, expected):
    for r, row in enumerate(expected):
        for c, value in enumerate(row):
            if name_or_result == 'result':
                flow.check('result %d %d %s' % (r, c, value))
            else:
                flow.check('cell %s %d %d %s' % (name_or_result, r, c, value))


A3 = [['1', '2', '3'], ['0', '1', '4'], ['5', '6', '0']]
B3 = [['2', '-3', '1'], ['2', '0', '-1'], ['1', '4', '5']]
LONG5 = [
    ['-123.456789', '2.5', '-0.000123456', '7', '1'],
    ['3', '-98765.4321', '0.125', '-4', '2'],
    ['-0.5', '6', '-4.44444444', '1', '0'],
    ['1', '-2', '3', '1234567.891', '-5'],
    ['0', '1', '-0.75', '2', '-88.8888888'],
]


def flow_main():
    f = Flow()
    f.shot('01-home-empty')
    f.edit('A', 3, A3, {'open': '02-editor-new-2x2', 'typing': '04-editor-typing', 'filled': '05-editor-A-3x3'})
    f.edit('B', 3, B3, {'filled': '06-editor-B-3x3'})
    f.shot('07-home-filled')
    f.operate('add', 'A', 'B', {'first': '08-pick-first', 'second': '09-pick-second'})
    f.check('kind matrix', 'resultdims 3 3')
    matrix_check(f, 'result', [[3, -1, 4], [2, 1, 3], [6, 10, 5]])
    f.shot('10-result-add')
    f.done()
    f.operate('sub', 'A', 'B')
    matrix_check(f, 'result', [[-1, 5, 2], [-2, 1, 5], [4, 2, -5]])
    f.shot('11-result-sub')
    f.done()
    f.operate('mul', 'A', 'B')
    matrix_check(f, 'result', [[9, 9, 14], [6, 16, 19], [22, -15, -1]])
    f.shot('12-result-mul')
    f.done()
    f.operate('det', 'A')
    f.check('kind scalar', 'scalar 1')
    f.shot('13-result-det')
    f.done()
    f.operate('inv', 'A', shots={'first': '14-pick-unary'})
    matrix_check(f, 'result', [[-24, 18, 5], [20, -15, -4], [-5, 4, 1]])
    f.shot('15-result-inverse')
    f.key('sto')
    f.check('store_open 1')
    f.shot('16-store-chooser')
    f.key('right', 'right', 'exe')
    f.check('store_open 0', 'set C 1', 'dims C 3 3')
    matrix_check(f, 'C', [[-24, 18, 5], [20, -15, -4], [-5, 4, 1]])
    f.shot('17-result-stored')
    f.done()
    f.operate('det', 'B')
    f.check('scalar 49')
    f.done()
    f.operate('trn', 'B')
    matrix_check(f, 'result', [[2, 2, 1], [-3, 0, 4], [1, -1, 5]])
    f.shot('18-result-transpose')
    f.done()
    f.home('C')
    f.shot('19-home-C-stored')
    return f


def flow_errors():
    f = Flow()
    # Empty operand: nothing entered yet.
    f.operate('add', 'A', 'B')
    f.check('kind error', 'error empty', 'message A is empty.')
    f.shot('20-error-empty')
    f.key('back')
    f.check('view pick', 'step 1')
    f.key('back', 'back')
    f.check('view home')
    f.focus = HOME['add']
    # Singular inverse: C = [[1,2],[2,4]].
    f.edit('C', 2, [['1', '2'], ['2', '4']])
    f.operate('inv', 'C')
    f.check('kind error', 'error singular', 'message C is singular (det = 0). No inverse.')
    f.shot('21-error-singular')
    f.done()
    f.operate('det', 'C')
    f.check('scalar 0')
    f.done()
    # A×B with incompatible sizes: A 2×3, B 2×2.
    f.edit('A', 2, [['1', '2', '3'], ['4', '5', '6']])
    f.edit('B', 2, [['1', '0'], ['0', '1']])
    f.operate('mul', 'A', 'B')
    f.check('kind error', 'error inner',
            'message A is 2\u00d73, B is 2\u00d72. Columns of A must equal rows of B.')
    f.shot('22-error-mul-mismatch')
    f.done()
    f.operate('add', 'A', 'B')
    f.check('error size', 'message A is 2\u00d73, B is 2\u00d72. Both must be the same size to add.')
    f.shot('23-error-add-mismatch')
    f.done()
    f.operate('det', 'A')
    f.check('error square', 'message A is 2\u00d73. Only a square matrix has a determinant.')
    f.shot('24-error-det-nonsquare')
    f.done()
    # B×A is defined (2×2 · 2×3) and gives a 2×3 result.
    f.operate('mul', 'B', 'A')
    f.check('kind matrix', 'resultdims 2 3', 'result 1 2 6')
    f.done()
    return f


def flow_long():
    f = Flow()
    f.edit('A', 5, LONG5, {'filled': '25-editor-5x5-long'})
    # Values are kept as typed (13 characters max per entry).
    f.check('cell A 3 3 1234567.891', 'cell A 0 2 -0.000123456')
    f.shot('25b-home-5x5-preview')
    f.home('A')
    f.key('exe')
    f.check('view editor')
    f.key('down', 'down', 'down', 'right', 'right', 'right', 'right')
    f.check('editcell 3 4')
    f.shot('26-editor-5x5-last-col')
    f.key('back')
    f.operate('det', 'A')
    f.check('kind scalar')
    f.shot('27-result-det-5x5')
    f.done()
    f.operate('inv', 'A')
    f.check('kind matrix', 'resultdims 5 5')
    f.shot('28-result-inverse-5x5')
    f.key('right', 'right', 'right', 'right', 'right', 'right', 'right', 'right', 'right', 'right',
          'down', 'down', 'down', 'down', 'down', 'down')
    f.shot('29-result-inverse-5x5-scrolled')
    # Scrolling is bounded: more presses never move the matrix off screen.
    f.key(*(['right'] * 30 + ['down'] * 30))
    f.shot('30-result-inverse-5x5-scroll-end')
    f.done()
    f.operate('mul', 'A', 'A')
    f.check('kind matrix', 'resultdims 5 5')
    f.shot('31-result-mul-5x5')
    f.done()
    return f


def flow_back():
    """BACK from every step, and the data a step back keeps."""
    f = Flow()
    f.edit('A', 3, A3)
    f.home('A')
    f.key('exe')
    # Typing, then BACK: the cell's previous value is restored.
    f.key('9', '9')
    f.check('typing 1')
    f.key('back')
    f.check('typing 0', 'view editor', 'cell A 0 0 1')
    # DEL edits the current value; AC empties the typed entry; BACK cancels.
    f.key('del')
    f.check('typing 1')
    f.shot('32-editor-del-edit')
    f.key('back')
    f.check('cell A 0 0 1')
    # Size picker: BACK reverts to the original size.
    f.key('tools', 'down', 'right', 'down')
    f.check('dims A 2 2')
    f.shot('03-editor-size-picker')
    f.key('back')
    f.check('size_open 0', 'dims A 3 3', 'cell A 2 2 0', 'cell A 2 0 5')
    # Shrink, then grow again: hidden values come back unchanged.
    f.key('tools', '1', 'right', '1', 'exe')
    f.check('dims A 1 1')
    f.key('tools', '3', 'right', '3', 'exe')
    f.check('dims A 3 3', 'cell A 2 1 6', 'cell A 1 2 4')
    # AC sets the current cell to 0.
    f.key('right', 'ac')
    f.check('cell A 0 1 0')
    # (-) starts a negative entry; pressed again it flips the sign back.
    f.key('neg', '2', 'neg', 'neg', 'exe')
    f.check('cell A 0 1 -2', 'editcell 0 2')
    f.key('back')
    f.check('view home', 'focus 0')
    f.edit('B', 3, B3)
    # Pick: step 1 → step 0 → Home.
    f.home('mul')
    f.key('exe', 'exe')
    f.check('view pick', 'step 1')
    f.key('back')
    f.check('view pick', 'step 0', 'pickfocus 0')
    f.key('back')
    f.check('view home', 'focus 5')
    # Result → second operand; store chooser → result.
    f.key('exe', 'exe', 'exe')
    f.check('view result')
    f.key('sto')
    f.check('store_open 1')
    f.key('back')
    f.check('store_open 0', 'view result', 'set C 0')
    f.key('back')
    f.check('view pick', 'step 1', 'pickfocus 1')
    f.key('back', 'back')
    f.check('view home')
    # Unary operation: result → the only operand step.
    f.focus = HOME['mul']
    f.operate('det', 'A')
    f.key('back')
    f.check('view pick', 'step 0')
    f.key('back')
    f.check('view home')
    f.key('back')
    f.lines.append('wait 40')
    f.lines.append('assert_app Menu')
    # Re-entering keeps the matrices of this session.
    f.lines += ['open_app matrices', 'wait 30']
    f.check('view home', 'set A 1', 'cell A 0 1 -2', 'cell B 0 1 -3')
    return f


def flow_perf():
    """Timing only (--perf): time_key = one key, then a forced full refresh."""
    f = Flow()
    t = lambda *keys: f.lines.extend('time_key ' + k for k in keys)
    f.edit('A', 5, LONG5)
    f.edit('B', 5, LONG5)
    f.lines.append('pool_probe perf-home-5x5')
    t('right', 'left', 'down', 'up')                  # Home focus moves
    f.focus = HOME['B']                                # right, left, down, up ends on B
    t('exe')                                           # open the 5x5 editor
    f.lines.append('pool_probe perf-editor-5x5')
    t('right', 'down', '1', '2', '3', '.', '4', 'del', '-', 'exe', 'left', 'ac', 'tools', '4', 'back', 'back')
    f.check('view home')
    f.home('inv')
    t('exe', 'exe')                                    # pick → inverse of 5x5
    f.lines.append('pool_probe perf-result-5x5')
    t('right', 'down', 'sto', 'right', 'exe', 'exe')
    f.home('mul')
    t('exe', 'exe', 'exe')                             # A×B 5x5
    t('back', 'back', 'back')
    return f


FLOWS = {'main': flow_main, 'errors': flow_errors, 'long': flow_long, 'back': flow_back}


# ── Layout and glyph walk (UI_BOUNDS lines printed at each screenshot) ──────
def parse_bounds(lines):
    rows, stack = [], []
    for line in lines:
        f = dict(t.split('=', 1) for t in line.split('|')[1:7])
        absent, text = line.split('|absent=', 1)[1].split('|text=', 1)
        depth = int(f['depth'])
        box = tuple(map(int, f['box'].split(',')))
        stack = stack[:depth]
        clip = (0, 0, 319, 239)
        for a in stack:
            clip = (max(clip[0], a[0]), max(clip[1], a[1]), min(clip[2], a[2]), min(clip[3], a[3]))
        vis = (max(box[0], clip[0]), max(box[1], clip[1]), min(box[2], clip[2]), min(box[3], clip[3]))
        rows.append(dict(depth=depth, kind=f['kind'], box=box, font=f['font'], missing=int(f['missing']),
                         absent=absent.strip(), text=text, vis=vis, idx=len(rows)))
        stack.append(box)
    return rows


def empty(a):
    return a[0] > a[2] or a[1] > a[3]


def analyze(lines):
    rows = parse_bounds(lines)
    report = {'overlaps': [], 'offscreen': [], 'missing': []}
    texts = [r for r in rows if r['kind'] in ('label', 'table', 'canvas')
             and (r['text'].strip() or r['kind'] == 'canvas') and not empty(r['vis'])]

    def descendant(a, b):
        if b['idx'] < a['idx']:
            a, b = b, a
        for r in rows[a['idx'] + 1:]:
            if r['depth'] <= a['depth']:
                return False
            if r['idx'] == b['idx']:
                return True
        return False

    for i, a in enumerate(texts):
        for b in texts[i + 1:]:
            if descendant(a, b):
                continue
            box = (max(a['vis'][0], b['vis'][0]), max(a['vis'][1], b['vis'][1]),
                   min(a['vis'][2], b['vis'][2]), min(a['vis'][3], b['vis'][3]))
            if not empty(box):
                report['overlaps'].append([a['kind'] + ':' + a['text'][:40], a['vis'],
                                           b['kind'] + ':' + b['text'][:40], b['vis']])
    for r in rows:
        b = r['box']
        if r['depth'] and (b[0] < 0 or b[1] < 0 or b[2] > 319 or b[3] > 239):
            report['offscreen'].append([r['kind'], b, r['text'][:50]])
        if r['missing']:
            report['missing'].append([r['font'], r['missing'], r['absent'], r['text'][:50]])
    return report


def run(binary, name, flow, out, png):
    script = out / (name + '.numos')
    prefix = os.path.relpath(out, ROOT).replace(os.sep, '/') + '/'
    script.write_text(flow.script(prefix), encoding='utf-8')
    frames = sum(int(l.split()[1]) if l.startswith('wait ') else 1 for l in flow.lines) + 400
    env = dict(os.environ, NUMOS_UI_BOUNDS='1')
    if os.name == 'nt':
        env['PATH'] = 'C:/mingw64/bin;C:/SDL2/x86_64-w64-mingw32/bin;' + env['PATH']
    proc = subprocess.run([binary, '--headless', '--deterministic', '--quiet', '--frames', str(frames),
                           '--script', os.path.relpath(script, ROOT)], cwd=ROOT, env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
    log = proc.stdout.decode('utf-8', 'replace')
    (out / (name + '.log')).write_text(log, encoding='utf-8')
    failures = [l for l in log.splitlines() if '[ASSERT]' in l and 'FAIL' in l]
    passes = sum(1 for l in log.splitlines() if '[ASSERT]' in l and 'PASS' in l)
    # Split the walk per screenshot: each starts after its "SHOT name" log line.
    walks, current = {}, None
    for line in log.splitlines():
        if 'SHOT ' in line and not line.startswith('UI_BOUNDS'):
            current = line.split('SHOT ', 1)[1].strip()
            walks[current] = []
        elif line.startswith('UI_BOUNDS|') and current:
            walks[current].append(line)
    probes = {}
    for line in log.splitlines():
        if line.startswith('POOL_PROBE|'):
            parts = line.split('|')
            probes[parts[1]] = dict(p.split('=', 1) if '=' in p else (str(i), p) for i, p in enumerate(parts[2:]))
    shots = {}
    for shot in flow.shots:
        rep = analyze(walks.get(shot, []))
        rep['walked'] = len(walks.get(shot, []))
        shots[shot] = rep
        if png:
            try:
                from PIL import Image
                Image.open(out / (shot + '.ppm')).save(out / (shot + '.png'))
            except Exception as exc:  # Pillow is optional
                print('png skipped:', exc)
    ok = proc.returncode == 0 and 'FLOW_DONE' in log and not failures and all(
        s['walked'] and not (s['overlaps'] or s['offscreen'] or s['missing']) for s in shots.values())
    timing = [l for l in log.splitlines() if l.startswith('KEY_TIME|')]
    return ok, dict(exit=proc.returncode, passes=passes, failures=failures, shots=shots, probes=probes,
                    timing=timing)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--bin', required=True)
    parser.add_argument('--out', default=str(ROOT / 'out' / 'matrices-rebuild' / 'candidate'))
    parser.add_argument('--only')
    parser.add_argument('--png', action='store_true')
    parser.add_argument('--perf', action='store_true', help='also run the timing flow')
    args = parser.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    summary, all_ok = {}, True
    flows = dict(FLOWS, perf=flow_perf) if args.perf else FLOWS
    for name, make in flows.items():
        if args.only and name != args.only:
            continue
        ok, result = run(args.bin, name, make(), out, args.png)
        summary[name] = result
        all_ok &= ok
        print('%s %-7s exit=%d asserts=%d fail=%d' % ('PASS' if ok else 'FAIL', name, result['exit'],
                                                      result['passes'], len(result['failures'])))
        for line in result['failures']:
            print('   ', line)
        for line in result['timing']:
            print('   ', line)
        for shot, rep in result['shots'].items():
            bad = {k: rep[k] for k in ('overlaps', 'offscreen', 'missing') if rep[k]}
            print('    %-34s objects=%3d overlaps=%d offscreen=%d missing=%d' % (
                shot, rep['walked'], len(rep['overlaps']), len(rep['offscreen']), len(rep['missing'])))
            for kind, items in bad.items():
                for item in items:
                    print('       ', kind, item)
    (out / 'summary.json').write_text(json.dumps(summary, indent=1, ensure_ascii=False), encoding='utf-8')
    print('ALL PASS' if all_ok else 'FAILURES')
    return 0 if all_ok else 1


if __name__ == '__main__':
    sys.exit(main())
