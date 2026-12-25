// SPDX-License-Identifier: GPL-3.0-or-later
// SequencesDraw.cpp — text with subscripts, tabs, cards, editor and menus. See
// SequencesApp.h. Nothing here computes: refresh() prepared everything.

#include "SequencesApp.h"
#include "SequencesUi.h"
#include "../fonts/StixMathFont.h"
#include "../math/VariableManager.h"

#include <algorithm>
#include <cmath>

using namespace vpam;
using namespace numos::seqapp;
namespace sq = numos::seq;
namespace probui = numos::probui;
using probui::put;
using sui::MUTED;
using sui::TEXT;
using sui::WARN_TEXT;

namespace numos::seqapp {

namespace {

struct Piece { std::string text; char mode; };     // 0, LOW or HIGH

std::vector<Piece> pieces(const std::string& s) {
    std::vector<Piece> out;
    std::string plain;
    auto flush = [&] { if (!plain.empty()) out.push_back({plain, 0}); plain.clear(); };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == LOW || s[i] == HIGH) {
            flush();
            const size_t to = s.find(END, i);
            out.push_back({s.substr(i + 1, to - i - 1), s[i]});
            if (to == std::string::npos) break;
            i = to;
        } else plain += s[i];
    }
    flush();
    return out;
}

const lv_font_t* fontOf(const Piece& p, int px) {
    if (p.mode == LOW) return px >= 14 ? &stix_math_12 : &stix_math_8;
    if (p.mode == HIGH) return px <= 10 ? &stix_math_8 : probui::face(px >= 20 ? 14 : 10);
    return probui::face(px);
}

std::string low(const std::string& s) { return LOW + s + END; }

}  // namespace

std::string letter(int seq) { return std::string("\xF0\x9D\x91") + static_cast<char>(0xA2 + seq); }

std::string named(int seq, int shift) {
    return letter(seq) + low("\xF0\x9D\x91\x9B" + (shift ? (shift < 0 ? MINUS : "+") + std::to_string(std::abs(shift)) : std::string()));
}

std::string at(int seq, int32_t n) { return letter(seq) + low(sui::withMinus(std::to_string(n).c_str())); }
std::string sumName(int seq) { return "\xF0\x9D\x91\x86" + low(letter(seq)); }

int richWidth(const std::string& s, int px) {
    int w = 0;
    for (const Piece& p : pieces(s)) w += sui::textWidth(p.text.c_str(), fontOf(p, px)) + (p.mode ? 1 : 0);
    return w;
}

void rich(lv_layer_t* layer, const std::string& s, int px, uint32_t color, lv_text_align_t align, int x1, int y, int x2) {
    const std::vector<Piece> all = pieces(s);
    if (all.size() == 1 && !all[0].mode) { put(layer, s, px, color, align, x1, y, x2); return; }
    const int w = richWidth(s, px);
#ifdef NATIVE_SIM
    if (w > x2 - x1 + 1) probui::auditBox(("too wide: " + s).c_str(), -1, 0, 0, 0);
#endif
    int x = align == LV_TEXT_ALIGN_RIGHT ? x2 - w + 1 : align == LV_TEXT_ALIGN_CENTER ? (x1 + x2 + 1 - w) / 2 : x1;
    const lv_font_t* line = probui::face(px);
    for (const Piece& p : all) {
        const lv_font_t* f = fontOf(p, px);
        const int pw = sui::textWidth(p.text.c_str(), f);
        if (p.mode == LOW) {   // STIX: its baseline on the line's, 3 px down
            const int baseline = y + lv_font_get_line_height(line) - line->base_line;
            const int top = baseline + 3 - (lv_font_get_line_height(f) - f->base_line);
            sui::drawText(layer, p.text.c_str(), f, color, LV_TEXT_ALIGN_LEFT, x, top, x + pw + 3, top + lv_font_get_line_height(f));
        } else if (p.mode == HIGH) {
            // At 10 px a smaller face, with its baseline 4 px up.
            const int top = px <= 10 ? y + lv_font_get_line_height(line) - line->base_line - 4 - (lv_font_get_line_height(f) - f->base_line) : y - (px >= 20 ? 3 : px >= 14 ? 2 : 1);
            sui::drawText(layer, p.text.c_str(), f, color, LV_TEXT_ALIGN_LEFT, x + 1, top, x + pw + 3, top + lv_font_get_line_height(f));
        } else put(layer, p.text, px, color, LV_TEXT_ALIGN_LEFT, x, y, x + pw + 2);
        x += pw + (p.mode ? 1 : 0);
    }
}

