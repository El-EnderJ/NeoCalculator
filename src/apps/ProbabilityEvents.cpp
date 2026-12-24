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

// ProbabilityEvents.cpp — the Events part of the Probability app: two events
// with their diagram, the tree with total probability, Bayes, and counting. The
// numbers come from numos::stats (StatsEvents.h, StatsCounting.h).

#include "ProbabilityApp.h"
#include "ProbabilityUi.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <istream>

using namespace numos::probui;
namespace st = numos::stats;
namespace prob = numos::prob;
namespace sui = numos::statsui;
using st::CountKind;
using st::EventAnswer;
using st::EventError;
using st::EventFact;
using st::EventQuestion;
using sui::MUTED;
using sui::TEXT;
using sui::WARN_TEXT;

namespace {
constexpr int GIVEN = 2;             // tree fields: P(A₁), P(A₂), then P(B | Aᵢ)
const char* const FACT_NAMES[4] = {"P(A∩B)", "P(A∪B)", "P(A|B)", "P(B|A)"};
const char* const QUESTION_NAMES[st::EVENT_QUESTIONS] = {   // null: said in words
    "P(A∪B)", "P(A∩B)", "P(A|B)", "P(B|A)", "P(A∩~B)", "P(~A∩B)", "P(~A∩~B)", nullptr, "P(A|~B)", "P(B|~A)", "P(~A)", "P(~B)"};

bool pressed(const KeyEvent& ev) { return ev.action == KeyAction::PRESS; }
bool isNumber(EventFact f) { return static_cast<int>(f) < st::EVENT_NUMBERS; }

std::string branchName(const char* pattern, int i) { return format(pattern, i + 1); }

std::string rangeText() { return format(tr(S_E_RANGE), "0", "1"); }
}  // namespace

// A number for a small place: fewer digits until it fits.
std::string numos::probui::fitted(double v, int px, int width, int most) {
    std::string s;
    for (int d = most; d >= 1; --d) if (sui::textWidth((s = sui::fmt(v, d)).c_str(), face(px)) <= width) return s;
    return "…";
}

// A count for a place `width` px wide: all its digits, or mantissa and exponent.
std::string numos::probui::countText(const st::Count& c, int px, int width) {
    if (c.exact) {
        const std::string all = std::to_string(static_cast<unsigned long long>(c.whole));
        if (sui::textWidth(all.c_str(), face(px)) <= width) return all;
    }
    std::string s;
    for (int d = std::min(digits(), c.digits); d >= 2; --d) {
        std::string m = sui::fmt(c.mantissa, d);
        int e = c.exponent;
        if (m == "10") { m = "1"; ++e; }   // 9.9999999 rounded up
        if (numberWidth(s = m + "e" + std::to_string(e), px) <= width) break;
    }
    return s;
}

std::string numos::probui::entryError(prob::EntryError e) {
    return tr(e == prob::EntryError::EMPTY ? S_E_MISSING : e == prob::EntryError::UNFINISHED ? S_E_UNFINISHED : S_E_UNDEFINED);
}

void numos::probui::drawRing(lv_layer_t* layer, int cx, int cy, int r, uint32_t color) {
    lv_draw_border_dsc_t d;
    lv_draw_border_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.width = 2;
    d.color = lv_color_hex(color);
    const lv_area_t a = {cx - r, cy - r, cx + r, cy + r};
    lv_draw_border(layer, &d, &a);
}

// ════════════════════════════════════════════════════════════════════════════
// Model
// ════════════════════════════════════════════════════════════════════════════

void ProbabilityApp::openEvents(View v, Focus focus) {
    if (_typing && !stopTyping(true)) return;
    _focus = focus;
    if (v == View::EVENTS && _view == View::LIST) _eventRow = _treeRow = _countRow = 0;
    show(v);
}

ProbabilityApp::Entry* ProbabilityApp::eventEntry() {
    Events& e = _events[0];
    if (_view == View::TREE) return _treeRow < GIVEN ? &e.prior[_treeRow] : &e.given[_treeRow - GIVEN];
    if (_view == View::COUNT) return _countRow == 0 ? &e.n : _countRow == 1 ? &e.k : nullptr;
    if (_view != View::EVENTS) return nullptr;
    const int row = _focus == Focus::BOUND ? _eventRow : 0;   // from the question, typing goes to P(A)
    if (row < 2) return &e.p[row];
    return e.fact < st::EVENT_NUMBERS ? &e.known[e.fact] : nullptr;
}

// The number on screen is the one that counts from now on.
void ProbabilityApp::eventEntryChanged() {
    Events& e = _events[0];
    if (_view == View::EVENTS && e.fact < st::EVENT_NUMBERS) e.source = e.fact;
    recomputeEvents();
}

