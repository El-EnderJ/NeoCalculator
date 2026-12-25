/*
 * NeoCalculator - NumOS
 * Copyright (C) 2026 Juan Ramon
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

// ProbabilityDraw.cpp — everything the Probability app draws, and its emulator
// checks. See ProbabilityApp.h.

#include "ProbabilityApp.h"
#include "ProbabilityUi.h"
#include "../Config.h"
#include "../fonts/StixMathFont.h"
#include "../math/MathAST.h"
#include "../math/VariableManager.h"
#include "../ui/MathTextMetrics.h"
#include "../ui/TutorFonts.h"
#include "../math/stats/StatsPlots.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

using namespace vpam;
using namespace numos::probui;
namespace st = numos::stats;
namespace prob = numos::prob;
namespace sui = numos::statsui;
using sui::MUTED;
using sui::TEXT;
using sui::WARN_TEXT;

// ════════════════════════════════════════════════════════════════════════════
// Text
// ════════════════════════════════════════════════════════════════════════════

namespace numos::probui {

int digits() { return std::min(std::max(setting_decimal_precision, 4), 12); }

// Montserrat, its Spanish letters, then STIX for μ, σ, χ, ≤… in the size whose
// small letters are as tall as Montserrat's.
const lv_font_t* face(int px) {
    static lv_font_t es[4], ui[4];
    static bool ready = false;
    if (!ready) {
        es[0] = montserrat_es_10; es[0].fallback = &stix_math_12;
        es[1] = montserrat_es_12; es[1].fallback = &stix_math_12;
        es[2] = montserrat_es_14; es[2].fallback = &stix_math_18;
        ui[0] = lv_font_montserrat_10; ui[0].fallback = &es[0];
        ui[1] = lv_font_montserrat_12; ui[1].fallback = &es[1];
        ui[2] = lv_font_montserrat_14; ui[2].fallback = &es[2];
        ui[3] = lv_font_montserrat_20; ui[3].fallback = &stix_math_18;
        ready = true;
    }
    return &ui[px >= 20 ? 3 : px >= 14 ? 2 : px >= 12 ? 1 : 0];
}

// STIX 14 only has ASCII, operators and italics: Greek comes from the 12 px
// face, and ∑ from its large operators.
const lv_font_t* formulaFace14() {
    static lv_font_t greek, f;
    if (!f.fallback) {
        greek = stix_math_12; greek.fallback = &stix_operators_12;
        f = stix_math_14; f.fallback = &greek;
    }
    return &f;
}

std::string plain(double v, int d) {
    std::string s = sui::fmt(v, d);
    const size_t e = s.find('e');
    if (e != std::string::npos) s[e] = 'E';
    return s;
}

namespace {
// "9.86e−10" → mantissa "9.86", exponent "−10".
bool splitExponent(const std::string& s, std::string& mantissa, std::string& exponent) {
    const size_t e = s.find('e');
    if (e == std::string::npos || e == 0 || !(s[e - 1] >= '0' && s[e - 1] <= '9')) return false;
    mantissa = s.substr(0, e) + "×10";
    exponent = s.substr(e + 1);
    return true;
}
int raised(int px) { return px >= 20 ? 14 : 10; }

#ifdef NATIVE_SIM
struct Drawn { std::string text; lv_area_t box; bool tooWide; int missing; };
std::vector<Drawn> g_drawn;
bool g_auditing = false;
int g_top = 0;

int missingGlyphs(const std::string& s, const lv_font_t* font) {
    int count = 0;
    for (size_t i = 0; i < s.size();) {
        uint32_t letter = static_cast<uint8_t>(s[i++]);
        int more = letter >= 0xF0 ? 3 : letter >= 0xE0 ? 2 : letter >= 0xC0 ? 1 : 0;
        if (more) letter &= 0x3F >> more;
        for (; more && i < s.size(); --more) letter = letter << 6 | (static_cast<uint8_t>(s[i++]) & 0x3F);
        lv_font_glyph_dsc_t d{};
        if (letter != '\n' && (!lv_font_get_glyph_dsc(font, &d, letter, 0) || !d.resolved_font)) ++count;
    }
    return count;
}

void record(const std::string& s, const lv_font_t* font, int x1, int y1, int x2, int y2, bool tooWide) {
    if (!g_auditing || s.empty()) return;
    for (const Drawn& d : g_drawn) if (d.text == s && d.box.x1 == x1 && d.box.y1 == y1 - g_top) return;   // another strip of the frame
    g_drawn.push_back({s, {x1, y1 - g_top, x2, y2 - g_top}, tooWide, missingGlyphs(s, font)});
}
#endif
}  // namespace

int numberWidth(const std::string& s, int px) {
    std::string m, e;
    if (!splitExponent(s, m, e)) return sui::textWidth(s.c_str(), face(px));
    return sui::textWidth(m.c_str(), face(px)) + 1 + sui::textWidth(e.c_str(), face(raised(px)));
}

void drawNumber(lv_layer_t* layer, const std::string& s, int px, uint32_t color, int x, int y) {
    std::string m, e;
    const lv_font_t* f = face(px);
    if (!splitExponent(s, m, e)) { m = s; e.clear(); }
    const int w = sui::textWidth(m.c_str(), f), h = lv_font_get_line_height(f);
    sui::drawText(layer, m.c_str(), f, color, LV_TEXT_ALIGN_LEFT, x, y, x + w + 2, y + h);
    if (!e.empty()) {
        const lv_font_t* small = face(raised(px));
        const int ex = x + w + 1, lift = px >= 20 ? 3 : px >= 14 ? 2 : 0;
        sui::drawText(layer, e.c_str(), small, color, LV_TEXT_ALIGN_LEFT, ex, y - lift, ex + sui::textWidth(e.c_str(), small) + 2, y - lift + lv_font_get_line_height(small));
    }
#ifdef NATIVE_SIM
    record(s, f, x, y, x + numberWidth(s, px) - 1, y + h - 1, false);
#endif
}

void put(lv_layer_t* layer, const std::string& s, int px, uint32_t color, lv_text_align_t align,
         int x1, int y, int x2, int lines) {
    if (s.empty()) return;
    const lv_font_t* f = face(px);
    const int h = lv_font_get_line_height(f);
    sui::drawText(layer, s.c_str(), f, color, align, x1, y, x2, y + h * lines);
#ifdef NATIVE_SIM
    lv_point_t size;
    lv_text_get_size(&size, s.c_str(), f, 0, 0, lines > 1 ? x2 - x1 + 1 : LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int w = size.x;
    const int left = align == LV_TEXT_ALIGN_RIGHT ? x2 - w + 1 : align == LV_TEXT_ALIGN_CENTER ? (x1 + x2 + 1 - w) / 2 : x1;
    record(s, f, left, y, left + w - 1, y + size.y - 1, w > x2 - x1 + 1 || size.y > h * lines);
#endif
}

#ifdef NATIVE_SIM
void auditReset(int panelTop) { g_drawn.clear(); g_auditing = true; g_top = panelTop; }

void auditBox(const char* what, int x1, int y1, int x2, int y2) {
    g_drawn.push_back({what, {x1, y1, x2, y2}, false, 0});
}

int auditProblems(std::string& detail) {
    g_auditing = false;
    int count = 0;
    detail.clear();
    auto say = [&](const std::string& what) { if (count++ < 4) detail += what + "; "; };
    for (size_t i = 0; i < g_drawn.size(); ++i) {
        const Drawn& a = g_drawn[i];
        if (a.missing) say("missing glyph in '" + a.text + "'");
        if (a.tooWide) say("too wide: '" + a.text + "'");
        if (a.box.x1 < 0 || a.box.x2 >= sui::SCREEN_W || a.box.y1 < 0 || a.box.y2 >= PANEL_H) say("off the panel: '" + a.text + "'");
        for (size_t j = i + 1; j < g_drawn.size(); ++j) {
            const Drawn& b = g_drawn[j];
            if (a.box.x1 <= b.box.x2 && b.box.x1 <= a.box.x2 && a.box.y1 + 1 <= b.box.y2 - 1 && b.box.y1 + 1 <= a.box.y2 - 1)
                say("'" + a.text + "' over '" + b.text + "'");
        }
    }
    detail = std::to_string(g_drawn.size()) + " texts, " + std::to_string(count) + " problems. " + detail;
    return count;
}
#endif

std::string shown(const prob::Entry& e) {
    char text[prob::DISPLAY_CAP];
    prob::display(e, text);
    return text;
}

std::string percent(double p) { return plain(p * 100, 6) + " %"; }

namespace {
struct MathName { std::string text; int bars = 0, bar[4][2] = {}; };   // bars: from … to, px

const lv_font_t* mathFace(int px) { return px >= 18 ? &stix_math_18 : px >= 14 ? formulaFace14() : &stix_math_12; }

MathName mathName(const char* s, const lv_font_t* f) {
    MathName m;
    bool bar = false;
    for (; *s; ++s) {
        if (*s == '~') { bar = true; continue; }
        const int from = bar ? sui::textWidth(m.text.c_str(), f) : 0;
        switch (*s) {
            case 'A': m.text += "\xF0\x9D\x90\xB4"; break;   // mathematical italics
            case 'B': m.text += "\xF0\x9D\x90\xB5"; break;
            case 'P': m.text += "\xF0\x9D\x91\x83"; break;
            case '_': m.text += std::string("\xE2\x82") + static_cast<char>(0x80 + *++s - '0'); break;
            default: m.text += *s;
        }
        if (bar && m.bars < 4) { m.bar[m.bars][0] = from; m.bar[m.bars++][1] = sui::textWidth(m.text.c_str(), f); }
        bar = false;
    }
    return m;
}
}  // namespace

int mathWidth(const char* s, int px) { const lv_font_t* f = mathFace(px); return sui::textWidth(mathName(s, f).text.c_str(), f); }

void drawMath(lv_layer_t* layer, const char* s, int px, uint32_t color, int x, int y) {
    const lv_font_t* f = mathFace(px);
    const MathName m = mathName(s, f);
    const lv_font_t* beside = face(px >= 18 ? 20 : px);   // on the same line as a put() with the same y
    const int w = sui::textWidth(m.text.c_str(), f), baseline = y + lv_font_get_line_height(beside) - beside->base_line, cap = px * 2 / 3;
    const int top = baseline - lv_font_get_line_height(f) + f->base_line;
    sui::drawText(layer, m.text.c_str(), f, color, LV_TEXT_ALIGN_LEFT, x, top, x + w + 4, top + lv_font_get_line_height(f));
    for (int i = 0; i < m.bars; ++i) sui::drawHLine(layer, x + m.bar[i][0] + px / 6, x + m.bar[i][1] - 1, baseline - cap - 3, color);
#ifdef NATIVE_SIM
    record(m.text, f, x, baseline - cap - (m.bars ? 3 : 0), x + w - 1, baseline + px / 4, false);
#endif
}

}  // namespace numos::probui

namespace {

// Heights of a small bar chart or curve that suggests each distribution's shape.
constexpr uint8_t SHAPES[15][9] = {
    {2, 6, 12, 16, 16, 12, 6, 2, 0}, {17, 13, 10, 8, 6, 4, 3, 2, 0}, {8, 16, 14, 8, 4, 2, 1, 0, 0},
    {5, 12, 17, 15, 11, 7, 4, 2, 0}, {3, 8, 13, 16, 14, 11, 8, 5, 0},
    {0, 12, 12, 12, 12, 12, 12, 12, 0}, {17, 12, 9, 6, 5, 3, 2, 1, 1}, {0, 1, 5, 13, 17, 13, 5, 1, 0},
    {1, 2, 6, 12, 15, 12, 6, 2, 1}, {0, 11, 16, 13, 9, 6, 4, 2, 1}, {0, 14, 17, 11, 7, 4, 3, 2, 1},
    {0, 9, 16, 16, 12, 8, 5, 3, 1}, {0, 5, 9, 13, 16, 17, 14, 8, 0}, {0, 6, 12, 16, 17, 13, 7, 2, 0}, {0, 15, 17, 9, 5, 3, 2, 1, 1}};

void drawShape(lv_layer_t* layer, int kind, int x, int base, uint32_t color) {
    const uint8_t* h = SHAPES[kind];
    if (st::probDiscrete(static_cast<st::ProbKind>(kind))) {
        for (int i = 0; i < 8; ++i) if (h[i]) sui::drawBox(layer, x + i * 4, base - h[i], x + i * 4 + 2, base, color, 0);
        return;
    }
    if (kind == 5) {   // uniform: a flat top, not a curve
        sui::drawBox(layer, x + 4, base - 12, x + 28, base - 11, color, 0);
        sui::drawBox(layer, x + 4, base - 12, x + 5, base, color, 0);
        sui::drawBox(layer, x + 27, base - 12, x + 28, base, color, 0);
        sui::drawBox(layer, x, base, x + 32, base, color, 0);
        return;
    }
    for (int i = 1; i < 9; ++i) sui::drawLine(layer, x + (i - 1) * 4, base - h[i - 1], x + i * 4, base - h[i], color, 2);
}

}  // namespace

// ════════════════════════════════════════════════════════════════════════════
// Panel
// ════════════════════════════════════════════════════════════════════════════

void ProbabilityApp::drawPanel(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_panel || _laws.empty()) return;
    lv_area_t a;
    lv_obj_get_coords(_panel, &a);
    if (_view == View::LIST) { drawList(layer, a.x1, a.y1); return; }
    if (_view == View::MULTI) { if (!_menuOpen) drawMulti(layer, a.x1, a.y1); return; }
    drawTabs(layer, a.x1, a.y1);
    if (_menuOpen) return;   // the menu covers the rest
    if (eventsView()) { drawEvents(layer, a.x1, a.y1); return; }
    if (_view == View::PARAMS) { drawParams(layer, a.x1, a.y1); return; }
    if (_view == View::FIND) { drawFind(layer, a.x1, a.y1); return; }
    if (_view == View::SUM) { drawSum(layer, a.x1, a.y1); return; }
    if (_view == View::DATA) { drawData(layer, a.x1, a.y1); return; }
    if (_view == View::SAMPLE) { drawSample(layer, a.x1, a.y1); return; }
    if (_view == View::APPROX) { drawHead(layer, a.x1, a.y1, ""); drawGraph(layer, a.x1, a.y1); drawApprox(layer, a.x1, a.y1); return; }
    if (_view != View::TABLE) drawHead(layer, a.x1, a.y1, _view == View::DETAILS ? lawName(_kind) : "");
    switch (_view) {
        case View::CALC: drawGraph(layer, a.x1, a.y1); drawAnswer(layer, a.x1, a.y1); break;
        case View::INVERSE: drawGraph(layer, a.x1, a.y1); drawInverse(layer, a.x1, a.y1); break;
        case View::TABLE: drawTable(layer, a.x1, a.y1); break;
        case View::DETAILS: drawDetails(layer, a.x1, a.y1); break;
        default: break;
    }
}

// B(20, 0.5): the parameters as they were typed.
std::string ProbabilityApp::modelTitle() const {
    std::string s = std::string(LAW_PREFIX[_kind]) + "(";
    const int count = st::probParams(static_cast<Kind>(_kind));
    for (int i = 0; i < count; ++i) {
        double v;
        const bool good = prob::evaluate(law().par[i], v) == EntryError::NONE;
        s += (i ? ", " : "") + (law().par[i].len <= 7 ? shown(law().par[i]) : good ? plain(v, 5) : std::string("…"));
    }
    return s + ")";
}

void ProbabilityApp::drawTabs(lv_layer_t* layer, int X, int Y) {
    constexpr Str LAW_TABS[4] = {S_TAB_CALC, S_TAB_INVERSE, S_TAB_TABLE, S_TAB_DETAILS};
    constexpr Str EVENT_TABS[4] = {S_EVENTS, S_TAB_TREE, S_TAB_BAYES, S_TAB_COUNT};
    const Str* const NAMES = eventsView() ? EVENT_TABS : LAW_TABS;
    const int active = static_cast<int>(tab()) - static_cast<int>(eventsView() ? View::EVENTS : View::CALC);
    const bool focus = _focus == Focus::TABS && tab() == _view && !_menuOpen;
    for (int i = 0; i < 4; ++i) {
        const int x1 = X + 2 + i * sui::TAB_W, x2 = x1 + sui::TAB_W - 5;
        if (i == active && focus) sui::drawBox(layer, x1, Y, x2, Y + sui::TAB_H - 1, FOCUS_FILL, 4, 2, ACCENT);
        put(layer, tr(NAMES[i]), 14, i == active ? ACCENT : MUTED, LV_TEXT_ALIGN_CENTER, x1, Y + 2, x2);
        if (i == active && !focus) sui::drawBox(layer, x1 + 14, Y + sui::TAB_H - 2, x2 - 14, Y + sui::TAB_H - 1, ACCENT, 1);
    }
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + sui::TAB_H + 1, sui::RULE);
}

// The distribution on screen: N(100, 15), or its name when that is too long.
std::string ProbabilityApp::pillText() const {
    static const char* const METHODS[4] = {"≈ Normal ±0.5", "≈ Normal", "≈ Poisson", "≈ Binomial"};
    if (_view == View::APPROX) return METHODS[static_cast<int>(approxMethod())];
    if (_tight && (_view == View::CALC || _view == View::INVERSE)) return LAW_PREFIX[_kind];
    const std::string title = modelTitle();
    for (const std::string& s : {title, std::string(lawName(_kind))})
        if (sui::textWidth(s.c_str(), face(14)) + 16 <= PILL_MAX) return s;
    return LAW_NOTATION[_kind];
}

// With several methods the pill of APPROX has arrows, 8 px more on each side.
int ProbabilityApp::pillWidth() const {
    return sui::textWidth(pillText().c_str(), face(14)) + 16 + (_view == View::APPROX && approxMethods(_kind) > 1 ? 16 : 0);
}

int ProbabilityApp::askLeft() const { return PILL_X + pillWidth() + 18; }

void ProbabilityApp::drawHead(lv_layer_t* layer, int X, int Y, const std::string& right) {
    const std::string pill = pillText();
    const int x2 = X + PILL_X + pillWidth();
    const bool several = _view == View::APPROX && approxMethods(_kind) > 1, chosen = several && _focus == Focus::TABS;
    sui::drawBox(layer, X + PILL_X, Y + PILL_Y, x2, Y + PILL_Y + PILL_H - 1, chosen ? TYPING_FILL : FOCUS_FILL, 9, chosen ? 2 : 1, ACCENT);
    if (several) {
        const int my = Y + PILL_Y + PILL_H / 2;
        const uint32_t arrows = chosen ? ACCENT : sui::FAINT;
        sui::drawTriangle(layer, X + PILL_X + 5, my, X + PILL_X + 10, my - 4, X + PILL_X + 10, my + 4, arrows);
        sui::drawTriangle(layer, x2 - 5, my, x2 - 10, my - 4, x2 - 10, my + 4, arrows);
    }
    put(layer, pill, 14, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, X + PILL_X, Y + PILL_Y, x2);
    put(layer, right, 12, MUTED, LV_TEXT_ALIGN_RIGHT, x2 + 8, Y + PILL_Y + 1, X + ROW_X2);
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + HEAD_RULE, sui::RULE);
}

// Two pages: the usual distributions and Events, then the less common ones with
// a line about the chosen one.
void ProbabilityApp::drawList(lv_layer_t* layer, int X, int Y) {
    const bool second = onSecondPage();
    put(layer, tr(S_DISCRETE), 12, MUTED, LV_TEXT_ALIGN_LEFT, X + LIST_X[0] + 4, Y + 4, X + LIST_X[0] + LIST_W);
    put(layer, tr(S_CONTINUOUS), 12, MUTED, LV_TEXT_ALIGN_LEFT, X + LIST_X[1] + 4, Y + 4, X + LIST_X[1] + LIST_W - 50);
    put(layer, second ? "2/2" : "1/2", 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + 270, Y + 4, X + 301);
    if (second) sui::drawTriangle(layer, X + 309, Y + 9, X + 305, Y + 15, X + 313, Y + 15, ACCENT);
    else sui::drawTriangle(layer, X + 309, Y + 15, X + 305, Y + 9, X + 313, Y + 9, ACCENT);
    const auto item = [&](int column, int row, bool focus, const char* name, const char* below, int width) {
        const int x = X + LIST_X[column], y = Y + LIST_Y + row * LIST_ROW_H;
        if (focus) sui::drawBox(layer, x, y, x + LIST_W - 1, y + LIST_ROW_H - 2, FOCUS_FILL, 5, 2, ACCENT);
        put(layer, name, 12, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, x + 6, y + 1, x + 115);
        put(layer, below, 10, MUTED, LV_TEXT_ALIGN_LEFT, x + 6, y + 14, x + width);
    };
    const auto ink = [](bool focus) -> uint32_t { return focus ? ACCENT : 0x90A4AE; };
    for (int k = second ? SECOND_PAGE : 0; k < (second ? KINDS : SECOND_PAGE); ++k) {
        const int column = k < FIRST_CONTINUOUS ? 0 : 1, row = second ? k - SECOND_PAGE : column ? k - FIRST_CONTINUOUS : k;
        const bool focus = k == _kind && onLaw();
        item(column, row, focus, lawName(k), LAW_NOTATION[k], 115);
        drawShape(layer, k, X + LIST_X[column] + 118, Y + LIST_Y + row * LIST_ROW_H + 23, ink(focus));
    }
    const int x = X + LIST_X[0];
    if (!second) {   // Events take the place left under the discrete ones
        sui::drawVLine(layer, X + 160, Y + 6, Y + LIST_Y + LIST_ROWS * LIST_ROW_H, sui::GRID);
        const int y = Y + LIST_Y + FIRST_CONTINUOUS * LIST_ROW_H;
        if (!onEvents()) sui::drawHLine(layer, x + 4, x + LIST_W - 5, y - 1, sui::GRID);
        item(0, FIRST_CONTINUOUS, onEvents(), tr(S_EVENTS), tr(S_EVENTS_USE), 117);
        drawRing(layer, x + 128, y + 14, 8, ink(onEvents()));
        drawRing(layer, x + 139, y + 14, 8, ink(onEvents()));
        return;
    }
    sui::drawVLine(layer, X + 160, Y + 6, Y + LIST_NOTE_Y - 8, sui::GRID);
    item(0, 0, onMulti(), tr(S_MULTI), "M(n; p₁, p₂, …)", 115);
    for (int i = 0; i < 3; ++i) sui::drawBox(layer, x + 120 + i * 10, Y + LIST_Y + 7 + i * 5, x + 126 + i * 10, Y + LIST_Y + 23, ink(onMulti()), 0);
    sui::drawHLine(layer, X + 6, X + 313, Y + LIST_NOTE_Y - 4, sui::GRID);
    put(layer, onMulti() ? tr(S_MULTI_USE) : lawConvention(_kind), 12, MUTED, LV_TEXT_ALIGN_LEFT, X + 9, Y + LIST_NOTE_Y, X + 311, 3);
}

std::string ProbabilityApp::fieldError(int i) const {
    switch (_parError[i]) {
        case EntryError::EMPTY: return tr(S_E_MISSING);
        case EntryError::UNFINISHED: return tr(S_E_UNFINISHED);
        case EntryError::UNDEFINED: return tr(S_E_UNDEFINED);
        case EntryError::NONE: break;
    }
    return _check.param == i ? checkText(_check) : "";
}

std::string ProbabilityApp::checkText(const st::ProbCheck& c) {
    switch (c.error) {
        case st::ProbError::NOT_WHOLE: return tr(S_E_WHOLE);
        case st::ProbError::RANGE: return format(tr(S_E_RANGE), plain(c.lo, 7).c_str(), plain(c.hi, 7).c_str());
        case st::ProbError::NOT_POSITIVE: return tr(S_E_POSITIVE);
        case st::ProbError::ZERO_P: return tr(S_E_ZERO_P);
        case st::ProbError::K_ABOVE_N: return tr(S_E_K_ABOVE);
        case st::ProbError::DRAW_ABOVE_N: return tr(S_E_DRAW_ABOVE);
        case st::ProbError::ORDER: return tr(S_E_ORDER);
        case st::ProbError::TOO_NARROW: return tr(S_E_NARROW);
        case st::ProbError::TOO_LARGE: return tr(S_E_LARGE);
        case st::ProbError::MISSING: return tr(S_E_MISSING);
        case st::ProbError::NONE: break;
    }
    return "";
}

// One field as in the inputs of a Statistics test: symbol, meaning, value.
void ProbabilityApp::drawField(lv_layer_t* layer, int X, int y, const std::string& symbol, const char* meaning, const Entry& e,
                               bool focus, bool wrong) {
    const bool typing = focus && _typing;
    if (focus) sui::drawBox(layer, X + 4, y, X + 309, y + ITEM_H - 1, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, wrong ? WARN_TEXT : ACCENT);
    put(layer, symbol, 14, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, y + 2, X + 34);
    const int w = sui::textWidth(meaning, face(14)), right = X + (typing ? 294 : 302);
    put(layer, meaning, 14, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 36, y + 2, X + 37 + w);
    put(layer, sui::fitTail(shown(e), face(14), right - X - 46 - w), 14, wrong ? WARN_TEXT : TEXT, LV_TEXT_ALIGN_RIGHT, X + 45 + w, y + 2, right);
    if (typing) sui::drawBox(layer, X + 297, y + 15, X + 303, y + 16, ACCENT, 0);
}

void ProbabilityApp::drawParams(lv_layer_t* layer, int X, int Y) {
    put(layer, format(tr(S_PARAMS_OF), lawName(_kind)), 10, MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + TITLE_Y, X + 220);
    put(layer, LAW_NOTATION[_kind], 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + 220, Y + TITLE_Y, X + 302);
    const int count = st::probParams(static_cast<Kind>(_kind));
    for (int i = 0; i < count; ++i) {
        const int y = Y + ITEMS_Y + i * PARAM_PITCH;
        const bool focus = i == _row;
        const Entry& e = law().par[i];
        const std::string error = focus && _typing ? "" : fieldError(i);
        drawField(layer, X, y, PARAM_SYMBOL[_kind][i], paramMeaning(_kind, i), e, focus, !error.empty());
        if (!error.empty()) put(layer, error, 10, WARN_TEXT, LV_TEXT_ALIGN_RIGHT, X + 12, y + ITEM_H + 1, X + 302);
        else {   // the value of an expression
            double v;
            bool expression = false;
            for (int j = 1; j < e.len; ++j) if (!((e.text[j] >= '0' && e.text[j] <= '9') || e.text[j] == '.')) expression = true;
            if (expression && prob::evaluate(e, v) == EntryError::NONE)
                put(layer, "= " + plain(v, 10), 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + 60, y + ITEM_H + 1, X + 302);
        }
    }
    put(layer, lawConvention(_kind), 12, MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 162, X + 308, 2);
}

// ── Graph ───────────────────────────────────────────────────────────────────

void ProbabilityApp::drawAxis(lv_layer_t* layer, int X, int Y, int x0, double scale) {
    const int base = Y + GRAPH_AXIS;
    // Axis labels on round values; whole numbers for a discrete distribution.
    const st::Axis axis = st::niceAxis(_lo, _hi, 6);
    const double step = !discrete() ? axis.step : axis.step == 2.5 ? 2 : std::max(1.0, axis.step);
    // Enough digits to tell a label from the next one, far from 0 too.
    const double reach = std::max(std::fabs(_lo), std::fabs(_hi)) / step;
    const int labelDigits = std::min(12, std::max(6, static_cast<int>(std::ceil(std::log10(std::max(reach, 1.0)))) + 2));
    int free = X;
    const int ticks = step > 0 ? static_cast<int>(std::min(40.0, std::floor((_hi - _lo) / step + 1e-6) + 2)) : 0;
    const double start = std::ceil(_lo / step - 1e-9) * step;
    for (int i = 0; i < ticks; ++i) {
        double v = start + i * step;
        if (v > _hi + step * 1e-6) break;
        if (std::fabs(v) < step * 1e-9) v = 0;
        const int x = x0 + static_cast<int>(std::lround((v - _lo) * scale));
        sui::drawVLine(layer, x, base + 1, base + 3, sui::AXIS_INK);
        const std::string t = plain(v, labelDigits);
        const int w = sui::textWidth(t.c_str(), face(10)), tx = std::min(std::max(x - w / 2, X + 2), X + sui::SCREEN_W - 3 - w);
        if (tx < free) continue;
        put(layer, t, 10, MUTED, LV_TEXT_ALIGN_LEFT, tx, Y + GRAPH_LABELS, tx + w);
        free = tx + w + 6;
    }
}

void ProbabilityApp::drawGraph(lv_layer_t* layer, int X, int Y) {
    const int left = X + GRAPH_X, base = Y + GRAPH_AXIS;
    // ◂ question ▸: LEFT and RIGHT change it while it is chosen.
    const int ax = X + lv_obj_get_x(_ask.obj()), ay = Y + ASK_Y + ASK_H / 2;
    const bool chosen = _focus == Focus::ASK && !_typing;
    if (chosen) sui::drawBox(layer, ax - 10, Y + ASK_Y + 1, X + 313, Y + ASK_Y + ASK_H - 3, FOCUS_FILL, 4, 2, ACCENT);
    const uint32_t arrows = chosen ? ACCENT : sui::FAINT;
    sui::drawTriangle(layer, ax - 5, ay, ax, ay - 4, ax, ay + 4, arrows);
    sui::drawTriangle(layer, X + 308, ay, X + 303, ay - 4, X + 303, ay + 4, arrows);
    sui::drawHLine(layer, left - 2, left + GRAPH_W + 1, base, sui::AXIS_INK);
    if (!_curveReady) return;

    // The values asked about, as marks on the axis and as a range of the graph.
    double marks[2], from = -INFINITY, to = INFINITY;
    int count = 0;
    bool any = true, outside = false;   // outside: the part up to `from` and the part from `to` on
    if (_view == View::INVERSE) {
        any = _pError == EntryError::NONE && _p >= 0 && _p <= 1;
        outside = any && tail() == Tail::OUTER;
        if (tail() != Tail::LEFT) { from = _inverse.lo; marks[count++] = from; }
        if (tail() != Tail::RIGHT) { to = _inverse.hi; marks[count++] = to; }
    } else {
        const Question q = question();
        for (int i : {interval() ? A : K, B}) {
            if (i == B && !interval()) break;
            any = any && _boundError[i] == EntryError::NONE;
            marks[count++] = _bound[i];
        }
        if (discrete()) st::probCovered(_model, q, marks[0], count > 1 ? marks[1] : 0, from, to);
        else if (q == Question::LE || q == Question::LT) to = marks[0];
        else if (q == Question::GE || q == Question::GT) from = marks[0];
        else if (q == Question::EQUAL) { from = 1; to = 0; }   // a line has no area
        else { from = marks[0]; to = marks[1]; }
    }
    if (!any) { from = 1; to = 0; }
    const double span = _hi - _lo;
    const int pitch = _bars ? std::min(GRAPH_W / _samples, 26) : 2;
    const int offset = _bars ? (GRAPH_W - pitch * _samples) / 2 : 0;
    auto px = [&](double v) {   // the centre of a bar, or the exact place on a continuous axis
        if (_bars) return left + offset + static_cast<int>(std::lround((v - _lo) * pitch)) + (pitch - 1) / 2;
        return left + static_cast<int>(std::lround((v - _lo) / span * (GRAPH_W - 2)));
    };
    if (_bars) {
        const int gap = pitch >= 9 ? 2 : pitch >= 4 ? 1 : 0;
        for (int i = 0; i < _samples; ++i) {
            const double x = _lo + i;
            const bool in = outside ? x <= from || x >= to : x >= from && x <= to;
            if (_height[i]) sui::drawBox(layer, left + offset + i * pitch, base - _height[i], left + offset + (i + 1) * pitch - 1 - gap,
                                         base - 1, in ? REGION : pitch >= 5 ? REST : 0xDDE3E6, 0, pitch >= 5 ? 1 : 0, in ? ACCENT : REST_EDGE);
        }
    } else {
        const int first = from == -INFINITY ? (outside ? INT32_MIN : left) : from > to ? INT32_MAX : px(std::max(from, _lo - span)),
                  last = to == INFINITY ? (outside ? INT32_MAX : left + GRAPH_W) : px(std::min(to, _hi + span));
        int run = 0;
        for (int c = 1; c <= GRAPH_W - 2; ++c) {   // equal neighbours in one box
            auto height = [&](int col) {
                const int i = std::min(col / 2, _samples - 1), j = std::min(i + 1, _samples - 1);
                return col % 2 ? (_height[i] + _height[j]) / 2 : static_cast<int>(_height[i]);
            };
            auto inside = [&](int col) { return outside ? left + col <= first || left + col >= last : left + col >= first && left + col <= last; };
            if (c < GRAPH_W - 2 && height(c) == height(run) && inside(c) == inside(run)) continue;
            if (height(run)) sui::drawBox(layer, left + run, base - height(run), left + c - 1, base - 1, inside(run) ? REGION : REST, 0);
            run = c;
        }
        for (int i = 1; i < _samples; ++i)
            sui::drawLine(layer, left + 2 * (i - 1), base - _height[i - 1], left + 2 * i, base - _height[i], ACCENT_DARK, 2);
    }

    if (_curveMethod >= 0 && _view == View::APPROX && _approx.ok) {
        if (_bars && st::probDiscrete(_approx.model.kind)) {   // a level across each bar
            const int gap = pitch >= 9 ? 2 : pitch >= 4 ? 1 : 0;
            for (int i = 0; i < _samples; ++i)
                sui::drawBox(layer, left + offset + i * pitch, base - _second[i] - 1, left + offset + (i + 1) * pitch - 1 - gap, base - _second[i], WARN_TEXT, 0);
        } else for (int i = 1; i < GRAPH_W / 2; ++i)
            sui::drawLine(layer, left + 2 * (i - 1), base - _second[i - 1], left + 2 * i, base - _second[i], WARN_TEXT, 2);
    }

    drawAxis(layer, X, Y, px(_lo), _bars ? pitch : (GRAPH_W - 2) / span);
    if (!any) return;
    // The bounds: a line up from the axis; an arrow at the edge if they are beyond it.
    for (int i = 0; i < count; ++i) {
        if (!std::isfinite(marks[i])) continue;
        const bool active = _view == View::INVERSE || count == 1 || i == _end;
        const uint32_t ink = active ? ACCENT_DARK : ACCENT;
        const int mid = base - 18;
        if (marks[i] > _hi + (_bars ? 0.5 : 0)) sui::drawTriangle(layer, X + 317, mid, X + 311, mid - 5, X + 311, mid + 5, ink);
        else if (marks[i] < _lo - (_bars ? 0.5 : 0)) sui::drawTriangle(layer, X + 2, mid, X + 8, mid - 5, X + 8, mid + 5, ink);
        else {
            const int x = px(marks[i]);
            if (!_bars) sui::drawVLine(layer, x, Y + GRAPH_TOP - 2, base - 1, ink);
            sui::drawTriangle(layer, x, base + 1, x - 4, base + 5, x + 4, base + 5, ink);
        }
    }
}

// ── Calculate ───────────────────────────────────────────────────────────────

void ProbabilityApp::drawAnswer(lv_layer_t* layer, int X, int Y) {
    const int right = X + sui::SCREEN_W - 7;
    const Question q = question();
    const int first = interval() ? A : K;
    if (_boundError[first] != EntryError::NONE || (interval() && _boundError[B] != EntryError::NONE)) {
        put(layer, "—", 20, sui::FAINT, LV_TEXT_ALIGN_CENTER, X + 6, Y + ANSWER_Y, right);
        put(layer, tr(S_UNFINISHED_BOUND), 12, WARN_TEXT, LV_TEXT_ALIGN_CENTER, X + 6, Y + NOTE_Y, right);
        return;
    }
    const std::string value = sui::fmt(_answer.value, digits());
    const int w = numberWidth(value, 20);
    const bool point = q == Question::EQUAL && !discrete();
    const int up = point ? 4 : 0;
    put(layer, tr(S_PROBABILITY), 14, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + ANSWER_Y + 4 - up, X + 110);
    drawNumber(layer, value, 20, ACCENT_DARK, X + ROW_X2 - w, Y + ANSWER_Y - up);
    if (point) {
        put(layer, tr(S_POINT_ZERO), 10, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y1, right);
        put(layer, format(tr(S_DENSITY), plain(_bound[K]).c_str(), plain(st::probMass(_model, _bound[K]), std::min(digits(), 8)).c_str()),
            10, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y2, right);
        return;
    }
    if (interval() && _bound[A] > _bound[B]) {
        put(layer, tr(S_EMPTY_INTERVAL), 10, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y, right);
        return;
    }
    // A result that rounds to 1 (or to 100 %) still says how far from 1 it is.
    if ((value == "1" || percent(_answer.value) == "100 %") && _answer.complement > 0) {
        const std::string rest = "1 " MINUS " ";
        const std::string tiny = sui::fmt(_answer.complement, 6);
        const int rw = sui::textWidth(rest.c_str(), face(12)), all = rw + numberWidth(tiny, 12);
        put(layer, rest, 12, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X2 - all, Y + NOTE_Y, X + ROW_X2 - all + rw);
        drawNumber(layer, tiny, 12, TEXT, X + ROW_X2 - all + rw, Y + NOTE_Y);
        return;
    }
    if (_answer.value >= 1e-6) put(layer, percent(_answer.value), 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + 220, Y + NOTE_Y, X + ROW_X2 - 1);
    double a = 0, b = 0;
    if (discrete()) st::probCovered(_model, q, _bound[first], _bound[B], a, b);
    std::string same;   // a strict question as the ≤ or ≥ students find in tables
    if (discrete() && q == Question::LT) same = "P(X ≤ " + plain(b, 10) + ")";
    if (discrete() && q == Question::GT) same = "P(X ≥ " + plain(a, 10) + ")";
    if (discrete() && q == Question::BETWEEN_OPEN && a <= b) same = "P(" + plain(a, 10) + " ≤ X ≤ " + plain(b, 10) + ")";
    if (!same.empty()) put(layer, format(tr(S_SAME_AS), same.c_str()), 12, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y, X + 219);
}

// ── Approximations ──────────────────────────────────────────────────────────

void ProbabilityApp::drawApprox(lv_layer_t* layer, int X, int Y) {
    const int right = X + sui::SCREEN_W - 7, middle = X + sui::SCREEN_W / 2;
    const int first = interval() ? A : K;
    if (_boundError[first] != EntryError::NONE || (interval() && _boundError[B] != EntryError::NONE) || !_approx.ok) {
        put(layer, tr(_approx.ok ? S_UNFINISHED_BOUND : approxMethod() <= st::ApproxMethod::NORMAL_PLAIN ? S_NO_NORMAL : S_NO_APPROX), 12, WARN_TEXT, LV_TEXT_ALIGN_CENTER, X + 6, Y + 164, right);
        return;
    }
    const Kind kind = _approx.model.kind;
    const double* const par = _approx.model.par;
    const std::string simple = std::string(LAW_PREFIX[static_cast<int>(kind)]) + "(" + plain(par[0], 5) + (kind == Kind::POISSON ? "" : ", " + plain(par[1], 4)) + "):  P(";
    const std::string from = plain(_approx.from, 9), to = plain(_approx.to, 9);
    std::string corrected = !std::isfinite(_approx.from) ? "Y ≤ " + to : !std::isfinite(_approx.to) ? "Y ≥ " + from : from + " ≤ Y ≤ " + to;
    if (_approx.from == _approx.to) corrected = "Y = " + to;
    if (_approx.from > _approx.to) corrected = "—";
    // The wider half goes to the approximation, which names its curve.
    const int split = middle - 28;
    std::string exactly = std::string(tr(S_EXACT)) + "  " + modelTitle();
    if (sui::textWidth(exactly.c_str(), face(10)) > split - 4 - X - 6) exactly = tr(S_EXACT);
    put(layer, exactly, 10, MUTED, LV_TEXT_ALIGN_CENTER, X + 6, Y + 155, split - 4);
    put(layer, simple + corrected + ")", 10, MUTED, LV_TEXT_ALIGN_CENTER, split + 4, Y + 155, right);
    sui::drawVLine(layer, split, Y + 158, Y + 180, sui::RULE);
    const std::string exact = sui::fitNumber(_approx.exact, digits(), face(14), split - X - 14), about = sui::fitNumber(_approx.approx, digits(), face(14), right - split - 14);
    drawNumber(layer, exact, 14, ACCENT_DARK, (X + 6 + split - 4 - numberWidth(exact, 14)) / 2, Y + 166);
    drawNumber(layer, about, 14, TEXT, (split + 4 + right - numberWidth(about, 14)) / 2, Y + 166);
    const bool good = _approx.reliable;
    const double* const rule = _approx.rule;
    std::string why = format(tr(good ? S_GOOD : S_POOR), plain(rule[0], 6).c_str(), plain(rule[1], 6).c_str());
    if (_approx.method == st::ApproxMethod::POISSON) why = tr(good ? S_POISSON_GOOD : S_POISSON_POOR);
    if (_approx.method == st::ApproxMethod::BINOMIAL) why = format(tr(good ? S_SAMPLE_GOOD : S_SAMPLE_POOR), percent(rule[0]).c_str());
    const bool point = _approx.method == st::ApproxMethod::NORMAL_PLAIN && question() == Question::EQUAL;
    if (point) why = tr(S_PLAIN_POINT);
    put(layer, why, 10, good && !point ? TEXT : WARN_TEXT, LV_TEXT_ALIGN_CENTER, X + 6, Y + 183, right);
}

// ── A missing parameter ─────────────────────────────────────────────────────

std::string ProbabilityApp::findProblem() const {
    const FindShape shape = finding();
    for (int i = 0; i < shape.count; ++i) switch (_findError[shape.fields[i]]) {
        case EntryError::EMPTY: return tr(S_E_MISSING);
        case EntryError::UNFINISHED: return tr(S_E_UNFINISHED);
        case EntryError::UNDEFINED: return tr(S_E_UNDEFINED);
        case EntryError::NONE: break;
    }
    const double* v = _findValue;
    switch (shape.trials ? _trials.status : _solved.status) {
        case st::SolveStatus::OK: return "";
        case st::SolveStatus::BAD_P: return tr(shape.trials ? S_X_TARGET : S_X_BAD_P);
        case st::SolveStatus::BAD_INPUT:
            if (!shape.trials && _solved.check.param == 1) return std::string(discrete() ? "k" : "x") + ":  " + checkText(_solved.check);
            if (!shape.trials && _solved.check.param == 0) return std::string(PARAM_SYMBOL[_kind][0]) + ":  " + checkText(_solved.check);
            if (!shape.trials) return std::string("σ:  ") + tr(S_E_POSITIVE);
            if (!(v[F_SECOND] >= 0 && v[F_SECOND] <= 1)) return "p:  " + format(tr(S_E_RANGE), "0", "1");
            return tr(S_X_SUCCESSES);
        case st::SolveStatus::WRONG_SIDE: return tr((v[F_P] < 0.5) != shape.right ? S_X_BELOW : S_X_ABOVE);
        case st::SolveStatus::AT_MEAN: return tr(S_X_AT_MEAN);
        case st::SolveStatus::NEEDS_MEAN: return tr(S_X_NEEDS_MEAN);
        case st::SolveStatus::NEVER: return tr(v[F_SECOND] == 0 ? S_X_NEVER_P : S_X_NEVER_1);
        case st::SolveStatus::TOO_MANY: return tr(S_X_TOO_MANY);
        case st::SolveStatus::OUTSIDE: return tr(S_X_OUTSIDE);
    }
    return "";
}

void ProbabilityApp::drawFind(lv_layer_t* layer, int X, int Y) {
    put(layer, menuText(MenuItem::FIND), 10, MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + TITLE_Y, X + 220);
    put(layer, LAW_NOTATION[_kind], 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + 220, Y + TITLE_Y, X + 302);
    // ◂ ▸: LEFT and RIGHT change what is asked.
    const int ax = X + lv_obj_get_x(_ask.obj()), ax2 = ax + lv_obj_get_width(_ask.obj()), ay = Y + FIND_ASK_Y + ASK_H / 2;
    sui::drawTriangle(layer, ax - 9, ay, ax - 4, ay - 4, ax - 4, ay + 4, ACCENT);
    sui::drawTriangle(layer, ax2 + 9, ay, ax2 + 4, ay - 4, ax2 + 4, ay + 4, ACCENT);
    const FindShape shape = finding();
    for (int i = 0; i < shape.count; ++i) {
        const int f = shape.fields[i], y = Y + FIND_Y + i * ITEM_PITCH;
        const bool focus = i == _findRow;
        const char* symbol = f == F_P ? (shape.trials ? "≥" : "P") : f == F_X ? (discrete() ? "k" : "x") : PARAM_SYMBOL[_kind][f];
        const char* meaning = f == F_X ? tr(shape.trials ? S_FIND_K : S_FIND_X) : f == F_P ? tr(shape.trials ? S_FIND_TARGET : S_FIND_P)
                                                                                           : paramMeaning(_kind, f);
        drawField(layer, X, y, symbol, meaning, _find[f], focus, _findError[f] != EntryError::NONE && !(focus && _typing));
    }
    const int right = X + sui::SCREEN_W - 7;
    const std::string problem = findProblem();
    if (!problem.empty()) {
        put(layer, "—", 20, sui::FAINT, LV_TEXT_ALIGN_CENTER, X + 6, Y + FIND_ANSWER_Y, right);
        put(layer, problem, 12, WARN_TEXT, LV_TEXT_ALIGN_CENTER, X + 2, Y + 168, X + sui::SCREEN_W - 3);
        return;
    }
    const std::string v = sui::fmt(findAnswer(), digits());
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + FIND_ANSWER_Y - 4, sui::RULE);
    put(layer, std::string(PARAM_SYMBOL[_kind][shape.param]) + " =", 20, TEXT, LV_TEXT_ALIGN_LEFT, X + 12, Y + FIND_ANSWER_Y, X + 70);
    drawNumber(layer, v, 20, ACCENT_DARK, X + 302 - numberWidth(v, 20), Y + FIND_ANSWER_Y);
    if (shape.trials) {   // enough, and one trial less is not
        const bool one = _trials.n <= std::max(1.0, _findValue[F_X]);
        const std::string at = plain(_trials.reached, 6), before = plain(_trials.before, 6);
        put(layer, one ? "P(X ≥ " + plain(_findValue[F_X], 7) + ") = " + at
                       : format(tr(S_FIND_STEP), plain(_trials.n, 7).c_str(), at.c_str(), plain(_trials.n - 1, 7).c_str(), before.c_str()),
            12, MUTED, LV_TEXT_ALIGN_CENTER, X + 2, Y + 168, X + sui::SCREEN_W - 3);
        return;
    }
    // How: the formula with the names of the fields, when there is one.
    std::string how = tr(S_FIND_NUMERIC);
    if (normalLaw()) {
        const double mu = shape.param ? _findValue[F_FIRST] : _solved.value, sigma = shape.param ? _solved.value : _findValue[F_SECOND];
        how = "z = " + plain((_findValue[F_X] - mu) / sigma, 8) + "      " + (shape.param ? "σ = (x − μ) / z" : "μ = x − z·σ");
    } else if (_kind == static_cast<int>(Kind::GEOMETRIC)) how = shape.right ? "p = 1 − P^(1 / (k − 1))" : "p = 1 − (1 − P)^(1 / k)";
    else if (_kind == static_cast<int>(Kind::EXPONENTIAL)) how = shape.right ? "λ = −ln(P) / x" : "λ = −ln(1 − P) / x";
    put(layer, how, 12, MUTED, LV_TEXT_ALIGN_LEFT, X + 12, Y + 168, right);
}

// ── Inverse ─────────────────────────────────────────────────────────────────

// ── aX + bY ─────────────────────────────────────────────────────────────────

std::string ProbabilityApp::sumName() const {
    std::string s;
    if (_sumValue[0] == 0 && _sumValue[1] == 0) return "0";
    for (int i = 0; i < 2; ++i) {
        const double v = _sumValue[i];
        if (v == 0) continue;   // 0X + 2Y is 2Y
        s += s.empty() ? (v < 0 ? "−" : "") : v < 0 ? " − " : " + ";
        if (std::fabs(v) != 1) s += plain(std::fabs(v), 6);
        s += i ? 'Y' : 'X';
    }
    return s;
}

std::string ProbabilityApp::sumTitle(int d) const { return modelText(_sumLaw.model, d); }

std::string numos::probui::modelText(const st::ProbModel& m, int d) {
    std::string s = std::string(LAW_PREFIX[static_cast<int>(m.kind)]) + "(";
    for (int i = 0; i < st::probParams(m.kind); ++i) s += (i ? ", " : "") + plain(m.par[i], d);
    return s + ")";
}

std::string ProbabilityApp::sumError() const {
    for (int i = 0; i < sumFields(); ++i) switch (_sumError[i]) {
        case EntryError::EMPTY: return tr(S_E_MISSING);
        case EntryError::UNFINISHED: return tr(S_E_UNFINISHED);
        case EntryError::UNDEFINED: return tr(S_E_UNDEFINED);
        case EntryError::NONE: break;
    }
    return _sumCheck.ok() ? "" : std::string(PARAM_SYMBOL[_kind][_sumCheck.param]) + ":  " + checkText(_sumCheck);
}

void ProbabilityApp::drawSum(lv_layer_t* layer, int X, int Y) {
    put(layer, "X ~ " + modelTitle(), 10, MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + TITLE_Y, X + 180);
    put(layer, tr(S_SUM_INDEPENDENT), 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + 180, Y + TITLE_Y, X + 302);
    for (int i = 0; i < sumFields(); ++i) {
        const bool focus = i == _sumRow, wrong = _sumError[i] != EntryError::NONE || (!_sumCheck.ok() && _sumCheck.param == i - 2);
        const std::string meaning = i < 2 ? format(tr(S_SUM_TIMES), i ? "Y" : "X") : format(tr(S_SUM_OF_Y), paramMeaning(_kind, i - 2));
        drawField(layer, X, Y + ITEMS_Y + i * ITEM_PITCH, i < 2 ? (i ? "b" : "a") : PARAM_SYMBOL[_kind][i - 2], meaning.c_str(), _sum[i], focus, wrong && !(focus && _typing));
    }
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + SUM_Y - 3, sui::RULE);
    const std::string error = sumError();
    const bool known = error.empty() && _sumLaw.law == st::SumLaw::KNOWN;
    const std::string name = error.empty() ? sumName() : "aX + bY";
    put(layer, name, 14, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + SUM_Y + 4, X + 150);
    if (known) {
        const int room = ROW_X2 - ROW_X1 - 10 - sui::textWidth(name.c_str(), face(14));
        std::string s;
        int px = 20;
        for (int d = digits(); d >= 4 && sui::textWidth((s = sumTitle(d)).c_str(), face(20)) > room; --d) {}
        for (int d = digits(); d >= 3 && sui::textWidth(s.c_str(), face(px)) > room; --d) { px = 14; s = sumTitle(d); }
        put(layer, s, px, ACCENT_DARK, LV_TEXT_ALIGN_RIGHT, X + ROW_X2 - room, Y + SUM_Y + (px == 20 ? 0 : 4), X + ROW_X2);
    } else put(layer, "—", 20, sui::FAINT, LV_TEXT_ALIGN_RIGHT, X + 200, Y + SUM_Y, X + ROW_X2);
    if (!error.empty()) { put(layer, error, 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + SUM_Y + 26, X + ROW_X2); return; }
    if (_sumLaw.law == st::SumLaw::CONSTANT) { put(layer, tr(S_SUM_ZERO), 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + SUM_Y + 26, X + ROW_X2); return; }
    // The mean, the variance and σ always follow, whatever the law.
    std::string part[3];
    int w[3];
    for (int d = 8; d >= 2; --d) {
        part[0] = std::string(tr(S_MEAN)) + " " + plain(_sumLaw.mean, d);
        part[1] = std::string(tr(S_VARIANCE)) + " " + plain(_sumLaw.variance, d);
        part[2] = "σ " + plain(_sumLaw.sd, d);
        int all = 0;
        for (int i = 0; i < 3; ++i) all += w[i] = sui::textWidth(part[i].c_str(), face(12));
        if (all <= ROW_X2 - ROW_X1 - 30) break;
    }
    const int y = Y + SUM_Y + 26, middle = (X + ROW_X1 + w[0] + X + ROW_X2 - w[2] - w[1]) / 2;
    put(layer, part[0], 12, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, y, X + ROW_X1 + w[0]);
    put(layer, part[1], 12, TEXT, LV_TEXT_ALIGN_LEFT, middle, y, middle + w[1]);
    put(layer, part[2], 12, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X2 - w[2] - 1, y, X + ROW_X2);
    std::string why = normalLaw() ? "μ = aμ₁ + bμ₂     σ² = a²σ₁² + b²σ₂²" : tr(binomialLaw() ? S_SUM_BINOMIAL : S_SUM_POISSON);
    if (_sumLaw.law == st::SumLaw::ONLY_SUM) why = tr(S_SUM_ONLY);
    if (_sumLaw.law == st::SumLaw::OTHER_P) why = tr(S_SUM_OTHER_P);
    if (_sumLaw.law == st::SumLaw::TOO_LARGE) why = tr(S_X_OUTSIDE);
    if (known && (_sumValue[0] == 0 || _sumValue[1] == 0)) why.clear();   // only one variable left: nothing was added
    if (!why.empty()) put(layer, why, 12, known ? MUTED : WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + SUM_Y + 43, X + ROW_X2);
}

void ProbabilityApp::drawInverse(lv_layer_t* layer, int X, int Y) {
    const int right = X + sui::SCREEN_W - 7;
    if (_pError != EntryError::NONE || !(_p >= 0 && _p <= 1)) {
        put(layer, "—", 20, sui::FAINT, LV_TEXT_ALIGN_CENTER, X + 6, Y + ANSWER_Y, right);
        const std::string why = _pError == EntryError::EMPTY ? tr(S_E_MISSING) : _pError == EntryError::UNFINISHED ? tr(S_E_UNFINISHED)
                                : _pError == EntryError::UNDEFINED ? tr(S_E_UNDEFINED) : format(tr(S_E_RANGE), "0", "1");
        put(layer, why, 12, WARN_TEXT, LV_TEXT_ALIGN_CENTER, X + 6, Y + NOTE_Y, right);
        return;
    }
    const Tail tail = this->tail();
    const bool two = twoValues(), outer = tail == Tail::OUTER;
    const double value = tail == Tail::RIGHT ? _inverse.lo : _inverse.hi;
    const int y = Y + ANSWER_Y - 3;
    if (!two) {
        const std::string v = sui::fmt(value, digits());
        const int lw = sui::textWidth(tr(S_VALUE), face(14));
        put(layer, tr(S_VALUE), 14, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, y + 4, X + ROW_X1 + lw + 1);
        put(layer, discrete() ? "k" : "x", 14, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1 + lw + 6, y + 4, X + 80);
        drawNumber(layer, v, 20, ACCENT_DARK, X + ROW_X2 - numberWidth(v, 20), y);
    } else {
        auto end = [&](double v, int d) { return discrete() && std::isinf(v) ? std::string("—") : sui::fmt(v, d); };
        std::string a = end(_inverse.lo, digits()), b = end(_inverse.hi, digits());
        const int half = 150, lw = sui::textWidth("b = ", face(20));
        const int px = lw + std::max(numberWidth(a, 20), numberWidth(b, 20)) <= half ? 20 : 14;
        const int l = sui::textWidth("b = ", face(px)), dy = px == 20 ? 0 : 5;
        for (int d = digits() - 1; d >= 4 && l + std::max(numberWidth(a, px), numberWidth(b, px)) > half; --d) {
            a = end(_inverse.lo, d);
            b = end(_inverse.hi, d);
        }
        const std::string* v[2] = {&a, &b};
        for (int i = 0; i < 2; ++i) {
            const int all = l + numberWidth(*v[i], px), x = X + 4 + i * 156 + (156 - all) / 2;
            put(layer, i ? "b = " : "a = ", px, MUTED, LV_TEXT_ALIGN_LEFT, x, y + dy, x + l);
            drawNumber(layer, *v[i], px, ACCENT_DARK, x + l, y + dy);
        }
    }
    const int d = std::min(digits(), 10);
    if (discrete() && (tail == Tail::LEFT || tail == Tail::RIGHT)) { drawSteps(layer, X, Y); return; }
    std::string line, second;
    const std::string each = plain((outer ? _p : 1 - _p) / 2, 8);
    if (outer && discrete()) {   // the critical region of a two-sided test
        const bool low = std::isfinite(_inverse.lo), high = std::isfinite(_inverse.hi);
        line = (low ? "P(X ≤ " + plain(_inverse.lo, 10) + ")" : std::string()) + (low && high ? " + " : "") + (high ? "P(X ≥ " + plain(_inverse.hi, 10) + ")" : std::string());
        line = line.empty() ? format(tr(S_OUTER_NOTE), each.c_str()) : line + " = " + plain(_inverse.reached, d);
        second = low && high ? format(tr(S_OUTER_NOTE), each.c_str()) : std::string(tr(S_OUTER_NONE));
    } else if ((!std::isfinite(_inverse.lo) && tail != Tail::LEFT) || (!std::isfinite(_inverse.hi) && tail != Tail::RIGHT)) line = tr(S_NO_END);
    else if (discrete()) {   // central: a discrete X rarely hits the probability exactly
        line = "P(" + plain(_inverse.lo, 10) + " ≤ X ≤ " + plain(_inverse.hi, 10) + ") = " + plain(_inverse.reached, d);
        second = format(tr(S_CENTRAL_NOTE), each.c_str());
    } else if (_model.kind == Kind::NORMAL) {
        const double z = (value - _model.par[0]) / _model.par[1];
        line = (two || outer ? "z = ±" : "z = ") + plain(z, d);
        if (outer) line += "   ·   " + format(tr(S_EACH_TAIL), each.c_str());
    } else if (outer) line = format(tr(S_EACH_TAIL), each.c_str());
    else if (!two) {
        line = (tail == Tail::LEFT ? "P(X ≥ " : "P(X ≤ ") + plain(value, 7) + ") = " + plain(1 - _p, d);
    } else line = format(tr(S_CENTRAL_NOTE), each.c_str());
    if (second.empty()) put(layer, line, 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + ROW_X1, Y + NOTE_Y, X + ROW_X2 - 1);
    else {
        put(layer, line, 10, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y1, right);
        put(layer, second, 10, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y2, right);
    }
}

// A discrete probability goes in steps: the value found and the one before it
// with what each gives, and which of them is closer to what was asked.
void ProbabilityApp::drawSteps(lv_layer_t* layer, int X, int Y) {
    const bool left = tail() == Tail::LEFT;
    const double k = left ? _inverse.hi : _inverse.lo;
    if (!std::isfinite(k)) {
        put(layer, tr(S_NO_END), 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + ROW_X1, Y + NOTE_Y, X + ROW_X2 - 1);
        return;
    }
    double lo, hi;
    st::probSupport(_model, lo, hi);
    const bool pair = k > lo;
    std::string cell[2];
    for (int d = std::min(digits(), 10); d >= 3; --d) {
        auto text = [&](double at, double p) { return (left ? "P(X ≤ " : "P(X ≥ ") + plain(at, 10) + ") = " + plain(p, d); };
        cell[0] = pair ? text(k - 1, _inverse.before) : std::string();
        cell[1] = text(k, _inverse.reached);
        if (sui::textWidth(cell[0].c_str(), face(10)) <= 146 && sui::textWidth(cell[1].c_str(), face(10)) <= 146) break;
    }
    put(layer, cell[0], 10, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y1, X + 155);
    put(layer, cell[1], 10, ACCENT_DARK, LV_TEXT_ALIGN_RIGHT, X + 158, Y + NOTE_Y1, X + ROW_X2 - 1);
    std::string note = format(tr(left ? S_STEP_LEFT : S_STEP_RIGHT), plain(_p, 6).c_str());
    if (pair && std::fabs(_inverse.before - _p) < std::fabs(_inverse.reached - _p)) note += format(tr(S_STEP_CLOSER), plain(k - 1, 10).c_str());
    else note += tr(S_STEP_CLOSEST);
    put(layer, note, 10, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + NOTE_Y2, X + sui::SCREEN_W - 7);
}

// ── Table ───────────────────────────────────────────────────────────────────

// The sheet of Statistics: header, zebra, column lines, and below the chosen
// row in full.
void ProbabilityApp::drawTable(lv_layer_t* layer, int X, int Y) {
    const std::string name = discrete() ? "k" : "x";
    const int top = Y + sui::CONTENT_Y - sui::TAB_Y, right = X + TABLE_X[3];
    const bool focusOn = _focus != Focus::TABS;
    for (int i = 0; i < TABLE_ROWS; ++i) {
        if (!_rows[i].valid) break;
        const int y = Y + TABLE_Y + i * sui::ROW_H;
        if ((_top + i) % 2) sui::drawBox(layer, X, y, right - 1, y + sui::ROW_H - 2, sui::ZEBRA, 0);
    }
    for (int c = 1; c < 4; ++c) sui::drawVLine(layer, X + TABLE_X[c], top, Y + TABLE_BOTTOM - 1, sui::RULE);
    sui::drawHLine(layer, X, right, Y + TABLE_Y - 1, sui::RULE);
    for (int i = 0; i < TABLE_ROWS; ++i) sui::drawHLine(layer, X, right - 1, Y + TABLE_Y + (i + 1) * sui::ROW_H - 1, sui::GRID);
    const std::string heads[3] = {name, discrete() ? "P(X = k)" : tr(S_DENSITY_COLUMN), "P(X ≤ " + name + ")"};
    for (int c = 0; c < 3; ++c)
        put(layer, heads[c], 12, focusOn ? ACCENT : TEXT, LV_TEXT_ALIGN_CENTER, X + TABLE_X[c] + 1, top + 1, X + TABLE_X[c + 1] - 1);
    for (int i = 0; i < TABLE_ROWS; ++i) {
        const TableRow& r = _rows[i];
        if (!r.valid) break;
        const int y = Y + TABLE_Y + i * sui::ROW_H;
        const bool focus = focusOn && _top + i == _sel;
        if (focus) sui::drawBox(layer, X + 1, y, right - 1, y + sui::ROW_H - 2, FOCUS_FILL, 3, 2, ACCENT);
        const double cells[3] = {r.x, r.mass, r.lower};
        for (int c = 0; c < 3; ++c) {
            const int room = TABLE_X[c + 1] - TABLE_X[c] - 12;
            std::string v;
            for (int d = std::min(digits(), 8); d >= 3; --d) if (sui::textWidth((v = sui::fmt(cells[c], d)).c_str(), face(14)) <= room) break;
            put(layer, v, 14, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_RIGHT, X + TABLE_X[c] + 6, y + 1, X + TABLE_X[c + 1] - 7);
        }
    }
    const double count = static_cast<double>(_last) - _first + 1;
    if (count > TABLE_ROWS) {   // where the window is, around the mean for unbounded supports
        const int track = TABLE_ROWS * sui::ROW_H - 2, h = 14;
        const double at = count < 1e6 ? (_top - static_cast<double>(_first)) / (count - TABLE_ROWS) : _first == _top ? 0 : 0.5;
        const int y = Y + TABLE_Y + static_cast<int>((track - h) * at);
        sui::drawBox(layer, X + sui::SCROLL_X, y, X + sui::SCROLL_X + 2, y + h - 1, sui::FAINT, 1);
    }
    // The value being typed, or the chosen row with every digit.
    sui::drawHLine(layer, X, X + sui::SCREEN_W - 1, Y + TABLE_BOTTOM, sui::RULE);
    const std::string model = pillText();
    const int mx = X + 313 - sui::textWidth(model.c_str(), face(12));
    std::string left = name + " = " + shown(_goto);
    if (!_typing) {
        const TableRow& r = _rows[_sel - _top];
        for (int d = digits(); d >= 4; --d)
            if (sui::textWidth((left = "P(X ≤ " + plain(r.x, 8) + ") = " + plain(r.lower, d)).c_str(), face(12)) < mx - X - 18) break;
    }
    put(layer, left, 12, _typing ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 6, Y + TABLE_BOTTOM + 3, mx - 8);
    if (_typing) {
        const int cx = X + 8 + sui::textWidth(left.c_str(), face(12));
        sui::drawBox(layer, cx, Y + TABLE_BOTTOM + 15, cx + 6, Y + TABLE_BOTTOM + 16, ACCENT, 0);
    }
    put(layer, model, 12, MUTED, LV_TEXT_ALIGN_LEFT, mx, Y + TABLE_BOTTOM + 3, X + 316);
}

// ── Details ─────────────────────────────────────────────────────────────────

void ProbabilityApp::drawDetails(lv_layer_t* layer, int X, int Y) {
    auto heading = [&](const std::string& t, int y) {
        const int w = sui::textWidth(t.c_str(), face(10));
        put(layer, t, 10, ACCENT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, y, X + ROW_X1 + w + 2);
        sui::drawHLine(layer, X + ROW_X1 + w + 6, X + ROW_X2, y + 6, sui::GRID);
    };
    const int track = 140, bar = Y + HEAD_RULE + 2 + (_page ? track / 2 : 0);   // two pages
    sui::drawBox(layer, X + sui::SCROLL_X, bar, X + sui::SCROLL_X + 2, bar + track / 2, sui::FAINT, 1);
    if (_page == 1) {
        heading(tr(S_GENERAL), Y + FORMULA_Y[0] - 11);
        heading(tr(S_WITH_VALUES) + (_shorter ? ":   " + askedText() : std::string()), Y + FORMULA_Y[1] - 11);
        return;
    }
    const st::ProbMoments m = st::probMoments(_model);
    int y = Y + HEAD_RULE + 2;
    auto line = [&](const std::string& label, const std::string& symbol, const std::string& value, bool number = true) {
        const int w = sui::textWidth(label.c_str(), face(12));
        put(layer, label, 12, TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, y + 1, X + ROW_X1 + w + 1);
        put(layer, symbol, 12, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1 + w + 6, y + 1, X + 200);
        if (number) drawNumber(layer, value, 14, TEXT, X + ROW_X2 - numberWidth(value, 14), y);
        else put(layer, value, 12, MUTED, LV_TEXT_ALIGN_RIGHT, X + ROW_X1 + w + 12, y + 1, X + ROW_X2 - 1);
        y += sui::LINE_H;
    };
    auto moment = [&](Str label, const char* symbol, double v, const char* needs) {
        if (std::isnan(v)) line(tr(label), "", format(tr(S_UNDEFINED), needs), false);
        else line(tr(label), symbol, sui::fmt(v, digits()));
    };
    const char* n1 = _model.kind == Kind::FISHER ? "d₂ > 2" : "ν > 1";
    const char* n2 = _model.kind == Kind::FISHER ? "d₂ > 4" : "ν > 2";
    heading(tr(S_H_CENTER), y + 3);
    y += sui::LINE_H;
    moment(S_MEAN, "μ", m.mean, n1);
    moment(S_VARIANCE, "σ²", m.variance, n2);
    moment(S_SD, "σ", m.sd, n2);
    heading(tr(S_H_VALUES), y + 3);
    y += sui::LINE_H;
    double lo, hi;
    st::probSupport(_model, lo, hi);
    std::string values;
    if (discrete()) {
        values = plain(lo, 10);
        if (hi > lo) values += ", " + plain(lo + 1, 10);
        if (hi > lo + 2) values += ", …";
        if (std::isfinite(hi) && hi > lo + 1) values += ", " + plain(hi, 10);
    } else if (!std::isfinite(lo)) values = "−∞ < x < ∞";
    else if (!std::isfinite(hi)) values = "x ≥ " + plain(lo);
    else values = plain(lo) + " ≤ x ≤ " + plain(hi);
    line(tr(S_VALUES), "", values, false);
    if (_model.kind == Kind::NORMAL) {   // the bounds of the question, standardized
        for (int i : {interval() ? A : K, B}) {
            if (i == B && !interval()) break;
            if (_boundError[i] != EntryError::NONE) continue;
            line(format(tr(S_Z_OF), plain(_bound[i], 10).c_str()), "", sui::fmt((_bound[i] - _model.par[0]) / _model.par[1], digits()));
        }
    }
    // What X and the parameters mean, where there is room (always in Parameters).
    if (y <= Y + 158) put(layer, lawConvention(_kind), 12, MUTED, LV_TEXT_ALIGN_LEFT, X + ROW_X1, Y + 163, X + ROW_X2, 2);
}

namespace {

// ── Formula building ────────────────────────────────────────────────────────
void append(NodeRow*) {}
template <class... Rest>
void append(NodeRow* row, NodePtr first, Rest... rest) {
    row->appendChild(std::move(first));
    append(row, std::move(rest)...);
}
template <class... Parts>
NodePtr rowOf(Parts... parts) {
    auto row = makeRow();
    append(static_cast<NodeRow*>(row.get()), std::move(parts)...);
    return row;
}
NodePtr num(const std::string& s) { return makeNumber(s); }
NodePtr var(char c) { return makeVariable(c); }
NodePtr sym(const char* s) { return makeSymbol(s); }
NodePtr word(const char* s) { return std::make_unique<NodeSymbol>(s, true); }
NodePtr op(OpKind k) { return isRelation(k) ? makeRelation(k) : makeOperator(k); }
template <class... Parts> NodePtr par(Parts... parts) { return makeParen(rowOf(std::move(parts)...)); }
NodePtr frac(NodePtr a, NodePtr b) { return makeFraction(rowOf(std::move(a)), rowOf(std::move(b))); }
NodePtr power(NodePtr base, NodePtr exponent) { return makePower(rowOf(std::move(base)), rowOf(std::move(exponent))); }
NodePtr sub(NodePtr base, NodePtr index) { return makeSubscript(rowOf(std::move(base)), rowOf(std::move(index))); }
NodePtr choose(NodePtr n, NodePtr k) { return rowOf(var('C'), par(std::move(n), num(", "), std::move(k))); }
NodePtr gammaOf(NodePtr a) { return rowOf(word("Γ"), makeParen(rowOf(std::move(a)))); }
NodePtr eq() { return op(OpKind::Eq); }
NodePtr minus() { return op(OpKind::Sub); }
NodePtr slash() { return sym("/"); }

NodePtr result(double v) {
    std::string s = sui::fmt(v, 8);
    const size_t e = s.find('e');
    if (e == std::string::npos) return num(s);
    return rowOf(num(s.substr(0, e)), op(OpKind::Mul), makePower(rowOf(num("10")), rowOf(num(s.substr(e + 1)))));
}

}  // namespace

// P(X ≤ 6), as text.
std::string ProbabilityApp::askedText() const {
    const Question q = question();
    if (interval()) {
        const char* o = q == Question::BETWEEN ? " ≤ " : " < ";
        return "P(" + plain(_bound[A], 10) + o + "X" + o + plain(_bound[B], 10) + ")";
    }
    const char* o = q == Question::LE ? " ≤ " : q == Question::LT ? " < " : q == Question::GE ? " ≥ " : q == Question::GT ? " > " : " = ";
    return std::string("P(X") + o + plain(_bound[K], 10) + ")";
}

// Two lines: the formula with its letters and the same one with the values of
// this question. Built only when the page is opened. When the second would
// need the smallest faces its question moves to the heading; when it does not
// fit even then, its result goes.
void ProbabilityApp::buildFormula() {
    constexpr int TRIES[4][2] = {{0, 1}, {1, 1}, {1, 2}, {2, 3}};   // what to leave out, smallest faces allowed
    for (const auto& t : TRIES) {
        _shorter = t[0];
        composeFormula(_shorter);
        int used = 0;
        for (int i = 0; i < 2; ++i) {
            _formula[i].setExpression(static_cast<NodeRow*>(_formulaNode[i].get()), nullptr);
            used = fitCanvas(_formula[i], _formulaNode[i].get());
        }
        if (used <= t[1]) return;
    }
}

void ProbabilityApp::composeFormula(int shorter) {
    for (int i = 0; i < 2; ++i) {
        _formula[i].clearHighlightNode();
        _formula[i].setExpression(nullptr, nullptr);
        _formulaNode[i].reset();
    }
    const Law& l = law();
    const double* p = _model.par;
    // A parameter as typed ("1/6"), in parentheses when it is an expression or negative.
    auto value = [&](int i, bool alone = false) {
        const Entry& e = l.par[i];
        bool simple = e.len > 0 && e.len <= 9;
        for (int j = 0; j < e.len; ++j) simple = simple && ((e.text[j] >= '0' && e.text[j] <= '9') || e.text[j] == '.');
        const std::string s = e.len <= 10 ? shown(e) : plain(p[i], 8);
        if (simple || alone || (e.len > 9 && p[i] >= 0)) return num(s);
        return par(num(s));
    };
    auto n = [&](double v) { return num(plain(v, 10)); };
    const Question q = question();
    double from = 0, to = 0;
    const int one = interval() ? A : K;
    const bool good = _boundError[one] == EntryError::NONE && (!interval() || _boundError[B] == EntryError::NONE);
    if (discrete() && good) {
        st::probCovered(_model, q, _bound[one], _bound[B], from, to);
        double lo, hi;
        st::probSupport(_model, lo, hi);
        from = std::max(from, lo);
        to = std::min(to, hi);
    }
    NodePtr general, filled;
    auto equals = [&]() { return shorter < 2 ? rowOf(eq(), result(_answer.value)) : makeRow(); };
    auto asked = [&]() -> NodePtr {   // P(X ≤ 6)
        if (shorter) return makeRow();
        if (interval()) {
            const OpKind o = q == Question::BETWEEN ? OpKind::Le : OpKind::Lt;
            return rowOf(var('P'), par(n(_bound[A]), op(o), var('X'), op(o), n(_bound[B])));
        }
        const OpKind o = q == Question::LE ? OpKind::Le : q == Question::LT ? OpKind::Lt : q == Question::GE ? OpKind::Ge
                         : q == Question::GT ? OpKind::Gt : OpKind::Eq;
        return rowOf(var('P'), par(var('X'), op(o), n(_bound[one])));
    };
    if (discrete()) {
        const bool single = from == to;
        auto k = [&]() { return single ? n(from) : var('k'); };
        // The mass with letters (true) or values (false).
        auto mass = [&](bool letters) -> NodePtr {
            auto P = [&](int i) { return letters ? var(PARAM_SYMBOL[_kind][i][0]) : value(i); };
            auto bare = [&](int i) { return letters ? var(PARAM_SYMBOL[_kind][i][0]) : value(i, true); };
            auto kk = [&]() { return letters ? var('k') : k(); };
            auto diff = [&](NodePtr a, double av, NodePtr b, double bv) -> NodePtr {   // a − b, computed when both are known
                if (!letters && single) return n(av - bv);
                return rowOf(std::move(a), minus(), std::move(b));
            };
            switch (_model.kind) {
                case Kind::BINOMIAL:
                    return rowOf(choose(bare(0), kk()), power(P(1), kk()), power(par(num("1"), minus(), bare(1)), diff(bare(0), p[0], kk(), from)));
                case Kind::GEOMETRIC:
                    return rowOf(power(par(num("1"), minus(), bare(0)), diff(kk(), from, num("1"), 1)), sym("·"), P(0));
                case Kind::HYPERGEOMETRIC:
                    return frac(rowOf(choose(bare(1), kk()), choose(letters ? rowOf(bare(0), minus(), bare(1)) : n(p[0] - p[1]),
                                                                    diff(bare(2), p[2], kk(), from))),
                                choose(bare(0), bare(2)));
                case Kind::POISSON: {
                    auto lambda = [&](bool base) { return letters ? sym("λ") : value(0, !base); };
                    return frac(rowOf(power(lambda(true), kk()), power(var('e'), rowOf(minus(), lambda(false)))), rowOf(kk(), num("!")));
                }
                default:   // negative binomial
                    return rowOf(choose(diff(kk(), from, num("1"), 1), letters ? rowOf(bare(0), minus(), num("1")) : n(p[0] - 1)),
                                 power(P(1), bare(0)), power(par(num("1"), minus(), bare(1)), diff(kk(), from, bare(0), p[0])));
            }
        };
        general = rowOf(var('P'), par(var('X'), eq(), var('k')), eq(), mass(true));
        if (!good) filled = rowOf(num("—"));
        else if (from > to) filled = rowOf(asked(), eq(), num("0"));
        else if (single) filled = rowOf(asked(), eq(), mass(false), equals());
        else filled = rowOf(asked(), eq(), makeSummation(rowOf(num(" "), var('k'), eq(), n(from)),
                                                         rowOf(num(" "), num(std::isfinite(to) ? plain(to, 10) : "∞")),   // a space: ∑ is narrow
                                                         mass(false)), equals());
    } else if (_model.kind == Kind::NORMAL || _model.kind == Kind::UNIFORM || _model.kind == Kind::EXPONENTIAL ||
               _model.kind == Kind::WEIBULL || _model.kind == Kind::LOGNORMAL) {
        // A closed form (Φ for the normal), written for the question asked.
        const bool lower = q == Question::LE, upper = q == Question::GE, two = interval();
        const bool logs = _model.kind == Kind::LOGNORMAL, weibull = _model.kind == Kind::WEIBULL;
        // P(X ≤ x), or P(X ≥ x) for the two with e; X() writes x.
        auto at = [&](bool letters, auto X) -> NodePtr {
            if (_model.kind == Kind::NORMAL || logs)
                return rowOf(word("Φ"), par(frac(rowOf(logs ? rowOf(word("ln"), par(X())) : X(), minus(), letters ? sym("μ") : value(0)), letters ? sym("σ") : value(1, true))));
            if (_model.kind == Kind::UNIFORM)
                return frac(rowOf(X(), minus(), letters ? var('a') : value(0)),
                            rowOf(letters ? var('b') : value(1, true), minus(), letters ? var('a') : value(0)));
            if (weibull) return power(var('e'), rowOf(minus(), power(par(X(), slash(), letters ? sym("η") : value(1)), letters ? sym("β") : value(0, true))));
            return power(var('e'), rowOf(minus(), letters ? sym("λ") : value(0), letters ? X() : par(X())));
        };
        auto cdf = [&](bool letters, char letter, double x) { return at(letters, [&]() { return letters ? var(letter) : n(x); }); };
        const bool ex = _model.kind == Kind::EXPONENTIAL || weibull;
        auto body = [&](bool letters) -> NodePtr {
            if (two) {
                if (_model.kind == Kind::UNIFORM && letters)
                    return frac(rowOf(sub(var('x'), num("2")), minus(), sub(var('x'), num("1"))), rowOf(var('b'), minus(), var('a')));
                if (_model.kind == Kind::UNIFORM)
                    return frac(rowOf(n(_bound[B]), minus(), n(_bound[A])), rowOf(value(1, true), minus(), value(0)));
                if (letters) {   // x₁ and x₂ are the two bounds
                    auto z = [&](const char* i) { return at(true, [&]() { return sub(var('x'), num(i)); }); };
                    return ex ? rowOf(z("1"), minus(), z("2")) : rowOf(z("2"), minus(), z("1"));
                }
                return ex ? rowOf(cdf(false, 'x', _bound[A]), minus(), cdf(false, 'x', _bound[B]))
                          : rowOf(cdf(false, 'x', _bound[B]), minus(), cdf(false, 'x', _bound[A]));
            }
            if (ex == upper) return cdf(letters, 'x', _bound[K]);
            return rowOf(num("1"), minus(), cdf(letters, 'x', _bound[K]));
        };
        if (!lower && !upper && !two) {   // P(X = x)
            general = rowOf(var('P'), par(var('X'), eq(), var('x')), eq(), num("0"));
            filled = rowOf(asked(), eq(), num("0"));
        } else {
            const OpKind o = lower ? OpKind::Le : OpKind::Ge;
            general = two ? rowOf(var('P'), par(sub(var('x'), num("1")), op(OpKind::Le), var('X'), op(OpKind::Le), sub(var('x'), num("2"))), eq(), body(true))
                          : rowOf(var('P'), par(var('X'), op(o), var('x')), eq(), body(true));
            double lo, hi;
            st::probSupport(_model, lo, hi);
            // Outside the values X can take the formula does not hold: only the result.
            const auto beyond = [&](double x) { return x < lo || x > hi || (logs && x <= 0); };
            const bool plainly = good && (two ? beyond(_bound[A]) || beyond(_bound[B]) || _bound[A] > _bound[B] : beyond(_bound[K]));
            filled = !good ? rowOf(num("—")) : plainly ? rowOf(asked(), eq(), result(_answer.value)) : rowOf(asked(), eq(), body(false), equals());
        }
    } else {   // t, χ², F, gamma and beta: the density; the probability is the area under it
        auto density = [&](bool letters) -> NodePtr {
            if (_model.kind == Kind::STUDENT) {
                auto v = [&]() { return letters ? sym("ν") : value(0, true); };
                NodePtr top = letters ? rowOf(par(v(), op(OpKind::Add), num("1")), slash(), num("2")) : n((p[0] + 1) / 2);
                NodePtr half = letters ? rowOf(v(), slash(), num("2")) : n(p[0] / 2);
                NodePtr exponent = letters ? rowOf(minus(), par(v(), op(OpKind::Add), num("1")), slash(), num("2")) : rowOf(minus(), n((p[0] + 1) / 2));
                return rowOf(frac(gammaOf(std::move(top)), rowOf(makeRoot(rowOf(v(), sym("π"))), gammaOf(std::move(half)))),
                             power(par(num("1"), op(OpKind::Add), frac(power(var('x'), num("2")), v())), std::move(exponent)));
            }
            if (_model.kind == Kind::CHI2) {
                auto half = [&](double less) -> NodePtr {
                    if (!letters) return n(p[0] / 2 - less);
                    return less ? rowOf(sym("ν"), slash(), num("2"), minus(), num("1")) : rowOf(sym("ν"), slash(), num("2"));
                };
                return frac(rowOf(power(var('x'), half(1)), power(var('e'), rowOf(minus(), var('x'), slash(), num("2")))),
                            rowOf(power(num("2"), half(0)), gammaOf(half(0))));
            }
            if (_model.kind == Kind::GAMMA || _model.kind == Kind::BETA) {
                auto P = [&](int i, bool alone) -> NodePtr { return letters ? sym(PARAM_SYMBOL[_kind][i]) : value(i, alone); };
                auto less = [&](int i) -> NodePtr { return letters ? rowOf(P(i, true), minus(), num("1")) : n(p[i] - 1); };
                if (_model.kind == Kind::BETA)
                    return frac(rowOf(power(var('x'), less(0)), power(par(num("1"), minus(), var('x')), less(1))),
                                rowOf(word("B"), par(P(0, true), num(", "), P(1, true))));
                return frac(rowOf(power(P(1, false), P(0, true)), power(var('x'), less(0)), power(var('e'), rowOf(minus(), P(1, false), var('x')))),
                            gammaOf(P(0, true)));
            }
            auto d = [&](int i) -> NodePtr { return letters ? sub(var('d'), num(i ? "2" : "1")) : value(i, true); };
            auto h = [&](int i) -> NodePtr { return letters ? rowOf(d(i), slash(), num("2")) : n(p[i] / 2); };
            NodePtr sum = letters ? par(d(0), op(OpKind::Add), d(1)) : nullptr;
            NodePtr last = letters ? rowOf(minus(), std::move(sum), slash(), num("2")) : rowOf(minus(), n((p[0] + p[1]) / 2));
            NodePtr ratio = frac(d(0), d(1));
            return rowOf(frac(rowOf(power(par(std::move(ratio)), h(0)), power(var('x'), letters ? rowOf(h(0), minus(), num("1")) : n(p[0] / 2 - 1))),
                              rowOf(word("B"), par(h(0), num(", "), h(1)))),
                         power(par(num("1"), op(OpKind::Add), rowOf(frac(d(0), d(1)), var('x'))), std::move(last)));
        };
        general = rowOf(var('f'), par(var('x')), eq(), density(true));
        filled = rowOf(var('f'), par(var('x')), eq(), density(false));
    }
    _formulaNode[0] = std::move(general);
    _formulaNode[1] = std::move(filled);
}

// ── Tools menu ──────────────────────────────────────────────────────────────

void ProbabilityApp::drawOverlay(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_overlay || !_menuOpen) return;
    lv_area_t a;
    lv_obj_get_coords(_overlay, &a);
    if (_storing) {
        double v = 0;
        storable(v);
        const bool two = _view == View::INVERSE && twoValues();
        const std::string value = (two ? (_storeWhich ? "b = " : "a = ") : "") + plain(v, digits());
        put(layer, format(tr(S_STORE_IN), value.c_str()), 10, MUTED, LV_TEXT_ALIGN_LEFT, a.x1 + 10, a.y1 + TITLE_Y, a.x1 + 311);
        for (int i = 0; i < 7; ++i) {   // Ans, A … F with what they hold now
            const int y = a.y1 + ITEMS_Y + i * ITEM_PITCH;
            const bool focus = i == _menuRow;
            if (focus) sui::drawBox(layer, a.x1 + 4, y, a.x1 + 309, y + ITEM_H - 1, FOCUS_FILL, 4, 2, ACCENT);
            const ExactVal now = VariableManager::instance().getVariable(i ? static_cast<char>('A' + i - 1) : VAR_ANS);
            put(layer, i ? std::string(1, static_cast<char>('A' + i - 1)) : "Ans", 14, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, a.x1 + 12, y + 2, a.x1 + 80);
            put(layer, now.ok ? plain(now.toDouble(), 8) : "…", 12, MUTED, LV_TEXT_ALIGN_RIGHT, a.x1 + 100, y + 3, a.x1 + 302);
        }
        return;
    }
    MenuItem items[MAX_MENU];
    const int n = menuItems(items);
    put(layer, tr(S_MENU) + std::string("  ·  ") + (eventsView() ? std::string(tr(S_EVENTS)) : _view == View::MULTI ? tr(S_MULTI) : _view == View::PARAMS ? lawName(_kind) : pillText()), 10, MUTED, LV_TEXT_ALIGN_LEFT, a.x1 + 10, a.y1 + TITLE_Y, a.x1 + 300);
    for (int i = 0; i < n; ++i) {
        const int y = a.y1 + ITEMS_Y + i * ITEM_PITCH;
        const bool focus = i == _menuRow;
        if (focus) sui::drawBox(layer, a.x1 + 4, y, a.x1 + 309, y + ITEM_H - 1, FOCUS_FILL, 4, 2, ACCENT);
        put(layer, menuText(items[i]), 14, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, a.x1 + 12, y + 2, a.x1 + 260);
        const char* key = menuKey(items[i]);
        if (key) put(layer, key, 10, MUTED, LV_TEXT_ALIGN_RIGHT, a.x1 + 262, y + 5, a.x1 + 302);
    }
}

std::string ProbabilityApp::menuText(MenuItem item) const {
    switch (item) {
        case MenuItem::PARAMS: return tr(S_M_PARAMS);
        case MenuItem::CALC: return tr(S_TAB_CALC);
        case MenuItem::LIST: return tr(S_M_LIST);
        case MenuItem::FIND: {   // "Find μ or σ", "Find λ"
            std::string what = PARAM_SYMBOL[_kind][finding().param];
            if (normalLaw() || binomialLaw()) what = std::string(PARAM_SYMBOL[_kind][0]) + tr(S_OR) + PARAM_SYMBOL[_kind][1];
            return format(tr(S_M_FIND), what.c_str());
        }
        case MenuItem::APPROX: return tr(approxMethods(_kind) > 1 ? S_M_APPROX : S_M_APPROX_BINOMIAL);
        case MenuItem::SUM: return tr(S_M_SUM);
        case MenuItem::DATA: return tr(S_M_DATA);
        case MenuItem::SAMPLE: return tr(S_M_SAMPLE);
        case MenuItem::STORE: return tr(S_M_STORE);
        case MenuItem::ALL: return tr(S_M_ALL);
        case MenuItem::MORE: return tr(S_MU_MORE);
        case MenuItem::FEWER: return tr(S_MU_FEWER);
        case MenuItem::BRANCHES: return format(tr(S_M_BRANCHES), 5 - _events[0].branches);
        case MenuItem::USE:
            if (_view == View::SUM) return format(tr(S_M_USE), sumTitle(6).c_str());
            if (_view == View::DATA) {
                st::ProbModel fit;
                return dataFit(fit) ? format(tr(S_M_USE), modelText(fit, 6).c_str()) : "";
            }
            return format(tr(S_M_USE), (std::string(PARAM_SYMBOL[_kind][finding().param]) + " = " + plain(findAnswer(), 10)).c_str());
    }
    return "";
}

const char* ProbabilityApp::menuKey(MenuItem item) const { return item == MenuItem::STORE ? "STO" : nullptr; }

// ════════════════════════════════════════════════════════════════════════════
// Emulator checks
// ════════════════════════════════════════════════════════════════════════════

bool ProbabilityApp::debugCheck(const std::string& query, std::string& detail) {
    std::istringstream in(query);
    std::string what, want;
    in >> what;
    if (_laws.empty()) { detail = "not open"; return false; }
    auto expect = [&](const std::string& actual) {   // '_' stands for a space
        in >> want;
        std::replace(want.begin(), want.end(), '_', ' ');
        detail = actual;
        return want == actual;
    };
    auto number = [&](double actual, double tolerance = 1e-10) {
        in >> want;
        char buf[40];
        std::snprintf(buf, sizeof(buf), "%.15g", actual);
        detail = buf;
        if (std::isnan(actual)) { detail = "undefined"; return want == detail; }
        double w = std::strtod(want.c_str(), nullptr);
        double t;
        if (in >> t) tolerance = t;
        if (std::isinf(actual) || std::isinf(w)) return actual == w;
        return w == 0 ? std::fabs(actual) <= tolerance : std::fabs(actual - w) <= tolerance * std::fabs(w);
    };
    static const char* const views[] = {"list", "params", "calc", "inverse", "table", "details", "find", "approx", "sum", "data", "sample", "multi", "events", "tree", "bayes", "count", "all"};
    static const char* const kinds[] = {"binomial", "geometric", "hypergeometric", "poisson", "negbinomial", "uniform",
                                        "exponential", "normal", "student", "chi2", "fisher", "gamma", "beta", "weibull", "lognormal"};
    static const char* const questions[] = {"le", "lt", "ge", "gt", "between", "open", "equal"};
    static const char* const errors[] = {"none", "missing", "whole", "range", "positive", "zero", "kn", "drawn", "order", "narrow", "large"};
    if (what == "view") return expect(_storing ? "store" : _menuOpen ? "menu" : views[static_cast<int>(_view)]);
    if (what == "kind") return expect(onEvents() ? "events" : onMulti() ? "multinomial" : kinds[_kind]);
    if (what == "multi") return debugMulti(in, detail);
    if (what == "events") return debugEvents(in, detail);
    if (what == "data") return debugData(in, detail);
    if (what == "question") return expect(questions[static_cast<int>(question())]);
    if (what == "tail") return expect(law().tail == 0 ? "left" : law().tail == 1 ? "right" : law().tail == 2 ? "central" : "outer");
    if (what == "typing") return expect(_typing ? (activeEntry().len ? activeEntry().text : "empty") : "none");
    if (what == "row") return expect(std::to_string((_view == View::FIND ? _findRow : _row) + 1));
    if (what == "focus") return expect(_focus == Focus::TABS ? "tabs" : _focus == Focus::ASK ? "ask" : "bound");
    if (what == "end") return expect(_end ? "b" : "a");
    if (what == "page") return expect(std::to_string(_page + 1));
    if (what == "title") return expect(modelTitle());
    if (what == "footer") return expect(lv_label_get_text(_footer));
    if (what == "param") { int i = 0; in >> i; return i >= 1 && i <= 3 && number(_model.par[i - 1]); }
    if (what == "text") { int i = 0; in >> i; return i >= 1 && i <= 3 && expect(law().par[i - 1].len ? law().par[i - 1].text : "empty"); }
    if (what == "error") {   // error N none|missing|unfinished|undefined|…: of parameter N
        int i = 0;
        in >> i;
        if (i < 1 || i > 3) return false;
        const EntryError e = _parError[i - 1];
        if (e != EntryError::NONE) return expect(e == EntryError::EMPTY ? "missing" : e == EntryError::UNFINISHED ? "unfinished" : "undefined");
        return expect(_check.param == i - 1 ? errors[static_cast<int>(_check.error)] : "none");
    }
    if (what == "bound") { in >> want; return number(_bound[want == "a" ? A : want == "b" ? B : K]); }
    if (what == "result") return number(_answer.value);
    if (what == "complement") return number(_answer.complement);
    if (what == "p") return number(_p);
    if (what == "lo") return number(_inverse.lo);
    if (what == "hi") return number(_inverse.hi);
    if (what == "reached") return number(_inverse.reached);
    if (what == "before") return number(_inverse.before);
    if (what == "method") { static const char* const names[] = {"corrected", "plain", "poisson", "binomial"}; return expect(names[static_cast<int>(approxMethod())]); }
    if (what == "reliable") return expect(_approx.reliable ? "yes" : "no");
    if (what == "mean") return number(st::probMoments(_model).mean);
    if (what == "variance") return number(st::probMoments(_model).variance);
    if (what == "sd") return number(st::probMoments(_model).sd);
    if (what == "tablerow") {   // tablerow N x mass lower
        int i = 0;
        double x, m, c;
        in >> i >> x >> m >> c;
        if (i < 1 || i > TABLE_ROWS || !_rows[i - 1].valid) { detail = "no such row"; return false; }
        const TableRow& r = _rows[i - 1];
        detail = format("%.12g %.12g %.12g", r.x, r.mass, r.lower);
        auto near = [](double a, double b) { return std::fabs(a - b) <= 1e-9 * std::max(std::fabs(b), 1e-300); };
        return near(r.x, x) && near(r.mass, m) && near(r.lower, c);
    }
    if (what == "selected") return number(_rows[_sel - _top].x);
    if (what == "found") return number(findProblem().empty() ? findAnswer() : NAN);
    if (what == "problem") {   // of the missing parameter
        static const char* const names[] = {"none", "badp", "input", "side", "atmean", "needsmean", "never", "many", "outside"};
        return expect(names[static_cast<int>(finding().trials ? _trials.status : _solved.status)]);
    }
    if (what == "reachedn") return number(_trials.reached);
    if (what == "stored") {   // stored A 0.128: a variable, or # for Ans
        char name = 0;
        in >> name;
        return number(VariableManager::instance().getVariable(name).toDouble(), 1e-14);
    }
    if (what == "exact") return number(_approx.exact);
    if (what == "approx") return number(_approx.approx);
    if (what == "sum") {   // sum name|law|mean|variance|sd|row|status …
        static const char* const names[] = {"known", "constant", "onlysum", "otherp", "large"};
        in >> what;
        if (what == "name") return expect(sumName());
        if (what == "law") return expect(_sumOk && _sumLaw.law == st::SumLaw::KNOWN ? sumTitle(12) : "none");
        if (what == "row") return expect(std::to_string(_sumRow + 1));
        if (what == "status") return expect(_sumOk ? names[static_cast<int>(_sumLaw.law)] : "error");
        return number(!_sumOk ? NAN : what == "mean" ? _sumLaw.mean : what == "sd" ? _sumLaw.sd : _sumLaw.variance);
    }
    if (what == "curve") return expect(_curveReady ? "ready" : "pending");
    if (what == "region") {   // how many bars are inside the question
        double from = 0, to = 0;
        st::probCovered(_model, question(), _bound[interval() ? A : K], _bound[B], from, to);
        return expect(std::to_string(static_cast<long>(to < from ? 0 : to - from + 1)));
    }
#ifdef NATIVE_SIM
    if (what == "layout") {   // redraws the whole screen and inspects every text
        lv_obj_update_layout(_screen);
        auditReset(PANEL_Y);
        lv_obj_invalidate(_screen);
        lv_refr_now(nullptr);
        std::string extra;
        for (MathCanvas* c : {&_ask, &_formula[0], &_formula[1]}) {
            if (!c->obj() || lv_obj_has_flag(c->obj(), LV_OBJ_FLAG_HIDDEN)) continue;
            lv_area_t box;
            lv_obj_get_coords(c->obj(), &box);
            auditBox("formula", box.x1, box.y1 + 3 - PANEL_Y, box.x2, box.y2 - 3 - PANEL_Y);
            if (c->hasHorizontalOverflow()) extra += "formula wider than the screen; ";
            if (c->hasVerticalOverflow()) extra += "formula taller than its box; ";
            for (uint32_t letter : {0x2211u, 0x393u, 0x3A6u, 0x3B1u, 0x3B2u, 0x3B7u, 0x3BBu, 0x3BCu, 0x3BDu, 0x3C0u, 0x3C3u, 0x221Eu, 0x2264u, 0x2212u, 0x21u, 0x2Fu, 0x2014u}) {
                lv_font_glyph_dsc_t d;
                const lv_font_t* from = nullptr;
                const uint32_t cp = letter == 0x2211 ? 0xE040 : letter;   // ∑ is drawn from its large form
                for (const lv_font_t* f : {static_cast<const lv_font_t*>(&stix_math_18), formulaFace14(), static_cast<const lv_font_t*>(&stix_math_12)})
                    if (!ui::mathTextGlyph(f, cp, 0, d, from) || !d.box_w) extra += "no U+" + format("%04X", static_cast<unsigned>(letter)) + " for formulas; ";
            }
        }
        const int hintWidth = sui::textWidth(hint(), face(10));
        if (hintWidth > 308) extra += "footer " + std::to_string(hintWidth) + " px; ";
        const int problems = auditProblems(detail);
        detail += extra;
        return problems == 0 && extra.empty();
    }
#endif
    detail = "unknown query";
    return false;
}
