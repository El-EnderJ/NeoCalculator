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
        """SHIFT+1..4 (soft keys F1..F4): Data, Model, Graph, Stats directly."""
        order = ['data', 'model', 'graph', 'stats']
        self.key('shift %d' % (order.index(name) + 1))
        self.lines.append('wait 20')
        self.check('tab ' + name)

    def clear(self):
        """TOOLS > Clear all data > EXE (confirm)."""
        self.key('tools down down exe')
        self.check('overlay confirm-clear')
        self.key('exe')
        self.check('rows 0', 'overlay none', 'tab data')

    def script(self, shot_prefix):
        return '\n'.join(self.lines).replace('@SHOT@', shot_prefix) + '\nwait 4\nlog FLOW_DONE\n'


SQUARES = [('1', '1'), ('2', '4'), ('3', '9'), ('4', '16')]
# 3·1.4^x with a little multiplicative noise (engine check D4, rounded)
GROWTH = [('0', '3.154'), ('1', '4.076'), ('2', '5.999'), ('3', '7.909'), ('4', '11.876'),
          ('5', '16.297'), ('6', '22.141'), ('7', '32.915')]
# 2x + 1 with one outlier at x = 8 (engine check D1)
OUTLIER = [('1', '3.3'), ('2', '4.8'), ('3', '7.1'), ('4', '8.6'), ('5', '11.2'),
           ('6', '13.1'), ('7', '14.7'), ('8', '21'), ('9', '19.2'), ('10', '20.9')]


def flow_main():
    f = Flow()
    f.check('focus 0 0', 'rows 0', 'choice linear', 'auto-warned 0')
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
    f.check('focus 0 0', 'tabs-focused 0', 'header 0')
    f.key('up')                       # the column head: the list x reads
    f.check('header 1', 'tabs-focused 0', 'list 0 L1', 'list 1 L2')
    f.key('up')
    f.check('tabs-focused 1', 'header 0')
    f.shot('04-tabs-focused')
    f.key('right')
    f.check('tab model', 'tabs-focused 1')
    f.key('down')
    f.check('tabs-focused 0', 'model linear', 'equation y=5x-5', 'r2 0.968992248')
    f.shot('05-model-linear')
    f.key('right')
    f.check('model quadratic', 'equation y=x^2', 'r2 1')
    f.shot('06-model-quadratic')
    f.key('right')
    f.check('model cubic', 'equation y=x^2')
    f.key('left left')
    f.check('model linear')
    # Auto: the first use explains it; BACK cancels and keeps the model.
    f.key('left')
    f.check('overlay auto-warning', 'choice linear')
    f.shot('07-auto-warning')
    f.key('back')
    f.check('overlay none', 'choice linear', 'auto-warned 0')
    f.key('left')
    f.check('overlay auto-warning')
    f.key('exe')
    f.check('overlay none', 'choice auto', 'auto-warned 1', 'auto-pick power', 'model power', 'equation y=x^2')
    f.lines.append('assert_regression_model power')
    f.shot('08-model-auto')
    # Never again once accepted.
    f.key('right left')
    f.check('overlay none', 'choice auto')
    # EXE: every model ranked.
    f.key('exe')
    f.check('overlay models')
    f.shot('09-model-list')
    f.key('down down exe')
    f.check('overlay none')
    f.tab('graph')
    f.check('trace -1')
    f.shot('10-graph')
    f.key('right right')
    f.check('trace 1')
    f.shot('11-graph-trace')
    f.key('back')
    f.check('trace -1', 'tab graph')
    f.key('back')
    f.check('tab data', 'rows 4')
    f.key('back')
    f.lines.append('assert_app Menu')
    # Data and the model persist across app sessions.
    # WHY the wait: the emulator defers end() until the menu fade is idle; an
    # open_app in the same frame would race it (the firmware flushes first).
    f.lines += ['wait 60', 'open_app Regression', 'wait 60', 'assert_app Regression']
    f.check('tab data', 'rows 4', 'cell 3 1 16')
    return f