void ProbabilityApp::recomputeEvents() {
    const Events& e = _events[0];
    double p[2] = {}, known = 0, prior[2] = {}, given[3] = {};
    for (int i = 0; i < 2; ++i) _eventError[i] = prob::evaluate(e.p[i], p[i]);
    const auto fact = static_cast<EventFact>(e.fact);
    _eventError[2] = isNumber(fact) ? prob::evaluate(e.known[e.fact], known) : EntryError::NONE;
    _twoOk = _eventError[0] == EntryError::NONE && _eventError[1] == EntryError::NONE && _eventError[2] == EntryError::NONE;
    _two = _twoOk ? st::solveTwoEvents(p[0], p[1], fact, known) : st::TwoEvents{};
    _twoOk = _twoOk && _two.ok();

    _treeOk = true;
    for (int i = 0; i < GIVEN + st::MAX_BRANCHES; ++i) {
        const bool used = i < GIVEN ? i < e.branches - 1 : i - GIVEN < e.branches;
        double& v = i < GIVEN ? prior[i] : given[i - GIVEN];
        _treeError[i] = used ? prob::evaluate(i < GIVEN ? e.prior[i] : e.given[i - GIVEN], v) : EntryError::NONE;
        _treeOk = _treeOk && _treeError[i] == EntryError::NONE;
    }
    _tree = _treeOk ? st::solveTree(e.branches, prior, given) : st::EventTree{};
    _tree.branches = e.branches;
    _treeOk = _treeOk && _tree.ok();

    if (_view != View::COUNT) return;
    _countOk = true;
    for (int i = 0; i < 2; ++i) {
        double& v = _countValue[i];
        _countError[i] = prob::evaluate(i ? e.k : e.n, v);
        _countOk = _countOk && _countError[i] == EntryError::NONE && v >= 0 && v <= st::COUNT_MAX && v == std::floor(v);
    }
    if (_countOk) for (int i = 0; i < st::COUNT_KINDS; ++i) _counts[i] = st::countWays(static_cast<CountKind>(i), _countValue[0], _countValue[1]);
}

// Another way of giving the same information: the value follows from the one
// that was typed, and coming back to that one finds it as it was.
void ProbabilityApp::changeFact(int direction) {
    Events& e = _events[0];
    e.fact = static_cast<uint8_t>((e.fact + direction + st::EVENT_FACTS) % st::EVENT_FACTS);
    double a, b, v;
    if (e.fact < st::EVENT_NUMBERS && e.fact != e.source && prob::evaluate(e.p[0], a) == EntryError::NONE &&
        prob::evaluate(e.p[1], b) == EntryError::NONE && prob::evaluate(e.known[e.source], v) == EntryError::NONE) {
        const st::TwoEvents t = st::solveTwoEvents(a, b, static_cast<EventFact>(e.source), v);
        v = t.ok() ? st::eventFact(t, static_cast<EventFact>(e.fact)) : NAN;
        if (std::isfinite(v)) e.known[e.fact].setNumber(v);
    }
    markChanged();
    recomputeEvents();
    refresh();
}

void ProbabilityApp::toggleBranches() {
    Events& e = _events[0];
    e.branches = static_cast<uint8_t>(st::MAX_BRANCHES + 2 - e.branches);
    e.branch = 0;
    _treeRow = 0;
    markChanged();
    show(_view);
}

bool ProbabilityApp::eventResult(double& v) const {
    const Events& e = _events[0];
    v = NAN;
    if (_view == View::EVENTS && _twoOk) v = st::askEvents(_two, static_cast<EventQuestion>(e.question)).value;
    if (_view == View::TREE && _treeOk) v = _tree.total;
    if (_view == View::COUNT && _countOk) v = _counts[e.counted].value();
    if (_view == View::BAYES && _treeOk) v = st::posterior(_tree, e.branch % e.branches, e.branch < e.branches);
    return std::isfinite(v);
}

std::string ProbabilityApp::eventError() const {
    for (EntryError e : _eventError) if (e != EntryError::NONE) return entryError(e);
    switch (_two.error) {
        case EventError::RANGE: return rangeText();
        case EventError::FACT_RANGE: return format(tr(S_E_FACT_RANGE), plain(_two.lo, 4).c_str(), plain(_two.hi, 4).c_str());
        case EventError::CONDITION_ZERO: return tr(S_E_CONDITION);
        case EventError::NOT_EXCLUSIVE: return tr(S_E_NOT_EXCLUSIVE);
        default: return "";
    }
}

std::string ProbabilityApp::treeError() const {
    for (EntryError e : _treeError) if (e != EntryError::NONE) return entryError(e);
    return _tree.error == EventError::RANGE ? rangeText() : _tree.error == EventError::SUM_ABOVE_ONE ? tr(S_E_BRANCHES) : "";
}

