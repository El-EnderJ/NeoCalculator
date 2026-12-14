#!/usr/bin/env python3
"""REGRESSION-APP-REVAMP-01: scripted emulator flows, layout and glyph walk.

Drives the Regression app through the physical keypad path (`key ...`),
checks the app's state after every step (`assert_regression ...`),
screenshots every screen and walks every LVGL object of each screenshot
(NUMOS_UI_BOUNDS): zero text overlaps, zero objects outside 320x240, zero
missing glyphs. The walk and the runner come from test-matrices-rebuild.py.

Writes review candidates only (out/regression-revamp/candidate by default).
Never promotes or edits accepted goldens.

Usage: python scripts/test-regression-revamp.py --bin <emulator program.exe>
       [--out DIR] [--only FLOW] [--png]
"""
import argparse
import importlib.util
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location('mx', ROOT / 'scripts' / 'test-matrices-rebuild.py')
mx = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(mx)
_parse = mx.parse_bounds


def _parse_complete(lines):
    # A walk line can be cut by an interleaved [ASSERT] line; drop it (the
    # assertion itself is reported as a failure anyway).
    return _parse([l for l in lines if '|absent=' in l and '|text=' in l and l.count('|') >= 8])


mx.parse_bounds = _parse_complete


class Flow:
    def __init__(self):
        self.lines = ['wait 200', 'open_app Regression', 'wait 60', 'assert_app Regression',
                      'assert_regression tab data']
        self.shots = []

    def key(self, *keys):
        for k in keys:
            for token in str(k).split():
                self.lines.append('key ' + token)

    def check(self, *queries):
        for q in queries:
            self.lines.append('assert_regression ' + q)

    def shot(self, name):
        self.shots.append(name)
        self.lines += ['wait 4', 'pool_probe ' + name, 'log SHOT ' + name, 'screenshot @SHOT@' + name + '.ppm']

    def type(self, value):
        for ch in value:
            self.key(ch)

    def point(self, x, y):
        """Types one point from the x cell: x EXE y EXE (ends on the next row's x)."""
        self.type(x)
        self.key('exe')
        self.type(y)
        self.key('exe')

    def points(self, pts):
        for x, y in pts:
            self.point(x, y)

    def tab(self, name):
        """SHIFT+1 / SHIFT+2 from anywhere (not typing): F1 / F2."""
        order = ['data', 'equation', 'graph']
        target = order.index(name)
        self.key('shift 1', 'shift 1')        # back to Data
        self.key(*(['shift 2'] * target))
        self.lines.append('wait 20')
        self.check('tab ' + name)

    def script(self, shot_prefix):
        return '\n'.join(self.lines).replace('@SHOT@', shot_prefix) + '\nwait 4\nlog FLOW_DONE\n'


SQUARES = [('1', '1'), ('2', '4'), ('3', '9'), ('4', '16')]


def flow_main():
    f = Flow()
    f.check('focus 0 0', 'rows 0')
    f.shot('01-empty')
    f.key('1')
    f.check('typing 1')
    f.shot('02-typing')
    f.key('exe')
    f.check('focus 0 1', 'cell 0 0 1')
    f.type('1')
    f.key('exe')
    f.check('focus 1 0')
    f.points(SQUARES[1:])
    f.check('rows 4', 'points 4', 'cell 3 1 16', 'focus 4 0')
    f.shot('03-data')
    f.key('up up up up')
    f.check('focus 0 0', 'tabs-focused 0')
    f.key('up')
    f.check('tabs-focused 1')
    f.shot('04-tabs-focused')
    f.key('right')
    f.check('tab equation', 'tabs-focused 1')
    f.key('down')
    f.check('tabs-focused 0', 'model linear', 'equation y=5x-5', 'r2 0.968992248')
    f.shot('05-eq-linear')
    f.key('right')
    f.check('model quadratic', 'equation y=x^2', 'r2 1')
    f.shot('06-eq-quad')
    f.key('left')
    f.check('model linear')
    f.key('exe')
    f.check('model quadratic')
    f.lines.append('assert_regression_model quadratic')
    f.key('shift 2')
    f.lines.append('wait 20')
    f.check('tab graph', 'trace -1')
    f.shot('07-graph-quad')
    f.key('right right')
    f.check('trace 1')
    f.shot('08-graph-trace')
    f.key('exe')
    f.check('model linear', 'trace 1')
    f.shot('09-graph-linear')
    f.key('back')
    f.check('trace -1', 'tab graph')
    f.key('back')
    f.check('tab data', 'rows 4')
    f.key('back')
    f.lines.append('assert_app Menu')
    # Data persists across app sessions.
    # WHY the wait: the emulator defers end() until the menu fade is idle; an
    # open_app in the same frame would race it (the firmware flushes first).
    f.lines += ['wait 60', 'open_app Regression', 'wait 60', 'assert_app Regression']
    f.check('tab data', 'rows 4', 'cell 3 1 16')
    return f


