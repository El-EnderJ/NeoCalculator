// SPDX-License-Identifier: GPL-3.0-or-later
// SequencesTable.cpp — the table, one value with all its digits, the sum from
// a to b, sending a column to a shared list and storing a value. See
// SequencesApp.h.

#include "SequencesApp.h"
#include "SequencesUi.h"
#include "../data/ListStore.h"
#include "../data/ListStoreFile.h"
#include "../input/generated/ProductionKeypadMap.generated.h"
#include "../math/CalculationEngine.h"
#include "../math/VariableManager.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

using namespace vpam;
using namespace numos::seqapp;
namespace sq = numos::seq;
namespace probui = numos::probui;
using numos::data::ListStore;
using probui::put;
using sui::MUTED;
using sui::TEXT;
using sui::WARN_TEXT;

namespace {

constexpr int HEAD_Y = 25, ROWS_Y = 44, ROW_H = 17, DETAIL_Y = 164;
constexpr char BAR = '\x04';                              // a line of _full: the bar of a fraction

NodeRow* rowOf(const NodePtr& n) { return static_cast<NodeRow*>(n.get()); }

std::string listName(int list) { return ListStore::instance().name(list); }

int filled(int list) {
    const ListStore& s = ListStore::instance();
    int count = 0;
    for (int r = 0; r < s.rows(list); ++r) count += s.has(list, r);
    return count;
}

}  // namespace

// ════════════════════════════════════════════════════════════════════════════
// Columns and values
// ════════════════════════════════════════════════════════════════════════════

std::vector<SequencesApp::Column> SequencesApp::columns() const {
    std::vector<Column> out{{-1, Quantity::N}};
    for (int8_t i = 0; i < SEQS; ++i) {
        if (!shown(i)) continue;
        out.push_back({i, Quantity::TERM});
        for (int bit = 0; bit < 4; ++bit)
            if (_set.columns >> bit & 1) out.push_back({i, static_cast<Quantity>(static_cast<int>(Quantity::SUM) + bit)});
    }
    return out;
}

SequencesApp::Column SequencesApp::column() const {
    const std::vector<Column> all = columns();
    return all[static_cast<size_t>(std::max(0, std::min(_col, static_cast<int>(all.size()) - 1)))];
}

int32_t SequencesApp::lowest() const {
    int32_t low = sq::INDEX_MAX;
    for (int i = 0; i < SEQS; ++i) if (shown(i)) low = std::min(low, _engine->first(i));
    return low == sq::INDEX_MAX ? 0 : low;
}

bool SequencesApp::quantity(const Column& c, int32_t n, Value& out) {
    if (c.what == Quantity::N) { out = Value::exact(sq::Rational(n)); return true; }
    if (n < _engine->first(c.seq)) { out = Value::undefined(sq::Why::BeforeFirst); out.seq = c.seq; out.index = n; return true; }
    if (c.what == Quantity::TERM) return _engine->term(c.seq, n, out);
    if (c.what == Quantity::SUM) return _engine->sum(c.seq, n, out);
    const int terms = c.what == Quantity::DIFF2 ? 3 : 2;
    Value t[3];
    bool known = true;
    for (int k = terms - 1; k >= 0; --k) known &= _engine->term(c.seq, n + k, t[k]);
    if (!known) return false;
    for (int k = 0; k < terms; ++k) if (!t[k].defined()) { out = Value::depends(c.seq, n + k); return true; }
    if (c.what == Quantity::DIFF) out = sq::sub(t[1], t[0]);
    else if (c.what == Quantity::RATIO) out = sq::div(t[1], t[0]);
    else out = sq::sub(sq::sub(t[2], t[1]), sq::sub(t[1], t[0]));
    out.settle();
    return true;
}

std::string SequencesApp::columnTitle(const Column& c) {
    switch (c.what) {
        case Quantity::N: return "n";
        case Quantity::TERM: return named(c.seq, 0);
        case Quantity::SUM: return sumName(c.seq) + "(n)";
        case Quantity::DIFF: return "Δ" + named(c.seq, 0);
        case Quantity::DIFF2: return "Δ" SUP2 + named(c.seq, 0);
        case Quantity::RATIO: return named(c.seq, 1) + " / " + named(c.seq, 0);
    }
    return "";
}

