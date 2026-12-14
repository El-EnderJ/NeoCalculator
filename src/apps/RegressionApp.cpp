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

/**
 * RegressionApp.cpp — Regression analysis application (REGRESSION-APP-REVAMP-01).
 *
 * Pixel budget (inclusive): shared header y=0..24, tab strip y=26..47 with a
 * rule at y=48, content y=52..219, footer y=224..236. Nothing overlaps: the
 * Data table, the Equation content and the Graph content share the content
 * band and only one is visible at a time.
 */

#include "RegressionApp.h"
#include "../ui/TutorFonts.h"
#include "../fonts/StixMathFont.h"
#include "../math/CalculationFormat.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

using namespace vpam;

namespace {
constexpr uint32_t ACCENT      = 0xBF360C;   // MainMenu Regression brown-red
constexpr uint32_t ACCENT_DARK = 0x8D2A0B;
constexpr uint32_t FOCUS_FILL  = 0xFBE9E7;
constexpr uint32_t TYPING_FILL = 0xFFE0D6;
constexpr uint32_t SURFACE     = 0xF5F5F5;
constexpr uint32_t RULE        = 0xE0E0E0;
constexpr uint32_t TEXT        = 0x333333;
constexpr uint32_t MUTED       = 0x757575;
constexpr uint32_t FAINT       = 0xBDBDBD;
constexpr uint32_t CURVE       = 0x1565C0;
constexpr uint32_t GRID        = 0xEEEEEE;
constexpr uint32_t AXIS        = 0x9E9E9E;

constexpr int SCREEN_W = 320;
constexpr int TAB_Y = 26, TAB_H = 22, TAB_W = 106;
constexpr int CONTENT_Y = 52, CONTENT_H = 168;
constexpr int FOOTER_Y = 224;

// Data table geometry (panel coordinates)
constexpr int IDX_X = 6, IDX_W = 26;
constexpr int COL_X[2] = {34, 174};
constexpr int COL_W = 136;
constexpr int HEAD_H = 18, ROW_Y0 = 22, ROW_H = 21;

// Graph plot geometry (plot object coordinates)
constexpr int PLOT_W = 308, PLOT_H = 142;
constexpr int PLOT_L = 34, PLOT_R = PLOT_W - 8, PLOT_T = 6, PLOT_B = PLOT_H - 16;

const char* const TAB_NAMES[] = {"Data", "Equation", "Graph"};
#define MINUS "\xE2\x88\x92"   // U+2212, from the STIX fallback below

// WHY: Montserrat has no "−" (U+2212). The shared UI fonts keep their
// accepted ASCII and Spanish glyphs; only codepoints that both lack fall back
// to STIX Two Math, which the math renderer already links. Struct copies only.
const lv_font_t* prose(int px) {
    static lv_font_t es10, es12, es14, ui10, ui12, ui14;
    static bool ready = false;
    if (!ready) {
        es10 = montserrat_es_10; es10.fallback = &stix_math_8;
        es12 = montserrat_es_12; es12.fallback = &stix_math_12;
        es14 = montserrat_es_14; es14.fallback = &stix_math_12;
        ui10 = lv_font_montserrat_10; ui10.fallback = &es10;
        ui12 = lv_font_montserrat_12; ui12.fallback = &es12;
        ui14 = lv_font_montserrat_14; ui14.fallback = &es14;
        ready = true;
    }
    return px >= 14 ? &ui14 : px >= 12 ? &ui12 : &ui10;
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t fill = SURFACE) {
    auto* obj = lv_obj_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 4, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

lv_obj_t* text(lv_obj_t* parent, const char* value, const lv_font_t* font, uint32_t color) {
    auto* label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, value);
    return label;
}

NodeRow* asRow(const NodePtr& node) { return static_cast<NodeRow*>(node.get()); }

// Display rule: integers below 10^10 in full, everything else to `digits`
// significant digits; never "-0". The text form uses U+2212 for the sign.
void formatNumber(double v, int digits, char* out, size_t size, bool unicodeMinus) {
    if (!std::isfinite(v)) { std::snprintf(out, size, "?"); return; }
    if (v == 0.0) v = 0.0;   // -0 → 0
    // Rounding noise first (1994007.0000001 is 1994007), then: integers below
    // 10^10 in full; a value with more integer digits than `digits` keeps
    // its whole integer part (1994007.3 → 1994007, not 1.99401×10⁶).
    char probe[40];
    std::snprintf(probe, sizeof(probe), "%.12g", v);
    v = std::strtod(probe, nullptr);
    const double mag = std::fabs(v);
    const int intDigits = mag >= 1.0 ? static_cast<int>(std::floor(std::log10(mag))) + 1 : 0;
    char buf[32];
    if (mag < 1e10 && v == std::floor(v)) std::snprintf(buf, sizeof(buf), "%.0f", v);
    else if (intDigits > digits && intDigits <= 10) std::snprintf(buf, sizeof(buf), "%.*g", intDigits, v);
    else std::snprintf(buf, sizeof(buf), "%.*g", digits, v);
    if (unicodeMinus) {
        // "e-07" → "e−7"-style is rare in a table; keep the mantissa sign readable.
        std::string s;
        for (const char* p = buf; *p; ++p) {
            if (*p == '-') s += MINUS;
            else s += *p;
        }
        std::snprintf(out, size, "%s", s.c_str());
    } else {
        std::snprintf(out, size, "%s", buf);
    }
}

constexpr int SHOW_DIGITS = 6;      // coefficients, r, r²
constexpr int CELL_DIGITS = 10;     // table values (what a 12-char entry holds)

NodePtr valueNode(double v, int digits = SHOW_DIGITS) {
    char buf[32];
    formatNumber(v, digits, buf, sizeof(buf), false);
    if (std::strchr(buf, 'e')) {
        if (auto scientific = numos::powerOfTenFormat(buf, false)) return scientific;
    }
    auto row = makeRow();
    const bool negative = buf[0] == '-';
    if (negative) asRow(row)->appendChild(makeOperator(OpKind::Sub));
    asRow(row)->appendChild(makeNumber(negative ? buf + 1 : buf));
    return row;
}

NodePtr squared(char name) {
    auto exponent = makeRow();
    asRow(exponent)->appendChild(makeNumber("2"));
    return makePower(makeVariable(name), std::move(exponent));
}

// "name = value" typeset, e.g. a = −5 or r² = 0.968992.
NodePtr statNode(NodePtr name, double value) {
    auto row = makeRow();
    asRow(row)->appendChild(std::move(name));
    asRow(row)->appendChild(makeRelation(OpKind::Eq));
    asRow(row)->appendChild(valueNode(value));
    return row;
}

void detach(MathCanvas& canvas) {
    lv_obj_t* obj = canvas.obj();
    canvas.setExpression(nullptr, nullptr);
    canvas.destroy();
    if (obj) lv_obj_delete(obj);
}

void createCanvas(MathCanvas& canvas, lv_obj_t* parent, int x, int y, int w, int h, MathStyle style) {
    canvas.create(parent);
    lv_obj_set_pos(canvas.obj(), x, y);
    lv_obj_set_size(canvas.obj(), w, h);
    canvas.setAutoHeightEnabled(false);
    canvas.setMathStyle(style);
    lv_obj_set_style_bg_opa(canvas.obj(), LV_OPA_TRANSP, 0);
}

// MathCanvas draws from its left padding; centring = narrowing the canvas to
// the expression and placing it in the middle of [x, x + width).
void centerCanvas(MathCanvas& canvas, MathNode* root, int x, int width) {
    if (!canvas.obj() || !root) return;
    root->calculateLayout(canvas.normalMetrics());
    const int needed = std::min(width, static_cast<int>(root->layout().width) + 2 * 8 + 4);
    lv_obj_set_width(canvas.obj(), needed);
    lv_obj_set_x(canvas.obj(), x + (width - needed) / 2);
}

// 1, 2 or 5 × 10ⁿ, about range/target.
double niceStep(double range, int target) {
    if (!(range > 0)) return 1.0;
    const double raw = range / target;
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    const double f = raw / mag;
    return (f < 1.5 ? 1.0 : f < 3.5 ? 2.0 : f < 7.5 ? 5.0 : 10.0) * mag;
}

void formatTick(double v, double step, char* out, size_t size) {
    if (std::fabs(v) < step * 1e-6) v = 0.0;
    const int decimals = std::max(0, static_cast<int>(-std::floor(std::log10(step) + 1e-9)));
    char buf[32];
    if (std::fabs(v) >= 1e5 || (v != 0.0 && std::fabs(v) < 1e-3)) std::snprintf(buf, sizeof(buf), "%.2g", v);
    else std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    std::string s;
    for (const char* p = buf; *p; ++p) {
        if (*p == '-') s += MINUS;
        else s += *p;
    }
    std::snprintf(out, size, "%s", s.c_str());
}

void plotDrawCb(lv_event_t* e) {
    if (auto* app = static_cast<RegressionApp*>(lv_event_get_user_data(e))) app->drawPlot(e);
}
void tabsDrawCb(lv_event_t* e) {
    if (auto* app = static_cast<RegressionApp*>(lv_event_get_user_data(e))) app->drawTabs(e);
}
void tableDrawCb(lv_event_t* e) {
    if (auto* app = static_cast<RegressionApp*>(lv_event_get_user_data(e))) app->drawTable(e);
}
void chipsDrawCb(lv_event_t* e) {
    if (auto* app = static_cast<RegressionApp*>(lv_event_get_user_data(e))) app->drawChips(e);
}

// Small draw helpers (layer coordinates). The text is copied (text_local).
void drawText(lv_layer_t* layer, const char* value, const lv_font_t* font, uint32_t color,
              lv_text_align_t align, int x1, int y1, int x2, int y2) {
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.font = font;
    d.color = lv_color_hex(color);
    d.align = align;
    d.text = value;
    d.text_local = 1;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_label(layer, &d, &a);
}

void drawBox(lv_layer_t* layer, int x1, int y1, int x2, int y2, uint32_t fill, int radius,
             int border = 0, uint32_t borderColor = 0) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = radius;
    d.bg_color = lv_color_hex(fill);
    d.bg_opa = LV_OPA_COVER;
    if (border > 0) {
        d.border_width = border;
        d.border_color = lv_color_hex(borderColor);
        d.border_opa = LV_OPA_COVER;
    }
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

void drawHLine(lv_layer_t* layer, int x1, int x2, int y, uint32_t color) {
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.width = 1;
    d.p1 = {static_cast<lv_value_precise_t>(x1), static_cast<lv_value_precise_t>(y)};
    d.p2 = {static_cast<lv_value_precise_t>(x2), static_cast<lv_value_precise_t>(y)};
    lv_draw_line(layer, &d);
}

lv_obj_t* drawnObject(lv_obj_t* parent, int x, int y, int w, int h, lv_event_cb_t cb, void* app) {
    auto* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);   // no theme styles: nothing to allocate
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj, cb, LV_EVENT_DRAW_MAIN_END, app);
    return obj;
}
}  // namespace