def flow_edit():
    f = Flow()
    # Negative and decimal entry: (-) / − then digits and the dot.
    f.type('-2.5')
    f.check('typing -2.5')
    f.shot('10-typing-negative')
    f.key('exe')
    f.check('cell 0 0 -2.5')
    f.type('.5')
    f.check('typing 0.5')
    f.key('exe')
    f.check('cell 0 1 0.5', 'focus 1 0')
    # DEL on a stored value edits it; − on a stored value flips its sign.
    f.key('up')
    f.check('focus 0 0')
    f.key('del')
    f.check('typing -2.')
    f.type('75')
    f.key('exe')
    f.check('cell 0 0 -2.75', 'focus 0 1')
    f.key('-')
    f.check('cell 0 1 -0.5')
    # BACK while typing keeps the old value.
    f.type('9')
    f.key('back')
    f.check('typing none', 'cell 0 1 -0.5')
    # AC deletes the focused point.
    f.key('down left')
    f.check('focus 1 0')
    f.points([('7', '7')])
    f.check('rows 2')
    f.key('up')
    f.check('focus 1 0')
    f.key('ac')
    f.check('rows 1', 'cell 0 0 -2.75')
    # A y = −x + 3 line: coefficient −1 is written as just −x.
    f.key('up ac')
    f.check('rows 0', 'focus 0 0')
    f.points([('0', '3'), ('1', '2'), ('2', '1')])
    f.check('points 3')
    f.shot('11-data-edited')
    f.tab('equation')
    f.check('equation y=-x+3', 'r2 1')
    f.shot('12-eq-minus-x')
    # Incomplete row: x only, ignored by the fit and counted.
    f.tab('data')
    f.key('down down down')
    f.check('focus 3 0')
    f.type('5')
    f.key('exe')
    f.check('rows 4', 'points 3', 'focus 3 1')
    f.shot('13-data-incomplete')
    f.tab('equation')
    f.check('equation y=-x+3')
    f.shot('14-eq-incomplete')
    # Quadratic with a negative leading coefficient: y = −x² + 2x − 3.
    f.tab('data')
    f.key('tools exe')
    f.check('rows 0')
    f.points([('-2', '-11'), ('0', '-3'), ('1', '-2'), ('3', '-6')])
    f.tab('equation')
    f.key('right')
    f.check('model quadratic', 'equation y=-x^2+2x-3')
    f.shot('15-eq-neg-quad')
    f.tab('graph')
    f.shot('16-graph-neg-quad')
    return f


def flow_errors():
    f = Flow()
    f.tab('equation')
    f.check('status few-points', 'equation none')
    f.shot('20-eq-no-data')
    f.tab('graph')
    f.shot('21-graph-no-data')
    f.tab('data')
    f.points([('2', '1')])
    f.tab('equation')
    f.check('status few-points', 'points 1')
    f.shot('22-eq-one-point')
    f.tab('data')
    f.points([('2', '5')])
    f.tab('equation')
    f.check('status same-x', 'points 2')
    f.shot('23-eq-same-x')
    f.key('exe')
    f.check('model quadratic', 'status few-points')
    f.shot('24-eq-quad-two-points')
    f.tab('data')
    f.points([('3', '4'), ('3', '6')])
    f.tab('equation')
    f.check('status same-x', 'points 4')
    f.shot('25-eq-quad-two-x')
    f.tab('graph')
    f.shot('26-graph-error')
    return f