int missing(const std::string& s, int px) {
    int count = 0;
    for (const Piece& p : pieces(s)) {
        const lv_font_t* f = fontOf(p, px);
        for (size_t i = 0; i < p.text.size();) {
            uint32_t c = static_cast<uint8_t>(p.text[i++]);
            int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
            if (more) c &= 0x3F >> more;
            for (; more && i < p.text.size(); --more) c = c << 6 | (static_cast<uint8_t>(p.text[i++]) & 0x3F);
            lv_font_glyph_dsc_t d{};
            if (!lv_font_get_glyph_dsc(f, &d, c, 0) || !d.resolved_font) ++count;
        }
    }
    return count;
}

std::string decimal(double v, int digits) {
    std::string s = sui::fmt(v, digits);
    const size_t e = s.find('e');
    return e == std::string::npos ? s : s.substr(0, e) + "×10" + HIGH + s.substr(e + 1) + END;
}

std::string fitted(double v, int most, int px, int width) {
    std::string s;
    for (int d = most; d >= 1; --d) if (richWidth(s = decimal(v, d), px) <= width) return s;
    if (v == 0 || !std::isfinite(v)) return s;
    const int e = static_cast<int>(std::floor(std::log10(std::fabs(v)) + 1e-9));
    for (int d = most; d >= 1; --d) if (richWidth(s = decimal(v / std::pow(10.0, e), d) + "×10" + HIGH + sui::withMinus(std::to_string(e).c_str()) + END, px) <= width) break;
    return s;
}

std::string exactText(const seq::Rational& r) { return sui::withMinus(r.text().c_str()); }

std::string numberText(const seq::Value& v, int px, int width, bool exact) {
    if (!v.defined()) return "";
    if (v.isExact() && (exact || v.r.isInteger()) && v.r.bits() * 0.3 * px * 0.4 < width) {
        const std::string t = exactText(v.r);
        if (sui::textWidth(t.c_str(), probui::face(px)) <= width) return t;
    }
    const std::string sign = exact ? "≈" : "";
    return sign + fitted(v.number(), std::min(probui::digits(), 12), px, width - richWidth(sign, px));
}

bool digitKey(const KeyEvent& ev, int& digit) { digit = keyCodeDigitValue(ev.code); return digit >= 0; }

}  // namespace numos::seqapp

