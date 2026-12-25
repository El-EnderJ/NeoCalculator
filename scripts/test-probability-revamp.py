#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Probability app flows on the emulator (PROBABILITY-REVAMP-01).

    python scripts/test-probability-revamp.py --bin <emulator> [--out DIR] [--only TEXT] [--jobs N]

Every flow types through the physical keypad path (SHIFT and ALPHA are presses
of their own) in its own folder, so nothing saved by one reaches another. `shot`
takes a screenshot and first checks the layout: no text over another, nothing
off the panel, no missing glyph, footer and formulas inside their space.
Reference numbers: scripts/validate-probability.py (mpmath).
"""
import argparse, concurrent.futures, os, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EVENTS, MULTI = 20, 21
KIND = {k: i for i, k in enumerate(['binomial', 'geometric', 'hypergeometric', 'poisson', 'negbinomial', 'uniform',
                                    'exponential', 'normal', 'student', 'chi2', 'fisher', 'gamma', 'beta', 'weibull', 'lognormal'])}


class Flow:
    def __init__(self, name, start=True):
        self.name, self.lines, self.shots, self.at = name, ['wait 200'], 0, KIND['normal']
        if start: self.do('open_app Probability', 'wait 60')

    def do(self, *lines): self.lines += lines; return self

    def keys(self, seq):
        """'120 exe', 'shift+1', '1 / 6': digits one by one, SHIFT as its own key."""
        names = {'/': 'divide', '-': 'neg', '^': 'pow', '*': 'mul', '.': 'dot', '<': 'less', '>': 'greater', '=': 'equal',
                 '(': 'lparen', ')': 'rparen'}
        for token in seq.split():
            for part in token.split('+') if len(token) > 1 and '+' in token else [token]:
                if part.replace('.', '').isdigit() and len(part) > 0:
                    for c in part: self.do('key ' + ('dot' if c == '.' else c))
                else: self.do('key ' + names.get(part, part))
        return self

    def check(self, *queries):
        self.do('wait 2'); return self.do(*('assert_probability ' + q for q in queries))

    def shot(self, name=''):
        self.shots += 1
        self.do('wait 12', 'assert_probability layout')
        return self.do('screenshot %s-%02d%s.ppm' % (self.name, self.shots, '-' + name if name else ''))

    def pick(self, k):
        """In the list: 0-4, Events and Multinomial on the left, 5-14 on the right;
        row 6 is the first of the second page."""
        place = lambda i: (0, 5) if i == EVENTS else (0, 6) if i == MULTI else (0, i) if i < 5 else (1, i - 5)
        (column, row), (to_column, to_row) = place(self.at), place(k)
        if column != to_column:
            self.keys('right' if to_column else 'left')
            if not to_column: row = min(row, 6)
        self.keys(' '.join(['down'] * (to_row - row) if to_row > row else ['up'] * (row - to_row)))
        self.at = k
        return self

    def events(self): return self.pick(EVENTS).check('kind events').keys('exe').check('view events')

    def multi(self): return self.pick(MULTI).check('kind multinomial').keys('exe').check('view multi')

    def mu(self, *queries): return self.check(*('multi ' + q for q in queries))

    def ev(self, *queries): return self.check(*('events ' + q for q in queries))

    def law(self, kind, *params):
        """From the list: choose a distribution, type its parameters, open Calculate."""
        self.pick(KIND[kind]).check('kind ' + kind).keys('exe').check('view params')
        for p in params: self.keys(str(p) + ' exe')
        return self.check('view calc') if params else self


def text(self): return '\n'.join(self.lines) + '\n'


FLOWS = []


def flow(name, **kw):
    def wrap(fn):
        f = Flow(name, **kw); fn(f); FLOWS.append(f); return fn
    return wrap


# Every distribution: the anchors, every question type, inverse, table, details.
@flow('normal')
def _(f):
    f.check('view list', 'kind normal').shot('list')
    f.law('normal').shot('params').keys('100 exe').check('param 1 100').keys('15').shot('typing').keys('exe').check('view calc', 'title N(100,_15)')
    f.keys('120').check('typing 120').shot('typing-bound').keys('exe').check('result 0.9087887802741', 'typing none').shot('le')
    f.check('focus ask').keys('down right').check('focus bound', 'bound k 121').shot('bound').keys('left left').check('bound k 119', 'result 0.897362748167864').keys('up right').check('focus ask', 'question ge', 'complement 0.897362748167864').shot('ge')
    f.keys('right').check('question between', 'end a').keys('90 exe').check('end b', 'bound a 90').keys('110 exe').check('end a')
    f.check('bound b 110', 'result 0.4950149249062').shot('between')
    f.keys('right').check('question equal', 'result 0').shot('equal').keys('right').check('question le').keys('left').check('question equal')
    f.keys('shift+2').check('view inverse', 'tail left', 'p 0.95', 'hi 124.6728044043').shot('inverse-left')
    f.keys('right').check('tail right', 'lo 75.3271955957').shot('inverse-right')
    f.keys('right').check('tail central', 'lo 70.6005402319', 'hi 129.3994597681').shot('inverse-central')
    f.keys('down right').check('p 0.96').shot('inverse-p').keys('left left').check('p 0.94')
    f.keys('up right').check('tail outer', 'p 0.05', 'lo 70.6005402319', 'hi 129.3994597681').shot('inverse-outer').keys('right').check('tail left', 'p 0.94')
    f.keys('shift+3').check('view table', 'selected 100', 'tablerow 3 100 0.0265961520267622 0.5').shot('table')
    f.keys('120').shot('table-goto').keys('exe').check('selected 120', 'tablerow 3 120 0.0109340049783996 0.908788780274132')
    f.keys('shift+4').check('view details', 'mean 100', 'variance 225', 'sd 15').shot('details').keys('down').check('page 2').shot('formula')


@flow('tails')
def _(f):
    f.law('normal', 0, 1).keys('> 6 exe').check('question ge', 'result 9.865876450377e-10').shot('six')
    f.keys('<').check('question le', 'complement 9.865876450377e-10').shot('one-minus')
    f.keys('- 38 exe').check('result 2.88542835e-316 1e-3').shot('tiny').keys('> 9 exe').shot('beyond')
    f.keys('- 2.5 exe').check('bound k -2.5').shot('negative').keys('1 / 3').shot('expression').keys('exe').check('bound k 0.333333333333333')


@flow('binomial')
def _(f):
    f.law('binomial').shot('params').keys('20 exe 0.5').shot('p').keys('exe').check('view calc', 'question le')
    f.keys('6 exe').check('result 0.05765914916992188', 'region 7').shot('le')
    f.keys('right').check('question lt', 'result 0.020694732666015625', 'region 6').shot('lt')
    f.keys('right').check('question equal', 'result 0.03696441650390625', 'region 1').shot('equal')
    f.keys('right').check('question gt').keys('12 exe').check('result 0.131587982177734', 'region 8').shot('gt')
    f.keys('right').check('question ge', 'result 0.2517223358154', 'region 9').shot('ge')
    f.keys('right').check('question between').keys('8 exe 12 exe').check('result 0.736824035644531', 'region 5').shot('between')
    f.keys('right').check('question open', 'result 0.496555328369141', 'region 3').shot('open')
    f.keys('down right').check('bound a 9').keys('exe right').check('bound b 13').keys('up left').check('end a', 'bound a 8').keys('right up').check('focus ask')
    f.keys('shift+2').check('hi 14', 'reached 0.979305267333984').shot('inverse-left')
    f.keys('right').check('lo 7', 'reached 0.942340850830078').shot('inverse-right')
    f.keys('right').check('lo 6', 'hi 14', 'reached 0.958610534667969').shot('inverse-central')
    f.keys('shift+3').check('selected 10', 'tablerow 3 10 0.176197052001953 0.588098526000977').shot('table')
    f.keys('up up up right right right').check('selected 20').shot('table-end').keys('left left left left').check('selected 0').shot('table-start')
    f.keys('shift+4').check('mean 10', 'variance 5', 'sd 2.23606797749979').shot('details').keys('down').shot('formula')
    f.keys('back back').check('view params').keys('down 1 / 6 exe').check('param 2 0.166666666666667').keys('left left left left').check('question equal')
    f.keys('3 exe shift+4 down').shot('formula-equal')


@flow('geometric')
def _(f):
    f.law('geometric').shot('params').keys('0.2 exe').keys('3 exe').check('result 0.488').shot('le')
    f.keys('=').check('question equal', 'result 0.128').shot('equal').keys('shift+>').check('question ge', 'result 0.64')
    f.keys('>').check('question gt', 'result 0.512').keys('<').check('question lt', 'result 0.36').keys('shift+<').check('question le')
    f.keys('shift+2').check('hi 14', 'reached 0.956019534889779').shot('inverse')
    f.keys('shift+3').shot('table').keys('shift+4').check('mean 5', 'variance 20').shot('details').keys('down').shot('formula')


@flow('hypergeometric')
def _(f):
    f.law('hypergeometric').shot('params').keys('50 exe 5 exe 10 exe').keys('= 2 exe').check('result 0.2098397175707').shot('equal')
    f.keys('shift+< 1 exe').check('result 0.741899979233136', 'region 2').shot('le')
    f.keys('shift+2').check('hi 2').shot('inverse').keys('shift+3').shot('table').keys('shift+4').check('mean 1', 'variance 0.73469387755102')
    f.shot('details').keys('down').shot('formula')


@flow('poisson')
def _(f):
    f.law('poisson').shot('params').keys('4 exe 2 exe').check('result 0.2381033055536').shot('le')
    f.keys('shift+> 10 exe').check('result 0.00813224279693387').shot('ge')
    f.keys('shift+2').check('hi 8', 'reached 0.978636565512016').shot('inverse').keys('shift+3').shot('table')
    f.keys('shift+4').check('mean 4', 'variance 4', 'sd 2').shot('details').keys('down').shot('formula')


@flow('negbinomial')
def _(f):
    f.law('negbinomial').shot('params').keys('3 exe 0.4 exe').keys('= 5 exe').check('result 0.13824').shot('equal')
    f.keys('shift+<').check('result 0.31744').shot('le').keys('shift+2').check('hi 14').shot('inverse')
    f.keys('shift+3').shot('table').keys('shift+4').check('mean 7.5', 'variance 11.25').shot('details').keys('down').shot('formula')


@flow('uniform')
def _(f):
    f.law('uniform').shot('params').keys('2 exe 6 exe').keys('5 exe').check('result 0.75').shot('le')
    f.keys('right right').check('question between').keys('3 exe 4.5 exe').check('result 0.375').shot('between')
    f.keys('shift+4 down').shot('formula-between').keys('shift+1 left').check('question ge').keys('shift+2').check('hi 5.8').shot('inverse')
    f.keys('shift+3').shot('table').keys('shift+4').check('mean 4', 'variance 1.33333333333333').shot('details').keys('down').shot('formula')


@flow('exponential')
def _(f):
    f.law('exponential').shot('params').keys('0.5 exe').keys('3 exe').check('result 0.7768698398516').shot('le')
    f.keys('shift+4 down').shot('formula-le').keys('shift+1 right').check('question ge', 'result 0.22313016014843').shot('ge')
    f.keys('right 1 exe 3 exe').check('result 0.383400499564203').shot('between').keys('shift+4 down').shot('formula-between')
    f.keys('shift+2').check('hi 5.99146454710798').shot('inverse').keys('shift+3').shot('table').keys('shift+4').check('mean 2', 'variance 4').shot('details')


@flow('student')
def _(f):
    f.law('student').shot('params').keys('9 exe').keys('2.262157162798 exe').check('result 0.975 1e-10').shot('le')
    f.keys('shift+2 0.975 exe').check('hi 2.262157162798').shot('inverse').keys('right right 0.95 exe').check('hi 2.262157162798').shot('central')
    f.keys('shift+3').shot('table').keys('shift+4').check('mean 0', 'variance 1.28571428571429').shot('details').keys('down').shot('formula')
    f.keys('shift+1 back 1 exe').check('param 1 1').shot('cauchy').keys('shift+4').check('mean undefined', 'variance undefined', 'sd undefined').shot('undefined')
    f.keys('back back 2 exe shift+4').check('mean 0', 'variance undefined').shot('no-variance')


@flow('chi2')
def _(f):
    f.law('chi2').shot('params').keys('4 exe').keys('shift+> 9.4877 exe').check('result 0.0500005995412347').shot('ge')
    f.keys('shift+2').check('hi 9.487729036781').shot('inverse').keys('shift+3').shot('table').keys('shift+4').check('mean 4', 'variance 8').shot('details')
    f.keys('down').shot('formula').keys('back back 1 exe').shot('one').keys('shift+4 down').shot('formula-one')


@flow('fisher')
def _(f):
    f.law('fisher').shot('params').keys('5 exe 5 exe').keys('2 exe').check('result 0.7674886808696').shot('le')
    f.keys('shift+2').check('hi 5.05032905763264').shot('inverse').keys('shift+3').shot('table')
    f.keys('shift+4').check('mean 1.66666666666667', 'variance 8.88888888888889').shot('details').keys('down').shot('formula')
    f.keys('back back down 2 exe shift+4').check('mean undefined', 'variance undefined').shot('undefined')


# Wrong parameters: one message beside the field, and the way out.
@flow('errors')
def _(f):
    def wrong(kind, row, typed, error, shot=''):
        f.keys('back').check('view list').law(kind).keys(' '.join(['down'] * row)).keys(typed + ' exe').check('view params', 'error %d %s' % (row + 1, error))
        if shot: f.shot(shot)
    f.law('normal').keys('down 0 exe').check('view params', 'error 2 positive').shot('sigma')
    f.keys('shift+1').check('view params').keys('shift+3').check('view params', 'row 2').keys('ac 2 exe').check('view calc', 'error 2 none').keys('back')
    wrong('binomial', 0, '2.5', 'whole', 'n-whole'); f.keys('10 exe up'); wrong('binomial', 1, '1.2', 'range', 'p-range')
    f.keys('- 0.1 exe').check('error 2 range').keys('1 / 0 exe').check('error 2 undefined').shot('undefined').keys('1 / exe').check('error 2 unfinished').shot('unfinished')
    f.keys('ac exe').check('error 2 missing').shot('missing').keys('0.5 exe').check('view calc').keys('back')
    f.keys('up 2000000 exe').check('error 1 range').shot('n-large').keys('10 exe').keys('0.5 exe').check('view calc').keys('back')
    wrong('geometric', 0, '0', 'zero', 'zero-p'); f.keys('0.2 exe').check('view calc').keys('back')
    wrong('hypergeometric', 1, '51', 'kn', 'k-above'); f.keys('5 exe'); wrong('hypergeometric', 2, '60', 'drawn', 'n-above'); f.keys('10 exe').check('view calc').keys('back')
    wrong('poisson', 0, '- 2', 'positive', 'lambda'); f.keys('4 exe').check('view calc').keys('back')
    wrong('negbinomial', 0, '0', 'range', 'r'); f.keys('3 exe').keys('0.5 exe').check('view calc').keys('back')
    wrong('uniform', 1, '0', 'order', 'order'); f.keys('1 exe').check('view calc').keys('back')
    wrong('exponential', 0, '0', 'positive'); f.keys('1 exe').check('view calc').keys('back')
    wrong('student', 0, '0.5', 'range', 'nu'); f.keys('10 exe').check('view calc').keys('back')
    wrong('chi2', 0, '- 1', 'range'); f.keys('4 exe').check('view calc').keys('back')
    wrong('fisher', 1, '0', 'range', 'df'); f.keys('10 exe').check('view calc')
    f.keys('1 / ').check('typing 1/').shot('bound-unfinished').keys('exe').check('typing 1/').keys('shift+2').check('view calc').keys('back').check('typing none').shot('bound-back')
    f.keys('shift+2 1.5 exe').check('p 1.5').shot('p-range').keys('ac').shot('p-empty').keys('back').check('p 1.5').keys('1 exe').check('hi inf').shot('p-one').keys('0.9 exe').check('p 0.9')


# BACK: one step at a time from everywhere, and nothing is lost.
@flow('back')
def _(f):
    f.law('binomial', 20, 0.5).keys('6 exe tools').check('view menu').shot('menu').keys('back').check('view calc', 'bound k 6')
    for tab in ('shift+2', 'shift+3', 'shift+4'):
        f.keys(tab).keys('tools').check('view menu').keys('back back').check('view calc')
    f.keys('up').check('focus tabs').keys('right right right').check('view details', 'focus tabs').keys('exe down').check('page 2').keys('back').check('view calc', 'result 0.05765914916992188')
    f.keys('7').check('typing 7').keys('back').check('typing none', 'bound k 7', 'view calc').keys('back').check('view params', 'param 1 20')
    f.keys('up 3').keys('back').check('param 1 3', 'typing none', 'view params').keys('ac back').check('param 1 3')
    f.keys('back').check('view list', 'kind binomial').do('key back', 'wait 60', 'assert_app Menu')
    f.do('open_app Probability', 'wait 60').check('view list', 'kind binomial').keys('exe').check('param 1 3', 'param 2 0.5').keys('exe exe').check('bound k 7')
    f.keys('shift+3 5').check('typing 5').keys('back').check('view table', 'selected 3').keys('home').do('wait 60', 'assert_app Menu')
    f.do('open_app Probability', 'wait 60').keys('tools').check('view list').keys('shift+2').check('view list')


@flow('spanish-exam', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Probability', 'wait 60').law('normal', 100, 15).keys('120 exe tools').shot('menu').keys('exe').shot('find')
    f.keys('down down 0.4 exe').shot('side').keys('0.5 exe').shot('half').keys('1 exe').shot('bad-p').keys('0.9 exe up 100 exe').shot('at-mean').keys('up 120 exe tools').shot('menu-find')
    f.keys('down exe').shot('places').keys('exe').shot('stored').keys('back back back').law('binomial', 100, 0.5).keys('55 exe tools').shot('menu-binomial').keys('exe').shot('trials')
    f.keys('0 exe').shot('never').keys('up 0.5 exe 0 exe').shot('k').keys('1 exe 0 exe').shot('target').keys('0.95 exe up up 0.0000001 exe').shot('many').keys('back tools down exe').shot('approx')
    f.keys('back back up up 10 exe exe').keys('tools down exe right right right right right').shot('approx-two')


# The tab strip, as in Statistics: ↑ reaches it, ←→ switch, ↓ or EXE enters.
@flow('tabs')
def _(f):
    f.law('binomial', 20, 0.5).check('focus ask').keys('up').check('focus tabs').shot('calculate').keys('7').check('typing none')
    f.keys('left').check('view calc').keys('right').check('view inverse', 'focus tabs').shot('inverse').keys('down').check('focus ask').keys('up right').check('view table').shot('table')
    f.keys('down').check('selected 10').keys('left left up').check('selected 0', 'focus tabs').keys('right right').check('view details').shot('details')
    f.keys('exe down').check('page 2').keys('up').check('page 1', 'focus ask').keys('up').check('focus tabs').keys('back').check('view calc', 'focus ask')
    f.keys('up back').check('view calc', 'focus ask').keys('up tools').check('view menu').shot('menu').keys('back').check('focus tabs')
    f.keys('exe down 1').check('typing 1').keys('right').check('typing none', 'bound k 1', 'question le').keys('back').check('view params')


# Two events: every question, every way of giving the third fact, every error.
@flow('events')
def _(f):
    f.events().check('focus ask').ev('fact both', 'question either', 'result 0.6', 'independent no', 'exclusive no').shot('either')
    for name, value in (('both', .3), ('agivenb', .75), ('bgivena', .6), ('onlya', .2), ('onlyb', .1), ('neither', .4), ('one', .3),
                        ('agivennotb', 1 / 3), ('bgivennota', .2), ('nota', .5), ('notb', .6)):
        f.keys('right').ev('question ' + name, 'result %.15g' % value).shot(name)
    f.keys('right').ev('question either').keys('left').ev('question notb').keys('right')
    f.keys('down').check('focus bound').ev('row 1').shot('field').keys('down down').ev('row 3').keys('down').ev('row 3').shot('fact')
    for name, value in (('either', .6), ('agivenb', .75), ('bgivena', .6)): f.keys('right').ev('fact ' + name, 'known %g' % value, 'result 0.6').shot('fact-' + name)
    f.keys('right').ev('fact independent', 'result 0.7', 'independent yes').shot('independent').keys('7').check('typing none')
    f.keys('right').ev('fact exclusive', 'result 0.9', 'exclusive yes').shot('exclusive').keys('right').ev('fact both', 'known 0.3')
    f.keys('0.2').check('typing 0.2').shot('typing').keys('exe').check('focus ask').ev('independent yes', 'result 0.7').shot('product')
    f.keys('1 / 3').check('typing 1/3', 'focus bound').ev('row 1').keys('exe').ev('row 2', 'result 0.533333333333333').shot('third')
    f.keys('back').check('view list', 'kind events').shot('list').keys('exe').ev('result 0.533333333333333')


@flow('events-errors')
def _(f):
    f.events().keys('down down down 0.45 exe').ev('error 3factrange', 'result undefined').shot('above').keys('up').check('focus tabs').keys('down down down down right').ev('fact either').keys('0.45 exe').ev('error 3factrange').shot('union')
    f.keys('0.8 exe').ev('row 2', 'error 3factrange').keys('0.7 exe left').ev('fact both').keys('0.4 exe').ev('error 3factrange').shot('below')
    f.keys('down down down right right right right right').ev('fact exclusive', 'error 3notexclusive').shot('exclusive').keys('up up 1.2 exe').ev('error 1range').shot('range')
    f.keys('up ac exe').ev('error 1missing').shot('missing').keys('up 1 / 0 exe').ev('error 1undefined').shot('undefined').keys('up 1 / exe').ev('error 1unfinished').shot('unfinished')
    f.keys('up 0.5 exe 0 exe').ev('row 3').keys('right').ev('fact both').keys('0 exe').ev('error none').keys('right right').ev('question agivenb', 'result undefined').shot('no-condition')
    f.keys('down down down right right').ev('fact agivenb').keys('0.5 exe').ev('error 3condition').shot('condition')
    f.keys('tools').check('view menu').shot('menu').keys('back').check('view events').keys('sto').check('view events')
    f.keys('down 0.123456789012 exe 0.98765432101 exe left left').ev('fact both').keys('0.12 exe').ev('error none').shot('long').keys('tools exe').check('view all').shot('long-all')


# The tree and Bayes, with 2 and 3 branches.
@flow('tree')
def _(f):
    f.events().keys('shift+2').check('view tree').ev('row 1', 'branches 3', 'last 0.2', 'result 0.021').shot('three')
    f.keys('exe').ev('row 3').keys('exe').ev('row 2').keys('exe').ev('row 4').keys('exe').ev('row 5').shot('last').keys('exe').ev('row 5')
    f.keys('left').ev('row 2').keys('left').ev('row 2').keys('right').ev('row 4').keys('up').ev('row 3').keys('up').check('focus tabs').keys('down').check('focus ask')
    f.keys('0.123456789').shot('typing').keys('exe').ev('row 2').keys('1 / 3').shot('typing-prior').keys('exe').ev('last 0.166666666666667').shot('fractions')
    f.keys('left 0.7 exe').ev('treeerror 2sum', 'result undefined').shot('sum').keys('left ac exe').ev('treeerror 2missing').shot('missing').keys('left 0.3 exe 1.5 exe').ev('treeerror 4range').shot('range')
    f.keys('shift+3').check('view bayes').ev('result undefined').shot('bayes-wrong').keys('shift+2 up 0.02 exe').ev('treeerror none')
    f.keys('up up 0.01 exe').ev('result 0.021').keys('shift+3').check('view bayes').ev('bayes 1', 'result 0.238095238095238').shot('bayes-1')
    f.keys('right').ev('bayes 2', 'result 0.285714285714286').keys('right').ev('bayes 3', 'result 0.476190476190476').shot('bayes-3')
    f.keys('right').ev('bayes 1not', 'result 0.505617977528090').shot('bayes-not').keys('right right right').ev('bayes 1').keys('left').ev('bayes 3not').keys('right')
    f.keys('tools').shot('menu').keys('exe').check('view bayes').ev('branches 2', 'bayes 1').shot('bayes-two').keys('shift+2').ev('row 1', 'last 0.5').shot('two')
    f.keys('0.01 exe 0.95 exe 0.05 exe').ev('result 0.059').shot('test').keys('shift+3').ev('result 0.161016949152542').shot('bayes-test')
    f.keys('sto down exe').check('stored A 0.161016949152542 1e-12', 'view bayes').shot('stored').keys('back').check('view events').keys('back').check('view list')
    f.keys('exe shift+2 exe 0 exe 0 exe').ev('result 0').shot('never').keys('shift+3').ev('result undefined').shot('bayes-never').keys('7 exe').check('view bayes', 'typing none')
    f.keys('shift+2 0.000000001 exe').shot('small').keys('shift+3').shot('bayes-small')


# Tabs, BACK, the list of all, storing, and what is kept after leaving.
@flow('events-keys')
def _(f):
    f.events().keys('up').check('focus tabs').shot('tabs').keys('left').check('view events').keys('right').check('view tree', 'focus tabs').shot('tree').keys('right right right').check('view count', 'focus tabs').keys('left').check('view bayes', 'focus tabs').shot('bayes')
    f.keys('exe').check('focus ask').keys('up back').check('view events', 'focus ask').keys('up back').check('view events', 'focus ask')
    f.keys('shift+4').check('view count').keys('back').check('view events').keys('tools').check('view menu').shot('menu').keys('exe').check('view all').shot('all').keys('5 right').check('view all', 'typing none').keys('back').check('view events')
    f.keys('sto').check('view store').shot('store').keys('down down exe').check('stored B 0.6').shot('stored').keys('right').ev('question both')
    f.keys('down 0.95 back').check('typing none').ev('error 3factrange').shot('back-typing').keys('up up').check('focus tabs').keys('down down 0.5 exe').ev('error none')
    f.keys('0.45 exe').do('key back', 'wait 4').check('view list').do('key back', 'wait 60', 'assert_app Menu')
    f.do('open_app Probability', 'wait 60').check('view list', 'kind events').keys('exe').ev('question both', 'result 0.3', 'error none').keys('home').do('wait 60', 'assert_app Menu')
    f.do('open_app Probability', 'wait 60').keys('up').check('kind negbinomial').keys('down').check('kind events').keys('down').check('kind multinomial').keys('up').check('kind events').keys('right').check('kind fisher').keys('left').check('kind events')
    f.at = EVENTS
    f.law('normal', 100, 15).keys('120 exe').check('result 0.9087887802741')


@flow('events-spanish', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Probability', 'wait 60').events().shot('list')
    f.keys(' '.join(['right'] * 7)).ev('question one').shot('one').keys('down down down').shot('fact').keys('right right right right').shot('independent').keys('right').shot('exclusive').keys('right 0.45 exe').shot('range')
    f.keys('down 0.8 exe 0.7 exe left').shot('not-exclusive').keys('up up 0.5 exe 0.4 exe right 0.3 exe tools').shot('menu').keys('exe').shot('all').keys('back up').shot('tabs')
    f.keys('down shift+2').shot('tree').keys('down 0.7 exe').shot('sum').keys('shift+3').shot('bayes-wrong').keys('shift+2 left 0.3 exe shift+3').shot('bayes').keys('left').shot('bayes-not').keys('tools').shot('branches')
    f.keys('exe shift+2 exe 0 exe 0 exe shift+3').shot('never')


# Counting: the five answers, exact or as mantissa and exponent, and its errors.
@flow('counting')
def _(f):
    f.events().keys('shift+4').check('view count').ev('countrow n', 'count 1 120', 'count 2 720', 'count 3 220', 'count 4 1000', 'count 5 3628800', 'result 120').shot('first')
    f.keys('49').shot('typing').keys('exe').ev('countrow k').keys('6 exe').ev('countrow 1', 'count 1 13983816', 'result 13983816').shot('lottery')
    f.keys('up').ev('countrow k').keys('down down').ev('countrow 2', 'result 10068347520').shot('ordered').keys('down').ev('countrow 3', 'result 25827165').shot('repeated').keys('down').ev('countrow 4', 'result 13841287201').shot('power')
    f.keys('down').ev('countrow 5', 'count 5 6.0828186E62').shot('factorial').keys('down').ev('countrow 5').keys('sto').check('view store').shot('store').keys('down exe').check('stored A 6.082818640342675e62 1e-13', 'view count').shot('stored')
    f.keys('5').check('typing 5').ev('countrow n').keys('exe 8 exe').ev('countrow 5', 'count 1 0', 'count 2 0', 'count 3 495', 'count 4 390625').keys('up up up up').ev('countrow 1', 'result 0').shot('few')
    f.keys('up').ev('countrow k').keys('up').ev('countrow n').keys('up').check('focus tabs').shot('tabs').keys('right').check('view count').keys('left').check('view bayes').keys('right down').check('view count', 'focus ask').ev('countrow n')
    f.keys('1000 exe 500 exe').ev('count 1 2.7028824E299').shot('large').keys('up up 1000000 exe 500000 exe').ev('count 1 7.8995788E301026', 'count 5 8.2639317E5565708').shot('largest').keys('down down down').shot('largest-power').keys('down').shot('largest-factorial').keys('sto').check('view count').keys('up up up up')
    f.keys('2.5 exe').ev('counterror n', 'result undefined').shot('whole').keys('3 exe').ev('counterror n').keys('up up 1000001 exe').ev('counterror n').shot('range').keys('up 9 exe ac exe').ev('counterror k').shot('missing').keys('0 exe').ev('counterror k')
    f.keys('0 exe').ev('counterror none', 'count 1 1', 'count 3 1', 'count 4 1', 'count 5 1').shot('empty').keys('down down').shot('empty-repeated').keys('up up up up 9 exe').ev('count 2 1', 'count 5 362880').shot('zero')
    f.keys('exe 67 exe 33 exe').ev('count 1 14226520737620288370').shot('full').keys('up up 5 ac back').check('typing none').ev('count 1 14226520737620288370').keys('back').check('view events').keys('home').do('wait 60')
    f.do('open_app Probability', 'wait 60').check('kind events').keys('exe shift+4').ev('count 1 14226520737620288370')


# 10C3, 10P3 and 5! typed in a field with the keys of the keypad.
@flow('counting-keys')
def _(f):
    f.law('binomial').keys('10 exe 10 shift+8 3 / 2 ^ 10').check('typing 10C3/2^10').shot('typing').keys('exe').check('param 2 0.1171875').keys('back').shot('value')
    f.keys('6 shift+7 2').check('typing 6P2').keys('exe').check('error 2 range').shot('range').keys('5 shift+8 exe').check('error 2 unfinished').keys('4 shift+8 2 * 48 shift+8 3 / 52 shift+8 5 exe').check('param 2 %.15g' % (6 * 17296 / 2598960), 'view calc').shot('hand')
    f.keys('back up 5 shift+* exe').check('param 1 120').keys('0.5 exe').keys('5 shift+8 2 exe').check('bound k 10').shot('bound').keys('back back')
    f.events().keys('3 shift+* / 10 exe').ev('error none').shot('event')


# aX + bY for the three families, and the sum taken to Calculate.
@flow('sum')
def _(f):
    f.law('normal', 100, 15).keys('tools').shot('menu').keys('down exe').check('view sum', 'sum name X_+_Y', 'sum law N(200,_21.2132034356)', 'sum row 1').shot('start')
    f.keys('3 exe').keys('- 2 exe').keys('65 exe 20').check('typing 20').shot('typing').keys('exe').check('sum name 3X_−_2Y', 'sum law N(170,_60.207972894)', 'sum mean 170', 'sum variance 3625', 'sum sd 60.2079728939615').shot('normal')
    f.keys('tools').shot('use').keys('exe').check('view calc', 'param 1 170', 'param 2 60.207972894').shot('used').keys('back back').check('view list')
    f.law('normal', 0, 1).keys('tools down exe').check('sum row 1', 'sum name 3X_−_2Y').keys('0 exe').check('sum name −2Y', 'sum law N(-130,_40)'.replace('-', '−')).shot('one').keys('0 exe').check('sum status constant', 'sum name 0').shot('zero')
    f.keys('up 0.5 exe').check('sum name 0.5Y').keys('0 exe 0 exe').check('sum status error').shot('sigma').keys('ac exe').check('sum status error').shot('missing').keys('1 / 3 exe').check('sum status known').keys('back').check('view calc').keys('back back')
    f.law('binomial', 20, 0.5).keys('tools down down exe').check('sum law B(40,_0.5)').shot('binomial').keys('down down 30 exe').check('sum law B(50,_0.5)', 'sum variance 12.5').keys('0.4 exe').check('sum status otherp', 'sum mean 22', 'sum variance 12.2').shot('other-p')
    f.keys('0.5 exe up up up 2 exe').check('sum status onlysum', 'sum mean 35', 'sum variance 27.5').shot('only-sum').keys('up 1 exe down 999999 exe').check('sum status large').shot('large').keys('up 30.5 exe').check('sum status error').shot('whole').keys('up 30 exe tools exe').check('view calc', 'param 1 50').shot('binomial-used')
    f.keys('tools down exe').check('view approx').keys('tools').shot('menu-approx').keys('back back').check('view calc').keys('back back')
    f.law('poisson', 4).keys('tools down exe').check('sum law Po(8)').shot('poisson').keys('down down 2.5 exe').check('sum law Po(6.5)').keys('up up - 1 exe').check('sum status onlysum', 'sum mean -1.5', 'sum variance 6.5').shot('difference')
    f.keys('up 1 exe tools exe').check('view calc').keys('back back').law('normal', 1234567.891, 0.123456789).keys('tools down exe').keys('up up up 1234.56789 exe - 9876.54321 exe 98765.4321 exe 0.00123456 exe').shot('long')


# Counting and aX + bY in Spanish.
@flow('spanish-5b', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Probability', 'wait 60').events().shot('list-events').keys('shift+4').shot('count').keys('down down down').shot('ordered').keys('down').shot('repeated').keys('down').shot('power').keys('down').shot('factorial')
    f.keys('up up up up up up 2 exe').shot('few').keys('up 2.5 exe').shot('whole').keys('up 1000001 exe').shot('range').keys('up ac exe').shot('missing').keys('back back')
    f.law('normal', 100, 15).keys('tools').shot('menu').keys('down exe').shot('normal').keys('0 exe 0 exe').shot('zero').keys('back back back')
    f.law('binomial', 20, 0.5).keys('tools down down exe').shot('binomial').keys('up down down 30 exe 0.4 exe').shot('other-p').keys('0.5 exe up up up up 2 exe').shot('only-sum').keys('tools').shot('menu-sum').keys('back back back back')
    f.law('poisson', 4).keys('tools down exe').shot('poisson').keys('down 1000000 exe').shot('large')


# The Spanish texts, on every screen.
@flow('spanish', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Probability', 'wait 60').shot('list')
    for kind in KIND:
        f.law(kind).shot(kind).keys('shift+1').keys('back back')
    f.law('normal', 100, 15).shot('calc').keys('=').shot('equal').keys('= right right right').shot('between').keys('3').shot('typing').keys('exe').shot('empty')
    f.keys('shift+2').shot('inverse').keys('shift+3').shot('table').keys('shift+4').shot('details').keys('down').shot('formula').keys('tools').shot('menu')
    f.keys('back back back back').law('binomial', 20, 0.5).keys('right').shot('strict').keys('shift+2').shot('inv-left').keys('right').shot('inv-right').keys('right').shot('inv-central').keys('right').shot('inv-outer')
    f.keys('left 0 exe').keys('left left 1.2 exe').shot('p-range').keys('back back back').law('student', 2).keys('shift+4').shot('undefined')
    f.keys('back back 0 exe').shot('error').keys('1 / 0 exe').shot('error-undefined').keys('1 / exe').shot('error-unfinished').keys('ac exe').shot('error-missing')


# A missing parameter: μ or σ of a normal, the trials of a binomial.
@flow('find-normal')
def _(f):
    f.law('normal', 100, 15).keys('120 exe tools').shot('menu').keys('exe').check('view find').shot('start')
    f.check('found 15.6060829214 1e-11').keys('back').check('view calc').keys('tools exe')
    f.keys('down 125 exe').check('row 3', 'found 19.5076036518 1e-10').keys('up 120').shot('typing').keys('exe 0.9 exe').check('found 15.6060829214 1e-11')
    f.keys('right').shot('side').check('problem side').keys('0.1 exe').check('found 15.6060829214 1e-11').shot('right')
    f.keys('right').check('problem none').keys('up up 15 exe').check('found 139.223273483 1e-10').shot('mu-left').keys('right').check('found 100.776726516 1e-10').shot('mu-right')
    f.keys('left left left').keys('up up 100 exe 120 exe 0.9 exe').keys('tools').shot('menu-find').keys('exe').check('view calc', 'param 2 15.6060829214 1e-11', 'bound k 120', 'result 0.9 1e-11').shot('used')


@flow('find-problems')
def _(f):
    f.law('normal', 100, 15).keys('120 exe tools exe').check('view find')
    f.keys('down down 0.5 exe').check('problem needsmean').shot('needs-mean').keys('up 100 exe').check('problem atmean').shot('at-mean')
    f.keys('1 exe').check('problem badp').shot('bad-p').keys('0.3 exe').check('problem atmean').keys('up 120 exe').check('problem side').shot('below')
    f.keys('1 / exe').shot('unfinished').check('found undefined').keys('ac exe').shot('missing').keys('0.9 exe').check('problem none')
    f.keys('right right up up 0 exe').check('problem input').shot('sigma').keys('tools').shot('menu').keys('back back').check('view calc')


@flow('find-trials')
def _(f):
    f.law('binomial', 10, '1 / 6').keys('tools exe').check('view find', 'found 17', 'reachedn 0.95492675588967').shot('start')
    f.keys('down 5 exe 0.9 exe').check('found 46', 'reachedn 0.90107900358624').shot('five').keys('1 exe').check('problem never').shot('never-1').keys('0 exe').check('problem badp').shot('target')
    f.keys('0.9 exe up 2.5 exe').check('problem input').shot('k').keys('up 5 exe up up 0 exe').check('problem never').shot('never-p')
    f.keys('up 0.0000001 exe').check('problem many').shot('many').keys('up 1.5 exe').check('problem input').shot('p').keys('up 1 / 6 exe')
    f.check('found 46').keys('tools exe').check('view calc', 'param 1 46', 'question ge', 'bound k 5').shot('used')


# Exact and normal approximation side by side.
@flow('approximation')
def _(f):
    f.law('binomial', 100, 0.5).keys('55 exe tools').shot('menu').keys('down exe').check('view approx', 'exact 0.8643734880 1e-9', 'approx 0.8643339391 1e-9').shot('le')
    f.keys('right').check('question lt', 'approx 0.815939874653241 1e-9').shot('lt').keys('right').check('question equal').shot('equal')
    f.keys('right right right').check('question between').keys('45 exe 55 exe').check('exact 0.728746975925 1e-9', 'approx 0.728667878107 1e-9').shot('between')
    f.keys('down right').check('bound a 46').keys('back').check('view calc', 'question between', 'bound a 46').shot('back')
    f.keys('back up up 10 exe 0.1 exe').keys('tools').keys('down exe').check('view approx').shot('poor')
    f.keys('back back 0 exe').keys('tools down exe').check('view approx').shot('p-zero')


# Without the continuity correction, Poisson for the binomial, binomial for the hypergeometric.
@flow('approximation-methods')
def _(f):
    f.law('binomial', 100, 0.5).keys('55 exe tools down exe').check('view approx', 'method corrected', 'reliable yes').keys('up').check('focus tabs').shot('chosen')
    f.keys('right').check('method plain', 'approx 0.841344746068543 1e-12').shot('plain').keys('right').check('method poisson', 'reliable no', 'approx 0.784470400693950 1e-12').shot('poisson-poor')
    f.keys('right').check('method corrected').keys('left left').check('method plain').keys('down').check('focus ask').keys('=').check('question equal', 'approx 0').shot('plain-equal')
    f.keys('right').check('question gt').shot('plain-gt').keys('back back down 0.02 exe tools down exe').check('method plain', 'reliable no').keys('up right').check('method poisson', 'reliable yes')
    f.keys('down shift+< 3 exe').check('exact 0.858961563398295 1e-12', 'approx 0.857123460498547 1e-12').shot('poisson').keys('up').keys('7').check('typing 7', 'focus bound').keys('back')
    f.keys('up right right right').check('question gt').shot('poisson-gt').keys('back').check('view calc').keys('back down 0 exe tools down exe').check('view approx').shot('poisson-none')
    f.keys('back back up 1000000 exe 0.00001 exe tools down exe').check('method poisson', 'reliable yes').shot('poisson-large')
    f.keys('back back back').law('hypergeometric', 1000, 100, 20).keys('= 2 exe tools').shot('menu').keys('exe').check('view approx', 'method binomial', 'reliable yes', 'approx 0.285179807064298 1e-12').shot('hyper')
    f.keys('up').check('focus ask').keys('shift+< down right').check('bound k 3').shot('hyper-le').keys('back').check('view calc').keys('back up up 50 exe 5 exe 10 exe tools exe').check('reliable no').shot('hyper-poor')


# Every other parameter: p of a binomial, geometric and negative binomial, λ of a Poisson and an exponential.
@flow('find-others')
def _(f):
    f.law('binomial', 10, 0.5).keys('tools').shot('menu').keys('exe').check('view find', 'found 5').keys('right').check('found 0.0367714378874651 1e-11').shot('binomial-le')
    f.keys('right').check('found 0.258865550893052 1e-11').shot('binomial-ge').keys('down 11 exe').check('problem input').shot('k-range').keys('up 2.5 exe').check('problem input').shot('k-whole').keys('up 0 exe').check('problem input')
    f.keys('up 3 exe 0.5 exe').check('problem none').keys('0 exe').check('problem badp').shot('bad-p').keys('0.5 exe').keys('tools exe').check('view calc', 'question ge', 'bound k 3', 'result 0.5 1e-11').shot('used')
    f.keys('back back').law('geometric', 0.2).keys('3 exe tools').shot('menu-geometric').keys('exe').check('view find', 'row 1').keys('down 0.488 exe').check('found 0.2 1e-11').shot('geometric')
    f.keys('right 0.64 exe').check('found 0.2 1e-11').shot('geometric-ge').keys('up 1 exe').check('problem input').shot('geometric-one').keys('up 1000000 exe 0.9999 exe').check('problem outside').shot('outside').keys('back back back')
    f.law('poisson', 4).keys('2 exe tools exe 2 exe 0.2381033055535 exe').check('found 4 1e-10').shot('poisson').keys('right').shot('poisson-ge').keys('tools exe').check('question ge').shot('poisson-used').keys('back back')
    f.law('negbinomial', 3, 0.4).keys('tools exe').check('row 1').keys('exe 5 exe 0.31744 exe').check('found 0.4 1e-10').shot('negbinomial').keys('up up 6 exe').check('problem input').shot('negbinomial-k').keys('back back back')
    f.law('exponential', 0.5).keys('tools exe').keys('3 exe 0.7768698398516 exe').check('found 0.5 1e-11').shot('exponential').keys('right').shot('exponential-ge').keys('up 0 exe').check('problem input').shot('exponential-zero')
    f.keys('back back back').law('uniform', 0, 1).keys('tools').shot('menu-uniform')


# Inverse with two outer tails, and the step of a discrete one.
@flow('outer')
def _(f):
    f.law('student', 9).keys('shift+2 left').check('tail outer', 'p 0.05', 'hi 2.262157162798').shot('student').keys('sto').shot('store').keys('left right down exe').check('stored A 2.262157162798 1e-11')
    f.keys('0.01 exe').check('p 0.01', 'hi 3.24983554159').shot('one-percent').keys('left').check('tail central', 'p 0.95').keys('right').check('p 0.01').keys('back back back')
    f.law('normal', 0, 1).keys('shift+2 left').check('hi 1.95996398454').shot('normal').keys('0 exe').check('hi inf').shot('zero').keys('0.05 exe back back 2 exe').check('param 2 2').keys('back back')
    f.law('chi2', 4).keys('shift+2 left').check('lo 0.484418557087', 'hi 11.1432867819').shot('chi2').keys('back back back')
    f.law('binomial', 20, 0.5).keys('shift+2 left').check('lo 5', 'hi 15', 'reached 0.041389465332').shot('binomial').keys('sto right down down exe').check('stored B 15')
    f.keys('0.00000001 exe').check('lo -inf', 'hi inf').shot('none').keys('sto').check('view inverse').keys('left left left').check('tail left', 'hi 14', 'before 0.942340850830078').shot('step-left')
    f.keys('0.94 exe').check('hi 13', 'reached 0.942340850830078').shot('step-close').keys('0.95 exe right').check('tail right', 'lo 7', 'before 0.979305267333984').shot('step-right').keys('back back back')
    f.law('geometric', 0.2).keys('shift+2 left').check('lo -inf', 'hi 18').shot('geometric').keys('sto exe').check('stored # 18').keys('left left left 0.1 exe').check('hi 1').shot('first')


@flow('spanish-5a', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Probability', 'wait 60').law('binomial', 100, 0.5).keys('55 exe tools').shot('menu').keys('down exe up').shot('method').keys('right').shot('plain').keys('down =').shot('plain-equal')
    f.keys('up right').shot('poisson-poor').keys('back back down 0.02 exe tools down exe').shot('poisson').keys('back back down 0 exe tools down exe').shot('none').keys('back back down 0.5 exe tools exe right').shot('find-p').keys('up up 0 exe').shot('n-range')
    f.keys('back back back').law('hypergeometric', 1000, 100, 20).keys('tools').shot('menu-hyper').keys('exe').shot('hyper').keys('back back up up 50 exe 5 exe 10 exe tools exe').shot('hyper-poor')
    f.keys('back back back').law('geometric', 0.2).keys('tools exe').shot('geometric').keys('1000000 exe 0.0000000001 exe').shot('outside').keys('back shift+2').shot('left').keys('0.94 exe').shot('close').keys('right').shot('right').keys('right right').shot('outer')
    f.keys('back back back').law('normal', 0, 1).keys('shift+2 left').shot('outer-normal').keys('back back back').law('exponential', 1).keys('tools exe').shot('exponential')


# Ans and A … F: full precision, then used in Calculation.
@flow('store')
def _(f):
    f.law('normal', 0, 1).keys('> 6 exe sto').check('view store').shot('places').keys('down exe').check('view calc').shot('stored')
    f.check('stored A 9.865876450376946e-10').keys('down').shot('notice-gone').keys('< 1.96 exe tools').keys('down down down exe').check('view store').keys('exe').check('stored # 0.9750021048517795')
    f.do('open_app Calculation', 'wait 60').keys('ans exe').do('wait 40', 'screenshot store-calc-ans.ppm').keys('ac alpha varx * 1 0 pow 1 0 exe').do('wait 40', 'screenshot store-calc-a.ppm')
    f.shots += 2
    f.do('open_app Probability', 'wait 60').keys('exe shift+2 right right sto').check('view store').shot('central').keys('right').shot('central-b').keys('down down exe').check('view inverse')
    f.check('stored B 1.959963984540054').keys('0 exe').keys('left left 0 exe sto').check('view inverse').shot('nothing')
    f.keys('back back back').check('view list').law('binomial', 20, 0.5).keys('shift+2 0.95 exe sto').keys('down down down exe').check('stored C 14').keys('sto back').check('view inverse')


# The checklist for the calculator, key by key (docs/PROBABILITY_REVAMP_01.md).
@flow('device-checklist')
def _(f):
    f.keys('exe 100 exe 15 exe 120 exe').check('title N(100,_15)', 'result 0.9087887802741').shot('1')
    f.keys('down right left left').check('bound k 119', 'result 0.897362748167864').keys('up right right 90 exe 110 exe').check('result 0.4950149249062').shot('2')
    f.keys('right').check('question equal', 'result 0').shot('2b')
    f.keys('shift+2 0.95 exe').check('hi 124.6728044043').shot('3').keys('right right').check('lo 70.6005402319', 'hi 129.3994597681').keys('up right').check('focus tabs', 'view table', 'selected 100').shot('4').keys('right').check('view details').shot('4b').keys('down down').check('page 2').shot('4c')
    f.keys('tools exe').check('view find').keys('100 exe 120 exe 0.9 exe').check('found 15.6060829214 1e-11').shot('5').keys('tools exe').check('view calc', 'result 0.9 1e-11').shot('5b')
    f.keys('back back').law('binomial', 20, 0.5).keys('6 exe').check('result 0.05765914916992188').keys('right right').check('result 0.03696441650390625').keys('right right 12 exe').check('question ge', 'result 0.2517223358154').shot('6')
    f.keys('shift+2 0.95 exe').check('hi 14', 'reached 0.979305267333984').shot('6b')
    f.keys('back back up 100 exe 0.5 exe').keys('right right right 55 exe').check('question le').keys('tools down exe').check('view approx', 'exact 0.8643734880 1e-9', 'approx 0.8643339391 1e-9').shot('7')
    f.keys('back back back').law('geometric', 0.2).keys('3 exe').check('result 0.488').keys('right right').check('result 0.128').shot('8')
    f.keys('back back').law('hypergeometric', 50, 5, 10).keys('right right 2 exe').check('result 0.2098397175707').keys('back back').law('poisson', 4).keys('2 exe').check('result 0.2381033055536')
    f.keys('back back').law('exponential', 0.5).keys('3 exe').check('result 0.7768698398516').keys('back back').law('student', 9).keys('shift+2 0.975 exe').check('hi 2.262157162798').shot('9')
    f.keys('back back back').law('chi2', 4).keys('shift+2 0.95 exe').check('hi 9.487729036781').keys('back back back').law('fisher', 5, 5).keys('2 exe').check('result 0.7674886808696').shot('9b')
    f.keys('back back').law('normal', 0, 1).keys('right 6 exe').check('question ge', 'result 9.865876450377e-10').shot('10').keys('sto down exe').check('stored A 9.865876450376946e-10').shot('10b')
    f.keys('back down 0 exe').check('error 2 positive').shot('11').keys('1 exe').check('view calc')
    f.keys('back back').events().ev('result 0.6').keys('right right').ev('result 0.75').shot('12').keys('down down down right right right right').ev('fact independent', 'result 0.5').shot('13').keys('shift+2').ev('result 0.021')
    f.keys('shift+3').ev('result 0.238095238095238').keys('right right').ev('result 0.476190476190476').keys('tools exe shift+2 0.01 exe 0.95 exe 0.05 exe').ev('result 0.059').keys('shift+3').ev('result 0.161016949152542').shot('14')


@flow('device-checklist-5a')
def _(f):
    f.law('normal', 0, 1).keys('shift+2 left').check('tail outer', 'hi 1.959963984540').shot('30').keys('back back back')
    f.law('binomial', 20, 0.5).keys('shift+2').check('hi 14', 'before 0.942340850830078').shot('31')
    f.keys('back back up 100 exe 0.02 exe 3 exe tools down exe up right right').check('method poisson', 'exact 0.858961563398295 1e-12', 'approx 0.857123460498547 1e-12', 'reliable yes').shot('32')
    f.keys('left').check('method plain', 'approx 0.762474737973023 1e-12', 'reliable no').shot('33').keys('back back back')
    f.law('exponential', 1).keys('tools exe 2 exe 0.9 exe').check('found 1.15129254649702 1e-11').shot('34')


@flow('device-checklist-5b')
def _(f):
    f.events().keys('shift+4 49 exe 6 exe').ev('count 1 13983816', 'countrow 1').shot('35').keys('down').ev('result 10068347520').shot('36').keys('back back')
    f.law('binomial', 10, '0.5').keys('back down 10 shift+8 3 / 2 ^ 10 exe').check('param 2 0.1171875').shot('37').keys('back back')
    f.law('normal', 100, 15).keys('tools down exe 3 exe').keys('- 2 exe 65 exe 20 exe').check('sum law N(170,_60.207972894)').shot('38').keys('tools exe 200 exe').check('result 0.690854139576676').shot('39')


# Phase 5C: the second page of the list.
@flow('list-pages')
def _(f):
    f.shot('page-1').keys('down down down').check('kind fisher').keys('down').check('kind gamma').shot('gamma').keys('up').check('kind fisher').keys('down down').check('kind beta').shot('beta')
    f.keys('down').check('kind weibull').shot('weibull').keys('down down').check('kind lognormal').shot('lognormal').keys('left').check('kind multinomial').shot('multinomial').keys('left down').check('kind multinomial')
    f.keys('right').check('kind gamma').keys('left up').check('kind events').keys('up').check('kind negbinomial').keys('down down').check('kind multinomial').keys('exe').check('view multi').keys('back').check('view list', 'kind multinomial')
    f.do('key mode', 'wait 80', 'open_app Probability', 'wait 60').check('view list', 'kind multinomial').keys('right exe').check('view params').keys('back').check('view list', 'kind gamma')


@flow('gamma')
def _(f):
    f.law('gamma').shot('params').keys('exe exe').check('view calc', 'mean 2', 'variance 2').shot('calc').keys('4 exe').check('result 0.908421805556329').keys('right 3 exe').check('question ge', 'result 0.199148273471456').shot('ge')
    f.keys('= ').check('result 0').shot('density').keys('shift+2').check('hi 4.74386451839058').shot('inverse').keys('right').check('lo 0.355361510698662').keys('right').check('lo 0.242209278543965', 'hi 5.5716433909389').shot('central').keys('right').shot('outer')
    f.keys('shift+3').shot('table').keys('shift+4').shot('details').keys('down').shot('formula').keys('back back up 3 exe 0.5 exe')
    f.keys('> 10 exe').check('result 0.124652019483081').shot('events').keys('back up 0.1 exe 1 exe').shot('steep').keys('back up 100000 exe 1 exe').check('mean 100000').shot('large').keys('shift+4 down').shot('large-formula')
    f.keys('back back up 0.05 exe').check('error 1 range').shot('error').keys('2 exe 0 exe').check('error 2 positive').keys('1 exe').check('view calc')


@flow('beta')
def _(f):
    f.law('beta', 2, 3).check('mean 0.4', 'variance 0.04').keys('0.5 exe').check('result 0.6875').shot('calc').keys('= right right').keys('= left').check('question between').keys('0.2 exe 0.6 exe').check('result 0.64').shot('between')
    f.keys('shift+2').check('hi 0.751395374269818').shot('inverse').keys('shift+3').shot('table').keys('shift+4').shot('details').keys('down').shot('formula')
    f.keys('back back up 0.5 exe 0.5 exe').check('view calc').shot('both-ends').keys('back up 2 exe 0.5 exe').shot('right-end').keys('back up 1 exe 1 exe').shot('flat').keys('back up 5000 exe 5000 exe').shot('narrow').keys('back up 0.1 exe 100000 exe').shot('extreme')
    f.keys('back up 2 exe 3 exe = left < 2 exe').check('question le', 'result 1').shot('above-1').keys('shift+4 down').shot('formula-outside').keys('back back up 200000 exe').check('error 1 range').shot('error')


@flow('weibull')
def _(f):
    f.law('weibull', 2, 10).check('mean 8.86226925452758', 'variance 21.4601836602552').keys('5 exe').check('result 0.221199216928595').shot('calc').keys('right 10 exe').check('result 0.367879441171442').shot('ge')
    f.keys('shift+2 0.1 exe').check('hi 3.24592845974501').shot('inverse').keys('shift+3').shot('table').keys('shift+4').shot('details').keys('down').shot('formula').keys('back right').shot('between').keys('shift+4 down').shot('formula-between')
    f.keys('back back up 1.5 exe 1000 exe = left left 500 exe').check('question ge', 'result 0.70218850132656').shot('lifetime').keys('back up 0.1 exe 1 exe').shot('heavy').keys('back up 1000 exe 5 exe').shot('needle').keys('shift+3').shot('needle-table').keys('back back up 1001 exe').check('error 1 range').shot('error')


@flow('lognormal')
def _(f):
    f.law('lognormal', 0, 1).check('mean 1.64872127070013', 'variance 4.6707742704716', 'sd 2.1611974158951').keys('2 exe').check('result 0.755891404214417').shot('calc').keys('shift+4').shot('details').keys('down').shot('formula')
    f.keys('back right right 0.5 exe 3 exe').check('question between', 'result 0.619922796572993').shot('between').keys('shift+4 down').shot('formula-between').keys('shift+2').check('hi 5.18025160223301').shot('inverse').keys('shift+3').shot('table')
    f.keys('back').keys('0 exe').shot('from-zero').keys('shift+4 down').shot('formula-zero').keys('back back up 3 exe 0.5 exe = left left 30 exe').check('question ge', 'result 0.211162320655279').shot('thirty').keys('shift+4 down').shot('formula-ge')
    f.keys('back back up - 100 exe 10 exe').shot('far').keys('back up 100 exe 0.001 exe').shot('huge').keys('shift+4').shot('huge-details').keys('shift+3').shot('huge-table').keys('back back up 0 exe 0 exe').check('error 2 range').shot('error')


@flow('multinomial')
def _(f):
    f.multi().mu('result 0.135', 'orders 60', 'n 6', 'p 3 0.2', 'outcomes 3', 'cell p1').shot('start').keys('f1 f2 shift+3').check('view multi')
    f.keys('0.4 exe').mu('cell x1', 'p 3 0.3').keys('1 exe').mu('cell p2').keys('0.3 exe 3 exe').mu('cell x3', 'p 3 0.3').keys('2').shot('typing').keys('exe').mu('result 0.05832', 'cell x3')
    f.keys('down left').mu('cell x3').keys('up left').mu('cell p2').keys('down').mu('cell p2').keys('up').mu('cell p1').keys('up left').mu('cell p1')
    f.keys('tools').shot('menu').keys('exe').mu('outcomes 4', 'p 4 0', 'result 0.05832').shot('four').keys('tools exe tools exe').mu('outcomes 6', 'result 0.05832').shot('six').keys('tools').shot('menu-six').keys('back').check('view multi')
    f.keys('1 / 6 exe 2 exe 1 / 6 exe 2 exe 1 / 6 exe 2 exe 1 / 6 exe 2 exe 1 / 6 exe 2 exe 2 exe').mu('orders 7484400', 'n 12', 'result 0.00343828589391861').shot('dice')
    f.keys('sto down exe').check('view multi', 'stored A 0.00343828589391861').shot('stored').keys('tools exe').mu('outcomes 5', 'n 10').keys('back').check('view list').keys('exe').mu('outcomes 5')


@flow('multinomial-errors')
def _(f):
    f.multi().keys('0.9 exe').mu('error p2sum').shot('sum').keys('up left 1.5 exe').mu('error p1prange').shot('range').keys('left 0.5 exe 2.5 exe').mu('error x1whole').shot('whole').keys('up right 1000001 exe').mu('error x1xrange').shot('xrange')
    f.keys('up right 1000000 exe').mu('error x2many').shot('many').keys('up right ac exe').mu('error x1typed').shot('missing').keys('up right 0 exe').mu('error none').keys('0.5 exe 4 exe').mu('p 3 0', 'result 0').shot('impossible')
    f.keys('0 exe').mu('orders 1', 'result 0.0625').shot('one-order').keys('up 500000 exe').keys('up up 499999 exe').mu('n 999999').shot('large').keys('back exe').mu('n 999999', 'cell p1').keys('tools down down down exe').check('view list')


@flow('spanish-5c', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Probability', 'wait 60')
    for kind, name in ((KIND['gamma'], 'gamma'), (KIND['beta'], 'beta'), (KIND['weibull'], 'weibull'), (KIND['lognormal'], 'lognormal')):
        f.pick(kind).shot('list-' + name).keys('exe').shot(name).keys('back')
    f.pick(MULTI).shot('list').keys('exe').shot('multinomial').keys('tools').shot('menu').keys('back 0.9 exe').shot('sum').keys('up left 0.4 exe 1000000 exe').shot('many').keys('up right 0 exe 0.3 exe 0 exe').shot('one-order').keys('up left 0.5 exe 499999 exe 0.4 exe 500000 exe').shot('large')
    f.keys('back').law('weibull', 2, 10).shot('calc').keys('shift+4').shot('details')


@flow('device-checklist-5c')
def _(f):
    f.keys('down down down down').check('kind gamma').shot('41').keys('up up up up').law('gamma', 3, '0.5').keys('right 10 exe').check('result 0.124652019483081').shot('42').keys('back back')
    f.law('weibull', '1.5', 1000).keys('shift+2 0.1 exe').check('hi 223.075525636917').shot('43').keys('back back back')
    f.law('beta', 2, 3).keys('0.5 exe').check('result 0.6875').shot('44').keys('back back').law('lognormal', 3, '0.5').keys('right 30 exe').check('result 0.211162320655279').shot('45').keys('back back')
    f.multi().mu('result 0.135').shot('46').keys('tools exe tools exe tools exe').keys('1 / 6 exe 2 exe 1 / 6 exe 2 exe 1 / 6 exe 2 exe 1 / 6 exe 2 exe 1 / 6 exe 2 exe 2 exe').mu('orders 7484400', 'result 0.00343828589391861').shot('47')


# A list of Statistics beside the distribution, and random samples for it.
@flow('data')
def _(f):
    data = lambda *q: f.check(*('data ' + x for x in q))
    f.do('open_app Statistics', 'wait 60').keys('95 exe 102 exe 110 exe 88 exe 100 exe 121 exe 99 exe 104 exe')
    f.do('open_app Probability', 'wait 60').law('normal', 100, 15).keys('tools').shot('menu').keys('down down exe').check('view data')
    data('list L1', 'n 8', 'mean 102.375', 'sd 9.89859297360705', 'outside 0', 'fit N(102.375,_9.89859)').shot('typed')
    data('width 10', 'start 80', 'bins 5', 'count 1 1', 'count 2 2', 'count 3 3', 'count 4 1', 'count 5 1').keys('right left').check('data list L1').keys('5 sto').check('view data', 'typing none')
    f.keys('tools').shot('menu-data').keys('exe').check('view data', 'param 1 102.375', 'param 2 9.89859297361 1e-11').shot('used').keys('back').check('view calc').keys('tools down down exe')
    f.keys('exe').check('view sample'); data('target L2', 'row 1', 'size 100', 'seed 1', 'error no').shot('sample')
    f.keys('200 exe').check('data row 2').shot('list').keys('left').check('data target L1').shot('replace').keys('right down').check('data row 3').keys('7 exe').check('data row 4').shot('go')
    f.keys('exe').check('view data').shot('filled'); data('list L2', 'n 200', 'seed 8', 'outside 0').keys('left').check('data list L1', 'data n 8').keys('left').check('data list L2')
    f.keys('exe').check('view sample', 'data target L2', 'data row 1').keys('up').check('data row 1').keys('down down down').shot('again').keys('back').check('view data').keys('back').check('view calc')
    f.do('open_app Statistics', 'wait 60', 'wait 20', 'screenshot data-stats.ppm').shots += 1
    f.do('open_app Probability', 'wait 60').keys('exe exe exe').check('view calc').keys('tools down down exe').check('data list L2', 'data n 200')


@flow('data-laws')
def _(f):
    """Every distribution with a sample of its own."""
    for i, (k, *p) in enumerate((('binomial', 20, 0.5), ('geometric', 0.2), ('hypergeometric', 50, 5, 10), ('poisson', 4), ('negbinomial', 3, 0.4), ('uniform', 2, 6), ('exponential', 0.5),
                                 ('normal', 100, 15), ('student', 5), ('chi2', 4), ('fisher', 5, 10), ('gamma', 3, 0.5), ('beta', 2, 3), ('weibull', 1.5, 1000), ('lognormal', 0, 1))):
        f.law(k, *p).keys('shift+3 tools').do('wait 1')
        f.keys('back up up up up up up up up up up up up').keys('tools' + ' down' * {'binomial': 3, 'normal': 2, 'poisson': 2, 'hypergeometric': 1, 'geometric': 1, 'negbinomial': 1, 'exponential': 1}.get(k, 0) + ' exe').check('view data')
        f.keys('exe').check('view sample').keys('500 exe exe exe exe' if not i else 'exe exe exe exe').check('view data', 'data n 500', 'data seed %d' % (i + 2)).shot(k).keys('back').check('view table').keys('back back back').check('view list')


@flow('data-edges')
def _(f):
    data = lambda *q: f.check(*('data ' + x for x in q))
    f.law('student', 1).keys('tools exe').check('view data'); data('list none', 'fit none').shot('none').keys('left right').check('data list none')
    f.keys('exe 1000 exe exe exe exe'); data('n 1000', 'fit none').shot('cauchy').keys('exe 1 exe exe exe').shot('lost').keys('exe'); data('n 1').shot('one')
    f.keys('exe 0 exe').check('data error yes').shot('zero').keys('up 1001 exe').shot('many').keys('up 2.5 exe').shot('whole').keys('up ac exe').shot('missing').keys('down down down').check('data row 4').keys('exe').check('view sample')
    f.keys('up up up 10 exe exe 1000000000 exe').check('data error yes').shot('seed').keys('999999999 exe exe').check('view data', 'data seed 0', 'data n 10')
    f.keys('back back back').law('binomial', 1000000, 0.5).keys('tools down down down exe').shot('far').keys('exe 1000 exe exe exe exe').check('data n 1000').shot('wide').keys('tools exe').check('view data').shot('wide-used').keys('back back back')
    f.law('normal', 0, 0.001).keys('tools down down exe').shot('narrow').keys('back back back').law('chi2', 1).keys('tools exe').shot('unbounded').keys('exe 300 exe exe exe exe').shot('unbounded-own').keys('back back back')
    f.law('beta', 0.5, 0.5).keys('tools exe exe exe exe exe exe').check('data high 1').shot('both-ends').keys('back back up 5 exe 0.2 exe').check('view calc').keys('tools exe exe exe exe exe exe').shot('right-end').keys('back back back')
    f.law('normal', 1234567.891, 0.123456789).keys('tools down down exe exe exe exe exe exe').shot('long').keys('tools').shot('long-menu').keys('back back back back').law('poisson', 1000000).keys('tools down down exe exe exe exe exe exe').shot('poisson')
    f.keys('back back back').law('binomial', 1, 0.5).keys('tools down down down exe exe exe exe exe exe').check('data bins 2').shot('coin').keys('tools down down down exe').check('view params').keys('back').check('view list')


@flow('data-from')
def _(f):
    f.law('poisson', 4).keys('back tools').shot('menu').keys('down down down exe').check('view data').keys('back').check('view params').keys('shift+2 tools down down exe').check('view data').keys('back').check('view inverse')
    f.keys('tools down down exe tools').check('view menu').keys('exe').check('view sample').keys('tools').shot('menu-sample').keys('exe').check('view data').keys('exe tools down exe').check('view calc')
    f.keys('tools down down exe').check('view data').keys('shift+3').check('view table').keys('back back 0 exe').check('view params').keys('tools').shot('menu-wrong')


@flow('spanish-5d', start=False)
def _(f):
    f.do('set_locale es-ES', 'open_app Probability', 'wait 60').law('binomial', 10, 0.3).keys('tools').shot('menu').keys('down down down exe').shot('none').keys('exe').shot('sample').keys('down').shot('list').keys('down down').shot('go').keys('exe').shot('filled')
    f.keys('tools').shot('menu-data').keys('back exe').shot('replace').keys('0 exe').shot('zero').keys('1 exe exe exe exe').shot('one-value').keys('back back back').law('student', 1).keys('tools exe').shot('student').keys('exe 1000 exe exe exe exe').shot('outside')


@flow('device-checklist-5d')
def _(f):
    f.law('normal', 100, 15).keys('tools down down exe').check('view data').shot('47').keys('exe 200 exe exe 1 exe exe').check('data n 200', 'data list L1').shot('48').keys('tools exe').shot('49').keys('exe').check('data row 1').keys('down down down').shot('50')


# The largest accepted parameters and the settings' precision.
@flow('limits')
def _(f):
    f.law('binomial', 1000000, 0.5).keys('500000 exe').check('result 0.500398942180667').shot('binomial').keys('shift+2').check('hi 500822').shot('binomial-inverse')
    f.keys('shift+3').shot('binomial-table').keys('shift+4').shot('binomial-details').keys('down').shot('binomial-formula').keys('back back back')
    f.law('poisson', 1000000).shot('poisson').keys('shift+3 right right').shot('poisson-table').keys('back back back')
    f.law('hypergeometric', 1000000, 500000, 500000).shot('hypergeometric').keys('shift+4 down').shot('hypergeometric-formula').keys('back back back')
    f.law('geometric', '0.000000001').shot('geometric').keys('shift+2').shot('geometric-inverse').keys('back back back')
    f.law('negbinomial', 100000, '0.000000001').shot('negbinomial').keys('shift+4').shot('negbinomial-details').keys('back back back')
    f.law('fisher', 100000, 100000).shot('fisher').keys('shift+4 down').shot('fisher-formula').keys('back back back')
    f.law('normal', '- 1234.5678', '0.00001').shot('normal').keys('shift+2').shot('normal-inverse').keys('shift+4').shot('normal-details').keys('down').shot('normal-formula')


@flow('precision')
def _(f):
    f.do('open_app Settings', 'wait 40').keys('down down exe').do('open_app Probability', 'wait 60').law('normal', 0, 1).keys('> 6 exe').shot('twelve').keys('shift+2').shot('inverse').keys('right right').shot('central').keys('shift+4').shot('details')
    f.do('open_app Settings', 'wait 40').keys('down down exe').do('open_app Probability', 'wait 60').keys('exe exe exe').shot('six')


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
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--bin', type=Path, required=True)
    ap.add_argument('--out', type=Path, default=ROOT / 'out' / 'probability-revamp' / 'flows')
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