std::string ProbabilityApp::countError() const {
    for (int i = 0; i < 2; ++i) {
        const std::string name = i ? "k:  " : "n:  ";
        if (_countError[i] != EntryError::NONE) return name + entryError(_countError[i]);
        const double v = _countValue[i];
        if (!(v >= 0 && v <= st::COUNT_MAX)) return name + format(tr(S_E_RANGE), "0", plain(st::COUNT_MAX, 7).c_str());
        if (v != std::floor(v)) return name + tr(S_E_WHOLE);
    }
    return "";
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

const char* ProbabilityApp::eventsHint() const {
    switch (_view) {
        case View::EVENTS: return tr(_focus != Focus::BOUND ? S_F_EVENTS : _eventRow == 2 ? S_F_EV_FACT : S_F_EV_FIELD);
        case View::TREE: return tr(S_F_TREE);
        case View::BAYES: return tr(S_F_BAYES);
        case View::COUNT: return tr(_countRow == 2 ? S_F_CT_LIST : S_F_CT_FIELD);
        default: return tr(S_F_ALL);
    }
}

// The tabs, the question, P(A), P(B) and the third fact, from top to bottom.
void ProbabilityApp::keyEvents(const KeyEvent& ev) {
    Events& e = _events[0];
    const bool field = _focus == Focus::BOUND;
    switch (ev.code) {
        case KeyCode::LEFT: case KeyCode::RIGHT: {
            if (_typing) { stopTyping(true); return; }   // take the number first
            const int by = ev.code == KeyCode::RIGHT ? 1 : -1;
            if (field) { if (_eventRow == 2) changeFact(by); return; }
            e.question = static_cast<uint8_t>((e.question + by + st::EVENT_QUESTIONS) % st::EVENT_QUESTIONS);
            markChanged();
            refresh();
            return;
        }
        case KeyCode::UP:
            if (!pressed(ev)) return;
            if (_typing) stopTyping(true);
            if (!field) { setFocus(Focus::TABS); return; }
            if (_eventRow == 0) { setFocus(Focus::ASK); return; }
            --_eventRow;
            refresh();
            return;
        case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE:
            if (!pressed(ev)) return;
            if (_typing) stopTyping(true);
            if (!field) { _eventRow = 0; setFocus(Focus::BOUND); }
            else if (_eventRow < 2) { ++_eventRow; refresh(); }
            else if (ev.code != KeyCode::DOWN) setFocus(Focus::ASK);   // EXE after the last one: back to the question
            return;
        default:
            if (!field && !_typing) _eventRow = 0;
            typeKey(ev);
    }
}

// Two columns, P(Aᵢ) and P(B | Aᵢ); EXE goes along each branch.
void ProbabilityApp::keyTree(const KeyEvent& ev) {
    const int n = _events[0].branches;
    const bool prior = _treeRow < GIVEN;
    int row = _treeRow;
    switch (ev.code) {
        case KeyCode::UP:
            if (!pressed(ev)) return;
            if (_typing) stopTyping(true);
            if (row == 0 || row == GIVEN) { setFocus(Focus::TABS); return; }
            --row;
            break;
        case KeyCode::DOWN: if (row != (prior ? n - 2 : GIVEN + n - 1)) ++row; break;
        case KeyCode::LEFT: if (!prior) row = std::min(row - GIVEN, n - 2); break;
        case KeyCode::RIGHT: if (prior) row += GIVEN; break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (!pressed(ev)) return;
            if (prior) row += GIVEN;
            else if (row - GIVEN < n - 2) row -= GIVEN - 1;
            else if (row - GIVEN < n - 1) ++row;
            break;
        default: typeKey(ev); return;
    }
    if (_typing) stopTyping(true);
    _treeRow = row;
    refresh();
}

void ProbabilityApp::keyBayes(const KeyEvent& ev) {
    Events& e = _events[0];
    if (ev.code == KeyCode::UP) { if (pressed(ev)) setFocus(Focus::TABS); return; }
    if (ev.code != KeyCode::LEFT && ev.code != KeyCode::RIGHT) return;
    const int n = 2 * e.branches;
    e.branch = static_cast<uint8_t>((e.branch + (ev.code == KeyCode::RIGHT ? 1 : n - 1)) % n);
    markChanged();
    refresh();
}

// n, k, then the five answers; the chosen one is written large and stored.
void ProbabilityApp::keyCount(const KeyEvent& ev) {
    Events& e = _events[0];
    const bool list = _countRow == 2;
    switch (ev.code) {
        case KeyCode::UP:
            if (list && e.counted > 0) { --e.counted; markChanged(); break; }
            if (!pressed(ev)) return;
            if (_typing) stopTyping(true);
            if (_countRow == 0) { setFocus(Focus::TABS); return; }
            --_countRow;
            break;
        case KeyCode::DOWN:
            if (list) { if (e.counted + 1 < st::COUNT_KINDS) { ++e.counted; markChanged(); } break; }
            if (!pressed(ev)) return;
            if (_typing) stopTyping(true);
            ++_countRow;
            break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (!pressed(ev)) return;
            if (_typing) stopTyping(true);
            if (!list) ++_countRow;
            break;
        default:
            if (list) _countRow = 0;   // typing starts again with n
            if (!typeKey(ev) && list) _countRow = 2;
            return;
    }
    refresh();
}

// ════════════════════════════════════════════════════════════════════════════
// Drawing (panel coordinates)
// ════════════════════════════════════════════════════════════════════════════

void ProbabilityApp::drawEvents(lv_layer_t* layer, int X, int Y) {
    switch (_view) {
        case View::EVENTS: drawTwoEvents(layer, X, Y); break;
        case View::TREE: drawTree(layer, X, Y); break;
        case View::BAYES: drawBayes(layer, X, Y); break;
        case View::COUNT: drawCount(layer, X, Y); break;
        default: drawAll(layer, X, Y); break;
    }
}

// ◂ question ▸ at the right of the head, as in Calculate.
void ProbabilityApp::drawEventAsk(lv_layer_t* layer, int X, int Y, const std::string& name, bool typeset) {
    const int w = typeset ? mathWidth(name.c_str(), 18) : sui::textWidth(name.c_str(), face(14)), x = X + ASK_X2 - 4 - w, y = Y + ASK_Y + ASK_H / 2 - 1;
    const bool chosen = _focus == Focus::ASK;
    if (chosen) sui::drawBox(layer, x - 17, Y + ASK_Y + 1, X + 313, Y + ASK_Y + ASK_H - 3, FOCUS_FILL, 4, 2, ACCENT);
    const uint32_t ink = chosen ? ACCENT : sui::FAINT;
    sui::drawTriangle(layer, x - 12, y, x - 7, y - 4, x - 7, y + 4, ink);
    sui::drawTriangle(layer, X + 308, y, X + 303, y - 4, X + 303, y + 4, ink);
    if (typeset) drawMath(layer, name.c_str(), 18, TEXT, x, Y + ASK_Y);
    else put(layer, name, 14, TEXT, LV_TEXT_ALIGN_LEFT, x, Y + ASK_Y + 4, x + w);
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + HEAD_RULE, sui::RULE);
}

void ProbabilityApp::drawEventAnswer(lv_layer_t* layer, int X, int Y, double v) {
    if (std::isfinite(v)) {
        const std::string value = sui::fmt(v, digits());
        drawNumber(layer, value, 20, ACCENT_DARK, X + ROW_X2 - numberWidth(value, 20), Y + ANSWER_Y);
    } else put(layer, "—", 20, sui::FAINT, LV_TEXT_ALIGN_RIGHT, X + 220, Y + ANSWER_Y, X + ROW_X2);
}