// ════════════════════════════════════════════════════════════════════════════
// Lifecycle
// ════════════════════════════════════════════════════════════════════════════

RegressionApp::RegressionApp() = default;
RegressionApp::~RegressionApp() { end(); }

void RegressionApp::begin() {
    if (_screen) return;
    _screen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(_screen, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(_screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(_screen, LV_OBJ_FLAG_SCROLLABLE);
    _statusBar.create(_screen);
    _statusBar.setTitle("Regression");
    _statusBar.setBatteryLevel(100);

    _tabStrip = drawnObject(_screen, 0, TAB_Y, SCREEN_W, TAB_H + 2, tabsDrawCb, this);
    _dataPanel = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, tableDrawCb, this);
    _body = box(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, 0xFFFFFF);
    lv_obj_set_style_radius(_body, 0, 0);
    _footer = text(_screen, "", prose(10), MUTED);
    lv_obj_set_pos(_footer, 6, FOOTER_Y);

    showTab(Tab::DATA);
}

void RegressionApp::end() {
    if (!_screen) return;
    clearBody();
    _statusBar.destroy();
    lv_obj_delete(_screen);
    _screen = _tabStrip = _footer = _dataPanel = _body = nullptr;
    _typing = _tabsFocused = _confirmClear = false;
    _trace = -1;
    _tab = Tab::DATA;
}

void RegressionApp::load() {
    if (!_screen) begin();
    _typing = _tabsFocused = _confirmClear = false;
    _trace = -1;
    _row = std::min(_row, _rows);
    showTab(Tab::DATA);
    _statusBar.update();
    lv_screen_load_anim(_screen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, false);
}

// ════════════════════════════════════════════════════════════════════════════
// Tabs and footer
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::clearBody() {
    // WHY: canvases hold borrowed AST pointers; detach them before any tree dies.
    for (auto& canvas : _canvas) detach(canvas);
    for (auto& node : _node) node.reset();
    _chips = nullptr;
    _plot = _info = nullptr;
    if (_body) lv_obj_clean(_body);
}

void RegressionApp::showTab(Tab t) {
    _tab = t;
    _trace = -1;
    clearBody();
    const bool data = t == Tab::DATA;
    if (_dataPanel) {
        if (data && !_confirmClear) lv_obj_remove_flag(_dataPanel, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(_dataPanel, LV_OBJ_FLAG_HIDDEN);
    }
    if (_body) {
        if (data && !_confirmClear) lv_obj_add_flag(_body, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(_body, LV_OBJ_FLAG_HIDDEN);
    }
    recompute();
    switch (t) {
        case Tab::DATA:     refreshTable(); break;
        case Tab::EQUATION: buildEquationTab(); break;
        case Tab::GRAPH:    buildGraphTab(); break;
    }
    styleTabs();
    refreshFooter();
}

void RegressionApp::styleTabs() {
    if (_tabStrip) lv_obj_invalidate(_tabStrip);
}

void RegressionApp::drawTabs(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_tabStrip) return;
    lv_area_t a;
    lv_obj_get_coords(_tabStrip, &a);
    for (int i = 0; i < NUM_TABS; ++i) {
        const bool active = i == static_cast<int>(_tab);
        const int x1 = a.x1 + 2 + i * TAB_W, x2 = x1 + TAB_W - 5;
        if (active && _tabsFocused)
            drawBox(layer, x1, a.y1, x2, a.y1 + TAB_H - 1, FOCUS_FILL, 4, 2, ACCENT);
        drawText(layer, TAB_NAMES[i], prose(14), active ? ACCENT : MUTED, LV_TEXT_ALIGN_CENTER,
                 x1, a.y1 + 2, x2, a.y1 + TAB_H - 3);
        if (active && !_tabsFocused)
            drawBox(layer, x1 + 16, a.y1 + TAB_H - 2, x2 - 16, a.y1 + TAB_H - 1, ACCENT, 1);
    }
    drawHLine(layer, a.x1, a.x2, a.y1 + TAB_H + 1, RULE);
}

void RegressionApp::refreshFooter() {
    if (!_footer) return;
    const char* hint = "";
    if (_confirmClear) hint = "EXE Clear all   BACK Keep";
    else if (_tabsFocused) hint = "LEFT/RIGHT Switch tab   DOWN Enter   BACK Data";
    else if (_tab == Tab::DATA) {
        if (_typing) hint = "EXE Confirm   DEL Erase   (-) Sign   BACK Cancel";
        else if (_row == 0) hint = "Type a number   EXE Next   AC Delete point   UP Tabs";
        else hint = "Type a number   EXE Next   AC Delete point   TOOLS Clear";
    } else if (_tab == Tab::EQUATION) hint = "LEFT/RIGHT or EXE Model   UP Tabs   BACK Data";
    else hint = _trace >= 0 ? "LEFT/RIGHT Trace   EXE Model   BACK Stop trace"
                            : "LEFT/RIGHT Trace   EXE Model   UP Tabs   BACK Data";
    lv_label_set_text(_footer, hint);
}

// ════════════════════════════════════════════════════════════════════════════
// Data tab
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::refreshTable() {
    const int shown = std::min(_rows + 1, MAX_ROWS);   // + the waiting new row
    _row = std::max(0, std::min(_row, shown - 1));
    if (_row < _top) _top = _row;
    if (_row >= _top + VISIBLE_ROWS) _top = _row - VISIBLE_ROWS + 1;
    _top = std::max(0, std::min(_top, std::max(0, shown - VISIBLE_ROWS)));
    if (_dataPanel) lv_obj_invalidate(_dataPanel);
    if (_tabStrip) lv_obj_invalidate(_tabStrip);
}

void RegressionApp::drawTable(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_dataPanel) return;
    lv_area_t a;
    lv_obj_get_coords(_dataPanel, &a);
    const int X = a.x1, Y = a.y1;

    drawText(layer, "#", prose(12), FAINT, LV_TEXT_ALIGN_CENTER, X + IDX_X, Y + 2, X + IDX_X + IDX_W - 1, Y + HEAD_H);
    const char* heads[2] = {"x", "y"};
    for (int c = 0; c < 2; ++c)
        drawText(layer, heads[c], prose(14), MUTED, LV_TEXT_ALIGN_RIGHT,
                 X + COL_X[c] + 8, Y, X + COL_X[c] + COL_W - 12, Y + HEAD_H);
    drawHLine(layer, X + IDX_X, X + IDX_X + 307, Y + HEAD_H + 1, RULE);

    const int shown = std::min(_rows + 1, MAX_ROWS);
    for (int i = 0; i < VISIBLE_ROWS; ++i) {
        const int r = _top + i;
        if (r >= shown) break;
        const int y = Y + ROW_Y0 + i * ROW_H;
        char idx[8];
        std::snprintf(idx, sizeof(idx), "%d", r + 1);
        // The waiting new row reads lighter; an incomplete row is flagged.
        drawText(layer, idx, prose(12), r >= _rows ? FAINT : rowComplete(r) ? MUTED : ACCENT,
                 LV_TEXT_ALIGN_CENTER, X + IDX_X, y + 3, X + IDX_X + IDX_W - 1, y + ROW_H - 2);
        for (int c = 0; c < 2; ++c) {
            const int x1 = X + COL_X[c], x2 = x1 + COL_W - 1;
            const bool focus = !_tabsFocused && r == _row && c == _col;
            const bool typing = focus && _typing;
            if (focus) drawBox(layer, x1, y, x2, y + ROW_H - 2, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, ACCENT);
            else drawHLine(layer, x1, x2, y + ROW_H - 2, RULE);
            std::string value;
            if (typing) {
                for (int k = 0; k < _len; ++k) {
                    if (_buf[k] == '-') value += MINUS;
                    else value += _buf[k];
                }
            } else if (r < _rows && (c == 0 ? _hasX[r] : _hasY[r])) {
                char buf[40];
                formatNumber(c == 0 ? _x[r] : _y[r], CELL_DIGITS, buf, sizeof(buf), true);
                value = buf;
            }
            if (!value.empty())
                drawText(layer, value.c_str(), prose(14), focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_RIGHT,
                         x1 + 6, y + 1, x2 - 12, y + ROW_H - 2);
            if (typing) drawBox(layer, x2 - 10, y + 3, x2 - 9, y + 16, ACCENT, 0);
        }
    }
    if (shown > VISIBLE_ROWS) {
        const int track = VISIBLE_ROWS * ROW_H - 2;
        const int h = std::max(12, track * VISIBLE_ROWS / shown);
        const int y = Y + ROW_Y0 + (track - h) * _top / std::max(1, shown - VISIBLE_ROWS);
        drawBox(layer, X + 314, y, X + 316, y + h - 1, FAINT, 1);
    }
}

void RegressionApp::startTyping(const char* initial) {
    _typing = true;
    std::snprintf(_buf, sizeof(_buf), "%s", initial);
    _len = static_cast<int>(std::strlen(_buf));
}

void RegressionApp::refreshTypingCell() {
    refreshTable();
    refreshFooter();
}

void RegressionApp::commitTyping() {
    if (!_typing) return;
    _typing = false;
    const bool empty = _len == 0 || std::strcmp(_buf, "-") == 0;
    double value = 0.0;
    bool valid = false;
    if (!empty) {
        char* end = nullptr;
        value = std::strtod(_buf, &end);
        valid = end && end != _buf && *end == '\0' && std::isfinite(value);
        if (!valid) return;   // unparsable text: keep the old value
    }
    if (_row >= _rows) {
        if (empty || _rows >= MAX_ROWS) return;
        _x[_rows] = _y[_rows] = 0.0;
        _hasX[_rows] = _hasY[_rows] = false;
        ++_rows;
    }
    if (_col == 0) { _x[_row] = value; _hasX[_row] = valid; }
    else           { _y[_row] = value; _hasY[_row] = valid; }
    if (value == 0.0 && valid) {
        if (_col == 0) _x[_row] = 0.0; else _y[_row] = 0.0;   // never store -0
    }
    compact();
}

void RegressionApp::cancelTyping() {
    _typing = false;
    _len = 0;
    _buf[0] = '\0';
}

void RegressionApp::compact() {
    int w = 0;
    for (int r = 0; r < _rows; ++r) {
        if (!_hasX[r] && !_hasY[r]) {
            if (r < _row) --_row;
            continue;
        }
        _x[w] = _x[r]; _y[w] = _y[r]; _hasX[w] = _hasX[r]; _hasY[w] = _hasY[r];
        ++w;
    }
    _rows = w;
    _row = std::max(0, std::min(_row, std::min(_rows, MAX_ROWS - 1)));
    recompute();
}

void RegressionApp::deleteRow(int row) {
    if (row < 0 || row >= _rows) return;
    for (int r = row; r + 1 < _rows; ++r) {
        _x[r] = _x[r + 1]; _y[r] = _y[r + 1];
        _hasX[r] = _hasX[r + 1]; _hasY[r] = _hasY[r + 1];
    }
    --_rows;
    _row = std::min(_row, _rows);
    recompute();
}

void RegressionApp::moveFocus(int dr, int dc) {
    const int last = std::min(_rows, MAX_ROWS - 1);
    _row = std::max(0, std::min(last, _row + dr));
    _col = std::max(0, std::min(1, _col + dc));
}

void RegressionApp::advance() {
    if (_col == 0) { _col = 1; return; }
    if (_row >= MAX_ROWS - 1) return;   // full table: stay on the last y
    _col = 0;
    moveFocus(1, 0);
}

void RegressionApp::openClear() {
    if (_rows == 0) return;
    _confirmClear = true;
    lv_obj_add_flag(_dataPanel, LV_OBJ_FLAG_HIDDEN);
    clearBody();
    lv_obj_remove_flag(_body, LV_OBJ_FLAG_HIDDEN);
    char msg[48];
    std::snprintf(msg, sizeof(msg), "Clear all %d rows of data?", _rows);
    auto* title = text(_body, msg, prose(14), TEXT);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 50);
    auto* note = text(_body, "This cannot be undone.", prose(12), MUTED);
    lv_obj_align(note, LV_ALIGN_TOP_MID, 0, 76);
    refreshFooter();
}