std::string SequencesApp::quantityName(const Column& c, int32_t n) {
    switch (c.what) {
        case Quantity::N: return "n";
        case Quantity::TERM: return at(c.seq, n);
        case Quantity::SUM: return sumName(c.seq) + "(" + std::to_string(n) + ")";
        case Quantity::DIFF: return at(c.seq, n + 1) + " " MINUS " " + at(c.seq, n);
        case Quantity::DIFF2: return "Δ" SUP2 + at(c.seq, n);
        case Quantity::RATIO: return at(c.seq, n + 1) + " / " + at(c.seq, n);
    }
    return "";
}

std::string SequencesApp::reasonText(const Value& v) const {
    using W = sq::Why;
    const std::string name = v.seq >= 0 && v.seq < SEQS ? at(v.seq, v.index) : "n";
    switch (v.why) {
        case W::DivZero: return tr(S_W_ZERO);
        case W::NotReal: return tr(S_W_REAL);
        case W::Domain: return tr(S_W_DOMAIN);
        case W::NotInteger: return tr(S_W_INTEGER);
        case W::IndexNotInteger: return tr(S_W_INDEX);
        case W::BeforeFirst: return format(tr(S_W_BEFORE), name.c_str());
        case W::Depends: return format(tr(S_W_DEPENDS), name.c_str());
        case W::NoCase: return tr(S_W_NOCASE);
        case W::Circular: return tr(S_W_CIRCULAR);
        case W::TooFar: return tr(S_W_FAR);
        case W::TooMuchWork: return tr(S_W_WORK);
        case W::TooLarge: return tr(S_W_LARGE);
        case W::Parity: return tr(S_W_PARITY);
        default: return tr(S_W_ENGINE);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Table
// ════════════════════════════════════════════════════════════════════════════

int32_t SequencesApp::rowIndex(int row) const {
    const int64_t n = _n + static_cast<int64_t>(row - _top) * _set.step;
    return n > sq::INDEX_MAX || n < 0 ? -1 : static_cast<int32_t>(n);
}

int SequencesApp::indexWidth() const { return _n + static_cast<int64_t>(ROWS) * _set.step >= 1000000 ? 78 : 48; }

SequencesApp::Cell SequencesApp::cell(const Column& c, int32_t n, int px, int width) {
    Value v;
    if (!quantity(c, n, v)) return {"…", sui::FAINT, false};
    if (v.defined()) return {numberText(v, px, width, _set.exact), TEXT, false};
    if (v.why == sq::Why::BeforeFirst && v.seq == c.seq && v.index == n) return {"—", sui::FAINT, false};
    return {tr(v.why == sq::Why::TooLarge ? S_LARGE : S_UNDEFINED), MUTED, true};
}

void SequencesApp::refreshTable() {
    _cells.assign(static_cast<size_t>(ROWS * (COLUMNS + 1)), Cell{});
    _detail[0].clear();
    _detail[1].clear();
    if (!shownCount()) return;
    const std::vector<Column> all = columns();
    const int count = static_cast<int>(all.size());
    _col = std::max(1, std::min(_col, count - 1));
    _firstCol = std::max(1, std::min(_firstCol, std::max(1, count - COLUMNS)));
    if (_col < _firstCol) _firstCol = _col;
    if (_col >= _firstCol + COLUMNS) _firstCol = _col - COLUMNS + 1;
    const int32_t low = lowest();
    _n = std::max(_n, low);
    _top = static_cast<int>(std::max<int64_t>(0, std::min<int64_t>(_top, std::min<int64_t>(ROWS - 1, (static_cast<int64_t>(_n) - low) / _set.step))));
    const int width = valueWidth() - 10;
    // The row of the cursor first: its value and its reason come before the rest.
    for (int k = 0; k < ROWS; ++k) {
        const int r = (_top + k) % ROWS;
        const int32_t n = rowIndex(r);
        if (n < 0) continue;
        _cells[static_cast<size_t>(r * (COLUMNS + 1))] = {std::to_string(n), TEXT, false};
        for (int c = 0; c < COLUMNS && _firstCol + c < count; ++c)
            _cells[static_cast<size_t>(r * (COLUMNS + 1) + c + 1)] = cell(all[static_cast<size_t>(_firstCol + c)], n, 12, width);
    }
    const Column c = all[static_cast<size_t>(_col)];
    Value v;
    const std::string name = quantityName(c, _n) + "  =  ";
    const int room = 306 - richWidth(name, 14);
    if (!quantity(c, _n, v)) { _detail[0] = name + tr(S_WORKING); return; }
    if (!v.defined()) { _detail[0] = name + tr(S_UNDEFINED); _detail[1] = reasonText(v); _detailMuted = false; return; }
    std::string value = numberText(v, 14, room, true);
    if (v.isExact() && !v.r.isInteger() && value.compare(0, 3, "≈") != 0) {
        const std::string both = value + "  ≈  " + decimal(v.number(), probui::digits());
        if (richWidth(both, 14) <= room) value = both;
    }
    // "= ≈1.44" says it twice.
    _detail[0] = value.compare(0, 3, "≈") ? name + value : name.substr(0, name.size() - 5) + "  ≈  " + value.substr(3);
    _detailMuted = true;
    int32_t from;
    if (_engine->approximateFrom(c.seq, from) && (c.what != Quantity::TERM || _n >= from)) {
        _detail[1] = format(tr(S_DECIMAL_FROM), static_cast<int>(from));
        _detailMuted = false;
    } else if (v.isExact() && v.r.isInteger() && v.r.bits() > 40) _detail[1] = format(tr(S_DIGITS), static_cast<int>(v.r.numText().size() - (v.r.sign() < 0)));
}

void SequencesApp::drawTable(lv_layer_t* layer, int top) {
    if (!shownCount()) {
        put(layer, tr(S_NOTHING), 14, TEXT, LV_TEXT_ALIGN_CENTER, 6, top + 82, 313);
        put(layer, tr(S_NOTHING2), 12, MUTED, LV_TEXT_ALIGN_CENTER, 6, top + 104, 313);
        return;
    }
    if (_cells.size() != static_cast<size_t>(ROWS * (COLUMNS + 1))) return;
    const std::vector<Column> all = columns();
    const int count = static_cast<int>(all.size()), nw = indexWidth(), vw = valueWidth();
    auto left = [&](int c) { return c == 0 ? 0 : nw + (c - 1) * vw; };
    const int used = 1 + std::min(COLUMNS, count - _firstCol), right = nw + COLUMNS * vw;
    for (int r = 1; r < ROWS; r += 2) sui::drawBox(layer, 0, top + ROWS_Y + r * ROW_H, right - 1, top + ROWS_Y + (r + 1) * ROW_H - 1, sui::ZEBRA, 0);
    for (int c = 1; c < used; ++c) {
        const Column col = all[static_cast<size_t>(_firstCol + c - 1)];
        const bool focus = _firstCol + c - 1 == _col && !_tabs;
        if (focus) sui::drawBox(layer, left(c) + 1, top + HEAD_Y, left(c) + vw - 1, top + ROWS_Y - 2, FOCUS_FILL, 0);
        rich(layer, columnTitle(col), 14, INK[col.seq], LV_TEXT_ALIGN_CENTER, left(c) + 1, top + HEAD_Y + 1, left(c) + vw - 1);
    }
    put(layer, "n", 12, TEXT, LV_TEXT_ALIGN_CENTER, 1, top + HEAD_Y + 2, nw - 1);
    for (int c = 1; c <= COLUMNS + 1; ++c) sui::drawVLine(layer, left(c), top + HEAD_Y, top + DETAIL_Y - 3, sui::RULE);
    sui::drawHLine(layer, 0, right, top + ROWS_Y - 1, sui::RULE);
    sui::drawHLine(layer, 0, 319, top + DETAIL_Y - 2, sui::RULE);
    if (!_tabs) sui::drawBox(layer, 1, top + ROWS_Y + _top * ROW_H, right - 1, top + ROWS_Y + (_top + 1) * ROW_H - 1, FOCUS_FILL, 3, 1, ACCENT);
    for (int r = 0; r < ROWS; ++r)
        for (int c = 0; c < used; ++c) {
            const Cell& k = _cells[static_cast<size_t>(r * (COLUMNS + 1) + c)];
            const bool focus = r == _top && _firstCol + c - 1 == _col && c > 0 && !_tabs;
            const int y = top + ROWS_Y + r * ROW_H;
            if (focus) sui::drawBox(layer, left(c) + 1, y, left(c) + vw - 1, y + ROW_H - 1, TYPING_FILL, 3, 2, ACCENT);
            rich(layer, k.text, k.small ? 10 : 12, k.color == TEXT && r == _top ? ACCENT_DARK : k.color, c ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_CENTER, left(c) + 3, y + (k.small ? 2 : 1), left(c + 1) - 5);
        }
    // There are more columns at that side.
    const int hy = top + HEAD_Y + 9;
    if (_firstCol > 1) sui::drawTriangle(layer, nw + 3, hy, nw + 8, hy - 4, nw + 8, hy + 4, ACCENT);
    if (_firstCol + COLUMNS < count) sui::drawTriangle(layer, 318, hy, 314, hy - 4, 314, hy + 4, ACCENT);
    if (_typing) {
        put(layer, format(tr(_typingStep ? S_STEP_IS : S_GOTO), (_typed + "_").c_str()), 14, ACCENT_DARK, LV_TEXT_ALIGN_LEFT, 6, top + DETAIL_Y + 5, 313);
        return;
    }
    rich(layer, _detail[0], 14, TEXT, LV_TEXT_ALIGN_LEFT, 6, top + DETAIL_Y, 316);
    rich(layer, _detail[1], 12, _detailMuted ? MUTED : WARN_TEXT, LV_TEXT_ALIGN_LEFT, 6, top + DETAIL_Y + 17, 316);
}

void SequencesApp::moveRow(int by) {
    const int32_t low = lowest();
    const int64_t to = _n + static_cast<int64_t>(by) * _set.step;
    if (to > sq::INDEX_MAX) return;
    if (to < low) {
        if (_n == low) return;
        _n = low;
        _top = 0;
    } else {
        _n = static_cast<int32_t>(to);
        _top = std::max(0, std::min(ROWS - 1, _top + by));
    }
}

void SequencesApp::goTo(int32_t n) {
    _n = std::max(n, lowest());
    _top = 0;
}

// A whole number typed over the old one. True when the key was for it.
bool SequencesApp::typeNumber(const KeyEvent& ev, int32_t& target, int32_t lo, int32_t hi) {
    int digit;
    if (digitKey(ev, digit)) {
        if (!_typing) { _typing = true; _typed.clear(); }
        if (_typed == "0") _typed.clear();
        if (_typed.size() < 10 && std::atoll((_typed + static_cast<char>('0' + digit)).c_str()) <= hi) _typed += static_cast<char>('0' + digit);
    } else if (ev.code == KeyCode::DEL) {
        if (!_typing) { _typing = true; _typed = std::to_string(target); }
        if (!_typed.empty()) _typed.pop_back();
    } else if (ev.code == KeyCode::AC) {
        _typing = true;
        _typed.clear();
    } else return false;
    target = std::max(lo, static_cast<int32_t>(std::atoll(_typed.empty() ? "0" : _typed.c_str())));
    return true;
}

void SequencesApp::keyTable(const KeyEvent& ev) {
    if (!shownCount()) { if (ev.code == KeyCode::UP) { _tabs = true; refresh(); } return; }
    if (_typing) {
        int32_t value = 0;
        if (typeNumber(ev, value, 0, _typingStep ? sq::FIRST_MAX : sq::INDEX_MAX)) { refresh(); return; }
        if (sui::isExe(ev)) {
            value = static_cast<int32_t>(std::atoll(_typed.c_str()));
            if (!_typed.empty() && _typingStep && value > 0) _set.step = value;
            if (!_typed.empty() && !_typingStep) goTo(value);
            _typing = _typingStep = false;
            markChanged();
            refresh();
        }
        return;
    }
    const bool full = _view == View::FULL;
    const auto id = static_cast<numos::input::SemanticId>(ev.semanticId);
    const int page = id == numos::input::SemanticId::cursor_page_up || id == numos::input::SemanticId::cursor_page_down ? ROWS : 1;
    int digit;
    switch (ev.code) {
        case KeyCode::UP:
            if (_n == lowest() && !full) { if (ev.action == KeyAction::PRESS) _tabs = true; break; }
            moveRow(-page);
            break;
        case KeyCode::DOWN: moveRow(page); break;
        case KeyCode::LEFT: if (_col > 1) --_col; break;
        case KeyCode::RIGHT: if (_col + 1 < static_cast<int>(columns().size())) ++_col; break;
        case KeyCode::ENTER: case KeyCode::EXE: if (full) return; show(View::FULL); return;
        case KeyCode::FORMAT: case KeyCode::FREE_EQ: _set.exact = !_set.exact; markChanged(); break;
        default:
            if (full || !digitKey(ev, digit)) return;
            _typing = true;
            _typingStep = false;
            _typed = std::to_string(digit);
            break;
    }
    if (column().seq >= 0) _seq = column().seq;           // the graph opens on it
    markChanged();
    refresh();
}

// ── One value, all of it ────────────────────────────────────────────────────

void SequencesApp::refreshFull() {
    const Column c = column();
    _full.clear();
    _fullTitle = quantityName(c, _n);
    _detail[0].clear();
    _detail[1].clear();
    Value v;
    if (!quantity(c, _n, v)) { _detail[0] = tr(S_WORKING); return; }
    if (!v.defined()) { _detail[0] = tr(S_UNDEFINED); _detail[1] = reasonText(v); return; }
    _detail[1] = decimal(v.number(), 12);
    int32_t from;
    if (!v.isExact()) {
        _full.push_back("≈ " + _detail[1]);
        _detail[1] = v.why == sq::Why::SizeLimit && _engine->approximateFrom(c.seq, from) ? format(tr(S_DECIMAL_FROM), static_cast<int>(from)) : "";
        _fullPx = 20;
        return;
    }
    const std::string parts[2] = {sui::withMinus(v.r.numText().c_str()), v.r.isInteger() ? "" : v.r.denText()};
    for (int px : {20, 14, 12, 10}) {
        _full.clear();
        _fullPx = px;
        const int h = lv_font_get_line_height(probui::face(px)) + (px > 10 ? 2 : 0);
        for (const std::string& digits : parts) {
            if (digits.empty()) continue;
            if (!_full.empty()) _full.push_back(std::string(1, BAR));
            const size_t per = static_cast<size_t>(300 / sui::textWidth("0", probui::face(px)));
            for (size_t i = 0; i < digits.size();) {       // the minus sign takes three bytes
                const size_t take = per + (i == 0 && digits.size() > 2 && static_cast<uint8_t>(digits[0]) > 127 ? 2 : 0);
                _full.push_back(digits.substr(i, take));
                i += take;
            }
        }
        if (static_cast<int>(_full.size()) * h <= 138) break;
    }
    const int count = static_cast<int>(v.r.numText().size()) - (v.r.sign() < 0);
    if (count > 6) _detail[0] = format(tr(S_DIGITS), count) + (parts[1].empty() ? "" : " / " + format(tr(S_DIGITS), static_cast<int>(parts[1].size())));
    if (v.r.isInteger() && count <= 12) _detail[1].clear();
}

void SequencesApp::drawFull(lv_layer_t* layer, int top) {
    const int seq = std::max<int>(0, column().seq);
    rich(layer, _fullTitle + "  =", 14, INK[seq], LV_TEXT_ALIGN_LEFT, 8, top + 27, 190);
    put(layer, _detail[0], 12, MUTED, LV_TEXT_ALIGN_RIGHT, 192, top + 28, 312);
    if (_full.empty()) { rich(layer, _detail[1], 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, 8, top + 60, 312); return; }
    const int h = lv_font_get_line_height(probui::face(_fullPx)) + (_fullPx > 10 ? 2 : 0);
    int bars = 0;
    for (const std::string& s : _full) bars += s[0] == BAR;
    int y = top + 46 + std::max(0, (128 - h * (static_cast<int>(_full.size()) - bars) - 5 * bars) / 2);
    const bool alone = static_cast<int>(_full.size()) == 1 || (bars && _full.size() == 3);
    for (const std::string& s : _full) {
        if (s[0] == BAR) {
            const int w = alone ? std::max(richWidth(_full[0], _fullPx), richWidth(_full[2], _fullPx)) + 8 : 304;
            sui::drawBox(layer, 160 - w / 2, y + 1, 160 + w / 2, y + 2, TEXT, 0);
            y += 5;
            continue;
        }
        rich(layer, s, _fullPx, TEXT, alone ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 9, y, 312);
        y += h;
    }
    if (!_detail[1].empty()) rich(layer, (_full[0].compare(0, 3, "≈") ? "≈ " : "") + _detail[1], 12, MUTED, LV_TEXT_ALIGN_RIGHT, 8, top + 179, 312);
}

// ════════════════════════════════════════════════════════════════════════════
// Sum from a to b
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::refreshSum() {
    _canvas[0].setExpression(nullptr, nullptr);
    auto small = [&](int32_t v) { return makeNumber(std::to_string(v)); };
    auto lower = makeRow(), upper = makeRow(), body = makeRow();
    rowOf(lower)->appendChild(makeVariable('n'));
    rowOf(lower)->appendChild(makeRelation(OpKind::Eq));
    rowOf(lower)->appendChild(small(_sumA));
    rowOf(upper)->appendChild(small(_sumB));
    rowOf(body)->appendChild(term(static_cast<char>('u' + _seq), 0));
    _sumNode = makeRow();
    rowOf(_sumNode)->appendChild(makeSummation(std::move(lower), std::move(upper), std::move(body)));
    rowOf(_sumNode)->appendChild(makeRelation(OpKind::Eq));
    place(0, rowOf(_sumNode), 4, 92, 118, 62, false);
    _detail[0].clear();
    _detail[1].clear();
    _detailMuted = true;
    Value v;
    if (_sumB < _sumA) { _detail[1] = tr(S_SUM_ORDER); _detailMuted = false; return; }
    if (!_engine->sum(_seq, _sumA, _sumB, v)) { _detail[0] = tr(S_WORKING); return; }
    if (!v.defined()) { _detail[0] = tr(S_UNDEFINED); _detail[1] = reasonText(v); _detailMuted = false; return; }
    _detail[0] = numberText(v, 14, 188, true);
    if (v.isExact() && !v.r.isInteger()) _detail[1] = "≈ " + decimal(v.number(), 12);
}

void SequencesApp::drawSum(lv_layer_t* layer, int top) {
    const Str labels[3] = {S_SUM_OF, S_SUM_FROM, S_SUM_TO};
    for (int i = 0; i < 3; ++i) {
        const int y = top + 28 + i * 21;
        const bool focus = i == _line;
        if (focus) sui::drawBox(layer, 4, y, 315, y + 19, FOCUS_FILL, 4, 2, ACCENT);
        put(layer, tr(labels[i]), 12, focus ? ACCENT_DARK : MUTED, LV_TEXT_ALIGN_LEFT, 12, y + 3, 130);
        const std::string value = i == 0 ? named(_seq, 0) : "n = " + (focus && _typing ? _typed + "_" : std::to_string(i == 1 ? _sumA : _sumB));
        rich(layer, value, 14, i == 0 ? INK[_seq] : TEXT, LV_TEXT_ALIGN_CENTER, 140, y + 2, 306);
        if (i == 0 && shownCount() > 1) {
            sui::drawTriangle(layer, 146, y + 10, 151, y + 6, 151, y + 14, focus ? ACCENT : sui::FAINT);
            sui::drawTriangle(layer, 302, y + 10, 297, y + 6, 297, y + 14, focus ? ACCENT : sui::FAINT);
        }
    }
    rich(layer, _detail[0], 14, ACCENT_DARK, LV_TEXT_ALIGN_LEFT, 122, top + 115, 314);
    rich(layer, _detail[1], 12, _detailMuted ? MUTED : WARN_TEXT, LV_TEXT_ALIGN_LEFT, 12, top + 166, 314);
}

void SequencesApp::keySum(const KeyEvent& ev) {
    if (_line > 0 && typeNumber(ev, _line == 1 ? _sumA : _sumB, 0, sq::INDEX_MAX)) { refresh(); return; }
    switch (ev.code) {
        case KeyCode::UP: _typing = false; if (_line > 0) --_line; break;
        case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE: _typing = false; if (_line < 2) ++_line; break;
        case KeyCode::LEFT: case KeyCode::RIGHT:
            if (_line) return;
            do _seq = (_seq + (ev.code == KeyCode::RIGHT ? 1 : SEQS - 1)) % SEQS; while (!shown(_seq));
            break;
        default: return;
    }
    refresh();
}

// ════════════════════════════════════════════════════════════════════════════
// Send a column to a list
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::drawSend(lv_layer_t* layer, int top) {
    numos::data::loadListStoreOnce();
    put(layer, tr(S_SEND_TITLE), 12, MUTED, LV_TEXT_ALIGN_LEFT, 12, top + 27, 300);
    const Str labels[4] = {S_COLUMN, S_ROW_FROM, S_ROW_COUNT, S_TO_LIST};
    const int held = filled(_sendList);
    for (int i = 0; i < 4; ++i) {
        const int y = top + 45 + i * 24;
        const bool focus = i == _line;
        if (focus) sui::drawBox(layer, 4, y, 315, y + 21, FOCUS_FILL, 4, 2, ACCENT);
        put(layer, tr(labels[i]), 12, focus ? ACCENT_DARK : MUTED, LV_TEXT_ALIGN_LEFT, 12, y + 4, 118);
        std::string value;
        if (i == 0) value = columnTitle(_sendColumn);
        else if (i == 3) value = listName(_sendList) + "   " + (held ? format(tr(S_LIST_HAS), held) : tr(S_EMPTY_LIST));
        else value = focus && _typing ? _typed + "_" : std::to_string(i == 1 ? _sendFrom : _sendRows);
        rich(layer, value, 14, i == 0 && _sendColumn.seq >= 0 ? INK[_sendColumn.seq] : TEXT, LV_TEXT_ALIGN_CENTER, 135, y + 3, 292);
        if (i == 0 || i == 3) {
            sui::drawTriangle(layer, 126, y + 11, 131, y + 7, 131, y + 15, focus ? ACCENT : sui::FAINT);
            sui::drawTriangle(layer, 306, y + 11, 301, y + 7, 301, y + 15, focus ? ACCENT : sui::FAINT);
        }
    }
    // Which rows go: n = 0, 2, 4, … 38
    const int64_t last = _sendFrom + static_cast<int64_t>(_sendRows - 1) * _set.step;
    std::string rows = "n = " + std::to_string(_sendFrom);
    if (_sendRows > 1) rows += ", " + std::to_string(_sendFrom + static_cast<int64_t>(_set.step));
    if (_sendRows > 2) rows += (_sendRows > 3 ? " … " : ", ") + std::to_string(last);
    put(layer, rows, 12, MUTED, LV_TEXT_ALIGN_LEFT, 12, top + 146, 312);
    std::string note;
    if (_sending) note = tr(S_WORKING);
    else if (_confirm) note = format(tr(S_LIST_FULL), listName(_sendList).c_str(), held);
    put(layer, note, 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, 12, top + 168, 312);
}

void SequencesApp::keySend(const KeyEvent& ev) {
    if (_sending) return;
    if (!sui::isExe(ev)) _confirm = false;
    if ((_line == 1 || _line == 2) && typeNumber(ev, _line == 1 ? _sendFrom : _sendRows, _line == 1 ? 0 : 1, _line == 1 ? sq::INDEX_MAX : ListStore::kMaxRows)) { refresh(); return; }
    switch (ev.code) {
        case KeyCode::UP: _typing = false; if (_line > 0) --_line; break;
        case KeyCode::DOWN: _typing = false; if (_line < 3) ++_line; break;
        case KeyCode::LEFT: case KeyCode::RIGHT: {
            const int by = ev.code == KeyCode::RIGHT ? 1 : -1;
            if (_line == 3) _sendList = (_sendList + by + ListStore::kMaxLists) % ListStore::kMaxLists;
            else if (_line == 0) {
                const std::vector<Column> all = columns();
                int at = 0;
                for (int i = 0; i < static_cast<int>(all.size()); ++i) if (all[static_cast<size_t>(i)].seq == _sendColumn.seq && all[static_cast<size_t>(i)].what == _sendColumn.what) at = i;
                _sendColumn = all[static_cast<size_t>((at + by + static_cast<int>(all.size())) % static_cast<int>(all.size()))];
            } else return;
            break;
        }
        case KeyCode::ENTER: case KeyCode::EXE:
            _typing = false;
            if (filled(_sendList) && !_confirm) { _confirm = true; break; }
            _confirm = false;
            _sending = true;
            break;                                         // refresh() sends when every value is known
        default: return;
    }
    refresh();
}

void SequencesApp::send() {
    std::vector<double, cas::PSRAMAllocator<double>> values(static_cast<size_t>(_sendRows), std::numeric_limits<double>::quiet_NaN());
    bool known = true;
    int gaps = 0;
    for (int i = 0; i < _sendRows; ++i) {
        const int64_t n = _sendFrom + static_cast<int64_t>(i) * _set.step;
        Value v = Value::undefined(sq::Why::TooFar);
        if (n <= sq::INDEX_MAX - 2 && !quantity(_sendColumn, static_cast<int32_t>(n), v)) { known = false; continue; }
        if (v.defined()) values[static_cast<size_t>(i)] = v.number();
        else ++gaps;
    }
    if (!known) return;
    _sending = false;
    ListStore& lists = ListStore::instance();
    numos::data::loadListStoreOnce();
    lists.clearList(_sendList);
    lists.setKind(_sendList, numos::data::ListKind::Numeric);
    if (!lists.setValues(_sendList, values.data(), _sendRows)) return;
    numos::data::saveListStoreIfChanged();
    const std::string title = columnTitle(_sendColumn), name = listName(_sendList);
    _notice = gaps ? format(tr(S_SEND_GAPS), _sendRows, title.c_str(), name.c_str(), gaps) : format(tr(S_SENT), _sendRows, title.c_str(), name.c_str());
    _view = View::TABLE;
    refresh();
}

// ════════════════════════════════════════════════════════════════════════════
// Store a value in Ans or A…F
// ════════════════════════════════════════════════════════════════════════════

bool SequencesApp::storable(Value& v, std::string& name) {
    if (_view == View::DEFINE || _view == View::EDIT || _view == View::SEND || !shownCount()) return false;
    if (_view == View::SUM) {
        name = sumName(_seq);
        return _sumB >= _sumA && _engine->sum(_seq, _sumA, _sumB, v);
    }
    const Column c = _view == View::GRAPH ? Column{static_cast<int8_t>(_seq), Quantity::TERM} : column();
    if (c.what == Quantity::TERM && !shown(c.seq)) return false;
    name = quantityName(c, _n);
    return quantity(c, _n, v);
}

void SequencesApp::store(int place) {
    Value v;
    std::string name;
    if (!storable(v, name) || !v.defined()) { closePanel(); return; }
    ExactVal value;
    int64_t n = 0, d = 1;
    const double x = v.number();
    if (v.isExact() && v.r.small()) { n = v.r.num64(); d = v.r.den64(); }
    if (v.isExact() && v.r.small() && std::llabs(n) < 1000000000000000LL && d < 1000000000000000LL) {
        value = ExactVal::fromInt(n);
        value.den = d;
    } else {
        // A double, not a fraction. The fraction beside it is what the variable
        // file can hold after a restart.
        double den = 1;
        while (den < 1e18 && std::fabs(x) * den < 1e14) den *= 10;
        if (std::fabs(x) * den < 9e18) { value.num = std::llround(x * den); value.den = static_cast<int64_t>(den); }
        value.approximate = true;
        value.approxVal = x;
    }
    auto& variables = VariableManager::instance();
    auto& engine = numos::CalculationEngine::instance();
    const std::string target = place ? std::string(1, static_cast<char>('A' + place - 1)) : "Ans";
    if (place == 0) {
        variables.updateAns(value);
        engine.noteAnsRotated("");
    } else {
        variables.setVariable(target[0], value);
        engine.noteVariableStored(target[0]);
    }
    variables.saveToFlash();
    _notice = format(tr(S_STORED), (name + " = " + numberText(v, 10, 150, _set.exact)).c_str(), target.c_str());
    if (place) { _engine->refresh(); _windowReady = false; }   // a rule may use that letter
    closePanel();
}

void SequencesApp::keyStore(const KeyEvent& ev) {
    constexpr int PLACES = 7;
    const int letter = static_cast<int>(ev.semanticId) - static_cast<int>(numos::input::SemanticId::alpha_A);
    if (letter >= 0 && letter < PLACES - 1) {              // ALPHA + the letter goes to its row
        _row = letter + 1;
        _confirm = false;
    } else if (sui::isExe(ev)) {
        const ExactVal held = _row ? VariableManager::instance().getVariable(static_cast<char>('A' + _row - 1)) : ExactVal();
        if (_row && !_confirm && (!held.ok || held.toDouble() != 0)) _confirm = true;
        else { store(_row); return; }
    } else {
        _confirm = false;
        if (ev.code == KeyCode::UP) _row = (_row + PLACES - 1) % PLACES;
        else if (ev.code == KeyCode::DOWN) _row = (_row + 1) % PLACES;
    }
    refresh();
}