def flow_models():
    f = Flow()
    f.points(GROWTH)
    f.check('points 8')
    f.tab('model')
    shots = [('linear', 'y=3.97039x-0.8505'), ('quadratic', None), ('cubic', None), ('quartic', None),
             ('medmed', None), ('ln', 'none'), ('exp', 'y=3.02019*1.40032^x'), ('power', 'none'),
             ('sin', None), ('logistic', None), ('multiple', 'none')]
    for i, (key, eq) in enumerate(shots):
        if i:
            f.key('right')
        f.check('model ' + key)
        if eq:
            f.check('equation ' + eq)
        f.shot('20-model-%02d-%s' % (i, key))
    f.check('status need-columns')
    f.key('right')   # → Auto (warning), accept
    f.check('overlay auto-warning')
    f.key('exe')
    f.check('choice auto', 'auto-pick exp', 'model exp')
    f.key('exe')
    f.check('overlay models')
    f.shot('21-model-list-growth')
    f.key('down down down down down down down down down down')
    f.shot('22-model-list-scrolled')
    f.key('back')
    f.check('overlay none', 'choice auto')
    f.tab('stats')
    f.shot('23-stats-exp')
    # Fitted on ln y: no SE/t/p or bands until ln-y inference exists.
    f.check('inference 0')
    f.tab('graph')
    f.shot('24-graph-exp-band')
    return f


def flow_curves():
    f = Flow()
    # Monthly temperatures: a sinusoid.
    temps = [(str(m), '%.1f' % (15 + 10 * __import__('math').sin(0.5235987756 * m - 2))) for m in range(1, 13)]
    f.points(temps)
    f.tab('model')
    f.key('right right right right right right right right')   # linear → sin
    f.check('model sin')
    f.shot('30-model-sin')
    f.tab('graph')
    f.shot('31-graph-sin')
    # Logistic on years: a does not fit a double, the equation shows e^(ln a − bx).
    f.tab('data')
    f.clear()
    import math
    pts = [(str(x), '%.1f' % (1000 / (1 + 50 * math.exp(-0.5 * (x - 2000))))) for x in range(1995, 2026, 2)]
    f.points(pts)
    f.tab('model')
    f.key('right')   # the choice survives Clear: sin → logistic
    f.check('model logistic')
    f.shot('32-model-logistic-years')
    f.tab('graph')
    f.shot('33-graph-logistic-years')
    f.tab('stats')
    f.shot('34-stats-logistic')
    # Logarithmic and power on positive data.
    f.tab('data')
    f.clear()
    f.points([('1', '2'), ('2', '4.1'), ('3', '5.3'), ('4', '6.2'), ('5', '6.8'), ('6', '7.4')])
    f.tab('model')
    f.key('left left left left')   # logistic → ln
    f.check('model ln')
    f.shot('35-model-ln')
    f.key('right right')
    f.check('model power')
    f.shot('36-model-power')
    return f


def flow_outlier():
    f = Flow()
    f.points(OUTLIER)
    f.tab('model')
    f.check('model linear', 'flagged 8')
    f.tab('data')
    f.key('up up')
    f.shot('40-data-flagged')
    f.tab('graph')
    f.shot('41-graph-band-flagged')
    f.key('format')
    f.check('resid 1')
    f.shot('42-graph-residuals')
    f.key('left left left')
    f.check('trace 7')
    f.shot('43-graph-residuals-trace')
    f.key('back')
    # Prediction at x = 12 with its 95 % intervals.
    f.type('12')
    f.shot('44-graph-predict-typing')
    f.key('exe')
    f.check('prediction 26.1345455 3.85754539')
    f.shot('45-graph-prediction')
    f.key('back')
    f.tab('stats')
    f.check('se 0 0.145052475', 'pval 1 0.422966607')
    f.shot('46-stats-top')
    f.key('down down down down down down down down')
    f.shot('47-stats-flags')
    return f