void RegressionApp::closeClear(bool apply) {
    _confirmClear = false;
    if (apply) { _rows = 0; _row = 0; _col = 0; _top = 0; recompute(); }
    showTab(Tab::DATA);
}

// ════════════════════════════════════════════════════════════════════════════
// Fit
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::recompute() {
    RegressionEngine::Point pts[MAX_ROWS];
    _points = _incomplete = 0;
    double yScale = 0.0, xScale = 0.0;
    for (int i = 0; i < _rows; ++i) {
        if (!rowComplete(i)) { if (_hasX[i] || _hasY[i]) ++_incomplete; continue; }
        pts[_points] = {_x[i], _y[i]};
        _order[_points] = i;
        yScale = std::max(yScale, std::fabs(_y[i]));
        xScale = std::max(xScale, std::fabs(_x[i]));
        ++_points;
    }
    std::sort(_order, _order + _points, [&](int a, int b) { return _x[a] < _x[b]; });

    const bool linear = _model == RegressionEngine::Model::LINEAR;
    const int need = linear ? 2 : 3;
    int distinct = 0;
    for (int i = 0; i < _points; ++i) {
        bool seen = false;
        for (int j = 0; j < i; ++j) if (_x[_order[j]] == _x[_order[i]]) { seen = true; break; }
        if (!seen) ++distinct;
    }
    _result = linear ? RegressionEngine::fitLinear(pts, _points)
                     : RegressionEngine::fitQuadratic(pts, _points);
    _result.model = _model;
    if (_points < need) _status = Status::FewPoints;
    else if (distinct < need || !_result.ok) _status = distinct < need ? Status::SameX : Status::Failed;
    else _status = Status::OK;

    _coef[0] = _result.a; _coef[1] = _result.b; _coef[2] = linear ? 0.0 : _result.c;
    _r = 0.0;
    if (_status != Status::OK) return;
    // A term whose contribution over the data is below 1e-9 of the largest |y|
    // is rounding noise (y = x² fitted exactly leaves b ≈ 3.6e-15): show 0.
    const double tol = 1e-9 * (yScale > 0.0 ? yScale : 1.0);
    const double xs = std::max(xScale, 1e-300);
    if (linear) {
        if (std::fabs(_coef[0]) * xs < tol) _coef[0] = 0.0;
        if (std::fabs(_coef[1]) < tol) _coef[1] = 0.0;
        const double r2 = std::max(0.0, std::min(1.0, _result.r2));
        _r = _coef[0] == 0.0 ? 0.0 : std::copysign(std::sqrt(r2), _coef[0]);
    } else {
        if (std::fabs(_coef[0]) * xs * xs < tol) _coef[0] = 0.0;
        if (std::fabs(_coef[1]) * xs < tol) _coef[1] = 0.0;
        if (std::fabs(_coef[2]) < tol) _coef[2] = 0.0;
    }
}

