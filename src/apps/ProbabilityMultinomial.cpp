// SPDX-License-Identifier: GPL-3.0-or-later
// The distributions of the Probability app (PROBABILITY-REVAMP-01), on top of
// StatsDistributions. Pure C++, no heap, checked on the PC against mpmath and
// scipy (scripts/validate-probability.py).
//
// Conventions
//  - Geometric(p) and NegBinomial(r, p) count trials, the last one included:
//    the trial of the first success (k ≥ 1) and of the r-th success (k ≥ r).
//  - Exponential(λ) takes the rate λ: density λe^(−λx), mean 1/λ.
//  - lower(x) = P(X ≤ x) and upper(x) = P(X ≥ x). For the discrete laws both
//    include x, so they overlap in P(X = x). Each is computed directly on the
//    side where it is small: a tail of 1e-15 keeps its digits.
//  - The inverse of a discrete law is the smallest k with P(X ≤ k) ≥ p; the
//    right-tail inverse is the smallest k with P(X ≥ k) ≤ q.
//  - Moments that do not exist or are not finite are NaN.

// ProbabilityMultinomial.cpp — n trials with two to six possible outcomes: the
// probability of getting each one so many times. See ProbabilityApp.h.

#include "ProbabilityApp.h"
#include "ProbabilityUi.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

using namespace numos::probui;
namespace st = numos::stats;
namespace prob = numos::prob;
namespace sui = numos::statsui;
using sui::MUTED;
using sui::TEXT;
using sui::WARN_TEXT;
using MultiError = st::Multinomial::Error;

ProbabilityApp::Entry* ProbabilityApp::multiEntry() {
    Events& e = _events[0];
    const int i = _cell / 2;
    if (_cell % 2) return &e.x_[i];
    return i < e.outcomes - 1 ? &e.p_[i] : nullptr;
}

void ProbabilityApp::recomputeMulti() {
    const Events& e = _events[0];
    double p[st::MAX_CATEGORIES] = {}, x[st::MAX_CATEGORIES] = {};
    _multiOk = true;
    for (int i = 0; i < 2 * st::MAX_CATEGORIES; ++i) {
        const bool used = i / 2 < e.outcomes && i != 2 * (e.outcomes - 1);
        _cellError[i] = !used ? EntryError::NONE : i % 2 ? prob::evaluate(e.x_[i / 2], x[i / 2]) : prob::evaluate(e.p_[i / 2], p[i / 2]);
        _multiOk = _multiOk && _cellError[i] == EntryError::NONE;
    }
    _multi = _multiOk ? st::solveMultinomial(e.outcomes, p, x) : st::Multinomial{};
    _multiOk = _multiOk && _multi.ok();
    if (_multiOk) _orders = st::countOrders(x, e.outcomes);
}

// A new outcome starts empty: the last one keeps its probability, now typed.
void ProbabilityApp::changeOutcomes(int by) {
    Events& e = _events[0];
    if (by > 0) {
        if (_multiOk) e.p_[e.outcomes - 1].setNumber(_multi.p[e.outcomes - 1]);
        else e.p_[e.outcomes - 1].set("0");
        e.x_[e.outcomes].set("0");
    }
    e.outcomes = static_cast<uint8_t>(e.outcomes + by);
    _cell = std::min(_cell, 2 * e.outcomes - 1);
    markChanged();
    show(View::MULTI);
}

std::string ProbabilityApp::multiError(int& cell) const {
    for (cell = 0; cell < 2 * st::MAX_CATEGORIES; ++cell) if (_cellError[cell] != EntryError::NONE) return entryError(_cellError[cell]);
    cell = _multi.field;
    switch (_multi.error) {
        case MultiError::P_RANGE: return format(tr(S_E_RANGE), "0", "1");
        case MultiError::SUM_ABOVE_ONE: return tr(S_E_OUTCOMES);
        case MultiError::NOT_WHOLE: return tr(S_E_WHOLE);
        case MultiError::X_RANGE: return format(tr(S_E_RANGE), "0", plain(st::PROB_MAX_N, 7).c_str());
        case MultiError::TOO_MANY: return tr(S_E_TRIALS);
        case MultiError::NONE: break;
    }
    return "";
}