void ProbabilityApp::drawTwoEvents(lv_layer_t* layer, int X, int Y) {
    const Events& e = _events[0];
    const auto q = static_cast<EventQuestion>(e.question);
    const char* name = QUESTION_NAMES[e.question];
    put(layer, tr(S_EV_KNOWN), 10, ACCENT, LV_TEXT_ALIGN_LEFT, X + 10, Y + PILL_Y + 3, X + 150);
    drawEventAsk(layer, X, Y, name ? name : tr(S_EV_P_ONE), name != nullptr);

    const std::string error = _typing ? "" : eventError();
    const int wrong = [&] {
        for (int i = 0; i < 3; ++i) if (_eventError[i] != EntryError::NONE) return i;
        return _two.field;
    }();
    for (int i = 0; i < 3; ++i) {
        const int y = Y + EV_FIELD_Y + i * ITEM_PITCH, x = X + (i == 2 ? 20 : 12);
        const bool focus = _focus == Focus::BOUND && i == _eventRow, typing = focus && _typing, bad = !error.empty() && i == wrong;
        const uint32_t ink = focus ? ACCENT_DARK : TEXT;
        if (focus) sui::drawBox(layer, X + 4, y, X + EV_FIELD_X2, y + ITEM_H - 1, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, bad ? WARN_TEXT : ACCENT);
        const bool number = i < 2 || e.fact < st::EVENT_NUMBERS;
        const char* const symbol = i == 0 ? "P(A)" : i == 1 ? "P(B)" : number ? FACT_NAMES[e.fact] : tr(e.fact == static_cast<int>(EventFact::INDEPENDENT) ? S_EV_INDEPENDENT : S_EV_EXCLUSIVE);
        const int w = number ? mathWidth(symbol, 14) : sui::textWidth(symbol, face(14));
        if (number) drawMath(layer, symbol, 14, ink, x, y + 2);
        else put(layer, symbol, 14, bad ? WARN_TEXT : ink, LV_TEXT_ALIGN_LEFT, x, y + 2, x + w);
        if (i == 2) {
            const uint32_t arrow = focus ? ACCENT : sui::FAINT;
            sui::drawTriangle(layer, X + 9, y + 10, X + 14, y + 6, X + 14, y + 14, arrow);
            sui::drawTriangle(layer, x + w + 10, y + 10, x + w + 5, y + 6, x + w + 5, y + 14, arrow);
        }
        if (!number) continue;
        const Entry& entry = i < 2 ? e.p[i] : e.known[e.fact];
        const int right = X + (typing ? 143 : 151), left = x + w + (i == 2 ? 15 : 8);
        const std::string text = shown(entry);
        put(layer, typing ? sui::fitTail(text, face(14), right - left) : sui::fitHead(text, face(14), right - left), 14, bad ? WARN_TEXT : TEXT, LV_TEXT_ALIGN_RIGHT, left, y + 2, right);
        if (typing) sui::drawBox(layer, X + 146, y + 15, X + 152, y + 16, ACCENT, 0);
    }
    if (!error.empty()) put(layer, error, 10, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + 10, Y + EV_NOTE_Y, X + 160, 2);
    else if (_twoOk) {
        const bool exclusive = st::eventsExclusive(_two);
        put(layer, tr(st::eventsIndependent(_two) ? S_EV_IS_INDEPENDENT : S_EV_NOT_INDEPENDENT), 12, TEXT, LV_TEXT_ALIGN_LEFT, X + 12, Y + EV_NOTE_Y, X + 160);
        if (exclusive) put(layer, tr(S_EV_IS_EXCLUSIVE), 12, TEXT, LV_TEXT_ALIGN_LEFT, X + 12, Y + EV_NOTE_Y + 15, X + 160);
    }
    drawVenn(layer, X, Y);

    put(layer, tr(S_PROBABILITY), 14, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + ANSWER_Y + 4, X + 110);
    const EventAnswer a = _twoOk ? st::askEvents(_two, q) : EventAnswer{NAN, 0, 1};
    drawEventAnswer(layer, X, Y, a.value);
    if (!_twoOk) return;
    if (std::isnan(a.value)) { put(layer, tr(S_E_CONDITION), 12, WARN_TEXT, LV_TEXT_ALIGN_RIGHT, X + ROW_X1, Y + NOTE_Y, X + ROW_X2 - 1); return; }
    const bool conditional = q == EventQuestion::A_GIVEN_B || q == EventQuestion::B_GIVEN_A || q == EventQuestion::A_GIVEN_NOT_B || q == EventQuestion::B_GIVEN_NOT_A;
    if (conditional) put(layer, plain(a.top, 8) + " / " + plain(a.bottom, 8), 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + 90, Y + NOTE_Y, X + ROW_X2 - 1);
    else if (a.value == 0 || a.value >= 1e-6) put(layer, percent(a.value), 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + 200, Y + NOTE_Y, X + ROW_X2 - 1);
}