// The fitted equation as the user reads it: zero terms dropped, coefficient 1
// written as just x, signs folded into + / −, x² never x^1.
NodePtr RegressionApp::equationNode() const {
    auto row = makeRow();
    NodeRow* r = asRow(row);
    r->appendChild(makeVariable('y'));
    r->appendChild(makeRelation(OpKind::Eq));
    const bool linear = _model == RegressionEngine::Model::LINEAR;
    const int terms = linear ? 2 : 3;
    bool first = true;
    for (int t = 0; t < terms; ++t) {
        const double v = _coef[t];
        const int power = terms - 1 - t;
        if (v == 0.0) continue;
        const bool negative = v < 0.0;
        if (!first) r->appendChild(makeOperator(negative ? OpKind::Sub : OpKind::Add));
        else if (negative) r->appendChild(makeOperator(OpKind::Sub));
        char mag[32];
        formatNumber(std::fabs(v), SHOW_DIGITS, mag, sizeof(mag), false);
        if (power == 0 || std::strcmp(mag, "1") != 0) {
            auto number = valueNode(std::fabs(v));
            NodeRow* n = asRow(number);
            while (n->childCount() > 0) r->appendChild(n->removeChild(0));
        }
        if (power == 1) r->appendChild(makeVariable('x'));
        if (power == 2) r->appendChild(squared('x'));
        first = false;
    }
    if (first) r->appendChild(makeNumber("0"));
    return row;
}