def flow_long():
    f = Flow()
    years = [(str(2000 + k), str(0.5 * k * k + 3 * k + 7).rstrip('0').rstrip('.')) for k in range(12)]
    f.points(years)
    f.check('rows 12', 'points 12', 'focus 12 0')
    f.shot('30-data-scrolled')
    f.key('up up up up up up up up up up up up')
    f.check('focus 0 0')
    f.shot('31-data-top')
    f.tab('equation')
    f.key('right')
    f.check('equation y=0.5x^2-1997x+1994007', 'r2 1')
    f.shot('32-eq-years')
    f.tab('graph')
    f.shot('33-graph-years')
    f.key('left')
    f.check('trace 11')
    f.shot('34-graph-years-trace')
    # Tiny slope: scientific coefficient.
    f.tab('data')
    f.key('tools exe')
    f.points([('1', '0.0000001'), ('2', '0.0000002'), ('3', '0.0000003')])
    f.tab('equation')
    f.key('left')
    f.check('model linear', 'equation y=1e-07x')
    f.shot('35-eq-scientific')
    # Twenty rows: the table is full and no new row is offered.
    f.tab('data')
    f.key('tools exe')
    f.points([(str(k), str(2 * k)) for k in range(1, 21)])
    f.check('rows 20', 'focus 19 1')
    f.shot('36-data-full')
    return f


def flow_back():
    f = Flow()
    f.points(SQUARES)
    f.key('tools')
    f.check('confirm-clear 1')
    f.shot('40-confirm-clear')
    f.key('back')
    f.check('confirm-clear 0', 'rows 4', 'tab data')
    f.key('1')
    f.key('back')
    f.check('typing none', 'tab data')
    f.key('up up up up up')
    f.check('tabs-focused 1')
    f.key('back')
    f.check('tabs-focused 0', 'tab data')
    f.tab('graph')
    f.key('back')
    f.check('tab data')
    f.key('back')
    f.lines.append('assert_app Menu')
    return f


FLOWS = {'main': flow_main, 'edit': flow_edit, 'errors': flow_errors, 'long': flow_long, 'back': flow_back}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--bin', required=True)
    parser.add_argument('--out', default=str(ROOT / 'out' / 'regression-revamp' / 'candidate'))
    parser.add_argument('--only')
    parser.add_argument('--png', action='store_true')
    args = parser.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    summary, all_ok = {}, True
    for name, make in FLOWS.items():
        if args.only and name != args.only:
            continue
        ok, result = mx.run(args.bin, name, make(), out, args.png)
        summary[name] = result
        all_ok &= ok
        print('%s %-7s exit=%d asserts=%d fail=%d' % ('PASS' if ok else 'FAIL', name, result['exit'],
                                                      result['passes'], len(result['failures'])))
        for line in result['failures']:
            print('   ', line)
        for shot, rep in result['shots'].items():
            bad = {k: rep[k] for k in ('overlaps', 'offscreen', 'missing') if rep[k]}
            print('    %-28s objects=%3d overlaps=%d offscreen=%d missing=%d' % (
                shot, rep['walked'], len(rep['overlaps']), len(rep['offscreen']), len(rep['missing'])))
            for kind, items in bad.items():
                for item in items:
                    print('       ', kind, item)
    (out / 'summary.json').write_text(json.dumps(summary, indent=1, ensure_ascii=False), encoding='utf-8')
    print('ALL PASS' if all_ok else 'FAILURES')
    return 0 if all_ok else 1


if __name__ == '__main__':
    sys.exit(main())