// The diagram, with the part that is asked about filled in. For a conditional
// probability the condition is tinted too: it is the whole that counts.
void ProbabilityApp::drawVenn(lv_layer_t* layer, int X, int Y) {
    constexpr uint32_t WHITE = 0xFFFFFF;
    uint32_t outside = REST, a = WHITE, b = WHITE, both = WHITE;
    if (_twoOk) switch (static_cast<EventQuestion>(_events[0].question)) {
        case EventQuestion::EITHER: a = b = both = REGION; break;
        case EventQuestion::BOTH: both = REGION; break;
        case EventQuestion::A_GIVEN_B: both = REGION; b = FOCUS_FILL; break;
        case EventQuestion::B_GIVEN_A: both = REGION; a = FOCUS_FILL; break;
        case EventQuestion::ONLY_A: a = REGION; break;
        case EventQuestion::ONLY_B: b = REGION; break;
        case EventQuestion::NEITHER: outside = REGION; break;
        case EventQuestion::ONE: a = b = REGION; break;
        case EventQuestion::A_GIVEN_NOT_B: a = REGION; outside = FOCUS_FILL; break;
        case EventQuestion::B_GIVEN_NOT_A: b = REGION; outside = FOCUS_FILL; break;
        case EventQuestion::NOT_A: b = outside = REGION; break;
        case EventQuestion::NOT_B: a = outside = REGION; break;
    }
    const int cy = Y + (VENN_Y1 + VENN_Y2) / 2, half = (VENN_CX[1] - VENN_CX[0]) / 2, middle = X + VENN_CX[0] + half, r = VENN_R;
    sui::drawBox(layer, X + VENN_X1, Y + VENN_Y1, X + VENN_X2, Y + VENN_Y2, outside, 0, 1, REST_EDGE);
    for (int i = 0; i < 2; ++i) sui::drawBox(layer, X + VENN_CX[i] - r, cy - r, X + VENN_CX[i] + r, cy + r, i ? b : a, LV_RADIUS_CIRCLE);
    const int top = static_cast<int>(std::sqrt(static_cast<double>(r * r - half * half)));
    for (int y = -top; y <= top; ++y) {   // where they overlap, line by line; the outlines cover its edge
        const int w = static_cast<int>(std::sqrt(static_cast<double>(r * r - y * y))) - half - 1;
        if (w >= 0) sui::drawHLine(layer, middle - w, middle + w, cy + y, both);
    }
    for (int cx : VENN_CX) drawRing(layer, X + cx, cy, r, ACCENT_DARK);
    drawMath(layer, "A", 12, ACCENT_DARK, X + VENN_X1 + 7, Y + VENN_Y1 + 3);
    drawMath(layer, "B", 12, ACCENT_DARK, X + VENN_X2 - 15, Y + VENN_Y1 + 3);
    if (!_twoOk) return;
    const auto number = [&](double v, int cx, int y, int width) { put(layer, fitted(v, 10, width, 4), 10, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, cx - width / 2, y, cx + width / 2); };
    number(_two.onlyA, X + VENN_CX[0] - half / 2 - 7, cy - 6, 34);
    number(_two.both, middle, cy - 6, 26);
    number(_two.onlyB, X + VENN_CX[1] + half / 2 + 7, cy - 6, 34);
    put(layer, fitted(_two.neither, 10, 40, 4), 10, ACCENT_DARK, LV_TEXT_ALIGN_RIGHT, X + VENN_X2 - 50, Y + VENN_Y2 - 13, X + VENN_X2 - 4);
}