def flow_multi():
    f = Flow()
    f.key('tools')
    f.check('overlay menu')
    f.shot('50-menu')
    f.key('right')
    f.check('columns 2')
    f.shot('51-menu-columns')
    f.key('back')
    f.check('overlay none', 'tab data')
    x1 = [1, 2, 3, 4, 5, 6, 7, 8]
    x2 = [2, 1, 4, 3, 6, 5, 8, 9]
    y = ['3.1', '3.9', '7.2', '7.8', '11.1', '11.9', '15.2', '16.8']
    for a, b, c in zip(x1, x2, y):
        f.type(str(a)); f.key('exe')
        f.type(str(b)); f.key('exe')
        f.type(c); f.key('exe')
    f.check('rows 8', 'cell 7 1 9', 'cell 7 2 16.8')
    f.shot('52-data-two-x')
    f.tab('model')
    f.key('exe')
    f.check('overlay models')
    f.shot('53-model-list-multi')
    f.key('back')
    for _ in range(10):
        f.key('right')
    f.check('model multiple', 'equation y=1.36176x1+0.615686x2+0.572549')
    f.shot('54-model-multiple')
    f.tab('stats')
    f.check('se 0 0.0583691602', 'se 2 0.10685465', 'flagged 8')
    f.shot('55-stats-multiple')
    f.tab('graph')
    f.shot('56-graph-multiple')
    f.type('4.5')
    f.key('exe')
    f.type('4.5')
    f.key('exe')
    f.check('prediction 9.47107843 0.375106757')
    f.shot('57-graph-multiple-prediction')
    # Three columns, then back to one: hidden values are kept.
    f.key('tools right')
    f.check('columns 3')
    f.key('back')
    f.tab('data')
    f.shot('58-data-three-x')
    f.key('tools left left')
    f.check('columns 1')
    f.key('back')
    f.check('cell 7 1 16.8')
    return f


def flow_edit():
    f = Flow()
    # Negative and decimal entry: (-) / − then digits and the dot.
    f.type('-2.5')
    f.check('typing -2.5')
    f.shot('60-typing-negative')
    f.key('exe')
    f.check('cell 0 0 -2.5')
    f.type('.5')
    f.check('typing 0.5')
    f.key('exe')
    f.check('cell 0 1 0.5', 'focus 1 0')
    # ×10ⁿ entry: 1.5E3 and 2E−4.
    f.type('1.5')
    f.key('exp')
    f.type('3')
    f.check('typing 1.5e3')
    f.shot('61-typing-exponent')
    f.key('exe')
    f.check('cell 1 0 1500')
    f.type('2')
    f.key('exp')
    f.key('-')
    f.type('4')
    f.check('typing 2e-4')
    f.key('exe')
    f.check('cell 1 1 0.0002')
    f.key('up up')
    f.check('focus 0 0')
    # DEL on a stored value edits it; − on a stored value flips its sign.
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
    f.key('ac')
    f.check('rows 1', 'cell 0 0 -2.75')
    # A y = −x + 3 line: coefficient −1 is written as just −x.
    f.clear()
    f.points([('0', '3'), ('1', '2'), ('2', '1')])
    f.check('points 3')
    f.shot('62-data-edited')
    f.tab('model')
    f.check('equation y=-x+3', 'r2 1')
    f.shot('63-model-minus-x')
    # Incomplete row: x only, ignored by the fit and counted.
    f.tab('data')
    f.key('down down down')
    f.check('focus 3 0')
    f.type('5')
    f.key('exe')
    f.check('rows 4', 'focus 3 1')
    f.shot('64-data-incomplete')
    f.tab('model')
    f.check('equation y=-x+3', 'points 3')
    f.shot('65-model-incomplete')
    # Quadratic with a negative leading coefficient: y = −x² + 2x − 3.
    f.tab('data')
    f.clear()
    f.points([('-2', '-11'), ('0', '-3'), ('1', '-2'), ('3', '-6')])
    f.tab('model')
    f.key('right')
    f.check('model quadratic', 'equation y=-x^2+2x-3')
    f.shot('66-model-neg-quad')
    f.tab('graph')
    f.shot('67-graph-neg-quad')
    return f


def flow_errors():
    f = Flow()
    f.tab('model')
    f.check('status few-points', 'equation none')
    f.shot('70-model-no-data')
    f.tab('graph')
    f.shot('71-graph-no-data')
    f.tab('stats')
    f.shot('72-stats-no-data')
    f.tab('data')
    f.points([('2', '1')])
    f.tab('model')
    f.check('status few-points', 'points 1')
    f.tab('data')
    f.points([('2', '5')])
    f.tab('model')
    f.check('status same-x', 'points 2')
    f.shot('73-model-same-x')
    f.key('right')
    f.check('model quadratic', 'status few-points')
    f.shot('74-model-quad-two-points')
    # Domains: x = 0 and a negative y.
    f.tab('data')
    f.clear()
    f.points([('0', '1'), ('1', '-2'), ('2', '3'), ('3', '5')])
    f.tab('model')
    f.key('right right right right')   # quadratic → ln
    f.check('model ln', 'status domain-x')
    f.shot('75-model-ln-domain')
    f.key('right')
    f.check('status domain-y')
    f.key('right')
    f.check('status domain-xy')
    f.key('exe')
    f.shot('76-model-list-reasons')
    f.key('back')
    return f