// ════════════════════════════════════════════════════════════════════════════
// Panel
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::drawPanel(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_panel || !_engine) return;
    lv_area_t a;
    lv_obj_get_coords(_panel, &a);
    const int top = a.y1;
    if (_view != View::EDIT) {
        constexpr Str NAMES[3] = {S_TAB_DEFINE, S_TAB_TABLE, S_TAB_GRAPH};
        const int active = _view == View::DEFINE ? 0 : _view == View::GRAPH ? 2 : 1;
        for (int i = 0; i < 3; ++i) {
            const int x1 = 2 + i * sui::TAB_W, x2 = x1 + sui::TAB_W - 5;
            const bool focus = i == active && _tabs && _over == Panel::NONE;
            if (focus) sui::drawBox(layer, x1, top, x2, top + sui::TAB_H - 1, FOCUS_FILL, 4, 2, ACCENT);
            put(layer, tr(NAMES[i]), 14, i == active ? ACCENT : MUTED, LV_TEXT_ALIGN_CENTER, x1, top + 2, x2);
            if (i == active && !focus) sui::drawBox(layer, x1 + 14, top + sui::TAB_H - 2, x2 - 14, top + sui::TAB_H - 1, ACCENT, 1);
        }
        sui::drawHLine(layer, 0, sui::SCREEN_W - 1, top + sui::TAB_H + 1, sui::RULE);
    }
    if (_over != Panel::NONE) { drawOverlay(layer, top); return; }
    switch (_view) {
        case View::DEFINE: drawDefine(layer, top); break;
        case View::EDIT: drawEditor(layer, top); break;
        case View::TABLE: drawTable(layer, top); break;
        case View::FULL: drawFull(layer, top); break;
        case View::SUM: drawSum(layer, top); break;
        case View::SEND: drawSend(layer, top); break;
        case View::GRAPH: drawGraph(layer, top); break;
    }
}

void SequencesApp::drawFooter(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_footer) return;
    _drawn = true;
    lv_area_t a;
    lv_obj_get_coords(_footer, &a);
    // Not through put(): the footer is outside the panel the audit measures.
    const std::string s = _notice.empty() ? hint() : _notice;
    const uint32_t color = _notice.empty() && !(waiting() && !_confirm && _over == Panel::NONE) ? MUTED : ACCENT_DARK;
    int x = a.x1;
    for (const Piece& p : pieces(s)) {
        const lv_font_t* f = fontOf(p, 10);
        const int w = sui::textWidth(p.text.c_str(), f), y = a.y1 + (p.mode == LOW ? 5 : p.mode == HIGH ? -2 : 0);
        sui::drawText(layer, p.text.c_str(), f, color, LV_TEXT_ALIGN_LEFT, x, y, x + w + 3, y + lv_font_get_line_height(f));
        x += w + (p.mode ? 1 : 0);
    }
}

// ── Define ──────────────────────────────────────────────────────────────────

void SequencesApp::drawDefine(lv_layer_t* layer, int top) {
    auto known = [&](int i) { return static_cast<size_t>(i) < _cells.size() ? _cells[static_cast<size_t>(i)].text : std::string(); };
    for (int i = 0; i < SEQS; ++i) {
        const Written& w = _w[i];
        const int y = top + BODY + i * 57;
        const bool focus = i == _seq && !_tabs;
        sui::drawBox(layer, 4, y, 315, y + 53, focus ? FOCUS_FILL : 0xFFFFFF, 5, focus ? 2 : 1, focus ? ACCENT : sui::RULE);
        const bool dim = !w.visible;
        sui::drawBox(layer, 9, y + 9, 29, y + 29, dim ? 0xEEEEEE : PALE[i], 5, 1, dim ? sui::FAINT : INK[i]);
        rich(layer, letter(i), 14, dim ? MUTED : INK[i], LV_TEXT_ALIGN_CENTER, 9, y + 10, 29);
        if (w.empty()) {
            rich(layer, format(tr(S_NEW), named(i, 0).c_str()), 12, focus ? ACCENT_DARK : MUTED, LV_TEXT_ALIGN_LEFT, 38, y + 12, 300);
            continue;
        }
        put(layer, format(tr(S_FROM), static_cast<int>(w.first)), 10, MUTED, LV_TEXT_ALIGN_RIGHT, 212, y + 2, 310);
        for (int k = 0; k < 2; ++k) rich(layer, known(SEQS + 2 * i + k), 12, TEXT, LV_TEXT_ALIGN_RIGHT, 212, y + 14 + 15 * k, 310);
        const bool good = _engine->usable(i);
        const std::string left = cardNote(i);
        if (!left.empty()) put(layer, left, 10, MUTED, LV_TEXT_ALIGN_LEFT, 10, y + 41, 14 + richWidth(left, 10));
        rich(layer, known(i), 10, good ? MUTED : WARN_TEXT, LV_TEXT_ALIGN_RIGHT, good ? 10 : 60, y + 41, cardRight(i));
    }
}