void ProbabilityApp::drawTree(lv_layer_t* layer, int X, int Y) {
    const Events& e = _events[0];
    const int n = e.branches, pitch = n == 3 ? 18 : 27, first = (TREE_TOP + TREE_BOTTOM - (2 * n - 1) * pitch) / 2;
    const bool fields = _focus != Focus::TABS;
    const std::string error = _typing ? "" : treeError();
    int wrong = _tree.field;
    for (int i = 4; i >= 0; --i) if (_treeError[i] != EntryError::NONE) wrong = i;
    put(layer, tr(S_EV_BRANCH), 10, MUTED, LV_TEXT_ALIGN_CENTER, X + TREE_PRIOR - 30, Y + 26, X + TREE_PRIOR + 30);
    put(layer, tr(S_EV_THEN), 10, MUTED, LV_TEXT_ALIGN_CENTER, X + TREE_GIVEN - 30, Y + 26, X + TREE_GIVEN + 30);
    put(layer, tr(S_EV_JOINT), 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + 220, Y + 26, X + ROW_X2);

    const int rootX = 6, rootY = (TREE_TOP + TREE_BOTTOM) / 2, nodeX = 82, leafX = 184;
    // A value on its line, in a box when it is the chosen field.
    const auto value = [&](int cx, int cy, const Entry* entry, int field, double computed) {
        const bool focus = fields && field == _treeRow, typing = focus && _typing;
        const int x1 = X + cx - TREE_BOX / 2, x2 = X + cx + TREE_BOX / 2;
        std::string s = entry ? shown(*entry) : fitted(computed, 12, TREE_BOX - 6, 4);
        if (entry) s = typing ? sui::fitTail(s, face(12), TREE_BOX - 14) : s.empty() ? "?" : sui::fitHead(s, face(12), TREE_BOX - 6);
        const int w = sui::textWidth(s.c_str(), face(12));
        if (focus) sui::drawBox(layer, x1, Y + cy - 9, x2, Y + cy + 8, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, field == wrong && !error.empty() ? WARN_TEXT : ACCENT);
        else sui::drawBox(layer, X + cx - w / 2 - 3, Y + cy - 7, X + cx + w / 2 + 3, Y + cy + 7, 0xFFFFFF, 0);
        const uint32_t ink = !entry ? MUTED : field == wrong && !error.empty() ? WARN_TEXT : focus ? ACCENT_DARK : TEXT;
        put(layer, s, 12, ink, LV_TEXT_ALIGN_CENTER, x1, Y + cy - 7, x2 - (typing ? 8 : 0));
        if (typing) sui::drawBox(layer, x2 - 9, Y + cy + 4, x2 - 4, Y + cy + 5, ACCENT, 0);
    };
    for (int i = 0; i < n; ++i) {
        const int hit = first + 2 * i * pitch, miss = hit + pitch, node = (hit + miss) / 2;
        sui::drawLine(layer, X + rootX, Y + rootY, X + nodeX - 4, Y + node, ACCENT, 2);
        sui::drawLine(layer, X + nodeX + 20, Y + node, X + leafX - 4, Y + hit, ACCENT, 2);
        sui::drawLine(layer, X + nodeX + 20, Y + node, X + leafX - 4, Y + miss, REST_EDGE, 1);
    }
    for (int i = 0; i < n; ++i) {
        const int hit = first + 2 * i * pitch, miss = hit + pitch, node = (hit + miss) / 2;
        const int priorY = rootY + (node - rootY) * (TREE_PRIOR - rootX) / (nodeX - 4 - rootX);
        value(TREE_PRIOR, priorY, i < n - 1 ? &e.prior[i] : nullptr, i < n - 1 ? i : -1, _treeOk ? _tree.prior[i] : NAN);
        drawMath(layer, branchName("A_%d", i).c_str(), 14, TEXT, X + nodeX, Y + node - 8);
        value(TREE_GIVEN, node + (hit - node) * (TREE_GIVEN - nodeX - 20) / (leafX - 24 - nodeX), &e.given[i], GIVEN + i, 0);
        drawMath(layer, "B", 12, TEXT, X + leafX, Y + hit - 7);
        drawMath(layer, "~B", 12, MUTED, X + leafX, Y + miss - 6);
        drawMath(layer, branchName("P(A_%d∩B)", i).c_str(), 12, MUTED, X + leafX + 18, Y + hit - 7);
        if (!_treeOk) continue;
        put(layer, fitted(_tree.with[i], 12, 48), 12, ACCENT_DARK, LV_TEXT_ALIGN_RIGHT, X + 256, Y + hit - 7, X + ROW_X2);
        put(layer, fitted(_tree.without[i], 10, 48), 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + 256, Y + miss - 6, X + ROW_X2);
    }
    sui::drawHLine(layer, X + ROW_X1, X + ROW_X2, Y + ANSWER_Y - 5, sui::GRID);
    const int w = mathWidth("P(B)", 14);
    drawMath(layer, "P(B)", 14, TEXT, X + ROW_X1, Y + ANSWER_Y + 4);
    put(layer, tr(S_EV_TOTAL), 14, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1 + w + 5, Y + ANSWER_Y + 4, X + 110);
    drawEventAnswer(layer, X, Y, _treeOk ? _tree.total : NAN);
    if (!error.empty()) { put(layer, error, 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y, X + ROW_X2); return; }
    std::string sum;
    if (_treeOk) for (int i = 0; i < n; ++i) sum += (i ? " + " : "") + plain(_tree.with[i], 4);
    const int sumWidth = sui::textWidth(sum.c_str(), face(12));
    int left = X + ROW_X1;
    // The chosen field in full: its place in the tree is narrow.
    if (fields) {
        const std::string name = branchName(_treeRow < GIVEN ? "P(A_%d)" : "P(B|A_%d)", _treeRow < GIVEN ? _treeRow : _treeRow - GIVEN);
        const int nameWidth = mathWidth(name.c_str(), 12), room = ROW_X2 - ROW_X1 - sumWidth - 12 - nameWidth - 4;
        const std::string full = "= " + shown(*eventEntry());
        const bool fits = sui::textWidth(full.c_str(), face(12)) <= room;
        if (!fits) sum.clear();   // the value matters more than the sum beside it
        drawMath(layer, name.c_str(), 12, MUTED, left, Y + NOTE_Y);
        left += nameWidth + 4;
        put(layer, sui::fitTail(full, face(12), X + ROW_X2 - left), 12, MUTED, LV_TEXT_ALIGN_LEFT, left, Y + NOTE_Y, X + ROW_X2);
    }
    if (!sum.empty()) put(layer, sum, 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + ROW_X2 - 1 - sumWidth, Y + NOTE_Y, X + ROW_X2 - 1);
}