def flow_long():
    f = Flow()
    years = [(str(2000 + k), str(0.5 * k * k + 3 * k + 7).rstrip('0').rstrip('.')) for k in range(12)]
    f.points(years)
    f.check('rows 12', 'points 12', 'focus 12 0')
    f.shot('80-data-scrolled')
    f.key('up up up up up up up up up up up up')
    f.check('focus 0 0')
    f.tab('model')
    f.key('right')
    f.check('equation y=0.5x^2-1997x+1994007', 'r2 1')
    f.shot('81-model-years')
    f.tab('graph')
    f.shot('82-graph-years')
    f.key('left')
    f.check('trace 11')
    f.shot('83-graph-years-trace')
    # Tiny slope: scientific coefficient.
    f.tab('data')
    f.clear()
    f.points([('1', '0.0000001'), ('2', '0.0000002'), ('3', '0.0000003')])
    f.tab('model')
    f.key('left')
    f.check('model linear', 'equation y=1e-7x')
    f.shot('84-model-scientific')
    # Fifty rows: the table is full and no new row is offered.
    f.tab('data')
    f.clear()
    f.points([(str(k), str(2 * k)) for k in range(1, 51)])
    f.check('rows 50', 'focus 49 1')
    f.shot('85-data-full')
    # Lists longer than the table (a 51st row typed in Statistics): the fit
    # uses the first 50 rows and says so.
    f.key('back')
    f.lines += ['wait 40', 'open_app Statistics', 'wait 60']
    f.key(' '.join(['down'] * 50))
    f.lines.append('assert_statistics focus 1 51')
    f.key('5 1 exe right')
    f.lines.append('assert_statistics focus 2 51')
    f.key('1 0 2 exe')
    f.lines += ['assert_statistics rows 1 51', 'assert_statistics rows 2 51']
    f.key('back')
    f.lines += ['wait 40', 'open_app Regression', 'wait 60', 'assert_app Regression']
    f.check('rows 50', 'list-rows 51', 'points 50', 'focus 49 1')
    f.shot('86-data-longer')
    f.tab('stats')
    f.shot('87-stats-longer')
    return f


def flow_line():
    """The y = x data set: SHIFT+n tabs, shape tags, readable general forms."""
    f = Flow()
    f.type('0'); f.key('exe'); f.type('0')
    f.key('shift 2')                  # mid-entry: the cell is kept, Model opens
    f.lines.append('wait 20')
    f.check('tab model', 'rows 1')
    f.key('shift 1')
    f.lines.append('wait 20')
    f.check('tab data')
    f.key('down left')                # the y cell was committed: next row, x column
    f.points([('1', '1'), ('2', '2'), ('3', '3')])
    f.check('points 4')
    for n, name in ((4, 'stats'), (3, 'graph'), (1, 'data'), (2, 'model'), (4, 'stats'), (2, 'model')):
        f.key('shift %d' % n)
        f.lines.append('wait 10')
        f.check('tab ' + name)
    f.key('exe')
    f.check('overlay models')
    f.shot('A0-list-line')
    f.key('back')
    names = ['linear', 'quadratic', 'cubic', 'quartic', 'medmed', 'ln', 'exp', 'power', 'sin', 'logistic', 'multiple']
    for i, name in enumerate(names):
        if i:
            f.key('right')
        f.check('model ' + name)
        f.shot('A1-general-%02d-%s' % (i, name))
    f.key('left left')                # multiple → sin
    f.check('model sin')
    f.tab('graph')
    f.shot('A2-graph-sin')
    f.tab('model')
    f.key('right')
    f.check('model logistic')
    f.tab('graph')
    f.shot('A3-graph-logistic')
    return f


def flow_menu():
    f = Flow()
    f.points(GROWTH)
    f.tab('model')
    f.key('left exe')   # Auto, accept the warning
    f.check('choice auto', 'model exp')
    f.key('tools down down down')
    f.shot('90-menu-auto')
    f.key('exe')
    f.check('auto-enabled 0', 'choice exp')
    f.key('down exe down exe')
    f.check('band 0', 'resid 1')
    f.shot('91-menu-changed')
    f.key('back')
    f.check('overlay none', 'tab model', 'model exp')
    f.key('exe')
    f.shot('92-model-list-no-auto')
    f.key('back')
    f.tab('graph')
    f.shot('93-graph-no-band-resid')
    # Sorting: rows typed out of order.
    f.tab('data')
    f.clear()
    f.points([('3', '9'), ('1', '1'), ('2', '4')])
    f.key('tools down exe')
    f.check('overlay none', 'cell 0 0 1', 'cell 2 0 3')
    return f


