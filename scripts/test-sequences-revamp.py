#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Sequences app flows on the emulator (SEQUENCES-REVAMP-01).

    python scripts/test-sequences-revamp.py --bin <emulator> [--out DIR] [--only TEXT] [--jobs N]

Every flow types through the physical keypad path (SHIFT and ALPHA are presses
of their own) in its own folder, so nothing saved by one reaches another. `shot`
takes a screenshot and first checks the layout: no text over another, nothing
off the panel, no missing glyph, the footer inside its line. Reference numbers:
scripts/validate-sequences.py (Fraction and mpmath).
"""
import argparse, concurrent.futures, os, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NAMES = {'/': 'divide', '-': 'neg', '^': 'pow', '*': 'mul', '.': 'dot', '<': 'less', '>': 'greater', '=': 'equal',
         '(': 'lparen', ')': 'rparen', '~': 'sub', '&': 'add', 'n': 'x', 'v2': 'square'}


class Flow:
    def __init__(self, name, start=True):
        self.name, self.lines, self.shots = name, ['wait 200'], 0
        if start: self.do('open_app Sequences', 'wait 60')

    def do(self, *lines): self.lines += lines; return self

    def keys(self, seq):
        """'120 exe', 'shift+1', '1 / 6': digits one by one, SHIFT as its own key.
        n is the X key, & plus, ~ minus, - the sign key."""
        for token in seq.split():
            for part in token.split('+') if len(token) > 1 and '+' in token else [token]:
                if part.replace('.', '').isdigit():
                    for c in part: self.do('key ' + ('dot' if c == '.' else c))
                else: self.do('key ' + NAMES.get(part, part))
        return self

    def check(self, *queries):
        self.do('wait 3'); return self.do(*('assert_sequences ' + q for q in queries))

    def shot(self, name=''):
        self.shots += 1
        self.do('wait 12', 'assert_sequences layout')
        return self.do('screenshot %s-%02d%s.ppm' % (self.name, self.shots, '-' + name if name else ''))

    def write(self, kind, rule, first=None, initial=()):
        """On a card of Define with nothing written: 0 explicit, 1 or 2 the order."""
        self.keys('exe').check('field type0').keys('right ' * kind + 'down down').check('field rule0').keys(rule)
        if first is not None or initial:
            self.keys('down').check('field first0')
            if first is not None: self.keys(str(first))
            for i in initial: self.keys('down ' + i)
        return self.keys('exe').check('view define')

    def start(self, k):
        """Ready-made sequence k on the card of the cursor."""
        return self.keys('toolbox down exe').check('view start').keys('down ' * k + 'exe').check('view define')


def text(self): return '\n'.join(self.lines) + '\n'


FLOWS = []


def flow(name, **kw):
    def wrap(fn):
        f = Flow(name, **kw); fn(f); FLOWS.append(f); return fn
    return wrap


U, V, W = '\U0001D462', '\U0001D463', '\U0001D464'


# The three cases the old app got wrong, and the first steps of everything.
@flow('basics')
def _(f):
    f.check('view define', 'selected u').shot('empty').keys('exe').check('view edit', 'field type0', 'type 0').shot('editor-empty')
    f.keys('down').check('field cases0').shot('cases').keys('down 2 ^ n').check('field rule0', 'usable u yes', 'term u 3 8').shot('power').keys('exe').check('view define').shot('card')
    f.keys('down').check('selected v').keys('exe down down 3 n ~ 2 down').check('field first0').keys('1').check('first v 1', 'term v 1 1', 'term v 3 7').shot('first-index').keys('exe').check('view define')
    f.keys('down exe down down n ^ 3 exe').check('term w 3 27', 'view define').shot('three')
    f.keys('shift+2').check('view table', 'cell 3 1 8', 'cell 3 2 7', 'cell 3 3 27', 'cell 0 2 \u2014').shot('table')
    f.keys('shift+3').check('view graph', 'plot terms').shot('graph').keys('shift+1').check('view define')
    f.keys('up up up').check('view tabs').shot('tabs').keys('right').check('view tabs').keys('down').check('view table').keys('back').check('view define')


@flow('recursive')
def _(f):
    f.write(1, '1.5 shift+1 ~ 2', None, ['1']).check('type 1', 'term u 10 -173051/1024').shot('define')
    f.keys('down').write(2, 'shift+1 & shift+2', None, ['0', '1']).check('type 2', 'term v 100 354224848179261915075').shot('two')
    f.keys('down').write(1, 'frac alpha+9 down 2 right & 1', 1, ['3']).check('term w 2 5/2', 'term w 5 33/16').shot('all')
    f.keys('shift+2 1 0').check('view table').shot('goto').keys('exe').check('n 10', 'cell 0 1 \u2212173051/1024').shot('ten')
    f.keys('exe').check('view full').shot('full').keys('format').shot('full-decimal').keys('back').check('view table', 'mode decimal').keys('format right 100 exe').check('n 100')
    f.shot('hundred').keys('exe').check('view full').shot('full-100').keys('1000 back 1000 exe exe').shot('full-1000')


# Links: shifted terms, partial sums, coupled systems with the old values.
@flow('links')
def _(f):
    f.write(0, 'n square').check('term u 5 25').keys('down')
    f.write(0, 'shift+2 ~ shift+1').check('term v 5 11').keys('down').write(0, 'shift+3').check('term w 10 385').shot('define')
    f.keys('exe').check('field rule0').shot('sum-in-formula').keys('del').shot('sum-deleted').keys('back')
    f.keys('up up exe').keys('ac shift+1').check('usable u no', 'problem u 12').shot('circular').keys('back').check('view define').shot('circular-card')


@flow('coupled')
def _(f):
    f.write(1, 'shift+1 ( 1.05 ~ 0.001 shift+2 )', None, ['200']).check('usable u no', 'problem u 11').shot('needs-v').keys('down')
    f.write(1, 'shift+1 ( 0.97 & 0.0002 shift+2 )', None, ['20']).check('term u 1 206', 'term v 1 101/5', 'term u 2 530347/2500', 'term v 2 63832/3125').shot('define')
    f.keys('shift+3').check('plot terms').shot('terms').keys('ac').shot('one').keys('toolbox').check('view menu').shot('menu').keys('down down exe').check('plot phase').shot('phase')
    f.keys('right right right').check('n 3').shot('phase-trace').keys('down').shot('phase-swap').keys('toolbox down exe').check('plot cobweb').shot('no-cobweb-other')


# Conditions on the term, not on n.
@flow('collatz')
def _(f):
    f.start(4).check('branches 2', 'type 1', 'term u 1 3', 'term u 2 10', 'term u 8 1', 'term u 11 1').shot('card')
    f.keys('exe').check('field rule0').shot('editor').keys('down').check('field condition0', 'test 0 even').shot('condition').keys('down down').check('field condition1', 'test 1 odd')
    f.keys('down down').check('field initial0').keys('ac 27 exe').check('view define', 'term u 111 1', 'term u 77 9232', 'term u 110 2')
    f.keys('shift+2').shot('table').keys('shift+3').shot('graph').keys('111 exe').check('n 111').shot('graph-111').keys('- ac').keys('back')


@flow('cases')
def _(f):
    f.keys('exe down right right').check('branches 3').shot('three-empty').keys('down').check('field rule0').keys('n square right right').check('field condition0', 'test 0 relation')
    f.keys('n < 5').check('test 0 relation').shot('relation').keys('down').check('field rule1').keys('100 ~ n down').check('field condition1', 'test 1 relation')
    f.keys('5 shift+< n < 10').shot('chain').keys('down').check('field rule2').keys('0 down').check('field condition2', 'test 2 otherwise').shot('otherwise').keys('5').check('test 2 relation').keys('ac').shot('blank-condition')
    f.keys('format').check('test 2 even').shot('even').keys('format format').check('test 2 otherwise').keys('exe').check('view define', 'term u 4 16', 'term u 5 95', 'term u 9 91', 'term u 10 0').shot('card')
    f.keys('exe up right').check('branches 4').shot('four').check('test 3 otherwise', 'test 2 relation').keys('left').check('test 2 otherwise', 'term u 10 0').keys('left left').check('branches 1').keys('down').shot('one-again').keys('up right right').check('branches 3', 'term u 5 95')


# The first 15 steps of the device checklist (docs/SEQUENCES_REVAMP_01.md), key by key.
@flow('checklist')
def _(f):
    f.keys('exe down down 2 ^ n exe').check('term u 0 1', 'term u 3 8').shot('1')
    f.keys('down exe down down 3 n ~ 2 down 1 exe').check('first v 1', 'term v 1 1', 'term v 3 7').shot('2')
    f.keys('down exe down down n ^ 3 exe').check('term w 3 27').shot('3')
    f.keys('shift+2').check('cell 0 1 1', 'cell 0 2 \u2014', 'cell 0 3 0').keys('10 exe').check('n 10', 'cell 0 1 1024', 'cell 0 2 28', 'cell 0 3 1000').shot('4')
    f.keys('back up up toolbox down exe down down exe').check('confirm yes').keys('exe').check('term u 1 -1/2').shot('5')
    f.keys('shift+2').check('n 10', 'cell 0 1 \u2212173051/1024').keys('exe').check('view full').shot('6').keys('back').check('view table')
    f.keys('back down toolbox down exe down down down exe exe').check('term v 5 5').keys('shift+2 100 exe right exe').check('view full').shot('7')
    f.keys('back back down toolbox down exe down down down down exe exe').check('term w 8 1').shot('8')
    f.keys('exe up up').check('field type0').keys('right left').check('type 1', 'term w 8 1').keys('back').check('view define')
    f.keys('up up format down format').check('visible u no', 'visible v no').keys('shift+3').check('view graph', 'selected w').shot('10')
    f.keys('back up up format').check('visible u yes').keys('exe ac').check('usable u no').keys('2.5 shift+1 ( 1 ~ shift+1 ) down down ac 0.2 exe').check('view define', 'term u 1 2/5', 'term u 2 3/5').shot('11')
    f.keys('shift+3 toolbox down exe').check('plot cobweb').keys('0 exe right right').check('n 2').shot('12')
    f.keys('toolbox up up exe').check('vary 0.2').keys('right right right').check('vary 0.23').shot('13').keys('back').check('vary none', 'term u 0 1/5')
    f.keys('back down exe up up left ac').check('field type0', 'type 1')
    f.keys('left').check('type 0').keys('down down ac 1 / n down 0 exe').check('term v 0 undefined:zero', 'term v 1 1').shot('14')
    f.keys('exe ac 9 ^ 9 ^ n exe').check('view define').shot('15').keys('exe ac n exe').check('term v 5 5')


# Changing the type keeps everything that was typed.
@flow('types')
def _(f):
    f.write(1, '2 shift+1 & 1', None, ['5']).check('term u 2 23').keys('exe up up').check('field type0', 'type 1')
    f.keys('left').check('type 0', 'usable u no').shot('explicit').keys('right right').check('type 2', 'usable u no').shot('second').keys('left').check('type 1', 'term u 2 23').shot('back').keys('exe').check('view define')


@flow('start')
def _(f):
    f.keys('toolbox').check('view menu').shot('menu').keys('back').check('view define').keys('toolbox down exe').check('view start').shot('start').keys('exe').check('term u 4 14').shot('arithmetic')
    f.keys('toolbox down exe down exe').check('confirm yes').shot('confirm').keys('back').check('confirm no', 'view start', 'term u 4 14').keys('exe exe').check('term u 4 48').shot('geometric')
    f.keys('down').start(2).check('term v 10 -173051/1024').keys('down').start(3).check('term w 10 55').shot('all')
    f.keys('up format').check('visible v no').shot('hidden').keys('toolbox').shot('menu-four').keys('down down exe').check('visible v yes', 'view define')
    f.keys('toolbox up exe').check('confirm yes').shot('clear').keys('exe').check('usable v no', 'view define').shot('cleared')


@flow('table')
def _(f):
    f.write(0, '1 / n').keys('down').write(0, 'n square').keys('shift+2').check('cell 0 1 undefined').shot('undefined').keys('right left')
    f.keys('toolbox').shot('menu').keys('exe down exe down exe down exe').check('columns 11').shot('menu-on').keys('back').check('view table').shot('columns')
    f.keys('right').check('column \U0001D446\x01\U0001D462\x03(n)').shot('sum-column').keys('right right right right').shot('scrolled').keys('right right right right').shot('last')
    f.keys('toolbox up up up up').check('view menu').keys('exe').shot('step').keys('10 exe').check('step 10').keys('5 exe').check('n 5', 'cell 1 0 15').shot('steps')
    f.keys('down down down down down down down').check('n 75').keys('shift+down').check('n 145').keys('up').check('n 75').keys('shift shift up up').check('n 55').keys('format').check('mode decimal').shot('decimal')
    f.keys('123456789 exe').check('n 123456789').shot('far').keys('999999999 exe').shot('farthest').keys('0 exe up').check('view tabs').keys('down').check('view table', 'n 0')


@flow('sums')
def _(f):
    f.write(0, '( 1 / 2 ) ^ n').keys('down').write(0, 'n square').keys('shift+2 toolbox up up up exe').check('view sum').shot('sum').keys('down down 10').check('sum u 10 2047/1024').shot('half')
    f.keys('up up right').check('selected v').keys('down 5').shot('squares').keys('sto').check('view store').shot('store').keys('down exe').check('view sum').shot('stored')
    f.keys('up up left down 30 exe').shot('order').keys('back').check('view table')
    f.keys('5 exe right sto').check('view store').keys('down exe').check('confirm yes').shot('holds').keys('exe').check('view table').keys('sto exe').check('view table')


@flow('lists')
def _(f):
    f.write(1, '1.5 shift+1 ~ 2', None, ['1']).keys('shift+2 toolbox up up exe').check('view send').shot('form').keys('down down 5').shot('five').keys('exe').check('view table').shot('sent')
    f.keys('toolbox up up exe').keys('exe').check('confirm yes').shot('confirm').keys('back').check('confirm no', 'view send').keys('exe exe').check('view table')
    f.keys('toolbox up up exe left').shot('index').keys('back').check('view table').keys('back').check('view define')
    f.do('key home', 'wait 60', 'open_app Statistics', 'wait 60', 'assert_statistics cell 1 5 -11.1875')


@flow('graph')
def _(f):
    f.start(2).keys('down').write(0, 'n square').keys('shift+3').check('plot terms').shot('two').keys('5 exe').check('n 5').shot('go').keys('shift+2').check('view table', 'n 5').keys('down down').check('n 7').keys('shift+3').check('view graph', 'n 7').shot('from-table')
    f.keys('down up').check('selected u').shot('u').keys('ac').shot('u-alone').keys('& &').shot('zoom-in').keys('~ ~ ~ ~').shot('zoom-out').keys('ac').shot('auto')
    f.keys('toolbox down down down exe').check('view menu').keys('down exe').shot('menu').keys('back').check('view graph').shot('joined-sums')
    f.keys('50 exe').check('n 50').shot('fifty').keys('left').check('n 49').keys('up').check('view tabs')


@flow('flat')
def _(f):
    f.write(0, '2 ^ n').keys('down').write(0, 'sin n').keys('shift+3').shot('flat').keys('down ac').shot('alone')


@flow('cobweb')
def _(f):
    f.write(1, '2.5 shift+1 ( 1 ~ shift+1 )', None, ['0.2']).keys('shift+3 toolbox down exe').check('plot cobweb', 'n 0').shot('start')
    for i in range(4): f.keys('right').shot('step%d' % (i + 1))
    f.keys('left').check('n 3').keys('&').shot('zoom').keys('ac').keys('toolbox').shot('menu').keys('down down down down exe').check('vary 0.2').shot('vary').keys('right right right').check('vary 0.23').shot('varied')
    f.keys('up right').check('vary 0.33').keys('back').check('vary none', 'term u 0 1/5').keys('toolbox down down down down exe right exe').check('vary none', 'term u 0 21/100').shot('kept')
    f.keys('back').check('view define').shot('define')


# Even and odd only make sense for whole numbers: y = f(x) is drawn as dots.
@flow('cobweb-dots')
def _(f):
    f.start(4).keys('shift+3 toolbox down exe').check('plot cobweb').do('wait 40').check('curve 18').shot('start').keys('right right right right').check('n 4').shot('path')
    f.keys('toolbox down down down down exe up right right').check('vary 26').do('wait 40').shot('varied').keys('back - ac ~ ~ ~').do('wait 40').shot('wide')


# Both rules stay at 2 and share the window: the second curve must be the new one.
@flow('cobweb-same-window')
def _(f):
    f.write(1, 'shift+1 / 2 & 1', None, ['2']).keys('shift+3 toolbox down exe').do('wait 40').check('curve 260', 'curveat 0 117').shot('line')
    f.keys('back exe ac shift+1 square right / 2 exe').check('term u 5 2').keys('shift+3').do('wait 40').check('plot cobweb', 'curveat 0 168').shot('parabola')


@flow('cobweb-no')
def _(f):
    f.write(1, 'shift+1 & n', None, ['1']).keys('down').write(0, 'n').keys('down').write(2, 'shift+1 & shift+2', None, ['0', '1'])
    f.keys('shift+3 toolbox down exe').check('selected w').shot('second').keys('up').check('selected v').shot('explicit').keys('up').check('selected u', 'footer ↑_↓__sequence_____TOOLS__other_graphs_____BACK__define').shot('index')


@flow('vary')
def _(f):
    f.start(3).keys('shift+3 toolbox').shot('menu').keys('up up exe').check('vary 1').shot('second-term').keys('right right right right right').check('vary 1.5').shot('moved').keys('exe').check('term u 1 3/2').shot('kept')


@flow('undefined')
def _(f):
    f.write(1, '1 / ( shift+1 ~ 1 )', None, ['2']).check('term u 1 1', 'term u 2 undefined:zero', 'term u 3 undefined:depends').shot('define')
    f.keys('shift+2 2 exe').shot('zero').keys('down').shot('depends').keys('exe').shot('full').keys('back sto').check('view table').shot('no-store').keys('shift+3').shot('graph').keys('3 exe').shot('graph-undefined')
    f.keys('shift+1 down').write(0, 'sqrt 5 ~ n').check('term v 5 0', 'term v 6 undefined:real')


# Combinations of a negative total never come back from Giac: they are not sent to it.
@flow('negative-total')
def _(f):
    f.keys('exe down down toolbox ' + 'down ' * 5 + 'exe down down down exe n ~ 1 right n ~ 1').check('usable u yes', 'term u 0 undefined:domain', 'term u 1 1').shot('rule').keys('exe').check('view define').do('wait 60')
    f.keys('shift+2').check('cell 0 1 undefined', 'cell 1 1 1').shot('table').keys('back exe').check('field rule0').keys('ac 2 ^ n right down').check('field first0').keys('ac 1000000 exe').check('view define', 'first u 1000000').do('wait 60').keys('shift+2').check('view table').shot('large')


@flow('errors')
def _(f):
    f.keys('exe down down').shot('empty').keys('2 &').shot('incomplete')
    f.keys('ac var').check('view insert').shot('insert').keys('right right right').shot('insert-any').keys('back').check('view edit').keys('ac alpha+7').check('problem u 13').shot('self-explicit')
    f.keys('up up right').check('type 1').keys('down down').keys('ac var exe').shot('inserted').keys('ac shift+2').check('problem u 1').keys('down down 1').check('problem u 11').shot('needs-other').keys('exe').check('view define').keys('exe')
    f.keys('ac shift+& 1 right 5 right n').shot('sigma').keys('ac shift+~ 0 right 1 right n').shot('integral')
    f.keys('ac shift+~ 0 right n right n square right right n').check('usable u yes', 'term u 3 8/3', 'term u 4 9').shot('integral-whole').keys('exe').check('view define').keys('exe').check('field rule0').keys('back').check('view define').shot('card')


# Terms that need Calculation: the screen says that it is computing before the
# first of them, and BACK does not wait for the rest.
def waiting(f, footer):
    f.keys('exe down down shift+~ 0 right n right sin n square right right right').do('key x', 'assert_sequences footer ' + footer, 'screenshot %s-first.ppm' % f.name)
    f.shots += 1
    f.check('usable u yes').do('wait 200').check('idle', 'term u 0 0').shot('done').keys('exe').check('view define').keys('shift+2').do('wait 100').check('idle').keys('5 0')
    f.do('key exe', 'key back', 'assert_sequences view define')


@flow('waiting')
def _(f): waiting(f, 'computing…____the_keys_answer_after_each_term')


@flow('waiting-spanish', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Sequences', 'wait 60')
    waiting(f, 'calculando…____las_teclas_responden_tras_cada_término')


@flow('memory-file', start=True)
def _(f):
    f.start(4).keys('down').start(3).keys('format shift+2 toolbox exe back 7 exe').check('n 7').shot('before').do('key home', 'wait 60', 'open_app Sequences', 'wait 60')
    f.check('usable u yes', 'usable v yes', 'visible v no', 'branches 2', 'test 1 odd', 'columns 3').shot('after')


@flow('many-digits')
def _(f):
    f.write(0, '3 ^ n right').keys('down').write(1, 'shift+1 square right & 1', None, ['1']).keys('down').write(0, 'n shift+*').keys('shift+2 600 exe').shot('table').keys('exe').shot('power').keys('back right exe').shot('square').keys('back right exe').shot('factorial')
    f.keys('back 9 exe left').shot('nine').keys('exe').shot('nine-full').keys('down').shot('ten-full').keys('down').shot('eleven-full')


@flow('spanish', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Sequences', 'wait 60').shot('empty').keys('toolbox').shot('menu').keys('down exe').shot('start').keys('down down down down exe').shot('collatz')
    f.keys('exe').shot('editor').keys('up up').shot('type').keys('down').shot('cases').keys('down').shot('rule').keys('down').shot('condition').keys('format format').shot('otherwise').keys('left left').keys('down down down down').shot('first').keys('down').shot('initial').keys('back')
    f.keys('down').start(1).keys('shift+2').shot('table').keys('toolbox').shot('table-menu').keys('back exe').shot('full').keys('back toolbox up up up exe').shot('sum').keys('back toolbox up up exe').shot('send').keys('back sto').shot('store').keys('back shift+3').shot('graph')
    f.keys('toolbox').shot('graph-menu').keys('down exe').shot('cobweb').keys('toolbox down down exe').shot('phase').keys('toolbox down down down down exe').shot('phase-2')


def run(job):
    f, exe, out = job
    d = out / f.name
    if d.exists(): shutil.rmtree(d)
    d.mkdir(parents=True)
    (d / 'flow.numos').write_text(text(f), encoding='utf-8')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', NUMOS_UI_BOUNDS='1')
    for p in ('C:/SDL2/x86_64-w64-mingw32/bin', 'C:/mingw64/bin'):
        if os.path.isdir(p): env['PATH'] = p + os.pathsep + env['PATH']
    try:
        r = subprocess.run([str(exe), '--headless', '--deterministic', '--quiet', '--frames', '30000', '--script', 'flow.numos'],
                           cwd=d, env=env, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=100)
        log, rc = r.stdout + r.stderr, r.returncode
    except subprocess.TimeoutExpired as e:
        log, rc = str(e), 'timeout'
    (d / 'log.txt').write_text(log, encoding='utf-8')
    bad = [l for l in log.splitlines() if 'FAIL - ' in l or 'SCRIPT ERROR' in l or 'crash' in l.lower()]
    bad += ['missing glyph: ' + l for l in log.splitlines() if l.startswith('UI_BOUNDS') and '|missing=0|' not in l and '|kind=label' in l]
    shots = sorted(d.glob('*.ppm'))
    if len(shots) != f.shots: bad.append('%d of %d screenshots' % (len(shots), f.shots))
    try:
        from PIL import Image
        for s in shots: Image.open(s).save(s.with_suffix('.png'))
    except ImportError: pass
    return f.name, rc, log.count('PASS - '), bad


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--bin', type=Path, required=True)
    ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'sequences-revamp' / 'flows')
    ap.add_argument('--only', default='')
    ap.add_argument('--jobs', type=int, default=5)
    a = ap.parse_args()
    out = a.out.resolve()
    failed = total = 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for name, rc, passed, bad in pool.map(run, [(f, a.bin.resolve(), out) for f in FLOWS if a.only in f.name]):
            ok = rc == 0 and passed > 0 and not bad
            failed += not ok; total += passed
            print('%-4s %-22s exit=%s checks=%d' % ('PASS' if ok else 'FAIL', name, rc, passed))
            for b in bad[:12]: print('       ' + b[:260])
    print('%d checks passed, %d flows failed' % (total, failed))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