void ProbabilityApp::drawBayes(lv_layer_t* layer, int X, int Y) {
    const Events& e = _events[0];
    const int n = e.branches, chosen = e.branch % n;
    const bool happened = e.branch < n;
    const std::string pill = format(tr(S_EV_BRANCHES), n);
    const int x2 = X + PILL_X + sui::textWidth(pill.c_str(), face(14)) + 16;
    sui::drawBox(layer, X + PILL_X, Y + PILL_Y, x2, Y + PILL_Y + PILL_H - 1, FOCUS_FILL, 9, 1, ACCENT);
    put(layer, pill, 14, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, X + PILL_X, Y + PILL_Y, x2);
    drawEventAsk(layer, X, Y, branchName(happened ? "P(A_%d|B)" : "P(A_%d|~B)", chosen), true);
    put(layer, tr(S_PROBABILITY), 14, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + ANSWER_Y + 4, X + 110);
    double v;
    const bool good = eventResult(v);
    drawEventAnswer(layer, X, Y, v);
    if (!_treeOk) { put(layer, tr(S_E_DATA), 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + 10, Y + 58, X + ROW_X2); return; }
    put(layer, tr(happened ? S_EV_IF_B : S_EV_IF_NOT_B), 10, MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 54, X + ROW_X2);
    for (int i = 0; i < n; ++i) {   // P(Aᵢ) above, P(Aᵢ | B) below, from 0 to 1
        const int y = Y + BAYES_Y + i * BAYES_PITCH, x = X + BAYES_X;
        const double after = st::posterior(_tree, i, happened);
        const auto length = [](double p) { return static_cast<int>(std::lround(p * BAYES_W)); };
        drawMath(layer, branchName("A_%d", i).c_str(), 14, i == chosen ? ACCENT_DARK : TEXT, X + 10, y - 1);
        sui::drawBox(layer, x, y, x + length(_tree.prior[i]), y + 3, REST_EDGE, 0);
        if (!std::isfinite(after)) continue;
        sui::drawBox(layer, x, y + 5, x + length(after), y + 13, i == chosen ? REGION : FOCUS_FILL, 0, 1, ACCENT);
        put(layer, fitted(after, 12, 56, 4), 12, i == chosen ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_RIGHT, X + 246, y + 1, X + ROW_X2);
    }
    const int ly = Y + 137, second = X + BAYES_X + 24 + sui::textWidth(tr(S_EV_BEFORE), face(10));
    sui::drawBox(layer, X + BAYES_X, ly + 5, X + BAYES_X + 9, ly + 8, REST_EDGE, 0);
    put(layer, tr(S_EV_BEFORE), 10, MUTED, LV_TEXT_ALIGN_LEFT, X + BAYES_X + 14, ly, second);
    sui::drawBox(layer, second + 8, ly + 2, second + 17, ly + 9, REGION, 0, 1, ACCENT);
    put(layer, tr(S_EV_AFTER), 10, MUTED, LV_TEXT_ALIGN_LEFT, second + 22, ly, X + ROW_X2);
    if (!good) { put(layer, tr(S_E_CONDITION), 12, WARN_TEXT, LV_TEXT_ALIGN_RIGHT, X + ROW_X1, Y + NOTE_Y, X + ROW_X2 - 1); return; }
    const double given = happened ? _tree.given[chosen] : 1 - _tree.given[chosen], bottom = happened ? _tree.total : _tree.rest;
    put(layer, plain(_tree.prior[chosen], 6) + " · " + plain(given, 6) + " / " + plain(bottom, 6), 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + 60, Y + NOTE_Y, X + ROW_X2 - 1);
}

void ProbabilityApp::drawCount(lv_layer_t* layer, int X, int Y) {
    const Events& e = _events[0];
    const bool here = _focus != Focus::TABS;
    const std::string error = _typing ? "" : countError();
    for (int i = 0; i < 2; ++i) {
        const bool wrong = !error.empty() && error[0] == (i ? 'k' : 'n');
        drawField(layer, X, Y + COUNT_FIELD_Y + i * ITEM_PITCH, i ? "k" : "n", tr(i ? S_CT_K : S_CT_N), i ? e.k : e.n, here && _countRow == i, wrong);
    }
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + COUNT_RULE, sui::RULE);
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + ANSWER_Y - 4, sui::RULE);
    if (!error.empty()) put(layer, error, 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + 12, Y + COUNT_Y + 2, X + ROW_X2);
    for (int i = 0; i < st::COUNT_KINDS && error.empty(); ++i) {
        const int y = Y + COUNT_Y + i * COUNT_PITCH;
        const bool chosen = i == e.counted;
        if (chosen) sui::drawBox(layer, X + 4, y, X + 309, y + COUNT_PITCH - 1, FOCUS_FILL, 3, here && _countRow == 2 ? 1 : 0, ACCENT);
        const char* const name = tr(static_cast<Str>(S_CT_C + i));
        const int w = sui::textWidth(name, face(12));
        put(layer, name, 12, chosen ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, y, X + 12 + w);
        if (!_countOk) continue;
        const std::string value = countText(_counts[i], 12, 302 - 12 - w - 12);
        drawNumber(layer, value, 12, chosen ? ACCENT_DARK : TEXT, X + 302 - numberWidth(value, 12), y);
    }
    if (!_countOk) { put(layer, "—", 20, sui::FAINT, LV_TEXT_ALIGN_RIGHT, X + 220, Y + ANSWER_Y, X + ROW_X2); return; }
    const std::string value = countText(_counts[e.counted], 20, ROW_X2 - ROW_X1);
    const int left = X + ROW_X2 - numberWidth(value, 20);
    drawNumber(layer, value, 20, ACCENT_DARK, left, Y + ANSWER_Y);
    // The formula with these numbers, when there is room beside the answer.
    const double n = _countValue[0], k = _countValue[1];
    const auto s = [](double v) { return plain(v, 7); };
    const auto kind = static_cast<CountKind>(e.counted);
    const bool few = k > n && (kind == CountKind::COMBINATIONS || kind == CountKind::PERMUTATIONS);
    std::string formula, raised;
    switch (kind) {
        case CountKind::COMBINATIONS: formula = s(n) + "! / (" + s(k) + "! · " + s(n - k) + "!)"; break;
        case CountKind::PERMUTATIONS: formula = s(n) + "! / " + s(n - k) + "!"; break;
        case CountKind::REPEATED_COMBINATIONS: if (n > 0) formula = s(n + k - 1) + "! / (" + s(k) + "! · " + s(n - 1) + "!)"; break;
        case CountKind::REPEATED_PERMUTATIONS: formula = s(n); raised = s(k); break;
        case CountKind::FACTORIAL: formula = s(n) + "!"; break;
    }
    if (few) formula = "k > n";
    const int w = sui::textWidth(formula.c_str(), face(14)), up = sui::textWidth(raised.c_str(), face(10)), x = X + ROW_X1;
    if (x + w + up + 8 <= left) {
        put(layer, formula, 14, TEXT, LV_TEXT_ALIGN_LEFT, x, Y + ANSWER_Y + 4, x + w);
        put(layer, raised, 10, TEXT, LV_TEXT_ALIGN_LEFT, x + w + 1, Y + ANSWER_Y + 1, x + w + up + 2);
    }
    put(layer, tr(few ? S_CT_FEW : static_cast<Str>(S_CT_C_NOTE + e.counted)), 12, few ? WARN_TEXT : MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y, X + ROW_X2);
}