std::string RegressionApp::equationText() const {
    if (_status != Status::OK) return "none";
    std::string s = "y=";
    const bool linear = _model == RegressionEngine::Model::LINEAR;
    const int terms = linear ? 2 : 3;
    bool first = true;
    for (int t = 0; t < terms; ++t) {
        const double v = _coef[t];
        const int power = terms - 1 - t;
        if (v == 0.0) continue;
        if (v < 0.0) s += "-";
        else if (!first) s += "+";
        char mag[32];
        formatNumber(std::fabs(v), SHOW_DIGITS, mag, sizeof(mag), false);
        if (power == 0 || std::strcmp(mag, "1") != 0) s += mag;
        if (power == 1) s += "x";
        if (power == 2) s += "x^2";
        first = false;
    }
    if (first) s += "0";
    return s;
}

void RegressionApp::toggleModel() {
    _model = _model == RegressionEngine::Model::LINEAR ? RegressionEngine::Model::QUADRATIC
                                                       : RegressionEngine::Model::LINEAR;
    const int trace = _trace;
    showTab(_tab);
    if (_tab == Tab::GRAPH && trace >= 0 && trace < _points) { _trace = trace; refreshGraphInfo(); refreshFooter(); }
}

// ════════════════════════════════════════════════════════════════════════════
// Equation tab
// ════════════════════════════════════════════════════════════════════════════

namespace {
const char* statusMessage(bool linear, int status) {
    switch (status) {
        case 1: return linear ? "Enter at least 2 points (x, y)" : "A quadratic fit needs 3 points";
        case 2: return linear ? "All x values are equal: no line fits" : "A quadratic fit needs 3 different x values";
        default: return "These points cannot be fitted";
    }
}
}  // namespace

void RegressionApp::drawChips(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_chips) return;
    lv_area_t a;
    lv_obj_get_coords(_chips, &a);
    const char* names[2] = {"Linear", "Quadratic"};
    for (int i = 0; i < 2; ++i) {
        const bool active = static_cast<int>(_model) == i;
        const int x1 = a.x1 + i * 104, x2 = x1 + 99;
        drawBox(layer, x1, a.y1, x2, a.y1 + 23, active ? ACCENT : SURFACE, 12);
        drawText(layer, names[i], prose(14), active ? 0xFFFFFF : TEXT, LV_TEXT_ALIGN_CENTER,
                 x1, a.y1 + 4, x2, a.y1 + 21);
    }
}