def flow_back():
    f = Flow()
    f.points(SQUARES)
    f.key('tools')
    f.check('overlay menu')
    f.key('back')
    f.check('overlay none', 'rows 4', 'tab data')
    f.key('tools down down exe')
    f.check('overlay confirm-clear')
    f.shot('95-confirm-clear')
    f.key('back')
    f.check('overlay menu', 'rows 4')
    f.key('back')
    f.check('overlay none')
    f.key('1')
    f.key('back')
    f.check('typing none', 'tab data')
    f.key('up up up up up up')        # rows 4..1, the column head, the tabs
    f.check('tabs-focused 1')
    f.key('back')
    f.check('tabs-focused 0', 'tab data')
    f.tab('graph')
    f.type('7')
    f.key('back')
    f.check('tab graph')
    f.key('back')
    f.check('tab data')
    f.key('back')
    f.lines.append('assert_app Menu')
    return f

def flow_lists():
    """Shared lists (STATISTICS-REVAMP-01 phase 1B): Regression's x and y are
    the lists L1 and L2 that Statistics edits, both ways."""
    f = Flow()
    f.points(SQUARES)
    f.check('rows 4', 'list 0 L1', 'list 1 L2', 'equation y=5x-5')
    f.key('back')                     # leave Regression
    f.lines += ['wait 40', 'open_app Statistics', 'wait 60', 'assert_app Statistics']
    f.lines += ['assert_statistics rows 1 4', 'assert_statistics rows 2 4', 'assert_statistics cell 2 4 16']
    # A fifth point typed in Statistics: L1(5) = 5, L2(5) = 25.
    f.key('down down down down')
    f.lines.append('assert_statistics focus 1 5')
    f.key('5 exe right')
    f.lines.append('assert_statistics focus 2 5')
    f.key('2 5 exe')
    f.lines += ['assert_statistics cell 1 5 5', 'assert_statistics cell 2 5 25']
    f.key('back')
    f.lines += ['wait 40', 'open_app Regression', 'wait 60', 'assert_app Regression']
    f.check('rows 5', 'cell 4 0 5', 'cell 4 1 25', 'points 5', 'equation y=6x-7')
    # FORMAT leaves the focused point out of the fit; Statistics sees the marks.
    f.check('focus 4 0')              # the row it left on: now the fifth point
    f.key('format')
    f.check('row-excluded 4 1', 'excluded 1', 'points 4', 'equation y=5x-5')
    f.shot('96-data-excluded')
    f.tab('stats')
    f.shot('97-stats-excluded')
    f.tab('data')
    f.key('back')
    f.lines += ['wait 40', 'open_app Statistics', 'wait 60']
    f.lines += ['assert_statistics muted 1 5 1', 'assert_statistics muted 2 5 1']
    f.key('back')
    f.lines += ['wait 40', 'open_app Regression', 'wait 60', 'assert_app Regression']
    f.check('excluded 1')
    f.check('focus 4 0')
    f.key('format')
    f.check('row-excluded 4 0', 'excluded 0', 'points 5')
    # UP from row 1 reaches the column heads; EXE there picks the list.
    f.key('up up up up up')
    f.check('header 1', 'tabs-focused 0')
    f.shot('98-data-header')
    f.key('right exe')
    f.check('overlay lists')
    f.shot('99-list-picker')
    f.key('down exe')
    f.check('overlay none', 'list 1 L3', 'rows 5', 'points 0', 'status few-points', 'header 1')
    f.key('exe up exe')               # still on the head: back to L2 for y
    f.check('list 1 L2', 'points 5')
    # Clearing empties the shown lists in every app.
    f.clear()
    f.key('back')
    f.lines += ['wait 40', 'open_app Statistics', 'wait 60']
    f.lines += ['assert_statistics rows 1 0', 'assert_statistics rows 2 0']
    return f


FLOWS = {'line': flow_line, 'main': flow_main, 'models': flow_models, 'curves': flow_curves, 'outlier': flow_outlier,
         'multi': flow_multi, 'edit': flow_edit, 'errors': flow_errors, 'long': flow_long, 'menu': flow_menu,
         'back': flow_back, 'lists': flow_lists}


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