void ProbabilityApp::drawAll(lv_layer_t* layer, int X, int Y) {
    const auto heading = [&](const char* s, int y) {
        const int w = sui::textWidth(s, face(10));
        put(layer, s, 10, ACCENT, LV_TEXT_ALIGN_LEFT, X + 10, y, X + 12 + w);
        sui::drawHLine(layer, X + 16 + w, X + ROW_X2, y + 6, sui::GRID);
    };
    heading(tr(S_M_ALL), Y + 28);
    for (int i = 0; i < st::EVENT_QUESTIONS; ++i) {
        const int column = i % 2, y = Y + ALL_Y + i / 2 * ALL_PITCH, x = X + ALL_X[column], right = X + ALL_X2[column];
        const char* const name = QUESTION_NAMES[i] ? QUESTION_NAMES[i] : tr(S_EV_ONE);
        const int w = QUESTION_NAMES[i] ? mathWidth(name, 14) : sui::textWidth(name, face(12));
        if (QUESTION_NAMES[i]) drawMath(layer, name, 14, TEXT, x, y);
        else put(layer, name, 12, TEXT, LV_TEXT_ALIGN_LEFT, x, y + 1, x + w);
        const double v = st::askEvents(_two, static_cast<EventQuestion>(i)).value;
        put(layer, std::isfinite(v) ? fitted(v, 14, right - x - w - 8, digits()) : "—", 14, ACCENT_DARK, LV_TEXT_ALIGN_RIGHT, x + w + 6, y, right);
    }
    heading(tr(S_EV_INDEPENDENCE), Y + 151);
    const int y = Y + 165, w = mathWidth("P(A)·P(B)", 14);
    drawMath(layer, "P(A)·P(B)", 14, TEXT, X + 10, y);
    put(layer, "= " + fitted(_two.a * _two.b, 14, 74), 14, ACCENT_DARK, LV_TEXT_ALIGN_LEFT, X + 14 + w, y, X + 114 + w);
    put(layer, tr(st::eventsIndependent(_two) ? S_EV_IS_INDEPENDENT : S_EV_NOT_INDEPENDENT), 12, TEXT, LV_TEXT_ALIGN_RIGHT, X + 180, y + 1, X + ROW_X2);
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator checks: assert_probability events <what> …
// ════════════════════════════════════════════════════════════════════════════

bool ProbabilityApp::debugEvents(std::istream& in, std::string& detail) {
    static const char* const errors[] = {"none", "range", "factrange", "condition", "notexclusive", "sum"};
    static const char* const facts[] = {"both", "either", "agivenb", "bgivena", "independent", "exclusive"};
    static const char* const questions[] = {"either", "both", "agivenb", "bgivena", "onlya", "onlyb", "neither", "one", "agivennotb", "bgivennota", "nota", "notb"};
    std::string what, want;
    in >> what;
    const Events& e = _events[0];
    const auto expect = [&](const std::string& actual) { in >> want; detail = actual; return want == actual; };
    if (what == "fact") return expect(facts[e.fact]);
    if (what == "question") return expect(questions[e.question]);
    if (what == "branches") return expect(std::to_string(e.branches));
    if (what == "bayes") return expect(std::to_string(e.branch % e.branches + 1) + (e.branch < e.branches ? "" : "not"));
    if (what == "row") return expect(std::to_string((_view == View::TREE ? _treeRow : _eventRow) + 1));
    if (what == "independent") return expect(st::eventsIndependent(_two) ? "yes" : "no");
    if (what == "exclusive") return expect(st::eventsExclusive(_two) ? "yes" : "no");
    if (what == "countrow") return expect(_countRow == 0 ? "n" : _countRow == 1 ? "k" : std::to_string(e.counted + 1));
    if (what == "counterror") return expect(countError().empty() ? "none" : countError().substr(0, 1));
    if (what == "count") {   // count 1…5: all its digits, or 8 of them and the exponent
        int i = 0;
        in >> i;
        if (i < 1 || i > st::COUNT_KINDS || !_countOk) { detail = "no count"; return false; }
        const st::Count& c = _counts[i - 1];
        return expect(c.exact ? std::to_string(static_cast<unsigned long long>(c.whole)) : format("%.7fE%d", c.mantissa, static_cast<int>(c.exponent)));
    }
    if (what == "error" || what == "treeerror") {   // the field and its problem, or none
        const bool tree = what == "treeerror";
        const EntryError* const typed = tree ? _treeError : _eventError;
        for (int i = 0; i < (tree ? 5 : 3); ++i) if (typed[i] != EntryError::NONE)
            return expect(std::to_string(i + 1) + (typed[i] == EntryError::EMPTY ? "missing" : typed[i] == EntryError::UNFINISHED ? "unfinished" : "undefined"));
        const EventError error = tree ? _tree.error : _two.error;
        return expect(error == EventError::NONE ? "none" : std::to_string((tree ? _tree.field : _two.field) + 1) + errors[static_cast<int>(error)]);
    }
    double v = NAN;
    if (what == "result") eventResult(v);
    else if (what == "known") v = std::strtod(e.fact < st::EVENT_NUMBERS ? e.known[e.fact].text : "nan", nullptr);
    else if (what == "last") v = _tree.prior[e.branches - 1];
    else { detail = "unknown query"; return false; }
    in >> want;
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.15g", v);
    detail = std::isnan(v) ? "undefined" : buf;
    if (std::isnan(v)) return want == detail;
    const double w = std::strtod(want.c_str(), nullptr);
    return std::fabs(v - w) <= 1e-10 * std::max(std::fabs(w), 1e-12);
}