void RegressionApp::buildEquationTab() {
    const bool linear = _model == RegressionEngine::Model::LINEAR;
    _chips = drawnObject(_body, 6, 4, 204, 24, chipsDrawCb, this);

    char count[48];
    std::snprintf(count, sizeof(count), "n = %d", _points);
    _info = text(_body, count, prose(12), MUTED);
    lv_obj_set_width(_info, 98);
    lv_label_set_long_mode(_info, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(_info, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(_info, 216, 9);

    if (_status != Status::OK) {
        auto* message = text(_body, statusMessage(linear, static_cast<int>(_status)), prose(14), TEXT);
        lv_obj_set_width(message, 300);
        lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(message, 10, 60);
        auto* hint = text(_body, "Add points on the Data tab", prose(12), MUTED);
        lv_obj_set_width(hint, 300);
        lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(hint, 10, 90);
        return;
    }

    // Fitted equation, centred.
    _node[0] = equationNode();
    createCanvas(_canvas[0], _body, 0, 34, SCREEN_W, 44, MathStyle::TEXT);
    _canvas[0].setExpression(asRow(_node[0]), nullptr);
    centerCanvas(_canvas[0], _node[0].get(), 0, SCREEN_W);

    box(_body, 6, 84, 308, 1, RULE);
    auto* form = text(_body, linear ? "Model  y = ax + b" : "Model  y = ax\xC2\xB2 + bx + c", prose(12), MUTED);
    lv_obj_set_pos(form, 8, 89);
    if (_incomplete > 0) {
        char note[48];
        std::snprintf(note, sizeof(note), "%d incomplete row%s ignored", _incomplete, _incomplete == 1 ? "" : "s");
        auto* ignored = text(_body, note, prose(12), ACCENT);
        lv_obj_set_width(ignored, 162);
        lv_label_set_long_mode(ignored, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(ignored, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(ignored, 152, 89);
    }

    // Statistics, two columns.
    int k = 1;
    auto add = [&](NodePtr node, int col, int row) {
        _node[k] = std::move(node);
        createCanvas(_canvas[k], _body, 2 + col * 156, 104 + row * 31, 154, 30, MathStyle::TEXT);
        _canvas[k].setExpression(asRow(_node[k]), nullptr);
        ++k;
    };
    add(statNode(makeVariable('a'), _coef[0]), 0, 0);
    add(statNode(makeVariable('b'), _coef[1]), 1, 0);
    if (linear) {
        add(statNode(makeVariable('r'), _r), 0, 1);
        add(statNode(squared('r'), _result.r2), 1, 1);
    } else {
        add(statNode(makeVariable('c'), _coef[2]), 0, 1);
        add(statNode(squared('R'), _result.r2), 1, 1);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Graph tab
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::computeViewport() {
    if (_points == 0) { _vx0 = -5; _vx1 = 5; _vy0 = -5; _vy1 = 5; return; }
    double x0 = _x[_order[0]], x1 = _x[_order[_points - 1]];
    double y0 = 1e300, y1 = -1e300;
    for (int i = 0; i < _points; ++i) {
        y0 = std::min(y0, _y[_order[i]]);
        y1 = std::max(y1, _y[_order[i]]);
    }
    double xr = x1 - x0;
    if (!(xr > 0)) xr = std::max(1.0, std::fabs(x0));
    x0 -= xr * 0.1; x1 += xr * 0.1;
    if (_status == Status::OK) {
        for (int i = 0; i <= 32; ++i) {
            const double fy = RegressionEngine::evaluate(_result, x0 + (x1 - x0) * i / 32.0);
            if (std::isfinite(fy)) { y0 = std::min(y0, fy); y1 = std::max(y1, fy); }
        }
    }
    double yr = y1 - y0;
    if (!(yr > 0)) yr = std::max(1.0, std::fabs(y0));
    y0 -= yr * 0.1; y1 += yr * 0.1;
    _vx0 = x0; _vx1 = x1; _vy0 = y0; _vy1 = y1;
}

void RegressionApp::buildGraphTab() {
    computeViewport();
    if (_status == Status::OK) {
        _node[0] = equationNode();
        // Text size when it fits the strip, else script, else scriptscript.
        createCanvas(_canvas[0], _body, 0, 0, 176, 26, MathStyle::TEXT);
        _canvas[0].setExpression(asRow(_node[0]), nullptr);
        for (MathStyle smaller : {MathStyle::SCRIPT, MathStyle::SCRIPTSCRIPT}) {
            lv_obj_update_layout(_canvas[0].obj());
            if (!_canvas[0].hasHorizontalOverflow() && !_canvas[0].hasVerticalOverflow()) break;
            _canvas[0].setMathStyle(smaller);
        }
    }
    _info = text(_body, "", prose(12), _status == Status::OK ? TEXT : MUTED);
    lv_obj_set_width(_info, _status == Status::OK ? 136 : 304);
    lv_label_set_long_mode(_info, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(_info, _status == Status::OK ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_pos(_info, _status == Status::OK ? 178 : 8, 6);

    _plot = box(_body, 6, 26, PLOT_W, PLOT_H, 0xFFFFFF);
    lv_obj_set_style_border_width(_plot, 1, 0);
    lv_obj_set_style_border_color(_plot, lv_color_hex(RULE), 0);
    lv_obj_add_event_cb(_plot, plotDrawCb, LV_EVENT_DRAW_MAIN_END, this);
    refreshGraphInfo();
}

void RegressionApp::refreshGraphInfo() {
    if (!_info) return;
    char line[64];
    const bool linear = _model == RegressionEngine::Model::LINEAR;
    if (_trace >= 0 && _trace < _points) {
        const int i = _order[_trace];
        char xs[24], ys[24];
        formatNumber(_x[i], SHOW_DIGITS, xs, sizeof(xs), true);
        formatNumber(_y[i], SHOW_DIGITS, ys, sizeof(ys), true);
        std::snprintf(line, sizeof(line), "x = %s   y = %s", xs, ys);
    } else if (_status == Status::OK) {
        char rs[24];
        formatNumber(_result.r2, SHOW_DIGITS, rs, sizeof(rs), true);
        std::snprintf(line, sizeof(line), "%s\xC2\xB2 = %s", linear ? "r" : "R", rs);
    } else {
        std::snprintf(line, sizeof(line), "%s", statusMessage(linear, static_cast<int>(_status)));
    }
    lv_label_set_text(_info, line);
    if (_plot) lv_obj_invalidate(_plot);
}

void RegressionApp::drawPlot(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_plot) return;
    lv_area_t a;
    lv_obj_get_coords(_plot, &a);
    const double xr = _vx1 - _vx0, yr = _vy1 - _vy0;
    if (!(xr > 0) || !(yr > 0)) return;
    const int L = a.x1 + PLOT_L, R = a.x1 + PLOT_R, T = a.y1 + PLOT_T, B = a.y1 + PLOT_B;
    auto sx = [&](double x) { return L + (x - _vx0) / xr * (R - L); };
    auto sy = [&](double y) { return B - (y - _vy0) / yr * (B - T); };

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = prose(10);
    label.color = lv_color_hex(MUTED);
    char buf[24];

    // Grid + tick labels (x below the plot area, y to its left).
    const double stepX = niceStep(xr, 5), stepY = niceStep(yr, 4);
    line.color = lv_color_hex(GRID);
    line.width = 1;
    for (double v = std::ceil(_vx0 / stepX) * stepX; v <= _vx1 + stepX * 1e-9; v += stepX) {
        const int px = static_cast<int>(std::lround(sx(v)));
        line.p1 = {static_cast<lv_value_precise_t>(px), static_cast<lv_value_precise_t>(T)};
        line.p2 = {static_cast<lv_value_precise_t>(px), static_cast<lv_value_precise_t>(B)};
        lv_draw_line(layer, &line);
        formatTick(v, stepX, buf, sizeof(buf));
        // A label that would cross the plot border is skipped, never clipped.
        lv_point_t size;
        lv_text_get_size(&size, buf, label.font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (px - size.x / 2 < a.x1 + 2 || px + (size.x + 1) / 2 > a.x2 - 2) continue;
        lv_area_t la = {px - 24, B + 3, px + 24, B + 14};
        label.text = buf;
        label.text_local = 1;
        label.align = LV_TEXT_ALIGN_CENTER;
        lv_draw_label(layer, &label, &la);
    }
    for (double v = std::ceil(_vy0 / stepY) * stepY; v <= _vy1 + stepY * 1e-9; v += stepY) {
        const int py = static_cast<int>(std::lround(sy(v)));
        line.p1 = {static_cast<lv_value_precise_t>(L), static_cast<lv_value_precise_t>(py)};
        line.p2 = {static_cast<lv_value_precise_t>(R), static_cast<lv_value_precise_t>(py)};
        lv_draw_line(layer, &line);
        formatTick(v, stepY, buf, sizeof(buf));
        lv_area_t la = {a.x1 + 2, py - 6, L - 4, py + 6};
        label.text = buf;
        label.text_local = 1;
        label.align = LV_TEXT_ALIGN_RIGHT;
        lv_draw_label(layer, &label, &la);
    }
    // Axes where they are in view.
    line.color = lv_color_hex(AXIS);
    if (_vy0 <= 0 && _vy1 >= 0) {
        const int py = static_cast<int>(std::lround(sy(0)));
        line.p1 = {static_cast<lv_value_precise_t>(L), static_cast<lv_value_precise_t>(py)};
        line.p2 = {static_cast<lv_value_precise_t>(R), static_cast<lv_value_precise_t>(py)};
        lv_draw_line(layer, &line);
    }
    if (_vx0 <= 0 && _vx1 >= 0) {
        const int px = static_cast<int>(std::lround(sx(0)));
        line.p1 = {static_cast<lv_value_precise_t>(px), static_cast<lv_value_precise_t>(T)};
        line.p2 = {static_cast<lv_value_precise_t>(px), static_cast<lv_value_precise_t>(B)};
        lv_draw_line(layer, &line);
    }

    // Fitted curve, clipped to the plot area.
    if (_status == Status::OK) {
        line.color = lv_color_hex(CURVE);
        line.width = 2;
        line.round_start = line.round_end = 1;
        constexpr int N = 64;
        double px0 = L, py0 = sy(RegressionEngine::evaluate(_result, _vx0));
        for (int i = 1; i <= N; ++i) {
            const double x = _vx0 + xr * i / N;
            double px1 = sx(x), py1 = sy(RegressionEngine::evaluate(_result, x));
            double ax = px0, ay = py0, bx = px1, by = py1;
            bool draw = std::isfinite(ay) && std::isfinite(by) && !(ay < T && by < T) && !(ay > B && by > B);
            if (draw) {
                auto clip = [&](double& cx, double& cy, double ox, double oy) {
                    const double edge = cy < T ? T : cy > B ? B : cy;
                    if (edge != cy && oy != cy) { cx += (ox - cx) * (edge - cy) / (oy - cy); cy = edge; }
                };
                clip(ax, ay, bx, by);
                clip(bx, by, ax, ay);
                line.p1 = {static_cast<lv_value_precise_t>(ax), static_cast<lv_value_precise_t>(ay)};
                line.p2 = {static_cast<lv_value_precise_t>(bx), static_cast<lv_value_precise_t>(by)};
                lv_draw_line(layer, &line);
            }
            px0 = px1; py0 = py1;
        }
    }

    // Data points; the traced one gets a ring.
    lv_draw_rect_dsc_t dot;
    lv_draw_rect_dsc_init(&dot);
    dot.radius = LV_RADIUS_CIRCLE;
    dot.bg_color = lv_color_hex(ACCENT);
    dot.bg_opa = LV_OPA_COVER;
    for (int k = 0; k < _points; ++k) {
        const int i = _order[k];
        const int px = static_cast<int>(std::lround(sx(_x[i])));
        const int py = static_cast<int>(std::lround(sy(_y[i])));
        if (k == _trace) {
            lv_draw_rect_dsc_t ring;
            lv_draw_rect_dsc_init(&ring);
            ring.radius = LV_RADIUS_CIRCLE;
            ring.bg_opa = LV_OPA_TRANSP;
            ring.border_color = lv_color_hex(ACCENT_DARK);
            ring.border_width = 2;
            ring.border_opa = LV_OPA_COVER;
            lv_area_t ra = {px - 7, py - 7, px + 7, py + 7};
            lv_draw_rect(layer, &ring, &ra);
        }
        lv_area_t da = {px - 3, py - 3, px + 3, py + 3};
        lv_draw_rect(layer, &dot, &da);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

namespace {
bool isExe(const KeyEvent& ev) { return ev.code == KeyCode::ENTER || ev.code == KeyCode::EXE; }
}

void RegressionApp::handleKey(const KeyEvent& ev) {
    if (!_screen) return;
    if (ev.action != KeyAction::PRESS && ev.action != KeyAction::REPEAT) return;

    if (_confirmClear) {
        if (ev.action != KeyAction::PRESS) return;
        if (isExe(ev)) closeClear(true);
        else if (ev.code == KeyCode::AC) closeClear(false);
        return;
    }
    // Tab shortcuts: SHIFT+1 / SHIFT+2 (F1/F2) and GRAPH, when not typing.
    if (!_typing && ev.action == KeyAction::PRESS) {
        const int t = static_cast<int>(_tab);
        if (ev.code == KeyCode::F1) { if (t > 0) showTab(static_cast<Tab>(t - 1)); return; }
        if (ev.code == KeyCode::F2) { if (t < NUM_TABS - 1) showTab(static_cast<Tab>(t + 1)); return; }
        if (ev.code == KeyCode::GRAPH) { showTab(static_cast<Tab>((t + 1) % NUM_TABS)); return; }
    }
    if (_tabsFocused) { keyTabs(ev); return; }
    switch (_tab) {
        case Tab::DATA:     keyData(ev); break;
        case Tab::EQUATION: keyEquation(ev); break;
        case Tab::GRAPH:    keyGraph(ev); break;
    }
}

void RegressionApp::keyTabs(const KeyEvent& ev) {
    const int t = static_cast<int>(_tab);
    switch (ev.code) {
        case KeyCode::LEFT:  if (t > 0) showTab(static_cast<Tab>(t - 1)); return;
        case KeyCode::RIGHT: if (t < NUM_TABS - 1) showTab(static_cast<Tab>(t + 1)); return;
        case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS && !(ev.code == KeyCode::DOWN)) return;
            _tabsFocused = false;
            styleTabs();
            if (_tab == Tab::DATA) refreshTable();
            refreshFooter();
            return;
        default: return;
    }
}

void RegressionApp::keyData(const KeyEvent& ev) {
    // Only arrows and DEL repeat while held; every other key acts once.
    const bool repeats = ev.code == KeyCode::UP || ev.code == KeyCode::DOWN ||
                         ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT || ev.code == KeyCode::DEL;
    if (ev.action != KeyAction::PRESS && !repeats) return;
    const int digit = keyCodeDigitValue(ev.code);
    if (digit >= 0) {
        if (!_typing) startTyping("");
        if (_len < BUF_LEN) { _buf[_len++] = static_cast<char>('0' + digit); _buf[_len] = '\0'; }
        refreshTypingCell();
        return;
    }
    switch (ev.code) {
        case KeyCode::DOT:
            if (!_typing) startTyping("");
            if (!std::strchr(_buf, '.') && _len < BUF_LEN - 1) {
                if (_len == 0 || (_len == 1 && _buf[0] == '-')) _buf[_len++] = '0';
                _buf[_len++] = '.';
                _buf[_len] = '\0';
            }
            refreshTypingCell();
            return;
        case KeyCode::NEGATE: case KeyCode::SUB:
            if (ev.action != KeyAction::PRESS) return;
            if (_typing) {
                if (_buf[0] == '-') { std::memmove(_buf, _buf + 1, _len); --_len; }
                else if (_len < BUF_LEN) { std::memmove(_buf + 1, _buf, _len + 1); _buf[0] = '-'; ++_len; }
            } else if (_row < _rows && (_col == 0 ? _hasX[_row] : _hasY[_row])) {
                double& v = _col == 0 ? _x[_row] : _y[_row];
                v = v == 0.0 ? 0.0 : -v;
                recompute();
            } else {
                startTyping("-");
            }
            refreshTypingCell();
            return;
        case KeyCode::DEL:
            if (_typing) {
                if (_len > 0) _buf[--_len] = '\0';
            } else if (_row < _rows && (_col == 0 ? _hasX[_row] : _hasY[_row])) {
                char value[32];
                formatNumber(_col == 0 ? _x[_row] : _y[_row], CELL_DIGITS, value, sizeof(value), false);
                startTyping(value);
                if (_len > 0) _buf[--_len] = '\0';
            }
            refreshTypingCell();
            return;
        case KeyCode::AC:
            if (ev.action != KeyAction::PRESS) return;
            if (_typing) {
                if (_len > 0) { _len = 0; _buf[0] = '\0'; }
                else cancelTyping();
            } else {
                deleteRow(_row);
            }
            refreshTypingCell();
            return;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS) return;
            commitTyping();
            advance();
            refreshTypingCell();
            return;
        case KeyCode::TOOLBOX:
            if (ev.action != KeyAction::PRESS || _typing) return;
            openClear();
            return;
        case KeyCode::UP:
            commitTyping();
            if (_row == 0) { _tabsFocused = true; styleTabs(); }
            else moveFocus(-1, 0);
            refreshTypingCell();
            return;
        case KeyCode::DOWN:  commitTyping(); moveFocus(1, 0);  refreshTypingCell(); return;
        case KeyCode::LEFT:  commitTyping(); moveFocus(0, -1); refreshTypingCell(); return;
        case KeyCode::RIGHT: commitTyping(); moveFocus(0, 1);  refreshTypingCell(); return;
        default: return;
    }
}

void RegressionApp::keyEquation(const KeyEvent& ev) {
    if (ev.action != KeyAction::PRESS) return;
    const bool linear = _model == RegressionEngine::Model::LINEAR;
    switch (ev.code) {
        case KeyCode::LEFT:  if (!linear) toggleModel(); return;
        case KeyCode::RIGHT: if (linear) toggleModel(); return;
        case KeyCode::ENTER: case KeyCode::EXE: toggleModel(); return;
        case KeyCode::UP: _tabsFocused = true; styleTabs(); refreshFooter(); return;
        default: return;
    }
}

void RegressionApp::keyGraph(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::LEFT: case KeyCode::RIGHT:
            if (_points == 0) return;
            if (_trace < 0) _trace = ev.code == KeyCode::RIGHT ? 0 : _points - 1;
            else if (ev.code == KeyCode::RIGHT) _trace = std::min(_points - 1, _trace + 1);
            else _trace = std::max(0, _trace - 1);
            refreshGraphInfo();
            refreshFooter();
            return;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action == KeyAction::PRESS) toggleModel();
            return;
        case KeyCode::UP:
            if (ev.action != KeyAction::PRESS) return;
            _trace = -1;
            refreshGraphInfo();
            _tabsFocused = true; styleTabs(); refreshFooter();
            return;
        default: return;
    }
}

bool RegressionApp::navigateBack() {
    if (!_screen) return false;
    if (_confirmClear) { closeClear(false); return true; }
    if (_typing) { cancelTyping(); refreshTypingCell(); return true; }
    if (_tab == Tab::GRAPH && _trace >= 0) { _trace = -1; refreshGraphInfo(); refreshFooter(); return true; }
    if (_tab != Tab::DATA) { _tabsFocused = false; showTab(Tab::DATA); return true; }
    if (_tabsFocused) { _tabsFocused = false; styleTabs(); refreshTable(); refreshFooter(); return true; }
    return false;
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator assertions (read-only)
// ════════════════════════════════════════════════════════════════════════════

bool RegressionApp::debugCheck(const std::string& query, std::string& detail) const {
    std::istringstream in(query);
    std::string what;
    in >> what;
    char buf[96];
    if (what == "tab") {
        std::string want; in >> want;
        detail = _tab == Tab::DATA ? "data" : _tab == Tab::EQUATION ? "equation" : "graph";
        return want == detail;
    }
    if (what == "model") {
        std::string want; in >> want;
        detail = _model == RegressionEngine::Model::LINEAR ? "linear" : "quadratic";
        return want == detail;
    }
    if (what == "points") { int n = -1; in >> n; detail = std::to_string(_points); return n == _points; }
    if (what == "rows")   { int n = -1; in >> n; detail = std::to_string(_rows); return n == _rows; }
    if (what == "equation") {
        std::string want; in >> want;
        detail = equationText();
        return want == detail;
    }
    if (what == "status") {
        std::string want; in >> want;
        static const char* const names[] = {"ok", "few-points", "same-x", "failed"};
        detail = names[static_cast<int>(_status)];
        return want == detail;
    }
    if (what == "cell") {
        int r = -1, c = -1; std::string want; in >> r >> c >> want;
        if (r < 0 || r >= MAX_ROWS || c < 0 || c > 1) { detail = "bad cell"; return false; }
        const bool has = r < _rows && (c == 0 ? _hasX[r] : _hasY[r]);
        if (!has) { detail = "empty"; return want == "empty"; }
        const double v = c == 0 ? _x[r] : _y[r];
        std::snprintf(buf, sizeof(buf), "%.12g", v);
        detail = buf;
        char* end = nullptr;
        const double w = std::strtod(want.c_str(), &end);
        return end && *end == '\0' && std::fabs(v - w) <= 1e-9 * std::max(1.0, std::fabs(w));
    }
    if (what == "focus") {
        int r = -1, c = -1; in >> r >> c;
        std::snprintf(buf, sizeof(buf), "%d %d", _row, _col);
        detail = buf;
        return r == _row && c == _col;
    }
    if (what == "typing") {
        std::string want; in >> want;
        detail = _typing ? std::string(_buf) : "none";
        if (_typing && detail.empty()) detail = "empty";
        return want == detail;
    }
    if (what == "tabs-focused") { int f = -1; in >> f; detail = _tabsFocused ? "1" : "0"; return f == (_tabsFocused ? 1 : 0); }
    if (what == "trace") { int t = -2; in >> t; detail = std::to_string(_trace); return t == _trace; }
    if (what == "confirm-clear") { int f = -1; in >> f; detail = _confirmClear ? "1" : "0"; return f == (_confirmClear ? 1 : 0); }
    if (what == "r2") {
        double w = -1; in >> w;
        std::snprintf(buf, sizeof(buf), "%.9g", _result.r2);
        detail = buf;
        return _status == Status::OK && std::fabs(_result.r2 - w) <= 1e-6;
    }
    detail = "unknown query";
    return false;
}