// ── Editor ──────────────────────────────────────────────────────────────────

void SequencesApp::drawEditor(lv_layer_t* layer, int top) {
    const Written& w = _w[_seq];
    const Field active = field();
    auto frame = [&](const Field& f, uint32_t fill) {
        const Box b = box(f);
        const bool focus = f.kind == active.kind && f.index == active.index;
        sui::drawBox(layer, b.x1, top + b.y1, b.x2, top + b.y2, focus ? FOCUS_FILL : fill, 4, focus ? 2 : 1, focus ? ACCENT : sui::RULE);
        return focus;
    };
    // Type
    sui::drawBox(layer, 4, top + 1, 24, top + 20, PALE[_seq], 5, 1, INK[_seq]);
    rich(layer, letter(_seq), 14, INK[_seq], LV_TEXT_ALIGN_CENTER, 4, top + 2, 24);
    constexpr Str TYPES[3] = {S_EXPLICIT, S_FIRST_ORDER, S_SECOND_ORDER};
    const Box types = box({FieldKind::TYPE, 0});
    const bool onType = frame({FieldKind::TYPE, 0}, 0xFFFFFF);
    const int third = (types.x2 - types.x1) / 3;
    for (int i = 0; i < 3; ++i) {
        const bool chosen = i == sq::order(w.type);
        const int x1 = types.x1 + i * third;
        if (chosen) sui::drawBox(layer, x1 + 3, top + 3, x1 + third - 2, top + 18, ACCENT, 3);
        put(layer, tr(TYPES[i]), 12, chosen ? 0xFFFFFF : onType ? ACCENT_DARK : MUTED, LV_TEXT_ALIGN_CENTER, x1 + 2, top + 3, x1 + third - 1);
    }
    // Cases
    const Box cases = box({FieldKind::CASES, 0});
    const bool onCases = frame({FieldKind::CASES, 0}, 0xFFFFFF);
    put(layer, tr(S_CASES), 12, MUTED, LV_TEXT_ALIGN_LEFT, 6, top + cases.y1 + 2, cases.x1 - 4);
    put(layer, w.branches == 1 ? std::string(tr(S_ONE_FORMULA)) : std::to_string(w.branches), 12, onCases ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_CENTER, cases.x1 + 12, top + cases.y1 + 2, cases.x2 - 12);
    const int my = top + (cases.y1 + cases.y2) / 2;
    if (w.branches > 1) sui::drawTriangle(layer, cases.x1 + 5, my, cases.x1 + 10, my - 4, cases.x1 + 10, my + 4, onCases ? ACCENT : sui::FAINT);
    if (w.branches < sq::BRANCHES) sui::drawTriangle(layer, cases.x2 - 5, my, cases.x2 - 10, my - 4, cases.x2 - 10, my + 4, onCases ? ACCENT : sui::FAINT);
    // Formula
    const Box first = box({FieldKind::RULE, 0}), last = box({FieldKind::RULE, static_cast<uint8_t>(w.branches - 1)});
    const int middle = top + (first.y1 + last.y2) / 2;
    rich(layer, named(_seq, sq::order(w.type)) + " =", 14, INK[_seq], LV_TEXT_ALIGN_LEFT, 6, middle - 9, 6 + labelRight());
    if (w.branches > 1) {
        const int x = labelRight() + 3;
        sui::drawVLine(layer, x, top + first.y1 + 1, top + last.y2 - 1, TEXT);
        sui::drawHLine(layer, x, x + 3, top + first.y1 + 1, TEXT);
        sui::drawHLine(layer, x, x + 3, top + last.y2 - 1, TEXT);
        sui::drawHLine(layer, x - 2, x, middle, TEXT);
    }
    for (uint8_t b = 0; b < w.branches; ++b) {
        frame({FieldKind::RULE, b}, 0xFFFFFF);
        if (w.branches == 1) break;
        const Box c = box({FieldKind::CONDITION, b});
        const bool focus = frame({FieldKind::CONDITION, b}, 0xFFFFFF);
        const int ty = top + (c.y1 + c.y2) / 2 - 7;
        const uint32_t ink = focus ? ACCENT_DARK : TEXT;
        if (w.test[b] == sq::Test::Otherwise) { put(layer, tr(S_OTHERWISE), 12, ink, LV_TEXT_ALIGN_CENTER, c.x1 + 2, ty, c.x2 - 2); continue; }
        put(layer, tr(S_IF), 12, MUTED, LV_TEXT_ALIGN_LEFT, c.x1 - 14, ty, c.x1 - 1);
        if (w.test[b] != sq::Test::Relation) put(layer, tr(w.test[b] == sq::Test::Even ? S_EVEN : S_ODD), 10, ink, LV_TEXT_ALIGN_RIGHT, c.x2 - 48, ty + 1, c.x2 - 4);
    }
    // First index and initial terms
    const Box from = box({FieldKind::FIRST, 0});
    const bool onFirst = frame({FieldKind::FIRST, 0}, 0xFFFFFF);
    put(layer, tr(S_FIRST_INDEX), 12, MUTED, LV_TEXT_ALIGN_LEFT, 6, top + from.y1 + 4, from.x1 - 2);
    const std::string number = onFirst && _typing ? _typed : std::to_string(w.first);
    put(layer, number, 12, onFirst ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_CENTER, from.x1 + 2, top + from.y1 + 4, from.x2 - 2);
    for (uint8_t k = 0; k < sq::order(w.type); ++k) {
        const Box i = box({FieldKind::INITIAL, k});
        frame({FieldKind::INITIAL, k}, 0xFFFFFF);
        const std::string name = at(_seq, w.first + k) + " =";
        rich(layer, name, 14, INK[_seq], LV_TEXT_ALIGN_RIGHT, i.x1 - 90, top + i.y1 + 3, i.x1 - 3);
    }
    rich(layer, _message, 12, _problem ? WARN_TEXT : MUTED, LV_TEXT_ALIGN_LEFT, 6, top + 178, 314);
}