// EXE goes along each row: its probability, then its count.
void ProbabilityApp::keyMulti(const KeyEvent& ev) {
    const int n = _events[0].outcomes, last = 2 * n - 2;   // last: the probability that is computed
    int cell = _cell;
    switch (ev.code) {
        case KeyCode::UP: if (cell >= 2) cell -= 2; break;
        case KeyCode::DOWN: if (cell + 2 < 2 * n) cell += 2; break;
        case KeyCode::LEFT: if (cell % 2) --cell; break;
        case KeyCode::RIGHT: if (cell % 2 == 0) ++cell; break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS) return;
            if (cell < 2 * n - 1) ++cell;
            if (cell == last) ++cell;
            break;
        default: typeKey(ev); return;
    }
    if (_typing) stopTyping(true);
    if (cell != last) _cell = cell;
    refresh();
}

void ProbabilityApp::drawMulti(lv_layer_t* layer, int X, int Y) {
    const Events& e = _events[0];
    const int n = e.outcomes, w = sui::textWidth(tr(S_MULTI), face(14)) + 16;
    int bad = -1;
    const std::string error = _typing ? "" : multiError(bad);
    if (error.empty()) bad = -1;
    sui::drawBox(layer, X + PILL_X, Y + MULTI_TITLE, X + PILL_X + w, Y + MULTI_TITLE + PILL_H - 1, FOCUS_FILL, 9, 1, ACCENT);
    put(layer, tr(S_MULTI), 14, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, X + PILL_X, Y + MULTI_TITLE, X + PILL_X + w);
    if (_multiOk) put(layer, "n = " + plain(_multi.n, 7), 14, TEXT, LV_TEXT_ALIGN_RIGHT, X + 160, Y + MULTI_TITLE, X + ROW_X2);
    // The outcomes: number, probability, times it comes, times expected.
    const int bottom = MULTI_Y + n * MULTI_PITCH;
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + MULTI_HEAD - 2, sui::RULE);
    const std::string heads[4] = {"i", "p", "x", tr(S_MU_EXPECTED)};
    for (int c = 0; c < 4; ++c) {
        put(layer, heads[c], 12, ACCENT, LV_TEXT_ALIGN_CENTER, X + MULTI_X[c] + 1, Y + MULTI_HEAD, X + MULTI_X[c + 1] - 1);
        if (c) sui::drawVLine(layer, X + MULTI_X[c], Y + MULTI_HEAD - 1, Y + bottom - 1, sui::RULE);
    }
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + MULTI_Y - 1, sui::RULE);
    for (int i = 0; i < n; ++i) {
        const int y = Y + MULTI_Y + i * MULTI_PITCH;
        sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, y + MULTI_PITCH - 1, sui::GRID);
        put(layer, std::to_string(i + 1), 14, MUTED, LV_TEXT_ALIGN_CENTER, X + MULTI_X[0], y, X + MULTI_X[1]);
        for (int c = 0; c < 2; ++c) {
            const int cell = 2 * i + c, x1 = X + MULTI_X[c + 1] + 1, x2 = X + MULTI_X[c + 2] - 1;
            const bool focus = cell == _cell, typing = focus && _typing, given = c == 1 || i < n - 1;
            if (focus) sui::drawBox(layer, x1, y, x2, y + MULTI_PITCH - 2, typing ? TYPING_FILL : FOCUS_FILL, 3, 2, cell == bad ? WARN_TEXT : ACCENT);
            const std::string s = cell == bad && given && !(c ? e.x_[i] : e.p_[i]).len && !typing ? "—" : given ? shown(c ? e.x_[i] : e.p_[i]) : _multiOk ? fitted(_multi.p[i], 14, x2 - x1 - 12) : "…";
            put(layer, sui::fitTail(s, face(14), x2 - x1 - 16), 14, cell == bad ? WARN_TEXT : given ? TEXT : MUTED, LV_TEXT_ALIGN_RIGHT, x1 + 4, y, x2 - (typing ? 12 : 5));
            if (typing) sui::drawBox(layer, x2 - 10, y + 13, x2 - 5, y + 14, ACCENT, 0);
        }
        if (_multiOk) put(layer, fitted(_multi.n * _multi.p[i], 14, MULTI_X[4] - MULTI_X[3] - 16), 14, MUTED, LV_TEXT_ALIGN_RIGHT, X + MULTI_X[3] + 4, y, X + MULTI_X[4] - 6);
    }
    put(layer, tr(S_PROBABILITY), 14, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + ANSWER_Y + 4, X + 110);
    drawEventAnswer(layer, X, Y, _multiOk ? _multi.probability : NAN);
    if (!error.empty()) { put(layer, error, 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y, X + ROW_X2); return; }
    if (!_multiOk) return;
    // Every order of these outcomes is equally likely: how many, and the probability of one.
    double ln = 0;
    for (int i = 0; i < n; ++i) if (_multi.x[i] > 0) ln += _multi.x[i] * std::log(_multi.p[i]);
    std::string note = tr(S_MU_ONE_ORDER);
    const auto width = [&](int px) { return sui::textWidth(note.c_str(), face(px)); };
    const double ten = ln / std::log(10.0), power = std::floor(ten);
    for (int d = 5; d >= 2 && !(_orders.exact && _orders.whole == 1); --d) {   // fewer digits until it fits
        const std::string many = _orders.exact ? plain(static_cast<double>(_orders.whole), d + 4)
                                               : plain(_orders.mantissa, d) + "E" + std::to_string(_orders.exponent);
        // Beyond a double: mantissa and exponent.
        const std::string each = ten < -300 && std::isfinite(ten) ? plain(std::pow(10.0, ten - power), d) + "E" MINUS + std::to_string(static_cast<long>(-power))
                                                                  : plain(std::exp(ln), d);
        note = format(tr(S_MU_ORDERS), many.c_str(), each.c_str());
        if (width(10) <= ROW_X2 - ROW_X1) break;
    }
    put(layer, note, width(12) <= ROW_X2 - ROW_X1 ? 12 : 10, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y, X + ROW_X2);
}

// assert_probability multi result|orders|n|p 3|outcomes|cell|error …
bool ProbabilityApp::debugMulti(std::istream& in, std::string& detail) {
    std::string what, want;
    in >> what;
    const auto expect = [&](const std::string& actual) { in >> want; detail = actual; return want == actual; };
    if (what == "outcomes") return expect(std::to_string(_events[0].outcomes));
    if (what == "cell") return expect((_cell % 2 ? "x" : "p") + std::to_string(_cell / 2 + 1));
    if (what == "error") {
        static const char* const names[] = {"none", "prange", "sum", "whole", "xrange", "many"};
        int cell = 0;
        if (multiError(cell).empty()) return expect("none");
        return expect((cell % 2 ? "x" : "p") + std::to_string(cell / 2 + 1) + (_multi.ok() ? "typed" : names[static_cast<int>(_multi.error)]));
    }
    if (what == "orders") return expect(!_multiOk ? "none" : _orders.exact ? std::to_string(static_cast<unsigned long long>(_orders.whole))
                                                                           : format("%.5fE%d", _orders.mantissa, static_cast<int>(_orders.exponent)));
    int i = 1;
    if (what == "p") in >> i;
    const double v = !_multiOk ? NAN : what == "n" ? _multi.n : what == "p" ? _multi.p[(i - 1) % st::MAX_CATEGORIES] : _multi.probability;
    in >> want;
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.15g", v);
    detail = std::isnan(v) ? "undefined" : buf;
    if (std::isnan(v)) return want == detail;
    const double w = std::strtod(want.c_str(), nullptr);
    return std::fabs(v - w) <= 1e-10 * std::max(std::fabs(w), 1e-300);
}