// ── Menus ───────────────────────────────────────────────────────────────────

void SequencesApp::drawOverlay(lv_layer_t* layer, int top) {
    const int titleY = top + (_view == View::EDIT ? 4 : 26), y0 = titleY + 14;
    auto line = [&](int i, int pitch) {
        const int y = y0 + i * pitch;
        const bool focus = i == _row;
        if (focus) sui::drawBox(layer, 4, y, 315, y + pitch - 2, FOCUS_FILL, 4, 2, ACCENT);
        return y;
    };
    auto title = [&](const std::string& s) { rich(layer, s, 10, MUTED, LV_TEXT_ALIGN_LEFT, 10, titleY, 311); };
    auto ink = [&](int i) { return i == _row ? ACCENT_DARK : TEXT; };
    if (_over == Panel::MENU) {
        title(tr(S_OPTIONS));
        const std::vector<Item> all = items();
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            const int y = line(i, 19);
            const Item it = all[static_cast<size_t>(i)];
            rich(layer, itemText(it), 12, ink(i), LV_TEXT_ALIGN_LEFT, 12, y + 2, 285);
            int on = -1;
            switch (it) {
                case Item::PARTIAL: on = _set.columns & 1; break;
                case Item::DIFF: on = _set.columns >> 1 & 1; break;
                case Item::DIFF2: on = _set.columns >> 2 & 1; break;
                case Item::RATIO: on = _set.columns >> 3 & 1; break;
                case Item::JOIN: on = _set.join; break;
                case Item::OVERLAY: on = _set.overlay; break;
                case Item::TERMS: on = 2 + (_set.plot == 0); break;
                case Item::COBWEB: on = 2 + (_set.plot == 1); break;
                case Item::PHASE: on = 2 + (_set.plot == 2); break;
                default: break;
            }
            if (on < 0) continue;
            const int radius = on > 1 ? 5 : 2;
            sui::drawBox(layer, 295, y + 4, 304, y + 13, 0xFFFFFF, radius, 1, ACCENT);
            if (on & 1) sui::drawBox(layer, 297, y + 6, 302, y + 11, ACCENT, on > 1 ? 3 : 1);
        }
    } else if (_over == Panel::START) {
        title(format(tr(S_START_TITLE), letter(_seq).c_str()));
        constexpr Str NAMES[5] = {S_ARITHMETIC, S_GEOMETRIC, S_AFFINE, S_FIBONACCI, S_BY_CASES};
        const std::string u1 = named(_seq, 1), u = named(_seq, 0);
        const std::string rules[5] = {u1 + " = " + u + " + 3", u1 + " = 2" + u, u1 + " = 1.5" + u + " " MINUS " 2", named(_seq, 2) + " = " + u1 + " + " + u, u1 + " = " + u + "/2 , 3" + u + " + 1"};
        for (int i = 0; i < 5; ++i) {
            const int y = line(i, 24);
            put(layer, tr(NAMES[i]), 12, ink(i), LV_TEXT_ALIGN_LEFT, 12, y + 4, 158);
            rich(layer, rules[i], 14, i == _row ? INK[_seq] : MUTED, LV_TEXT_ALIGN_RIGHT, 160, y + 3, 307);
        }
    } else if (_over == Panel::STORE) {
        sq::Value v;
        std::string name;
        storable(v, name);
        title(format(tr(S_STORE_TITLE), (name + " = " + numberText(v, 10, 150, _set.exact)).c_str()));
        for (int i = 0; i < 7; ++i) {
            const int y = line(i, 19);
            const ExactVal held = VariableManager::instance().getVariable(i ? static_cast<char>('A' + i - 1) : VAR_ANS);
            put(layer, i ? std::string(1, static_cast<char>('A' + i - 1)) : "Ans", 12, ink(i), LV_TEXT_ALIGN_LEFT, 12, y + 2, 80);
            rich(layer, held.ok ? decimal(held.toDouble(), 8) : "…", 12, MUTED, LV_TEXT_ALIGN_RIGHT, 100, y + 2, 306);
        }
    } else if (_over == Panel::INSERT) {
        title(tr(S_INSERT_TITLE));
        for (int i = 0; i < 15; ++i) {
            const int seq = i / 5, k = i % 5, x = 5 + k * 62, y = y0 + 4 + seq * 34;
            const std::string names[5] = {named(seq, -1), named(seq, 0), named(seq, 1), sumName(seq) + "(n)", letter(seq) + "(…)"};
            const bool focus = i == _row;
            sui::drawBox(layer, x, y, x + 58, y + 29, focus ? FOCUS_FILL : 0xFFFFFF, 4, focus ? 2 : 1, focus ? ACCENT : sui::RULE);
            rich(layer, names[k], 14, INK[seq], LV_TEXT_ALIGN_CENTER, x + 2, y + 6, x + 56);
        }
    }
    if (_confirm) {
        std::string text;
        if (_over == Panel::START) text = format(tr(S_REPLACES), letter(_seq).c_str());
        else if (_over == Panel::STORE) {
            const char name = static_cast<char>('A' + _row - 1);
            text = format(tr(S_HOLDS), std::string(1, name).c_str(), decimal(VariableManager::instance().getVariable(name).toDouble(), 8).c_str());
        } else text = format(tr(S_CLEARS), letter(_seq).c_str());
        rich(layer, text, 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, 10, top + 178, 312);
    }
}
