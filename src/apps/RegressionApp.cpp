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
 * RegressionApp.cpp — Regression analysis application.
 *
 * Pixel budget (inclusive): shared header y=0..24, tab strip y=26..47 with a
 * rule at y=48, content y=52..219, footer y=224..236. The Data table, the
 * tab content and the overlays share the content band; only one is visible.
 */

#include "RegressionApp.h"
#include "../Config.h"
#include "../ui/TutorFonts.h"
#include "../fonts/StixMathFont.h"
#include "../math/CalculationFormat.h"
#include "../data/ListStore.h"
#include "../data/ListStoreFile.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

#if NUMOS_BOARD_PROD_WROOM1U_N16R8
#if NUMOS_PRODUCTION_DEMO_PROFILE
#include "../demo/DemoBootHealth.h"
#endif
#include <FS.h>
#include <LittleFS.h>
#define REGRESSION_HAS_FS 1
#elif defined(NATIVE_SIM) || defined(__EMSCRIPTEN__)
#include "../hal/FileSystem.h"
#define REGRESSION_HAS_FS 1
#else
#define REGRESSION_HAS_FS 0
#endif

using namespace vpam;
using RE = RegressionEngine;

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
constexpr uint32_t BAND        = 0x1E88E5;   // confidence band fill (translucent)
constexpr uint32_t PRED_LINE   = 0x90CAF9;   // prediction band edges
constexpr uint32_t GRID        = 0xEEEEEE;
constexpr uint32_t AXIS        = 0x9E9E9E;
constexpr uint32_t FLAG        = 0xFFB300;   // flagged point (outlier / influence)
constexpr uint32_t FLAG_TEXT   = 0x4E342E;
constexpr uint32_t WARN_TEXT   = 0xA15C00;   // amber text on white (shape warnings)
constexpr uint32_t GENERAL_INK = 0x8A8A8A;   // the general form: lighter than MUTED labels

constexpr int SCREEN_W = 320;
constexpr int TAB_Y = 26, TAB_H = 22, TAB_W = 80;
constexpr int CONTENT_Y = 52, CONTENT_H = 168;
constexpr int FOOTER_Y = 224;

// Data table geometry (panel coordinates)
constexpr int IDX_X = 4, IDX_W = 28;
constexpr int TABLE_X = 34, TABLE_R = 312;
constexpr int HEAD_H = 18, ROW_Y0 = 22, ROW_H = 21;

// Graph plot geometry (plot object coordinates)
constexpr int PLOT_W = 308, PLOT_H = 140;
constexpr int PLOT_L = 34, PLOT_R = PLOT_W - 8;

// Model tab: the selector row (pill + general form)
constexpr int MODEL_ROW_H = 34;

// Stats tab
constexpr int STAT_LINE_H = 17;
constexpr int STAT_VISIBLE = (CONTENT_H - 4) / STAT_LINE_H;
constexpr int STAT_TEXT_W = 300;   // a note line: x 8 .. 308, clear of the scroll bar

// Overlays
constexpr int LIST_ROW_H = 18, LIST_Y0 = 20;
constexpr int LIST_VISIBLE = (CONTENT_H - LIST_Y0) / LIST_ROW_H;
constexpr int MENU_ITEMS = 6;

const char* const TAB_NAMES[] = {"Data", "Model", "Graph", "Stats"};
#define MINUS "\xE2\x88\x92"   // U+2212, from the STIX fallback below
#define YHAT  "\xC5\xB7"       // U+0177 ŷ, from the montserrat_es subset
#define SUP2  "\xC2\xB2"

// WHY: LVGL's Montserrat has no "−" (U+2212) or ŷ. The shared UI fonts keep
// their ASCII glyphs; the regional subset (montserrat_es) adds the Spanish
// letters and ŷ from the same Montserrat TTF, and only codepoints that both
// lack fall back to STIX Two Math, which the math renderer already links.
// Struct copies only.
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

void setHidden(lv_obj_t* obj, bool hidden) {
    if (!obj) return;
    if (hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

NodeRow* asRow(const NodePtr& node) { return static_cast<NodeRow*>(node.get()); }

NodePtr rowOf(NodePtr child) {
    auto row = makeRow();
    asRow(row)->appendChild(std::move(child));
    return row;
}

void appendAll(NodeRow* target, NodePtr row) {
    NodeRow* r = asRow(row);
    while (r->childCount() > 0) target->appendChild(r->removeChild(0));
}

std::string withMinus(const char* s) {
    std::string out;
    for (const char* p = s; *p; ++p) {
        if (*p == '-') out += MINUS;
        else out += *p;
    }
    return out;
}

// Display rule: integers below 10^10 in full, everything else to `digits`
// significant digits; never "-0"; exponents as e−7, not e-07.
void formatNumber(double v, int digits, char* out, size_t size, bool unicodeMinus) {
    if (std::isnan(v)) { std::snprintf(out, size, "?"); return; }
    if (std::isinf(v)) { std::snprintf(out, size, unicodeMinus && v < 0 ? MINUS "\xE2\x88\x9E" : v < 0 ? "-inf" : unicodeMinus ? "\xE2\x88\x9E" : "inf"); return; }
    if (v == 0.0) v = 0.0;   // -0 → 0
    // Rounding noise first (1994007.0000001 is 1994007), then: integers below
    // 10^10 in full; a value with more integer digits than `digits` keeps
    // its whole integer part (1994007.3 → 1994007, not 1.99401×10⁶).
    char probe[40];
    std::snprintf(probe, sizeof(probe), "%.12g", v);
    v = std::strtod(probe, nullptr);
    const double mag = std::fabs(v);
    const int intDigits = mag >= 1.0 ? static_cast<int>(std::floor(std::log10(mag))) + 1 : 0;
    char buf[40];
    if (mag < 1e10 && v == std::floor(v)) std::snprintf(buf, sizeof(buf), "%.0f", v);
    else if (intDigits > digits && intDigits <= 10) std::snprintf(buf, sizeof(buf), "%.*g", intDigits, v);
    else std::snprintf(buf, sizeof(buf), "%.*g", digits, v);
    // "1.5e-07" → "1.5e-7", "2e+12" → "2e12"
    if (char* e = std::strchr(buf, 'e')) {
        const int exp = std::atoi(e + 1);
        std::snprintf(e, sizeof(buf) - (e - buf), "e%d", exp);
    }
    if (unicodeMinus) std::snprintf(out, size, "%s", withMinus(buf).c_str());
    else std::snprintf(out, size, "%s", buf);
}

std::string fmt(double v, int digits = 6) {
    char buf[48];
    formatNumber(v, digits, buf, sizeof(buf), true);
    return buf;
}

constexpr int SHOW_DIGITS = 6;      // coefficients, r, R²
constexpr int EQ_SHORT_DIGITS = 4;  // an equation too long for 6

NodePtr valueNode(double v, int digits = SHOW_DIGITS) {
    char buf[40];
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

bool showsAsOne(double v, int digits = SHOW_DIGITS) {
    char mag[40];
    formatNumber(std::fabs(v), digits, mag, sizeof(mag), false);
    return std::strcmp(mag, "1") == 0;
}

NodePtr xPower(int pw) {
    if (pw == 1) return makeVariable('x');
    return makePower(makeVariable('x'), rowOf(makeNumber(std::to_string(pw))));
}

NodePtr xSub(int j) {
    return makeSubscript(rowOf(makeVariable('x')), rowOf(makeNumber(std::to_string(j))));
}

NodePtr squared(char name) { return makePower(makeVariable(name), rowOf(makeNumber("2"))); }

// A coefficient is a number or, for the general form, a letter.
struct Coef {
    double v;
    char letter;
};

// ± |coef|·factor: a zero term is dropped, coefficient 1 is not written
// before a factor, the sign folds into + / −.
void appendTerm(NodeRow* r, bool& first, const Coef& c, NodePtr factor, int digits = SHOW_DIGITS) {
    if (!c.letter && c.v == 0.0) return;
    const bool negative = !c.letter && c.v < 0.0;
    if (!first) r->appendChild(makeOperator(negative ? OpKind::Sub : OpKind::Add));
    else if (negative) r->appendChild(makeOperator(OpKind::Sub));
    if (c.letter) r->appendChild(makeVariable(c.letter));
    else if (!factor || !showsAsOne(c.v, digits)) appendAll(r, valueNode(std::fabs(c.v), digits));
    if (factor) r->appendChild(std::move(factor));
    first = false;
}

void appendTermText(std::string& s, bool& first, double v, const char* factor) {
    if (v == 0.0) return;
    if (v < 0.0) s += "-";
    else if (!first) s += "+";
    char mag[40];
    formatNumber(std::fabs(v), SHOW_DIGITS, mag, sizeof(mag), false);
    if (!factor || std::strcmp(mag, "1") != 0) s += mag;
    if (factor) s += factor;
    first = false;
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

// Text style when it fits, else script, else scriptscript.
void fitStyle(MathCanvas& canvas) {
    for (MathStyle smaller : {MathStyle::SCRIPT, MathStyle::SCRIPTSCRIPT}) {
        lv_obj_update_layout(canvas.obj());
        if (!canvas.hasHorizontalOverflow() && !canvas.hasVerticalOverflow()) return;
        canvas.setMathStyle(smaller);
    }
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
    std::snprintf(out, size, "%s", withMinus(buf).c_str());
}

#define DRAW_CB(fn, method) \
    void fn(lv_event_t* e) { \
        if (auto* app = static_cast<RegressionApp*>(lv_event_get_user_data(e))) app->method(e); \
    }
DRAW_CB(plotDrawCb, drawPlot)
DRAW_CB(tabsDrawCb, drawTabs)
DRAW_CB(tableDrawCb, drawTable)
DRAW_CB(selectorDrawCb, drawSelector)
DRAW_CB(overlayDrawCb, drawOverlay)
DRAW_CB(statsDrawCb, drawStats)
#undef DRAW_CB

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

int textWidth(const char* value, const lv_font_t* font) {
    lv_point_t size;
    lv_text_get_size(&size, value, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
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

void drawLine(lv_layer_t* layer, double x1, double y1, double x2, double y2, uint32_t color, int width = 1,
              int dash = 0) {
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.width = width;
    if (dash > 0) { d.dash_width = dash; d.dash_gap = dash; }
    if (width > 1) d.round_start = d.round_end = 1;
    d.p1 = {static_cast<lv_value_precise_t>(x1), static_cast<lv_value_precise_t>(y1)};
    d.p2 = {static_cast<lv_value_precise_t>(x2), static_cast<lv_value_precise_t>(y2)};
    lv_draw_line(layer, &d);
}

void drawHLine(lv_layer_t* layer, int x1, int x2, int y, uint32_t color) { drawLine(layer, x1, y, x2, y, color); }

void drawDot(lv_layer_t* layer, int x, int y, int r, uint32_t fill, int ring = 0, uint32_t ringColor = 0) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = lv_color_hex(fill);
    d.bg_opa = LV_OPA_COVER;
    if (ring) { d.border_width = ring; d.border_color = lv_color_hex(ringColor); d.border_opa = LV_OPA_COVER; }
    lv_area_t a = {x - r, y - r, x + r, y + r};
    lv_draw_rect(layer, &d, &a);
}

void drawRing(lv_layer_t* layer, int x, int y, int r, uint32_t color) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_opa = LV_OPA_TRANSP;
    d.border_color = lv_color_hex(color);
    d.border_width = 2;
    d.border_opa = LV_OPA_COVER;
    lv_area_t a = {x - r, y - r, x + r, y + r};
    lv_draw_rect(layer, &d, &a);
}

void drawTriangle(lv_layer_t* layer, double ax, double ay, double bx, double by, double cx, double cy,
                  uint32_t color, lv_opa_t opa) {
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.opa = opa;
    d.p[0] = {static_cast<lv_value_precise_t>(ax), static_cast<lv_value_precise_t>(ay)};
    d.p[1] = {static_cast<lv_value_precise_t>(bx), static_cast<lv_value_precise_t>(by)};
    d.p[2] = {static_cast<lv_value_precise_t>(cx), static_cast<lv_value_precise_t>(cy)};
    lv_draw_triangle(layer, &d);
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

// The longest text of `value` at `digits` (down to 3) that fits `maxW`.
std::string fitNumber(double v, int digits, const lv_font_t* font, int maxW) {
    for (int d = digits; d >= 3; --d) {
        std::string s = fmt(v, d);
        if (textWidth(s.c_str(), font) <= maxW) return s;
    }
    return fmt(v, 3);
}

const char* modelKey(RE::Model m) {
    switch (m) {
        case RE::Model::LINEAR:    return "linear";
        case RE::Model::QUADRATIC: return "quadratic";
        case RE::Model::CUBIC:     return "cubic";
        case RE::Model::QUARTIC:   return "quartic";
        case RE::Model::MEDMED:    return "medmed";
        case RE::Model::LN:        return "ln";
        case RE::Model::EXP:       return "exp";
        case RE::Model::POWER:     return "power";
        case RE::Model::SIN:       return "sin";
        case RE::Model::LOGISTIC:  return "logistic";
        case RE::Model::MULTI:     return "multiple";
    }
    return "?";
}

const char* shapeMessage(RE::Shape s) {
    switch (s) {
        case RE::Shape::NoLevelling:   return "No levelling-off in the data: c is a guess";
        case RE::Shape::UnderOneCycle: return "Less than one cycle: the period is a guess";
        case RE::Shape::Aliased:       return "Period shorter than the x spacing";
        default:                       return "";
    }
}

// One line of the Model tab (236 px at 12 px); the full sentence is on Stats.
const char* noteShape(RE::Shape s) {
    switch (s) {
        case RE::Shape::NoLevelling:   return "No S-bend: c is a guess";
        case RE::Shape::UnderOneCycle: return "Under one cycle: period guessed";
        case RE::Shape::Aliased:       return "Period below the x spacing";
        default:                       return "";
    }
}

const char* shortShape(RE::Shape s) {
    switch (s) {
        case RE::Shape::NoLevelling:   return "no S-bend";
        case RE::Shape::UnderOneCycle: return "under 1 cycle";
        case RE::Shape::Aliased:       return "period too short";
        default:                       return "";
    }
}

bool isExe(const KeyEvent& ev) { return ev.code == KeyCode::ENTER || ev.code == KeyCode::EXE; }

const char* const MENU_LABELS[MENU_ITEMS] = {
    "Columns", "Sort rows by x", "Clear all data", "Auto model", "95% bands on graph", "Residual plot"};

#if REGRESSION_HAS_FS
constexpr const char* PREFS_PATH = "/regression.dat";
constexpr const char* PREFS_TEMP = "/regression.tmp";
constexpr uint8_t PREFS_MAGIC[4] = {'R', 'G', 'S', '1'};
#endif
constexpr uint32_t SAVE_IDLE_MS = 2000;   // /lists.dat: once the keypad is idle
}  // namespace

using numos::data::ListKind;
using numos::data::ListStore;

// ════════════════════════════════════════════════════════════════════════════
// Lifecycle
// ════════════════════════════════════════════════════════════════════════════

RegressionApp::RegressionApp() = default;
RegressionApp::~RegressionApp() { end(); }

void RegressionApp::begin() {
    if (_screen) return;
    numos::data::loadListStoreOnce();
    loadPrefs();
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
    lv_obj_set_size(_footer, 308, lv_font_get_line_height(prose(10)));   // one line: DOTS truncates
    lv_label_set_long_mode(_footer, LV_LABEL_LONG_MODE_DOTS);

    // WHY: fits are lazy (11 models per edit is too slow per key on the
    // device). The Data tab's flag badges still need them: fit once the keypad
    // has been idle for FIT_IDLE_MS. Every key restarts the wait.
    _fitTimer = lv_timer_create(fitTimerCb, FIT_IDLE_MS, this);
    lv_timer_pause(_fitTimer);
    // The shared lists are written after an edit once the keypad has been
    // idle for SAVE_IDLE_MS, and when the app closes: not per keystroke.
    _saveTimer = lv_timer_create(saveTimerCb, SAVE_IDLE_MS, this);
    lv_timer_pause(_saveTimer);
    syncFromStore();   // lists changed since the last session: the fits are stale
    scheduleFits();

    showTab(Tab::DATA);
}

void RegressionApp::saveTimerCb(lv_timer_t* t) {
    lv_timer_pause(t);
    numos::data::saveListStoreIfChanged();
}

void RegressionApp::scheduleFits() {
    if (!_fitTimer || !_fitsDirty) return;
    lv_timer_reset(_fitTimer);
    lv_timer_resume(_fitTimer);
}

void RegressionApp::fitTimerCb(lv_timer_t* t) {
    auto* self = static_cast<RegressionApp*>(lv_timer_get_user_data(t));
    lv_timer_pause(t);
    if (!self->_screen || !self->_fitsDirty || self->_tab != Tab::DATA || self->_overlayKind != Overlay::NONE) return;
    self->ensureFits();
    if (self->_dataPanel) lv_obj_invalidate(self->_dataPanel);
}

void RegressionApp::end() {
    if (!_screen) return;
    if (_fitTimer) { lv_timer_delete(_fitTimer); _fitTimer = nullptr; }
    if (_saveTimer) { lv_timer_delete(_saveTimer); _saveTimer = nullptr; }
    numos::data::saveListStoreIfChanged();
    clearBody();
    _statusBar.destroy();
    lv_obj_delete(_screen);
    _screen = _tabStrip = _footer = _dataPanel = _body = _overlay = nullptr;
    _typing = _tabsFocused = _predicting = _onHeader = false;
    _overlayKind = Overlay::NONE;
    _trace = -1;
    _tab = Tab::DATA;
}

void RegressionApp::load() {
    if (!_screen) begin();
    _typing = _tabsFocused = _predicting = _hasPrediction = _onHeader = false;
    if (_overlay) { lv_obj_delete(_overlay); _overlay = nullptr; }
    _overlayKind = Overlay::NONE;
    _trace = -1;
    syncFromStore();   // another app may have changed the lists
    showTab(Tab::DATA);
    _statusBar.update();
    lv_screen_load_anim(_screen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, false);
}

// ════════════════════════════════════════════════════════════════════════════
// Settings
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::loadPrefs() {
    if (_prefsLoaded) return;
    _prefsLoaded = true;
#if REGRESSION_HAS_FS
    // exists() first: opening or removing a missing file logs an [E] line.
    if (!LittleFS.exists(PREFS_PATH)) return;
    auto file = LittleFS.open(PREFS_PATH, "r");
    if (!file) return;   // first run: defaults
    // v1: 8 bytes (settings). v2: 12 bytes, + x columns and the four lists.
    uint8_t rec[12] = {};
    const size_t size = file.size();
    const bool complete = (size == 8 || size == 12) && file.read(rec, size) == size;
    file.close();
    if (!complete || std::memcmp(rec, PREFS_MAGIC, 4) != 0) return;
    if (!((rec[4] == 1 && size == 8) || (rec[4] == 2 && size == 12))) return;
    _autoEnabled = rec[5] & 1;
    _autoWarned  = rec[5] & 2;
    _showBand    = rec[5] & 4;
    _showResid   = rec[5] & 8;
    if (rec[4] == 2) {
        bool good = rec[6] >= 1 && rec[6] <= RE::MAX_X;
        for (int c = 0; c < 4; ++c) good = good && rec[8 + c] < ListStore::kMaxLists;
        if (good) {
            _nx = rec[6];
            for (int c = 0; c < 4; ++c) _bind[c] = rec[8 + c];
        }
    }
#endif
}

void RegressionApp::savePrefs() const {
#if REGRESSION_HAS_FS
#if NUMOS_BOARD_PROD_WROOM1U_N16R8 && NUMOS_PRODUCTION_DEMO_PROFILE
    if (numos::demo::safeModeActive()) return;
#endif
    const uint8_t rec[12] = {PREFS_MAGIC[0], PREFS_MAGIC[1], PREFS_MAGIC[2], PREFS_MAGIC[3], 2,
                             static_cast<uint8_t>((_autoEnabled ? 1 : 0) | (_autoWarned ? 2 : 0) |
                                                  (_showBand ? 4 : 0) | (_showResid ? 8 : 0)),
                             static_cast<uint8_t>(_nx), 0,
                             static_cast<uint8_t>(_bind[0]), static_cast<uint8_t>(_bind[1]),
                             static_cast<uint8_t>(_bind[2]), static_cast<uint8_t>(_bind[3])};
    if (LittleFS.exists(PREFS_TEMP)) LittleFS.remove(PREFS_TEMP);
    auto file = LittleFS.open(PREFS_TEMP, "w");
    if (!file) return;
    const bool complete = file.write(rec, sizeof(rec)) == sizeof(rec);
    file.close();
    if (!complete) { LittleFS.remove(PREFS_TEMP); return; }
    if (LittleFS.exists(PREFS_PATH)) LittleFS.remove(PREFS_PATH);
    LittleFS.rename(PREFS_TEMP, PREFS_PATH);
#endif
}

// ════════════════════════════════════════════════════════════════════════════
// Tabs and footer
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::clearBody() {
    // WHY: canvases hold borrowed AST pointers; detach them before any tree dies.
    for (auto& canvas : _canvas) detach(canvas);
    for (auto& node : _node) node.reset();
    _selector = _plot = _info = _note = _statsPanel = nullptr;
    if (_body) lv_obj_clean(_body);
}

void RegressionApp::showTab(Tab t) {
    if (t != _tab) {
        _trace = -1;
        _statsTop = 0;
        _predicting = false;
        _hasPrediction = false;
    }
    _tab = t;
    clearBody();
    const bool data = t == Tab::DATA;
    const bool overlay = _overlayKind != Overlay::NONE;
    setHidden(_dataPanel, !data || overlay);
    setHidden(_body, data || overlay);
    if (!data) ensureFits();
    switch (t) {
        case Tab::DATA:  refreshTable(); break;
        case Tab::MODEL: buildModelTab(); break;
        case Tab::GRAPH: buildGraphTab(); break;
        case Tab::STATS: buildStatsTab(); break;
    }
    invalidateAll();
    refreshFooter();
}

void RegressionApp::rebuild() { showTab(_tab); }

void RegressionApp::invalidateAll() {
    if (_tabStrip) lv_obj_invalidate(_tabStrip);
    if (_dataPanel) lv_obj_invalidate(_dataPanel);
    if (_overlay) lv_obj_invalidate(_overlay);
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
            drawBox(layer, x1 + 14, a.y1 + TAB_H - 2, x2 - 14, a.y1 + TAB_H - 1, ACCENT, 1);
    }
    drawHLine(layer, a.x1, a.x2, a.y1 + TAB_H + 1, RULE);
}

void RegressionApp::refreshFooter() {
    if (!_footer) return;
    std::string hint;
    switch (_overlayKind) {
        case Overlay::MENU:          hint = "\xE2\x86\x91\xE2\x86\x93 Choose   EXE / \xE2\x86\x90\xE2\x86\x92 Change   BACK Close"; break;
        case Overlay::CONFIRM_CLEAR: hint = "EXE Clear all   BACK Keep"; break;
        case Overlay::AUTO_WARNING:  hint = "EXE Use Auto   BACK Cancel"; break;
        case Overlay::LISTS:         hint = "\xE2\x86\x91\xE2\x86\x93 Choose   EXE Use list   BACK Close"; break;
        case Overlay::MODELS: {
            hint = "\xE2\x86\x91\xE2\x86\x93 Choose   EXE Use model   BACK Close";
            if (_listFocus >= 0 && _listFocus < _listCount && _listOrder[_listFocus] != AUTO) {
                const Result& r = _fits[_listOrder[_listFocus] - 1];
                if (r.ok && r.shape != RE::Shape::Ok) hint = shapeMessage(r.shape);
            }
            break;
        }
        case Overlay::NONE:
            if (_tabsFocused) hint = "\xE2\x86\x90\xE2\x86\x92 Switch tab   \xE2\x86\x93 Enter   BACK Data";
            else if (_tab == Tab::DATA) {
                const int textCol = textColumn();
                if (_typing) hint = "EXE Confirm   DEL Erase   (\xE2\x88\x92) Sign   BACK Cancel";
                else if (_onHeader) hint = "\xE2\x86\x90\xE2\x86\x92 Column   EXE Choose list   \xE2\x86\x93 Table   \xE2\x86\x91 Tabs";
                else if (textCol >= 0)
                    hint = std::string(ListStore::instance().name(_bind[storageCol(textCol)])) +
                           " holds text: \xE2\x86\x91 on its column head picks a list";
                else if (_row < _rows && rowMuted(_row)) hint = "Excluded from the fit   FORMAT Include   AC Delete";
                else if (_listRows > MAX_ROWS && _row >= _rows - 1)
                    hint = "Regression uses the first " + std::to_string(MAX_ROWS) + " rows of the lists";
                else hint = "Type a number   EXE Next   AC Delete   FORMAT Exclude";
            }
            else if (_tab == Tab::MODEL) hint = "\xE2\x86\x90\xE2\x86\x92 Model   EXE Compare all   TOOLS Menu";
            else if (_tab == Tab::GRAPH) {
                if (_predicting) hint = "EXE Predict   DEL Erase   (\xE2\x88\x92) Sign   BACK Cancel";
                else if (_trace >= 0) hint = "\xE2\x86\x90\xE2\x86\x92 Trace   0\xE2\x80\x93" "9 Predict   BACK Stop";
                else if (_hasPrediction) hint = "0\xE2\x80\x93" "9 New x   \xE2\x86\x90\xE2\x86\x92 Trace   BACK Clear";
                else hint = "\xE2\x86\x90\xE2\x86\x92 Trace   0\xE2\x80\x93" "9 Predict   FORMAT Residuals   EXE Models";
            } else hint = "\xE2\x86\x91\xE2\x86\x93 Scroll   \xE2\x86\x90\xE2\x86\x92 Model   EXE Compare all";
            break;
    }
    lv_label_set_text(_footer, hint.c_str());
}

// ════════════════════════════════════════════════════════════════════════════
// Data tab
// ════════════════════════════════════════════════════════════════════════════

bool RegressionApp::cellHas(int sc, int r) const {
    const ListStore& s = ListStore::instance();
    return s.kind(_bind[sc]) == ListKind::Numeric && s.has(_bind[sc], r);
}

double RegressionApp::cellValue(int sc, int r) const { return ListStore::instance().value(_bind[sc], r); }

bool RegressionApp::rowComplete(int r) const {
    if (!cellHas(YCOL, r)) return false;
    for (int j = 0; j < _nx; ++j) if (!cellHas(j, r)) return false;
    return true;
}

// Empty in every shown list (text included: a label is not nothing).
bool RegressionApp::rowEmpty(int r) const {
    for (int c = 0; c <= _nx; ++c) if (ListStore::instance().has(_bind[storageCol(c)], r)) return false;
    return true;
}

bool RegressionApp::rowMuted(int r) const {
    for (int c = 0; c <= _nx; ++c) if (ListStore::instance().muted(_bind[storageCol(c)], r)) return true;
    return false;
}

int RegressionApp::shownLists(int out[4]) const {
    int n = 0;
    for (int c = 0; c <= _nx; ++c) {
        const int l = _bind[storageCol(c)];
        bool seen = false;
        for (int i = 0; i < n; ++i) seen = seen || out[i] == l;
        if (!seen) out[n++] = l;
    }
    return n;
}

int RegressionApp::textColumn() const {
    for (int c = 0; c <= _nx; ++c)
        if (ListStore::instance().kind(_bind[storageCol(c)]) == ListKind::Categorical) return c;
    return -1;
}

std::string RegressionApp::shownListNames() const {
    int lists[4];
    const int n = shownLists(lists);
    std::string out;
    for (int i = 0; i < n; ++i) {
        if (i > 0) out += i == n - 1 ? " and " : ", ";
        out += ListStore::instance().name(lists[i]);
    }
    return out;
}

// Rows follow the shown lists; a change made anywhere (here or in another
// app) makes the fits stale.
void RegressionApp::syncFromStore() {
    const ListStore& s = ListStore::instance();
    int len = 0;
    for (int c = 0; c <= _nx; ++c) len = std::max(len, s.rows(_bind[storageCol(c)]));
    _listRows = len;
    _rows = std::min(len, MAX_ROWS);
    _row = std::max(0, std::min(_row, std::min(_rows, MAX_ROWS - 1)));
    if (s.revision() != _seenRevision) {
        _seenRevision = s.revision();
        dataChanged();
    }
}

bool RegressionApp::rowFlagged(int r) const {
    if (_fitsDirty || _status != Status::OK) return false;
    for (int i = 0; i < _points; ++i) {
        if (_sampleRow[i] != r) continue;
        const auto& p = _pinfo[i];
        return p.outlier || p.highLeverage || p.influential;
    }
    return false;
}

void RegressionApp::refreshTable() {
    const int shown = std::min(_rows + 1, MAX_ROWS);   // + the waiting new row
    _row = std::max(0, std::min(_row, shown - 1));
    _col = std::max(0, std::min(_col, _nx));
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
    const int cols = _nx + 1;
    const int gap = 4;
    const int colW = (TABLE_R - TABLE_X - (cols - 1) * gap) / cols;
    const lv_font_t* font = cols <= 3 ? prose(14) : prose(12);
    auto colX = [&](int c) { return X + TABLE_X + c * (colW + gap); };

    drawText(layer, "#", prose(12), FAINT, LV_TEXT_ALIGN_CENTER, X + IDX_X, Y + 2, X + IDX_X + IDX_W - 1, Y + HEAD_H);
    static const char* const heads1[] = {"x", "y"};
    static const char* const headsN[] = {"x\xE2\x82\x81", "x\xE2\x82\x82", "x\xE2\x82\x83"};
    const ListStore& store = ListStore::instance();
    for (int c = 0; c < cols; ++c) {
        const char* head = c == _nx ? "y" : (_nx == 1 ? heads1[0] : headsN[c]);
        const int x1 = colX(c), x2 = x1 + colW - 1;
        const bool focus = _onHeader && !_tabsFocused && _overlayKind == Overlay::NONE && c == _col;
        if (focus) drawBox(layer, x1, Y, x2, Y + HEAD_H, FOCUS_FILL, 4, 2, ACCENT);
        const int headW = textWidth(head, prose(14));
        drawText(layer, head, prose(14), focus ? ACCENT_DARK : MUTED, LV_TEXT_ALIGN_RIGHT, x1 + 6, Y,
                 x2 - 11, Y + HEAD_H);
        // The list this column reads, on the left of its head.
        const int list = _bind[storageCol(c)];
        const bool text = store.kind(list) == ListKind::Categorical;
        std::string name = store.name(list);
        const int room = colW - headW - 22;
        if (textWidth(name.c_str(), prose(10)) > room) {
            while (name.size() > 1 && textWidth((name + "\xE2\x80\xA6").c_str(), prose(10)) > room) {
                size_t cut = name.size() - 1;
                while (cut > 0 && (static_cast<unsigned char>(name[cut]) & 0xC0) == 0x80) --cut;
                name.erase(cut);
            }
            name += "\xE2\x80\xA6";
        }
        drawText(layer, name.c_str(), prose(10), text ? ACCENT : focus ? ACCENT_DARK : AXIS, LV_TEXT_ALIGN_LEFT,
                 x1 + 6, Y + 5, x2 - headW - 12, Y + HEAD_H);
    }
    drawHLine(layer, X + IDX_X, X + TABLE_R - 2, Y + HEAD_H + 1, RULE);

    const int shown = std::min(_rows + 1, MAX_ROWS);
    for (int i = 0; i < VISIBLE_ROWS; ++i) {
        const int r = _top + i;
        if (r >= shown) break;
        const int y = Y + ROW_Y0 + i * ROW_H;
        char idx[8];
        std::snprintf(idx, sizeof(idx), "%d", r + 1);
        // The waiting new row reads lighter; an incomplete row is in the
        // accent colour; a point the fit flags sits on an amber tag.
        const bool flagged = r < _rows && rowFlagged(r);
        const bool excluded = r < _rows && rowMuted(r);
        if (flagged) drawBox(layer, X + IDX_X + 2, y + 2, X + IDX_X + IDX_W - 3, y + ROW_H - 4, FLAG, 6);
        const uint32_t idxColor = flagged ? FLAG_TEXT : r >= _rows || excluded ? FAINT
                                : rowComplete(r) ? MUTED : ACCENT;
        drawText(layer, idx, prose(12), idxColor, LV_TEXT_ALIGN_CENTER, X + IDX_X, y + 3, X + IDX_X + IDX_W - 1,
                 y + ROW_H - 2);
        for (int c = 0; c < cols; ++c) {
            const int sc = storageCol(c);
            const int x1 = colX(c), x2 = x1 + colW - 1;
            const bool focus = !_tabsFocused && !_onHeader && _overlayKind == Overlay::NONE && r == _row && c == _col;
            const bool typing = focus && _typing;
            if (focus) drawBox(layer, x1, y, x2, y + ROW_H - 2, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, ACCENT);
            else drawHLine(layer, x1, x2, y + ROW_H - 2, RULE);
            const int maxW = colW - 20;
            std::string value;
            if (typing) {
                for (int k = 0; k < _len; ++k) {
                    if (_buf[k] == '-') value += MINUS;
                    else if (_buf[k] == 'e') value += "E";
                    else value += _buf[k];
                }
                // Long entries show their end, like a calculator's entry line.
                while (!value.empty() && textWidth(value.c_str(), font) > maxW - 8) {
                    size_t cut = 1;
                    while (cut < value.size() && (static_cast<unsigned char>(value[cut]) & 0xC0) == 0x80) ++cut;
                    value.erase(0, cut);
                    if (value.compare(0, 3, "\xE2\x80\xA6") != 0) value = "\xE2\x80\xA6" + value;
                }
            } else if (r < _rows && cellHas(sc, r)) {
                value = fitNumber(cellValue(sc, r), 10, font, maxW);
            } else if (r < _rows && store.has(_bind[sc], r)) {   // a label of a text list: not a number
                value = store.label(_bind[sc], static_cast<int>(store.value(_bind[sc], r)));
                while (value.size() > 1 && textWidth(value.c_str(), font) > maxW) value.pop_back();
            }
            const bool cellOut = !typing && r < _rows && store.muted(_bind[sc], r);
            const uint32_t ink = cellOut || (!typing && r < _rows && !cellHas(sc, r)) ? FAINT
                               : focus ? ACCENT_DARK : excluded ? MUTED : TEXT;
            if (!value.empty()) {
                const int ty = y + (cols <= 3 ? 1 : 3);
                drawText(layer, value.c_str(), font, ink, LV_TEXT_ALIGN_RIGHT, x1 + 4, ty, x2 - 12, y + ROW_H - 2);
                if (cellOut) {   // struck through: still there, left out of the fit
                    const int w = std::min(textWidth(value.c_str(), font), maxW);
                    drawHLine(layer, x2 - 12 - w - 1, x2 - 11, ty + lv_font_get_line_height(font) / 2 + 1, MUTED);
                }
            }
            if (typing) drawBox(layer, x2 - 10, y + 3, x2 - 9, y + 16, ACCENT, 0);
        }
    }
    if (shown > VISIBLE_ROWS) {
        const int track = VISIBLE_ROWS * ROW_H - 2;
        const int h = std::max(12, track * VISIBLE_ROWS / shown);
        const int y = Y + ROW_Y0 + (track - h) * _top / std::max(1, shown - VISIBLE_ROWS);
        drawBox(layer, X + 315, y, X + 317, y + h - 1, FAINT, 1);
    }
}

void RegressionApp::startTyping(const char* initial) {
    _typing = true;
    std::snprintf(_buf, sizeof(_buf), "%s", initial);
    _len = static_cast<int>(std::strlen(_buf));
}

// Digits, '.', ×10ⁿ, sign and DEL on the entry buffer (Data cells and the
// Graph's x). True when the key was used.
bool RegressionApp::editBuffer(const KeyEvent& ev) {
    const int digit = keyCodeDigitValue(ev.code);
    char* e = std::strchr(_buf, 'e');
    if (digit >= 0) {
        if (_len < BUF_LEN) { _buf[_len++] = static_cast<char>('0' + digit); _buf[_len] = '\0'; }
        return true;
    }
    switch (ev.code) {
        case KeyCode::DOT:
            if (!e && !std::strchr(_buf, '.') && _len < BUF_LEN - 1) {
                if (_len == 0 || (_len == 1 && _buf[0] == '-')) _buf[_len++] = '0';
                _buf[_len++] = '.';
                _buf[_len] = '\0';
            }
            return true;
        case KeyCode::EXP: {
            bool digits = false;
            for (int k = 0; k < _len; ++k) digits = digits || (_buf[k] >= '0' && _buf[k] <= '9');
            if (!e && digits && _len < BUF_LEN) { _buf[_len++] = 'e'; _buf[_len] = '\0'; }
            return true;
        }
        case KeyCode::NEGATE: case KeyCode::SUB: {
            if (ev.action != KeyAction::PRESS) return true;
            // After ×10ⁿ the sign belongs to the exponent.
            const int at = e ? static_cast<int>(e - _buf) + 1 : 0;
            if (_buf[at] == '-') { std::memmove(_buf + at, _buf + at + 1, _len - at); --_len; }
            else if (_len < BUF_LEN) { std::memmove(_buf + at + 1, _buf + at, _len - at + 1); _buf[at] = '-'; ++_len; }
            return true;
        }
        case KeyCode::DEL:
            if (_len > 0) _buf[--_len] = '\0';
            return true;
        default:
            return false;
    }
}

namespace {
// The entry as a number: a trailing "e" or "e−" counts as ×10⁰.
bool parseEntry(const char* buf, double& value, bool& empty) {
    char tmp[32];
    std::snprintf(tmp, sizeof(tmp), "%s", buf);
    size_t n = std::strlen(tmp);
    while (n > 0 && (tmp[n - 1] == 'e' || (tmp[n - 1] == '-' && n >= 2 && tmp[n - 2] == 'e'))) tmp[--n] = '\0';
    empty = n == 0 || std::strcmp(tmp, "-") == 0;
    if (empty) return true;
    char* end = nullptr;
    value = std::strtod(tmp, &end);
    if (value == 0.0) value = 0.0;
    return end && end != tmp && *end == '\0' && std::isfinite(value);
}
}  // namespace

void RegressionApp::commitTyping() {
    if (!_typing) return;
    _typing = false;
    double value = 0.0;
    bool empty = false;
    if (!parseEntry(_buf, value, empty)) return;   // unparsable text: keep the old value
    if (_row >= _rows && (empty || _rows >= MAX_ROWS)) return;
    ListStore& s = ListStore::instance();
    const int list = _bind[storageCol(_col)];
    if (empty) s.clearCell(list, _row);
    else s.setValue(list, _row, value);   // refused on a text list: nothing changes
    compactRow(_row);
    syncFromStore();
}

void RegressionApp::cancelTyping() {
    _typing = false;
    _len = 0;
    _buf[0] = '\0';
}

void RegressionApp::dataChanged() {
    _fitsDirty = true;
    _hasDiag = false;
    _hasPrediction = false;
    scheduleFits();
    if (_saveTimer) { lv_timer_reset(_saveTimer); lv_timer_resume(_saveTimer); }
}

// A row left with no value in any shown list disappears, as before the lists
// were shared: the same row goes from each of those lists.
void RegressionApp::compactRow(int row) {
    if (row < 0 || row >= _rows || !rowEmpty(row)) return;
    int lists[4];
    const int n = shownLists(lists);
    for (int i = 0; i < n; ++i) ListStore::instance().deleteRow(lists[i], row);
}

void RegressionApp::deleteRow(int row) {
    if (row < 0 || row >= _rows) return;
    int lists[4];
    const int n = shownLists(lists);
    for (int i = 0; i < n; ++i) ListStore::instance().deleteRow(lists[i], row);
    syncFromStore();
    _row = std::min(_row, _rows);
}

// Stable sort of the shown lists together by x₁ (whole lists, past
// MAX_ROWS too); rows without x₁ keep their order at the end. Exclusion
// marks move with their values. Not done while a shown list holds text.
void RegressionApp::sortRows() {
    if (textColumn() >= 0) return;
    ListStore& s = ListStore::instance();
    int lists[4];
    const int n = shownLists(lists);
    const int len = _listRows;
    const int key = _bind[0];
    std::vector<uint16_t, cas::PSRAMAllocator<uint16_t>> order;
    std::vector<double, cas::PSRAMAllocator<double>> values;
    std::vector<uint8_t, cas::PSRAMAllocator<uint8_t>> marks;
    try {
        order.resize(static_cast<size_t>(len));
        values.resize(static_cast<size_t>(len));
        marks.resize(static_cast<size_t>(len));
    } catch (const std::bad_alloc&) {
        return;
    }
    for (int r = 0; r < len; ++r) order[r] = static_cast<uint16_t>(r);
    std::stable_sort(order.begin(), order.end(), [&](uint16_t a, uint16_t b) {
        const bool ha = s.has(key, a), hb = s.has(key, b);
        if (ha != hb) return ha;
        return ha && s.value(key, a) < s.value(key, b);
    });
    for (int i = 0; i < n; ++i) {
        for (int r = 0; r < len; ++r) {
            values[r] = s.value(lists[i], order[r]);
            marks[r] = s.muted(lists[i], order[r]) ? 1 : 0;
        }
        if (!s.setValues(lists[i], values.data(), len)) continue;
        for (int r = 0; r < len; ++r) if (marks[r]) s.setMuted(lists[i], r, true);
    }
    syncFromStore();
}

void RegressionApp::clearData() {
    int lists[4];
    const int n = shownLists(lists);
    for (int i = 0; i < n; ++i) ListStore::instance().clearList(lists[i]);
    _row = 0; _col = 0; _top = 0;
    syncFromStore();
}

// FORMAT: leave the focused point out of the fit, or put it back. Every
// shown value of the row is marked, so Statistics leaves it out too.
void RegressionApp::toggleRowMute() {
    if (_row >= _rows || rowEmpty(_row)) return;
    ListStore& s = ListStore::instance();
    const bool mute = !rowMuted(_row);
    for (int c = 0; c <= _nx; ++c) {
        const int l = _bind[storageCol(c)];
        if (s.has(l, _row)) s.setMuted(l, _row, mute);
    }
    syncFromStore();
}

void RegressionApp::setColumns(int nx) {
    nx = std::max(1, std::min(RE::MAX_X, nx));
    if (nx == _nx) return;
    _nx = nx;
    _col = std::min(_col, _nx);
    savePrefs();
    syncFromStore();
    dataChanged();
}

void RegressionApp::moveFocus(int dr, int dc) {
    const int last = std::min(_rows, MAX_ROWS - 1);
    _row = std::max(0, std::min(last, _row + dr));
    _col = std::max(0, std::min(_nx, _col + dc));
}

void RegressionApp::advance() {
    if (_col < _nx) { ++_col; return; }
    if (_row >= MAX_ROWS - 1) return;   // full table: stay on the last y
    _col = 0;
    moveFocus(1, 0);
}

// ════════════════════════════════════════════════════════════════════════════
// Fit
// ════════════════════════════════════════════════════════════════════════════

RE::Model RegressionApp::effectiveModel() const {
    if (_choice == AUTO) return _autoPick >= 0 ? static_cast<Model>(_autoPick) : Model::LINEAR;
    return static_cast<Model>(_choice - 1);
}

RE::Model RegressionApp::model() const { return effectiveModel(); }

const RE::Result& RegressionApp::current() const { return _fits[static_cast<int>(effectiveModel())]; }

void RegressionApp::ensureFits() {
    if (!_fitsDirty) return;
    _points = _incomplete = _excluded = 0;
    for (int r = 0; r < _rows; ++r) {
        if (rowComplete(r)) {
            if (rowMuted(r)) { ++_excluded; continue; }
            RE::Sample& s = _samples[_points];
            for (int j = 0; j < RE::MAX_X; ++j) s.x[j] = j < _nx ? cellValue(j, r) : 0.0;
            s.y = cellValue(YCOL, r);
            _sampleRow[_points++] = r;
        } else {
            bool any = cellHas(YCOL, r);
            for (int j = 0; j < _nx; ++j) any = any || cellHas(j, r);
            if (any) ++_incomplete;
        }
    }
    for (int m = 0; m < RE::NUM_MODELS; ++m) {
        const Model model = static_cast<Model>(m);
        if (model == Model::MULTI && _nx < 2) {
            _fits[m] = Result();
            _fits[m].model = Model::MULTI;
            _fits[m].status = RE::Status::Failed;
            continue;
        }
        _fits[m] = RE::fit(model, _samples, _points, model == Model::MULTI ? _nx : 1);
    }
    _autoPick = _autoEnabled ? RE::autoSelect(_fits) : -1;
    _fitsDirty = false;
    computeCurrent();
}

void RegressionApp::computeCurrent() {
    const Model m = effectiveModel();
    const Result& r = current();
    if (_choice == AUTO && _autoPick < 0) _status = Status::AutoNone;
    else if (m == Model::MULTI && _nx < 2) _status = Status::NeedColumns;
    else if (r.ok) _status = Status::OK;
    else {
        switch (r.status) {
            case RE::Status::FewPoints:     _status = Status::FewPoints; break;
            case RE::Status::SameX:         _status = Status::SameX; break;
            case RE::Status::DomainX:       _status = Status::DomainX; break;
            case RE::Status::DomainY:       _status = Status::DomainY; break;
            case RE::Status::DomainXY:      _status = Status::DomainXY; break;
            case RE::Status::NoConvergence: _status = Status::NoConvergence; break;
            case RE::Status::Collinear:     _status = Status::Collinear; break;
            default:                        _status = Status::Failed; break;
        }
    }
    for (int j = 0; j < RE::MAX_PARAMS; ++j) _coef[j] = r.p[j];
    _hasDiag = false;
    for (int i = 0; i < _points; ++i) _pinfo[i] = RE::PointInfo();
    if (_status == Status::OK) {
        // A term whose contribution over the data is below 1e-9 of the largest
        // |y| is rounding noise (y = x² fitted exactly leaves b ≈ 3.6e-15): 0.
        double yScale = 0, xs[RE::MAX_X] = {}, lx = 0;
        for (int i = 0; i < _points; ++i) {
            yScale = std::max(yScale, std::fabs(_samples[i].y));
            for (int j = 0; j < RE::MAX_X; ++j) xs[j] = std::max(xs[j], std::fabs(_samples[i].x[j]));
            if (_samples[i].x[0] > 0) lx = std::max(lx, std::fabs(std::log(_samples[i].x[0])));
        }
        const double tol = 1e-9 * (yScale > 0.0 ? yScale : 1.0);
        auto snap = [&](int j, double scale) { if (std::fabs(_coef[j]) * scale < tol) _coef[j] = 0.0; };
        switch (m) {
            case Model::LINEAR: case Model::MEDMED: case Model::QUADRATIC: case Model::CUBIC: case Model::QUARTIC: {
                const int deg = r.params - 1;
                for (int j = 0; j <= deg; ++j) snap(j, std::pow(std::max(xs[0], 1e-300), deg - j));
                break;
            }
            case Model::LN: snap(0, 1); snap(1, lx); break;
            case Model::SIN: snap(3, 1); if (std::fabs(_coef[2]) < 1e-9) _coef[2] = 0.0; break;
            case Model::MULTI:
                for (int j = 0; j < r.nx; ++j) snap(j, xs[j]);
                snap(r.nx, 1);
                break;
            default: break;
        }
        _hasDiag = RE::diagnose(r, _samples, _points, _diag);
        if (!_hasDiag) _diag = RE::Diagnostics();
        RE::pointInfo(r, _diag, _samples, _points, _pinfo);
    }
    // Trace order: by x (by fitted value for MULTI).
    for (int i = 0; i < _points; ++i) _order[i] = i;
    const bool byFit = m == Model::MULTI && _status == Status::OK;
    std::sort(_order, _order + _points, [&](int a, int b) {
        return byFit ? _pinfo[a].fitted < _pinfo[b].fitted : _samples[a].x[0] < _samples[b].x[0];
    });
    if (_trace >= _points) _trace = -1;
}

// The fitted equation as the user reads it (or, with `general`, the model's
// form with letters): zero terms dropped, coefficient 1 written as just x,
// signs folded into + / −, x² never x^1.
NodePtr RegressionApp::equationNode(bool general, int digits, bool inlineFraction) const {
    const Model m = effectiveModel();
    const Result& res = current();
    auto row = makeRow();
    NodeRow* r = asRow(row);
    r->appendChild(makeVariable('y'));
    r->appendChild(makeRelation(OpKind::Eq));
    auto C = [&](int j) { return general ? Coef{0, static_cast<char>('a' + j)} : Coef{_coef[j], 0}; };
    const bool aBig = !general && RE::aExtreme(res);
    // a written as a factor in front of something else: e^(ln a) when a does
    // not fit a double, nothing when it is 1.
    auto aFactor = [&](NodeRow* target) {
        if (general) { target->appendChild(makeVariable('a')); return true; }
        if (aBig) {
            target->appendChild(makePower(makeConstant(ConstKind::E), valueNode(res.lnA, digits)));
            return true;
        }
        if (showsAsOne(_coef[0], digits)) return false;
        appendAll(target, valueNode(_coef[0], digits));
        return true;
    };
    bool first = true;
    switch (m) {
        case Model::LINEAR: case Model::MEDMED: case Model::QUADRATIC: case Model::CUBIC: case Model::QUARTIC: {
            const int deg = RE::paramCount(m) - 1;
            for (int j = 0; j <= deg; ++j) appendTerm(r, first, C(j), deg - j > 0 ? xPower(deg - j) : nullptr, digits);
            break;
        }
        case Model::LN:
            appendTerm(r, first, C(0), nullptr, digits);
            appendTerm(r, first, C(1), makeFunction(FuncKind::Ln, rowOf(makeVariable('x'))), digits);
            break;
        case Model::EXP: {
            if (aFactor(r)) r->appendChild(makeOperator(OpKind::UnitProduct));
            NodePtr base = general ? rowOf(makeVariable('b')) : valueNode(_coef[1], digits);
            r->appendChild(makePower(std::move(base), rowOf(makeVariable('x'))));
            first = false;
            break;
        }
        case Model::POWER: {
            const bool hadA = aFactor(r);
            if (general) r->appendChild(makePower(makeVariable('x'), rowOf(makeVariable('b'))));
            else if (_coef[1] == 0.0) { if (!hadA) r->appendChild(makeNumber("1")); }
            else if (showsAsOne(_coef[1], digits) && _coef[1] > 0) r->appendChild(makeVariable('x'));
            else r->appendChild(makePower(makeVariable('x'), valueNode(_coef[1], digits)));
            first = false;
            break;
        }
        case Model::SIN: {
            if (general) r->appendChild(makeVariable('a'));
            else if (!showsAsOne(_coef[0], digits)) appendAll(r, valueNode(_coef[0], digits));
            auto arg = makeRow();
            bool argFirst = true;
            appendTerm(asRow(arg), argFirst, C(1), makeVariable('x'), digits);
            appendTerm(asRow(arg), argFirst, C(2), nullptr, digits);
            r->appendChild(makeFunction(FuncKind::Sin, std::move(arg)));
            first = false;
            appendTerm(r, first, C(3), nullptr, digits);
            break;
        }
        case Model::LOGISTIC: {
            NodePtr num = general ? rowOf(makeVariable('c')) : valueNode(_coef[2], digits);
            auto den = makeRow();
            NodeRow* d = asRow(den);
            d->appendChild(makeNumber("1"));
            d->appendChild(makeOperator(OpKind::Add));
            auto exponent = makeRow();
            NodeRow* ex = asRow(exponent);
            if (general) {
                d->appendChild(makeVariable('a'));
                ex->appendChild(makeOperator(OpKind::Sub));
                ex->appendChild(makeVariable('b'));
                ex->appendChild(makeVariable('x'));
            } else {
                bool exFirst = true;
                if (aBig) appendTerm(ex, exFirst, Coef{res.lnA, 0}, nullptr, digits);
                else if (!showsAsOne(_coef[0], digits)) appendAll(d, valueNode(_coef[0], digits));
                appendTerm(ex, exFirst, Coef{-_coef[1], 0}, makeVariable('x'), digits);
            }
            d->appendChild(makePower(makeConstant(ConstKind::E), std::move(exponent)));
            if (inlineFraction) {
                // c/(1 + a·e^(−bx)) on one line, the solidus an ordinary atom as in TeX.
                appendAll(r, std::move(num));
                r->appendChild(std::make_unique<NodeSymbol>("/", true, MathClass::ORD));
                r->appendChild(makeParen(std::move(den)));
            } else {
                r->appendChild(makeFraction(std::move(num), std::move(den)));
            }
            first = false;
            break;
        }
        case Model::MULTI: {
            const int nx = std::max(2, _nx);
            for (int j = 0; j < nx; ++j) appendTerm(r, first, C(j), xSub(j + 1), digits);
            appendTerm(r, first, C(nx), nullptr, digits);
            break;
        }
    }
    if (first) r->appendChild(makeNumber("0"));
    return row;
}

std::string RegressionApp::equationText() const {
    if (_status != Status::OK) return "none";
    const Model m = effectiveModel();
    const Result& res = current();
    std::string s = "y=";
    bool first = true;
    char buf[48];
    auto num = [&](double v) { formatNumber(v, SHOW_DIGITS, buf, sizeof(buf), false); return std::string(buf); };
    auto aText = [&]() -> std::string {
        if (RE::aExtreme(res)) return "e^(" + num(res.lnA) + ")";
        return showsAsOne(_coef[0]) ? "" : num(_coef[0]);
    };
    switch (m) {
        case Model::LINEAR: case Model::MEDMED: case Model::QUADRATIC: case Model::CUBIC: case Model::QUARTIC: {
            const int deg = res.params - 1;
            for (int j = 0; j <= deg; ++j) {
                const int pw = deg - j;
                std::string f = pw == 0 ? "" : pw == 1 ? "x" : "x^" + std::to_string(pw);
                appendTermText(s, first, _coef[j], pw ? f.c_str() : nullptr);
            }
            break;
        }
        case Model::LN:
            appendTermText(s, first, _coef[0], nullptr);
            appendTermText(s, first, _coef[1], "ln(x)");
            break;
        case Model::EXP: {
            const std::string a = aText();
            s += a.empty() ? "" : a + "*";
            s += num(_coef[1]) + "^x";
            first = false;
            break;
        }
        case Model::POWER:
            s += aText();
            if (_coef[1] == 0.0) { if (aText().empty()) s += "1"; }
            else if (showsAsOne(_coef[1]) && _coef[1] > 0) s += "x";
            else s += "x^" + num(_coef[1]);
            first = false;
            break;
        case Model::SIN: {
            if (!showsAsOne(_coef[0])) s += num(_coef[0]);
            std::string arg;
            bool af = true;
            appendTermText(arg, af, _coef[1], "x");
            appendTermText(arg, af, _coef[2], nullptr);
            s += "sin(" + arg + ")";
            first = false;
            appendTermText(s, first, _coef[3], nullptr);
            break;
        }
        case Model::LOGISTIC: {
            std::string ex;
            bool ef = true;
            std::string a;
            if (RE::aExtreme(res)) appendTermText(ex, ef, res.lnA, nullptr);
            else if (!showsAsOne(_coef[0])) a = num(_coef[0]);
            appendTermText(ex, ef, -_coef[1], "x");
            s += num(_coef[2]) + "/(1+" + a + "e^(" + ex + "))";
            first = false;
            break;
        }
        case Model::MULTI: {
            const int nx = res.nx;
            for (int j = 0; j < nx; ++j) {
                const std::string f = "x" + std::to_string(j + 1);
                appendTermText(s, first, _coef[j], f.c_str());
            }
            appendTermText(s, first, _coef[nx], nullptr);
            break;
        }
    }
    if (first) s += "0";
    return s;
}

std::string RegressionApp::statusMessage() const {
    const Model m = effectiveModel();
    char buf[80];
    switch (_status) {
        case Status::OK: return "";
        case Status::FewPoints:
            if (m == Model::LINEAR) return "Enter at least 2 points (x, y)";
            std::snprintf(buf, sizeof(buf), "%s needs at least %d points", RE::name(m), RE::minPoints(m, _nx));
            return buf;
        case Status::SameX:
            if (m == Model::LINEAR) return "All x values are equal: no line fits";
            std::snprintf(buf, sizeof(buf), "%s needs more different x values", RE::name(m));
            return buf;
        case Status::DomainX:       return "Logarithmic needs every x > 0";
        case Status::DomainY:       return "Exponential needs every y > 0";
        case Status::DomainXY:      return "Power needs every x > 0 and y > 0";
        case Status::NoConvergence: return "The fit did not settle: try another model";
        case Status::Collinear:     return "One x column repeats the others";
        case Status::NeedColumns:   return "Multiple needs 2 or 3 x columns: set Columns in the TOOLS menu";
        case Status::AutoNone:      return "Auto has no model to suggest yet";
        case Status::Failed:        return "These points cannot be fitted";
    }
    return "";
}

void RegressionApp::setChoice(int choice) {
    if (choice == AUTO && !_autoEnabled) return;
    if (choice == AUTO && !_autoWarned) {
        _pendingChoice = AUTO;
        openOverlay(Overlay::AUTO_WARNING);
        return;
    }
    _choice = choice;
    _hasPrediction = false;
    computeCurrent();
    if (_overlayKind == Overlay::NONE) rebuild();
}

void RegressionApp::cycleChoice(int dir) {
    const int lo = _autoEnabled ? AUTO : 1;
    int c = _choice + dir;
    if (c < lo) c = NUM_CHOICES - 1;
    if (c >= NUM_CHOICES) c = lo;
    setChoice(c);
}

// ════════════════════════════════════════════════════════════════════════════
// Model tab
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::drawSelector(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_selector) return;
    lv_area_t a;
    lv_obj_get_coords(_selector, &a);
    drawBox(layer, a.x1, a.y1, a.x2, a.y2, ACCENT, 12);
    drawText(layer, "\xE2\x97\x82", prose(14), 0xFFFFFF, LV_TEXT_ALIGN_LEFT, a.x1 + 7, a.y1 + 4, a.x1 + 20, a.y2);
    drawText(layer, "\xE2\x96\xB8", prose(14), 0xFFFFFF, LV_TEXT_ALIGN_RIGHT, a.x2 - 20, a.y1 + 4, a.x2 - 7, a.y2);
    const std::string name = selectorName();
    const int avail = (a.x2 - a.x1) - 40;
    const lv_font_t* font = textWidth(name.c_str(), prose(14)) <= avail ? prose(14) : prose(12);
    drawText(layer, name.c_str(), font, 0xFFFFFF, LV_TEXT_ALIGN_CENTER, a.x1 + 20, a.y1 + (font == prose(14) ? 4 : 5),
             a.x2 - 20, a.y2);
}

std::string RegressionApp::selectorName() const {
    return _choice == AUTO
        ? std::string("Auto") + (_autoPick >= 0 ? std::string(": ") + RE::name(static_cast<Model>(_autoPick)) : "")
        : RE::name(effectiveModel());
}

void RegressionApp::buildModelTab() {
    // The pill is as wide as its name (arrows + padding: 44 px); the model's
    // general form gets the rest of the row, so it can stay at full size.
    const int pillW = std::max(104, std::min(152, textWidth(selectorName().c_str(), prose(14)) + 44));
    _selector = drawnObject(_body, 4, (MODEL_ROW_H - 24) / 2, pillW, 24, selectorDrawCb, this);
    showGeneralForm(pillW + 8, 0, SCREEN_W - pillW - 10, MODEL_ROW_H);

    if (_status != Status::OK) {
        auto* message = text(_body, statusMessage().c_str(), prose(14), TEXT);
        lv_obj_set_width(message, 300);
        lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(message, 10, 58);
        const bool needData = _status == Status::FewPoints || _status == Status::AutoNone;
        auto* hint = text(_body, needData ? "Add points on the Data tab" : "Choose another model: \xE2\x86\x90\xE2\x86\x92 or EXE",
                          prose(12), MUTED);
        lv_obj_set_width(hint, 300);
        lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(hint, 10, 104);
        return;
    }
    const Result& res = current();
    const Model m = effectiveModel();

    // Fitted equation, centred.
    showEquation(0, 0, MODEL_ROW_H + 1, 38, {SCREEN_W});
    centerCanvas(_canvas[0], _node[0].get(), 0, SCREEN_W);

    box(_body, 6, 74, 308, 1, RULE);
    char count[24];
    std::snprintf(count, sizeof(count), "n = %d", _points);
    _info = text(_body, count, prose(12), MUTED);
    lv_obj_set_pos(_info, 8, 76);
    std::string note;
    auto add = [&](const std::string& part) { if (!note.empty()) note += " \xC2\xB7 "; note += part; };
    if (res.shape != RE::Shape::Ok) add(noteShape(res.shape));
    if (_choice == AUTO) add("Auto suggestion (experimental)");
    if (_incomplete > 0) {
        char ignored[40];
        std::snprintf(ignored, sizeof(ignored), "%d incomplete row%s ignored", _incomplete, _incomplete == 1 ? "" : "s");
        add(ignored);
    }
    if (_excluded > 0) add(std::to_string(_excluded) + " excluded");
    if (!note.empty()) {
        _note = text(_body, note.c_str(), prose(12), ACCENT);
        // DOTS only truncates a label whose height is fixed: one line.
        lv_obj_set_size(_note, 236, lv_font_get_line_height(prose(12)));
        lv_label_set_long_mode(_note, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(_note, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(_note, 78, 76);
    }

    // Coefficients, then the fit measure; two columns, three rows.
    struct Slot { NodePtr name; double value; };
    std::vector<Slot> slots;
    const int k = res.params;
    for (int j = 0; j < k; ++j) {
        NodePtr name = makeVariable(static_cast<char>('a' + j));
        double value = _coef[j];
        if (j == 0 && RE::aExtreme(res)) {
            name = makeFunction(FuncKind::Ln, rowOf(makeVariable('a')));
            value = res.lnA;
        }
        slots.push_back({rowOf(std::move(name)), value});
    }
    if (m == Model::LINEAR && res.hasR) slots.push_back({rowOf(makeVariable('r')), res.r});
    slots.push_back({rowOf(squared(m == Model::LINEAR ? 'r' : 'R')), res.r2});
    for (size_t i = 0; i < slots.size() && i < 6; ++i) {
        auto row = makeRow();
        appendAll(asRow(row), std::move(slots[i].name));
        asRow(row)->appendChild(makeRelation(OpKind::Eq));
        appendAll(asRow(row), valueNode(slots[i].value));
        const int c = 2 + static_cast<int>(i);
        _node[c] = std::move(row);
        createCanvas(_canvas[c], _body, 2 + (static_cast<int>(i) % 2) * 156, 92 + (static_cast<int>(i) / 2) * 25,
                     154, 25, MathStyle::TEXT);
        _canvas[c].setExpression(asRow(_node[c]), nullptr);
        fitStyle(_canvas[c]);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Graph tab
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::computeViewport() {
    const bool multi = effectiveModel() == Model::MULTI && _status == Status::OK;
    if (_points == 0) { _vx0 = -5; _vx1 = 5; _vy0 = -5; _vy1 = 5; _ry = 1; return; }
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for (int i = 0; i < _points; ++i) {
        const double x = multi ? _pinfo[i].fitted : _samples[i].x[0];
        x0 = std::min(x0, x); x1 = std::max(x1, x);
        y0 = std::min(y0, _samples[i].y); y1 = std::max(y1, _samples[i].y);
    }
    if (_hasPrediction && !multi) {
        x0 = std::min(x0, _predictX[0]); x1 = std::max(x1, _predictX[0]);
    }
    if (multi) { x0 = y0 = std::min(x0, y0); x1 = y1 = std::max(x1, y1); }
    double xr = x1 - x0;
    if (!(xr > 0)) xr = std::max(1.0, std::fabs(x0));
    x0 -= xr * 0.1; x1 += xr * 0.1;
    if (_status == Status::OK && !multi) {
        const Result& r = current();
        for (int i = 0; i <= 32; ++i) {
            const double fy = RE::evaluate(r, x0 + (x1 - x0) * i / 32.0);
            if (std::isfinite(fy)) { y0 = std::min(y0, fy); y1 = std::max(y1, fy); }
        }
    }
    if (_hasPrediction && std::isfinite(_predFit)) {
        const double h = _predIntervals ? _predPred : 0.0;
        y0 = std::min(y0, _predFit - h); y1 = std::max(y1, _predFit + h);
    }
    double yr = y1 - y0;
    if (!(yr > 0)) yr = std::max(1.0, std::fabs(y0));
    y0 -= yr * 0.1; y1 += yr * 0.1;
    if (multi) { y0 = x0; y1 = x1; }
    _vx0 = x0; _vx1 = x1; _vy0 = y0; _vy1 = y1;
    double ry = 0;
    for (int i = 0; i < _points; ++i) ry = std::max(ry, std::fabs(_pinfo[i].resid));
    const Result& r = current();
    if (r.hasS) ry = std::max(ry, 2 * r.s);
    _ry = ry > 0 ? ry * 1.15 : 1.0;
}

void RegressionApp::computeBand() {
    _hasBand = false;
    if (!_hasDiag || effectiveModel() == Model::MULTI) return;
    const Result& r = current();
    for (int i = 0; i <= BAND_N; ++i) {
        const double xs[RE::MAX_X] = {_vx0 + (_vx1 - _vx0) * i / BAND_N, 0, 0};
        double f, hc, hp;
        if (RE::interval(r, _diag, xs, f, hc, hp)) {
            _band[0][i] = f - hc; _band[1][i] = f + hc; _band[2][i] = f - hp; _band[3][i] = f + hp;
            _hasBand = true;
        } else {
            for (int k = 0; k < 4; ++k) _band[k][i] = NAN;
        }
    }
}

// The fitted equation in _canvas[slot], as large as it can be read. Full text
// size first: 6 significant digits at each allowed width, then 4, then
// (logistic) the fraction inline as c/(1 + a·e^(−bx)), which is far shorter
// than a stacked fraction. Only then script size, inline first: a stacked
// fraction in script style sets its terms in scriptscript. The parameter rows
// always keep all 6 digits. Returns the width used.
int RegressionApp::showEquation(int slot, int x, int y, int h, std::initializer_list<int> widths) {
    const bool hasFraction = effectiveModel() == Model::LOGISTIC;
    const int digitsList[2] = {SHOW_DIGITS, EQ_SHORT_DIGITS};
    MathCanvas& canvas = _canvas[slot];
    auto attempt = [&](int w, int digits, bool inlineFraction, MathStyle style) {
        if (canvas.obj()) detach(canvas);
        _node[slot] = equationNode(false, digits, inlineFraction);
        createCanvas(canvas, _body, x, y, w, h, style);
        canvas.setExpression(asRow(_node[slot]), nullptr);
        lv_obj_update_layout(canvas.obj());
        return !canvas.hasHorizontalOverflow() && !canvas.hasVerticalOverflow();
    };
    // Precision before width: 6 digits on a wider row beat 4 beside R² (4
    // digits of a years polynomial, 1994007 → 1.994×10⁶, mislead).
    for (int inl = 0; inl < (hasFraction ? 2 : 1); ++inl)
        for (int digits : digitsList)
            for (int w : widths)
                if (attempt(w, digits, inl == 1, MathStyle::TEXT)) return w;
    for (int inl = hasFraction ? 1 : 0; inl >= 0; --inl)
        for (int digits : digitsList)
            for (int w : widths)
                if (attempt(w, digits, inl == 1, MathStyle::SCRIPT)) return w;
    const int widest = *(widths.end() - 1);
    attempt(widest, EQ_SHORT_DIGITS, hasFraction, MathStyle::SCRIPTSCRIPT);
    return widest;
}

// The model's general form in _canvas[1]: grey and a size below the fitted
// equation, so it reads as the template rather than the result, and always
// a real stacked fraction. A smaller face only if the row is too narrow.
void RegressionApp::showGeneralForm(int x, int y, int w, int h) {
    // 14 px: at 15 px and up the renderer takes its 18 px parentheses, too
    // big for sin(bx + c) at that size.
    struct Faces { const lv_font_t* text; const lv_font_t* script; };
    static const Faces faces[] = {{&stix_math_14, &stix_math_12}, {&stix_math_12, &stix_math_8}};
    MathCanvas& canvas = _canvas[1];
    for (const Faces& face : faces) {
        if (canvas.obj()) detach(canvas);
        _node[1] = equationNode(true);
        createCanvas(canvas, _body, x, y, w, h, MathStyle::TEXT);
        canvas.setFontFaces(face.text, face.script, &stix_math_8);
        canvas.setExpression(asRow(_node[1]), nullptr);
        canvas.setHighlightNode(_node[1].get(), lv_color_hex(GENERAL_INK));
        lv_obj_update_layout(canvas.obj());
        if (!canvas.hasHorizontalOverflow() && !canvas.hasVerticalOverflow()) return;
    }
}

void RegressionApp::buildGraphTab() {
    computeViewport();
    computeBand();
    _eqWide = false;
    if (_status == Status::OK) {
        // Beside R² when it fits at full size; else the whole row, and R²
        // stays on the Model and Stats tabs.
        _eqWide = showEquation(0, 0, 0, 28, {196, SCREEN_W}) > 196;
    }
    _info = text(_body, "", prose(12), TEXT);
    lv_label_set_long_mode(_info, LV_LABEL_LONG_MODE_DOTS);
    _plot = box(_body, 6, 28, PLOT_W, PLOT_H, 0xFFFFFF);
    lv_obj_set_style_border_width(_plot, 1, 0);
    lv_obj_set_style_border_color(_plot, lv_color_hex(RULE), 0);
    lv_obj_add_event_cb(_plot, plotDrawCb, LV_EVENT_DRAW_MAIN_END, this);
    refreshGraphInfo();
}

void RegressionApp::refreshGraphInfo() {
    if (!_info) return;
    const bool readout = _trace >= 0 || _predicting || _hasPrediction || _status != Status::OK;
    if (_canvas[0].obj()) setHidden(_canvas[0].obj(), readout);
    setHidden(_info, !readout && _eqWide);
    lv_obj_set_size(_info, readout ? 304 : 112, lv_font_get_line_height(prose(12)));   // one line: DOTS truncates
    lv_obj_set_style_text_align(_info, readout ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(_info, readout ? 8 : 200, 6);
    lv_obj_set_style_text_color(_info, lv_color_hex(_status == Status::OK ? TEXT : MUTED), 0);
    const Model m = effectiveModel();
    const bool multi = m == Model::MULTI;
    std::string line;
    if (_predicting) {
        static const char* const names[] = {"x\xE2\x82\x81", "x\xE2\x82\x82", "x\xE2\x82\x83"};
        line = multi ? names[_predictVar] : "x";
        line += " = ";
        for (int k = 0; k < _len; ++k) {
            if (_buf[k] == '-') line += MINUS;
            else if (_buf[k] == 'e') line += "E";
            else line += _buf[k];
        }
        line += "|";
    } else if (_hasPrediction) {
        if (!multi) line = "x = " + fmt(_predictX[0]) + "   ";
        if (!std::isfinite(_predFit)) line += "outside the model's domain";
        else {
            line += YHAT " = " + fmt(_predFit);
            if (_predIntervals)
                line += "   \xC2\xB1" + fmt(_predConf, 4) + " mean   \xC2\xB1" + fmt(_predPred, 4) + " new";
        }
    } else if (_trace >= 0 && _trace < _points) {
        const int i = _order[_trace];
        const auto& p = _pinfo[i];
        char idx[12];
        std::snprintf(idx, sizeof(idx), "#%d  ", _sampleRow[i] + 1);
        line = idx;
        if (!multi) line += "x = " + fmt(_samples[i].x[0]) + "  ";
        line += "y = " + fmt(_samples[i].y);
        if (_status == Status::OK) {
            line += "  " YHAT " = " + fmt(p.fitted);
            if (p.outlier) line += "  outlier";
            else if (p.influential) line += "  influential";
            else if (p.highLeverage) line += "  leverage";
        }
    } else if (_status == Status::OK) {
        line = std::string(m == Model::LINEAR ? "r" : "R") + SUP2 " = " + fmt(current().r2);
    } else {
        line = statusMessage();
    }
    lv_label_set_text(_info, line.c_str());
    if (_plot) lv_obj_invalidate(_plot);
}

void RegressionApp::commitPrediction() {
    double value = 0;
    bool empty = false;
    if (!parseEntry(_buf, value, empty) || empty) return;   // keep typing
    _predictX[_predictVar] = value;
    const bool multi = effectiveModel() == Model::MULTI;
    _len = 0;
    _buf[0] = '\0';
    if (multi && _predictVar + 1 < current().nx) { ++_predictVar; refreshGraphInfo(); return; }
    _predicting = false;
    const Result& r = current();
    double f = NAN, hc = NAN, hp = NAN;
    _predIntervals = _hasDiag && RE::interval(r, _diag, _predictX, f, hc, hp);
    if (!_predIntervals) f = RE::evaluate(r, _predictX);
    _predFit = f; _predConf = hc; _predPred = hp;
    _hasPrediction = true;
    _trace = -1;
    computeViewport();
    computeBand();
    refreshGraphInfo();
}

void RegressionApp::drawPlot(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_plot) return;
    lv_area_t a;
    lv_obj_get_coords(_plot, &a);
    const double xr = _vx1 - _vx0, yr = _vy1 - _vy0;
    if (!(xr > 0) || !(yr > 0)) return;
    const bool ok = _status == Status::OK;
    const bool multi = effectiveModel() == Model::MULTI && ok;
    const bool resid = _showResid && ok && _points > 0;
    const int L = a.x1 + PLOT_L, R = a.x1 + PLOT_R;
    const int T = a.y1 + (resid ? 4 : 6);
    const int B = a.y1 + (resid ? 78 : PLOT_H - 16);
    const int RT = a.y1 + 84, RB = a.y1 + PLOT_H - 16;   // residual panel
    auto sx = [&](double x) { return L + (x - _vx0) / xr * (R - L); };
    auto sy = [&](double y) { return B - (y - _vy0) / yr * (B - T); };
    auto ry = [&](double e) { return (RT + RB) / 2.0 - e / _ry * (RB - RT) / 2.0; };

    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = prose(10);
    label.color = lv_color_hex(MUTED);
    char buf[24];

    // Grid + tick labels (x below the lowest panel, y to the left of the main one).
    const double stepX = niceStep(xr, 5), stepY = niceStep(yr, resid ? 3 : 4);
    const int gridBottom = resid ? RB : B;
    for (double v = std::ceil(_vx0 / stepX) * stepX; v <= _vx1 + stepX * 1e-9; v += stepX) {
        const int px = static_cast<int>(std::lround(sx(v)));
        drawLine(layer, px, T, px, B, GRID);
        if (resid) drawLine(layer, px, RT, px, RB, GRID);
        formatTick(v, stepX, buf, sizeof(buf));
        // A label that would cross the plot border is skipped, never clipped.
        const int w = textWidth(buf, label.font);
        if (px - w / 2 < a.x1 + 2 || px + (w + 1) / 2 > a.x2 - 2) continue;
        lv_area_t la = {px - 24, gridBottom + 3, px + 24, gridBottom + 14};
        label.text = buf;
        label.text_local = 1;
        label.align = LV_TEXT_ALIGN_CENTER;
        lv_draw_label(layer, &label, &la);
    }
    for (double v = std::ceil(_vy0 / stepY) * stepY; v <= _vy1 + stepY * 1e-9; v += stepY) {
        const int py = static_cast<int>(std::lround(sy(v)));
        drawLine(layer, L, py, R, py, GRID);
        formatTick(v, stepY, buf, sizeof(buf));
        lv_area_t la = {a.x1 + 2, py - 6, L - 4, py + 6};
        label.text = buf;
        label.text_local = 1;
        label.align = LV_TEXT_ALIGN_RIGHT;
        lv_draw_label(layer, &label, &la);
    }
    // Axes where they are in view.
    if (_vy0 <= 0 && _vy1 >= 0) drawLine(layer, L, sy(0), R, sy(0), AXIS);
    if (_vx0 <= 0 && _vx1 >= 0) drawLine(layer, sx(0), T, sx(0), B, AXIS);
    // Multiple regression plots observed against fitted: name the axes in the
    // corners the diagonal leaves empty.
    if (multi) {
        drawText(layer, "observed y", prose(10), MUTED, LV_TEXT_ALIGN_LEFT, L + 4, T + 1, L + 100, T + 13);
        drawText(layer, "fitted " YHAT, prose(10), MUTED, LV_TEXT_ALIGN_RIGHT, R - 100, B - 13, R - 3, B - 1);
    }

    auto clipSegment = [&](double& ax, double& ay, double& bx, double& by) {
        if (!std::isfinite(ay) || !std::isfinite(by) || (ay < T && by < T) || (ay > B && by > B)) return false;
        auto clip = [&](double& cx, double& cy, double ox, double oy) {
            const double edge = cy < T ? T : cy > B ? B : cy;
            if (edge != cy && oy != cy) { cx += (ox - cx) * (edge - cy) / (oy - cy); cy = edge; }
        };
        clip(ax, ay, bx, by);
        clip(bx, by, ax, ay);
        return true;
    };

    // 95 % bands: the mean (confidence) band filled, the prediction band edged.
    if (_showBand && _hasBand && !multi) {
        for (int i = 0; i < BAND_N; ++i) {
            const double xa = sx(_vx0 + xr * i / BAND_N), xb = sx(_vx0 + xr * (i + 1) / BAND_N);
            const double la = sy(_band[0][i]), ha = sy(_band[1][i]), lb = sy(_band[0][i + 1]), hb = sy(_band[1][i + 1]);
            if (!std::isfinite(la) || !std::isfinite(ha) || !std::isfinite(lb) || !std::isfinite(hb)) continue;
            auto cl = [&](double v) { return std::max<double>(T, std::min<double>(B, v)); };
            drawTriangle(layer, xa, cl(la), xb, cl(lb), xb, cl(hb), BAND, LV_OPA_20);
            drawTriangle(layer, xa, cl(la), xb, cl(hb), xa, cl(ha), BAND, LV_OPA_20);
            for (int k = 2; k <= 3; ++k) {
                double ax = xa, ay = sy(_band[k][i]), bx = xb, by = sy(_band[k][i + 1]);
                if (clipSegment(ax, ay, bx, by)) drawLine(layer, ax, ay, bx, by, PRED_LINE, 1);
            }
        }
    }

    // Fitted curve (MULTI: the line ŷ = y), clipped to the plot area.
    if (ok) {
        constexpr int N = 64;
        const Result& r = current();
        auto f = [&](double x) { return multi ? x : RE::evaluate(r, x); };
        double px0 = L, py0 = sy(f(_vx0));
        for (int i = 1; i <= N; ++i) {
            const double x = _vx0 + xr * i / N;
            double px1 = sx(x), py1 = sy(f(x));
            double ax = px0, ay = py0, bx = px1, by = py1;
            if (clipSegment(ax, ay, bx, by)) drawLine(layer, ax, ay, bx, by, multi ? AXIS : CURVE, multi ? 1 : 2);
            px0 = px1; py0 = py1;
        }
    }

    // Data points; flagged ones amber; the traced one gets a ring.
    for (int k = 0; k < _points; ++k) {
        const int i = _order[k];
        const auto& p = _pinfo[i];
        const bool flagged = ok && (p.outlier || p.highLeverage || p.influential);
        const int px = static_cast<int>(std::lround(sx(multi ? p.fitted : _samples[i].x[0])));
        const int py = static_cast<int>(std::lround(sy(_samples[i].y)));
        if (k == _trace) drawRing(layer, px, py, 7, ACCENT_DARK);
        if (flagged) drawDot(layer, px, py, 4, FLAG, 1, ACCENT_DARK);
        else drawDot(layer, px, py, 3, ACCENT);
    }

    // Prediction: the point on the curve with its 95 % prediction bar.
    if (_hasPrediction && std::isfinite(_predFit)) {
        const double px = multi ? sx(_predFit) : sx(_predictX[0]);
        const double py = sy(_predFit);
        if (_predIntervals) {
            double ax = px, ay = sy(_predFit - _predPred), bx = px, by = sy(_predFit + _predPred);
            if (clipSegment(ax, ay, bx, by)) drawLine(layer, ax, ay, bx, by, CURVE, 1);
            for (double v : {_predFit - _predPred, _predFit + _predPred}) {
                const double cy = sy(v);
                if (cy >= T && cy <= B) drawLine(layer, px - 3, cy, px + 3, cy, CURVE, 1);
            }
            double cx = px, cy0 = sy(_predFit - _predConf), cx1 = px, cy1 = sy(_predFit + _predConf);
            if (clipSegment(cx, cy0, cx1, cy1)) drawLine(layer, cx, cy0, cx1, cy1, CURVE, 3);
        }
        if (py >= T && py <= B && px >= L && px <= R) drawDot(layer, static_cast<int>(px), static_cast<int>(py), 4,
                                                              0xFFFFFF, 2, CURVE);
    }

    // Residual panel: residuals against x (fitted for MULTI), 0 and ±2s.
    if (resid) {
        drawHLine(layer, L, R, RT - 3, RULE);
        drawLine(layer, L, ry(0), R, ry(0), AXIS);
        const Result& r = current();
        if (r.hasS && r.s > 0) {
            drawLine(layer, L, ry(2 * r.s), R, ry(2 * r.s), FAINT, 1, 3);
            drawLine(layer, L, ry(-2 * r.s), R, ry(-2 * r.s), FAINT, 1, 3);
            lv_area_t la = {a.x1 + 2, static_cast<int32_t>(ry(2 * r.s)) - 6, L - 4, static_cast<int32_t>(ry(2 * r.s)) + 6};
            label.text = "+2s";
            label.text_local = 1;
            label.align = LV_TEXT_ALIGN_RIGHT;
            lv_draw_label(layer, &label, &la);
            la.y1 = static_cast<int32_t>(ry(-2 * r.s)) - 6; la.y2 = la.y1 + 12;
            label.text = MINUS "2s";
            lv_draw_label(layer, &label, &la);
        }
        lv_area_t la0 = {a.x1 + 2, static_cast<int32_t>(ry(0)) - 6, L - 4, static_cast<int32_t>(ry(0)) + 6};
        label.text = "0";
        label.text_local = 1;
        label.align = LV_TEXT_ALIGN_RIGHT;
        lv_draw_label(layer, &label, &la0);
        for (int k = 0; k < _points; ++k) {
            const int i = _order[k];
            const auto& p = _pinfo[i];
            const bool flagged = p.outlier || p.highLeverage || p.influential;
            const int px = static_cast<int>(std::lround(sx(multi ? p.fitted : _samples[i].x[0])));
            const int py = static_cast<int>(std::lround(std::max<double>(RT, std::min<double>(RB, ry(p.resid)))));
            drawLine(layer, px, ry(0), px, py, FAINT);
            if (k == _trace) drawRing(layer, px, py, 6, ACCENT_DARK);
            if (flagged) drawDot(layer, px, py, 3, FLAG, 1, ACCENT_DARK);
            else drawDot(layer, px, py, 2, ACCENT);
        }
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Stats tab
// ════════════════════════════════════════════════════════════════════════════

enum class LineKind : uint8_t { Title, Cells, Head, Coef, Rule, Note, Flag };
struct RegressionApp::StatLine {
    LineKind kind;
    uint32_t color;
    std::string c[5];
};

namespace {
std::string pText(double p) {
    if (std::isnan(p)) return "\xE2\x80\x94";
    if (p < 0.0001) return "<0.0001";
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%.4f", p);
    return buf;
}
}  // namespace

int RegressionApp::statsLineCount() const {
    std::vector<StatLine> lines;
    buildStatsLines(lines);
    return static_cast<int>(lines.size());
}

void RegressionApp::buildStatsTab() {
    _statsPanel = drawnObject(_body, 0, 0, SCREEN_W, CONTENT_H, statsDrawCb, this);
}

void RegressionApp::drawStats(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_statsPanel) return;
    lv_area_t a;
    lv_obj_get_coords(_statsPanel, &a);
    std::vector<StatLine> lines;
    buildStatsLines(lines);
    const int total = static_cast<int>(lines.size());
    _statsTop = std::max(0, std::min(_statsTop, std::max(0, total - STAT_VISIBLE)));
    static const int coefX[5] = {8, 124, 196, 252, 310};   // name left; the rest right-aligned ends
    static const int cellX[3] = {8, 112, 216};
    static const int flagX[5] = {8, 44, 108, 160, 212};
    for (int i = 0; i < STAT_VISIBLE; ++i) {
        const int li = _statsTop + i;
        if (li >= total) break;
        const StatLine& l = lines[li];
        const int y = a.y1 + 2 + i * STAT_LINE_H;
        const uint32_t color = l.color;
        switch (l.kind) {
            case LineKind::Title:
                drawText(layer, l.c[0].c_str(), prose(14), ACCENT, LV_TEXT_ALIGN_LEFT, a.x1 + 8, y, a.x1 + 200, y + 16);
                if (!l.c[1].empty())
                    drawText(layer, l.c[1].c_str(), prose(12), ACCENT, LV_TEXT_ALIGN_RIGHT, a.x1 + 200, y + 1, a.x1 + 312, y + 16);
                break;
            case LineKind::Cells: {
                // Grid columns when the cells fit them; a long cell ("adj. R² =
                // 0.997306") pushes the next one right instead of wrapping into
                // the line below, and the row steps down to 10 px only if it
                // still overruns.
                const lv_font_t* font = prose(12);
                int xs[3];
                for (int pass = 0; pass < 2; ++pass) {
                    int end = 0;
                    for (int c = 0; c < 3; ++c) {
                        xs[c] = std::max(cellX[c], c ? end + 12 : cellX[0]);
                        if (!l.c[c].empty()) end = xs[c] + textWidth(l.c[c].c_str(), font);
                    }
                    if (end <= 312 || font == prose(10)) break;
                    font = prose(10);
                }
                for (int c = 0; c < 3; ++c)
                    if (!l.c[c].empty())
                        drawText(layer, l.c[c].c_str(), font, color, LV_TEXT_ALIGN_LEFT, a.x1 + xs[c],
                                 y + (font == prose(10) ? 3 : 1), a.x1 + 316, y + 16);
                break;
            }
            case LineKind::Head: case LineKind::Coef: {
                const uint32_t col = l.kind == LineKind::Head ? MUTED : color;
                const lv_font_t* font = prose(12);
                drawText(layer, l.c[0].c_str(), font, col, LV_TEXT_ALIGN_LEFT, a.x1 + coefX[0], y + 1, a.x1 + 60, y + 16);
                for (int c = 1; c < 5; ++c)
                    drawText(layer, l.c[c].c_str(), font, col, LV_TEXT_ALIGN_RIGHT, a.x1 + coefX[c - 1] + (c == 1 ? 30 : 4),
                             y + 1, a.x1 + coefX[c], y + 16);
                if (l.kind == LineKind::Head) drawHLine(layer, a.x1 + 8, a.x1 + 310, y + 15, RULE);
                break;
            }
            case LineKind::Rule:
                drawHLine(layer, a.x1 + 8, a.x1 + 310, y + 8, RULE);
                break;
            case LineKind::Note:
                drawText(layer, l.c[0].c_str(), prose(12), color, LV_TEXT_ALIGN_LEFT, a.x1 + 8, y + 1, a.x1 + 8 + STAT_TEXT_W, y + 16);
                break;
            case LineKind::Flag:
                for (int c = 0; c < 5; ++c)
                    drawText(layer, l.c[c].c_str(), prose(12), c == 0 ? FLAG_TEXT : color, LV_TEXT_ALIGN_LEFT,
                             a.x1 + flagX[c], y + 1, a.x1 + (c < 4 ? flagX[c + 1] - 2 : 316), y + 16);
                break;
        }
    }
    if (total > STAT_VISIBLE) {
        const int track = STAT_VISIBLE * STAT_LINE_H;
        const int h = std::max(12, track * STAT_VISIBLE / total);
        const int y = a.y1 + 2 + (track - h) * _statsTop / std::max(1, total - STAT_VISIBLE);
        drawBox(layer, a.x1 + 315, y, a.x1 + 317, y + h - 1, FAINT, 1);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Overlays: menu, model list, Auto warning, clear confirmation
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::openOverlay(Overlay kind) {
    _overlayKind = kind;
    setHidden(_dataPanel, true);
    setHidden(_body, true);
    if (!_overlay) _overlay = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, overlayDrawCb, this);
    lv_obj_invalidate(_overlay);
    refreshFooter();
}

void RegressionApp::closeOverlay() {
    _overlayKind = Overlay::NONE;
    if (_overlay) { lv_obj_delete(_overlay); _overlay = nullptr; }
    rebuild();
}

void RegressionApp::openModelList() {
    ensureFits();
    _listCount = 0;
    if (_autoEnabled) _listOrder[_listCount++] = AUTO;
    // Ranked: AICc ascending, then fits without AICc by adjusted R², then the
    // models that do not fit, in their usual order.
    int ranked[RE::NUM_MODELS], n = 0;
    for (int m = 0; m < RE::NUM_MODELS; ++m) ranked[n++] = m;
    std::stable_sort(ranked, ranked + n, [&](int a, int b) {
        const Result& ra = _fits[a];
        const Result& rb = _fits[b];
        const int ga = !ra.ok ? 2 : ra.hasAicc ? 0 : 1, gb = !rb.ok ? 2 : rb.hasAicc ? 0 : 1;
        if (ga != gb) return ga < gb;
        if (ga == 0) return ra.aicc < rb.aicc;
        if (ga == 1) return (ra.hasAdjR2 ? ra.adjR2 : ra.r2) > (rb.hasAdjR2 ? rb.adjR2 : rb.r2);
        return false;
    });
    for (int i = 0; i < n; ++i) _listOrder[_listCount++] = 1 + ranked[i];
    _listFocus = 0;
    for (int i = 0; i < _listCount; ++i) if (_listOrder[i] == _choice) _listFocus = i;
    _listTop = std::max(0, std::min(_listFocus - LIST_VISIBLE / 2, _listCount - LIST_VISIBLE));
    openOverlay(Overlay::MODELS);
}

void RegressionApp::drawOverlay(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_overlay) return;
    lv_area_t a;
    lv_obj_get_coords(_overlay, &a);
    const int X = a.x1, Y = a.y1;
    drawBox(layer, a.x1, a.y1, a.x2, a.y2, 0xFFFFFF, 0);
    switch (_overlayKind) {
        case Overlay::MENU: {
            static const int itemY[MENU_ITEMS] = {18, 39, 60, 99, 120, 141};
            drawText(layer, "Data", prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 3, X + 200, Y + 16);
            drawText(layer, "Settings", prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 84, X + 200, Y + 97);
            for (int i = 0; i < MENU_ITEMS; ++i) {
                const int y = Y + itemY[i];
                const bool focus = i == _menuFocus;
                if (focus) drawBox(layer, X + 4, y, X + 315, y + 19, FOCUS_FILL, 4, 2, ACCENT);
                drawText(layer, MENU_LABELS[i], prose(14), focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT,
                         X + 12, y + 2, X + 200, y + 19);
                std::string value;
                uint32_t color = MUTED;
                switch (i) {
                    case 0: value = _nx == 1 ? "x, y" : _nx == 2 ? "x\xE2\x82\x81, x\xE2\x82\x82, y"
                                                                 : "x\xE2\x82\x81, x\xE2\x82\x82, x\xE2\x82\x83, y";
                            value = "\xE2\x97\x82 " + value + " \xE2\x96\xB8"; color = TEXT; break;
                    case 2: if (_listRows > 0) value = std::to_string(_listRows) + (_listRows == 1 ? " row" : " rows"); break;
                    case 3: value = _autoEnabled ? "On" : "Off"; color = _autoEnabled ? 0x2E7D32 : 0xB71C1C; break;
                    case 4: value = _showBand ? "On" : "Off"; color = _showBand ? 0x2E7D32 : 0xB71C1C; break;
                    case 5: value = _showResid ? "On" : "Off"; color = _showResid ? 0x2E7D32 : 0xB71C1C; break;
                    default: break;
                }
                if (i == 3)
                    drawText(layer, "experimental", prose(10), ACCENT, LV_TEXT_ALIGN_LEFT,
                             X + 14 + textWidth(MENU_LABELS[i], prose(14)), y + 5, X + 240, y + 19);
                if (!value.empty())
                    drawText(layer, value.c_str(), prose(14), color, LV_TEXT_ALIGN_RIGHT, X + 160, y + 2, X + 308, y + 19);
            }
            break;
        }
        case Overlay::CONFIRM_CLEAR: {
            char msg[48];
            std::snprintf(msg, sizeof(msg), "Clear all %d rows of data?", _listRows);
            drawText(layer, msg, prose(14), TEXT, LV_TEXT_ALIGN_CENTER, X + 10, Y + 50, X + 310, Y + 68);
            const std::string lists = "Empties " + shownListNames() + " in every app.";
            drawText(layer, lists.c_str(), prose(12), MUTED, LV_TEXT_ALIGN_CENTER, X + 10, Y + 76, X + 310, Y + 92);
            drawText(layer, "This cannot be undone.", prose(12), MUTED, LV_TEXT_ALIGN_CENTER, X + 10, Y + 94, X + 310, Y + 110);
            break;
        }
        case Overlay::LISTS: {
            const ListStore& st = ListStore::instance();
            static const char* const heads1[] = {"x", "y"};
            static const char* const headsN[] = {"x\xE2\x82\x81", "x\xE2\x82\x82", "x\xE2\x82\x83"};
            const char* head = _col == _nx ? "y" : (_nx == 1 ? heads1[0] : headsN[_col]);
            const std::string title = std::string("List for ") + head;
            drawText(layer, title.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 14, Y + 4, X + 200, Y + 17);
            drawHLine(layer, X + 6, X + 312, Y + 18, RULE);
            const int current = _bind[storageCol(_col)];
            for (int i = 0; i < LIST_VISIBLE; ++i) {
                const int l = _pickTop + i;
                if (l >= ListStore::kMaxLists) break;
                const int y = Y + LIST_Y0 + i * LIST_ROW_H;
                const bool focus = l == _pickFocus;
                const bool text = st.kind(l) == ListKind::Categorical;
                if (focus) drawBox(layer, X + 4, y, X + 307, y + LIST_ROW_H - 1, FOCUS_FILL, 4, 2, ACCENT);
                const uint32_t ink = text ? FAINT : focus ? ACCENT_DARK : TEXT;
                drawText(layer, st.name(l), prose(14), ink, LV_TEXT_ALIGN_LEFT, X + 14, y + 1, X + 110, y + LIST_ROW_H);
                std::string info;
                const int n = st.rows(l);
                if (text) info = "text";
                else if (n == 0) info = "empty";
                else info = std::to_string(n) + (n == 1 ? " row" : " rows");
                // Used by another shown column of this table
                for (int c = 0; c <= _nx; ++c) {
                    if (c == _col || _bind[storageCol(c)] != l) continue;
                    const char* other = c == _nx ? "y" : (_nx == 1 ? heads1[0] : headsN[c]);
                    info += std::string(" \xC2\xB7 also ") + other;
                }
                if (l == current) info = "in use \xC2\xB7 " + info;
                drawText(layer, info.c_str(), prose(12), text ? FAINT : l == current ? ACCENT : MUTED,
                         LV_TEXT_ALIGN_RIGHT, X + 110, y + 3, X + 300, y + LIST_ROW_H);
            }
            if (ListStore::kMaxLists > LIST_VISIBLE) {
                const int track = LIST_VISIBLE * LIST_ROW_H - 2;
                const int h = std::max(12, track * LIST_VISIBLE / ListStore::kMaxLists);
                const int y = Y + LIST_Y0 + (track - h) * _pickTop / (ListStore::kMaxLists - LIST_VISIBLE);
                drawBox(layer, X + 313, y, X + 315, y + h - 1, FAINT, 1);
            }
            break;
        }
        case Overlay::AUTO_WARNING: {
            drawText(layer, "Auto is experimental", prose(14), ACCENT, LV_TEXT_ALIGN_LEFT, X + 12, Y + 8, X + 308, Y + 26);
            drawText(layer,
                     "Auto suggests the simplest model that fits well: the lowest AICc, and among the models "
                     "within 2 of it, the one with the fewest parameters. It skips curves whose shape the data "
                     "does not show.",
                     prose(12), TEXT, LV_TEXT_ALIGN_LEFT, X + 12, Y + 32, X + 308, Y + 100);
            drawText(layer, "It can be wrong. Look at the graph and the residuals, and decide yourself.",
                     prose(12), TEXT, LV_TEXT_ALIGN_LEFT, X + 12, Y + 104, X + 308, Y + 136);
            drawText(layer, "Turn Auto off any time in TOOLS \xE2\x80\xBA Settings.", prose(12), MUTED,
                     LV_TEXT_ALIGN_LEFT, X + 12, Y + 142, X + 308, Y + 160);
            break;
        }
        case Overlay::MODELS: {
            drawText(layer, "Model", prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 14, Y + 4, X + 120, Y + 17);
            drawText(layer, "R" SUP2, prose(10), MUTED, LV_TEXT_ALIGN_RIGHT, X + 170, Y + 4, X + 234, Y + 17);
            drawText(layer, "\xCE\x94" "AICc", prose(10), MUTED, LV_TEXT_ALIGN_RIGHT, X + 240, Y + 4, X + 304, Y + 17);
            drawHLine(layer, X + 6, X + 312, Y + 18, RULE);
            double best = INFINITY;
            for (int m = 0; m < RE::NUM_MODELS; ++m)
                if (_fits[m].ok && _fits[m].hasAicc) best = std::min(best, _fits[m].aicc);
            for (int i = 0; i < LIST_VISIBLE; ++i) {
                const int li = _listTop + i;
                if (li >= _listCount) break;
                const int c = _listOrder[li];
                const int y = Y + LIST_Y0 + i * LIST_ROW_H;
                const bool focus = li == _listFocus;
                if (focus) drawBox(layer, X + 4, y, X + 311, y + LIST_ROW_H - 2, FOCUS_FILL, 4, 2, ACCENT);
                if (c == _choice) drawDot(layer, X + 9, y + 8, 2, ACCENT);
                if (c == AUTO) {
                    drawText(layer, "Auto", prose(14), focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 14, y + 1,
                             X + 60, y + 17);
                    drawText(layer, "experimental", prose(10), ACCENT, LV_TEXT_ALIGN_LEFT, X + 52, y + 4, X + 140, y + 17);
                    std::string pick = _autoPick >= 0 ? std::string("\xE2\x86\x92 ") + RE::name(static_cast<Model>(_autoPick))
                                                      : "no suggestion yet";
                    drawText(layer, pick.c_str(), prose(12), MUTED, LV_TEXT_ALIGN_RIGHT, X + 140, y + 2, X + 304, y + 17);
                    continue;
                }
                const Model m = static_cast<Model>(c - 1);
                const Result& r = _fits[c - 1];
                const bool usable = r.ok && !(m == Model::MULTI && _nx < 2);
                std::string name = RE::name(m);
                drawText(layer, name.c_str(), prose(14), usable ? (focus ? ACCENT_DARK : TEXT) : FAINT,
                         LV_TEXT_ALIGN_LEFT, X + 14, y + 1, X + 150, y + 17);
                int tagX = X + 16 + textWidth(name.c_str(), prose(14));
                if (usable && c - 1 == _autoPick) {
                    drawText(layer, "auto", prose(10), ACCENT, LV_TEXT_ALIGN_LEFT, tagX + 2, y + 4, tagX + 40, y + 17);
                    tagX += 26;
                }
                // Why the curve is doubtful, in words (Stats has the full sentence).
                if (usable && r.shape != RE::Shape::Ok)
                    drawText(layer, shortShape(r.shape), prose(10), WARN_TEXT, LV_TEXT_ALIGN_LEFT, tagX + 4, y + 4,
                             X + 186, y + 17);
                if (!usable) {
                    char why[40];
                    switch (r.status) {
                        case RE::Status::FewPoints:
                            std::snprintf(why, sizeof(why), "needs %d points", RE::minPoints(m, _nx)); break;
                        case RE::Status::SameX:     std::snprintf(why, sizeof(why), "needs more different x"); break;
                        case RE::Status::DomainX:   std::snprintf(why, sizeof(why), "needs x > 0"); break;
                        case RE::Status::DomainY:   std::snprintf(why, sizeof(why), "needs y > 0"); break;
                        case RE::Status::DomainXY:  std::snprintf(why, sizeof(why), "needs x, y > 0"); break;
                        case RE::Status::Collinear: std::snprintf(why, sizeof(why), "x columns repeat"); break;
                        case RE::Status::NoConvergence: std::snprintf(why, sizeof(why), "did not settle"); break;
                        default:
                            std::snprintf(why, sizeof(why), m == Model::MULTI && _nx < 2 ? "needs 2+ x columns"
                                                                                         : "cannot fit");
                    }
                    drawText(layer, why, prose(12), FAINT, LV_TEXT_ALIGN_RIGHT, X + 150, y + 2, X + 304, y + 17);
                    continue;
                }
                drawText(layer, fmt(r.r2, 5).c_str(), prose(12), TEXT, LV_TEXT_ALIGN_RIGHT, X + 160, y + 2, X + 234, y + 17);
                std::string d = "\xE2\x80\x94";
                if (r.hasAicc && std::isfinite(best)) {
                    char buf[24];
                    std::snprintf(buf, sizeof(buf), "%.2f", r.aicc - best);
                    d = buf;
                }
                drawText(layer, d.c_str(), prose(12), MUTED, LV_TEXT_ALIGN_RIGHT, X + 240, y + 2, X + 304, y + 17);
            }
            if (_listCount > LIST_VISIBLE) {
                const int track = LIST_VISIBLE * LIST_ROW_H;
                const int h = std::max(12, track * LIST_VISIBLE / _listCount);
                const int y = Y + LIST_Y0 + (track - h) * _listTop / std::max(1, _listCount - LIST_VISIBLE);
                drawBox(layer, X + 315, y, X + 317, y + h - 1, FAINT, 1);
            }
            break;
        }
        case Overlay::NONE: break;
    }
}

void RegressionApp::menuActivate(int dir) {
    switch (_menuFocus) {
        case 0: {   // columns: EXE and RIGHT step up, LEFT steps down (wrapping)
            int nx = _nx + (dir < 0 ? -1 : 1);
            if (nx > RE::MAX_X) nx = 1;
            if (nx < 1) nx = RE::MAX_X;
            setColumns(nx);
            break;
        }
        case 1:
            if (dir != 0) return;
            sortRows();
            closeOverlay();
            showTab(Tab::DATA);
            return;
        case 2:
            if (dir != 0 || _listRows == 0) return;
            _overlayKind = Overlay::CONFIRM_CLEAR;
            break;
        case 3:
            _autoEnabled = !_autoEnabled;
            if (!_autoEnabled && _choice == AUTO) _choice = 1 + (_autoPick >= 0 ? _autoPick : 0);
            _fitsDirty = true;
            savePrefs();
            break;
        case 4: _showBand = !_showBand; savePrefs(); break;
        case 5: _showResid = !_showResid; savePrefs(); break;
        default: break;
    }
    if (_overlay) lv_obj_invalidate(_overlay);
    refreshFooter();
}

void RegressionApp::keyOverlay(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    switch (_overlayKind) {
        case Overlay::MENU:
            if (ev.code == KeyCode::UP) _menuFocus = std::max(0, _menuFocus - 1);
            else if (ev.code == KeyCode::DOWN) _menuFocus = std::min(MENU_ITEMS - 1, _menuFocus + 1);
            else if (!press) return;
            else if (isExe(ev)) { menuActivate(0); return; }
            else if (ev.code == KeyCode::LEFT) { if (_menuFocus == 0 || _menuFocus >= 3) menuActivate(-1); return; }
            else if (ev.code == KeyCode::RIGHT) { if (_menuFocus == 0 || _menuFocus >= 3) menuActivate(1); return; }
            else if (ev.code == KeyCode::TOOLBOX) { closeOverlay(); return; }
            else return;
            if (_overlay) lv_obj_invalidate(_overlay);
            return;
        case Overlay::CONFIRM_CLEAR:
            if (!press) return;
            if (isExe(ev)) {
                clearData();
                _overlayKind = Overlay::NONE;
                closeOverlay();
                showTab(Tab::DATA);
            } else if (ev.code == KeyCode::AC) {
                _overlayKind = Overlay::MENU;
                if (_overlay) lv_obj_invalidate(_overlay);
                refreshFooter();
            }
            return;
        case Overlay::AUTO_WARNING:
            if (!press || !isExe(ev)) return;
            _autoWarned = true;
            savePrefs();
            _choice = _pendingChoice >= 0 ? _pendingChoice : AUTO;
            _pendingChoice = -1;
            computeCurrent();
            closeOverlay();
            return;
        case Overlay::MODELS:
            if (ev.code == KeyCode::UP) _listFocus = std::max(0, _listFocus - 1);
            else if (ev.code == KeyCode::DOWN) _listFocus = std::min(_listCount - 1, _listFocus + 1);
            else if (press && isExe(ev)) {
                const int c = _listOrder[_listFocus];
                if (c == AUTO && !_autoWarned) {
                    _pendingChoice = AUTO;
                    _overlayKind = Overlay::AUTO_WARNING;
                    if (_overlay) lv_obj_invalidate(_overlay);
                    refreshFooter();
                    return;
                }
                _choice = c;
                _hasPrediction = false;
                computeCurrent();
                closeOverlay();
                return;
            } else return;
            if (_listFocus < _listTop) _listTop = _listFocus;
            if (_listFocus >= _listTop + LIST_VISIBLE) _listTop = _listFocus - LIST_VISIBLE + 1;
            if (_overlay) lv_obj_invalidate(_overlay);
            refreshFooter();
            return;
        case Overlay::LISTS: {
            const int last = ListStore::kMaxLists - 1;
            if (ev.code == KeyCode::UP) _pickFocus = std::max(0, _pickFocus - 1);
            else if (ev.code == KeyCode::DOWN) _pickFocus = std::min(last, _pickFocus + 1);
            else if (press && isExe(ev)) {
                if (ListStore::instance().kind(_pickFocus) == ListKind::Categorical) return;   // text: not offered
                _bind[storageCol(_col)] = _pickFocus;
                savePrefs();
                _row = 0; _top = 0;
                syncFromStore();
                dataChanged();
                closeOverlay();
                showTab(Tab::DATA);
                return;
            } else if (press && ev.code == KeyCode::AC) { closeOverlay(); return; }
            else return;
            if (_pickFocus < _pickTop) _pickTop = _pickFocus;
            if (_pickFocus >= _pickTop + LIST_VISIBLE) _pickTop = _pickFocus - LIST_VISIBLE + 1;
            if (_overlay) lv_obj_invalidate(_overlay);
            return;
        }
        case Overlay::NONE: return;
    }
}

void RegressionApp::openListPicker() {
    _pickFocus = _bind[storageCol(_col)];
    _pickTop = std::max(0, std::min(_pickFocus - LIST_VISIBLE / 2, ListStore::kMaxLists - LIST_VISIBLE));
    openOverlay(Overlay::LISTS);
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::handleKey(const KeyEvent& ev) {
    if (!_screen) return;
    if (ev.action != KeyAction::PRESS && ev.action != KeyAction::REPEAT) return;
    scheduleFits();   // still typing: push the idle fit back
    if (_overlayKind != Overlay::NONE) { keyOverlay(ev); return; }
    // Tab shortcuts: SHIFT+1..4 (soft keys F1..F4) open Data, Model, Graph and
    // Stats directly, even mid-entry: a typed cell is kept as with EXE, an
    // unfinished prediction is dropped. GRAPH cycles; TOOLS opens the menu.
    if (ev.action == KeyAction::PRESS) {
        int target = -1;
        switch (ev.code) {
            case KeyCode::F1: target = 0; break;
            case KeyCode::F2: target = 1; break;
            case KeyCode::F3: target = 2; break;
            case KeyCode::F4: target = 3; break;
            default: break;
        }
        if (target >= 0) {
            if (_typing) { commitTyping(); dataChanged(); }
            if (_predicting) { _predicting = false; _len = 0; _buf[0] = '\0'; }
            _tabsFocused = false;
            showTab(static_cast<Tab>(target));
            return;
        }
    }
    if (!_typing && !_predicting && ev.action == KeyAction::PRESS) {
        const int t = static_cast<int>(_tab);
        if (ev.code == KeyCode::GRAPH) { _tabsFocused = false; showTab(static_cast<Tab>((t + 1) % NUM_TABS)); return; }
        if (ev.code == KeyCode::TOOLBOX) { _menuFocus = 0; openOverlay(Overlay::MENU); return; }
    }
    if (_tabsFocused) { keyTabs(ev); return; }
    switch (_tab) {
        case Tab::DATA:  keyData(ev); break;
        case Tab::MODEL: keyModel(ev); break;
        case Tab::GRAPH: keyGraph(ev); break;
        case Tab::STATS: keyStats(ev); break;
    }
}

void RegressionApp::keyTabs(const KeyEvent& ev) {
    const int t = static_cast<int>(_tab);
    switch (ev.code) {
        case KeyCode::LEFT:  if (t > 0) showTab(static_cast<Tab>(t - 1)); return;
        case KeyCode::RIGHT: if (t < NUM_TABS - 1) showTab(static_cast<Tab>(t + 1)); return;
        case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS && ev.code != KeyCode::DOWN) return;
            _tabsFocused = false;
            invalidateAll();
            if (_tab == Tab::DATA) refreshTable();
            refreshFooter();
            return;
        default: return;
    }
}

// Focus on a column head: LEFT/RIGHT pick the column, EXE its list, DOWN goes
// back to the table, UP on to the tabs.
void RegressionApp::keyHeader(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::LEFT:  _col = std::max(0, _col - 1); break;
        case KeyCode::RIGHT: _col = std::min(_nx, _col + 1); break;
        case KeyCode::DOWN:  _onHeader = false; break;
        case KeyCode::UP:
            _onHeader = false;
            _tabsFocused = true;
            invalidateAll();
            break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS) return;
            openListPicker();
            return;
        default: return;
    }
    refreshTable(); refreshFooter();
}

void RegressionApp::keyData(const KeyEvent& ev) {
    if (_onHeader) { keyHeader(ev); return; }
    // Only arrows and DEL repeat while held; every other key acts once.
    const bool repeats = ev.code == KeyCode::UP || ev.code == KeyCode::DOWN ||
                         ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT || ev.code == KeyCode::DEL;
    if (ev.action != KeyAction::PRESS && !repeats) return;
    const bool entryKey = keyCodeDigitValue(ev.code) >= 0 || ev.code == KeyCode::DOT || ev.code == KeyCode::EXP;
    if (entryKey) {
        if (!_typing) {
            if (ev.code == KeyCode::EXP) return;   // ×10ⁿ needs a mantissa first
            startTyping("");
        }
        editBuffer(ev);
        refreshTable(); refreshFooter();
        return;
    }
    const int sc = storageCol(_col);
    const bool hasValue = _row < _rows && cellHas(sc, _row);
    switch (ev.code) {
        case KeyCode::NEGATE: case KeyCode::SUB:
            if (ev.action != KeyAction::PRESS) return;
            if (_typing) editBuffer(ev);
            else if (hasValue) {
                const double v = cellValue(sc, _row);
                ListStore::instance().setValue(_bind[sc], _row, v == 0.0 ? 0.0 : -v);
                syncFromStore();
            } else startTyping("-");
            refreshTable(); refreshFooter();
            return;
        case KeyCode::FORMAT:
            if (ev.action != KeyAction::PRESS || _typing) return;
            toggleRowMute();
            refreshTable(); refreshFooter();
            return;
        case KeyCode::DEL:
            if (_typing) editBuffer(ev);
            else if (hasValue) {
                char value[40];
                formatNumber(cellValue(sc, _row), 12, value, sizeof(value), false);
                startTyping(value);
                if (_len > 0) _buf[--_len] = '\0';
            }
            refreshTable(); refreshFooter();
            return;
        case KeyCode::AC:
            if (ev.action != KeyAction::PRESS) return;
            if (_typing) {
                if (_len > 0) { _len = 0; _buf[0] = '\0'; }
                else cancelTyping();
            } else {
                deleteRow(_row);
            }
            refreshTable(); refreshFooter();
            return;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS) return;
            commitTyping();
            advance();
            refreshTable(); refreshFooter();
            return;
        case KeyCode::UP:
            commitTyping();
            if (_row == 0) _onHeader = true;   // the column head: its list
            else moveFocus(-1, 0);
            refreshTable(); refreshFooter();
            return;
        case KeyCode::DOWN:  commitTyping(); moveFocus(1, 0);  refreshTable(); refreshFooter(); return;
        case KeyCode::LEFT:  commitTyping(); moveFocus(0, -1); refreshTable(); refreshFooter(); return;
        case KeyCode::RIGHT: commitTyping(); moveFocus(0, 1);  refreshTable(); refreshFooter(); return;
        default: return;
    }
}

void RegressionApp::keyModel(const KeyEvent& ev) {
    if (ev.action != KeyAction::PRESS) return;
    switch (ev.code) {
        case KeyCode::LEFT:  cycleChoice(-1); return;
        case KeyCode::RIGHT: cycleChoice(1); return;
        case KeyCode::ENTER: case KeyCode::EXE: openModelList(); return;
        case KeyCode::UP: _tabsFocused = true; invalidateAll(); refreshFooter(); return;
        default: return;
    }
}

void RegressionApp::keyGraph(const KeyEvent& ev) {
    if (_predicting) {
        if (isExe(ev)) { if (ev.action == KeyAction::PRESS) { commitPrediction(); refreshFooter(); } return; }
        if (ev.code == KeyCode::AC) {
            if (ev.action != KeyAction::PRESS) return;
            if (_len > 0) { _len = 0; _buf[0] = '\0'; }
            else _predicting = false;
            refreshGraphInfo(); refreshFooter();
            return;
        }
        if (editBuffer(ev)) refreshGraphInfo();
        return;
    }
    const bool startsEntry = keyCodeDigitValue(ev.code) >= 0 || ev.code == KeyCode::DOT ||
                             ev.code == KeyCode::NEGATE || ev.code == KeyCode::SUB;
    if (startsEntry && ev.action == KeyAction::PRESS && _status == Status::OK) {
        _predicting = true;
        _predictVar = 0;
        _trace = -1;
        _len = 0;
        _buf[0] = '\0';
        editBuffer(ev);
        refreshGraphInfo(); refreshFooter();
        return;
    }
    switch (ev.code) {
        case KeyCode::LEFT: case KeyCode::RIGHT:
            if (_points == 0) return;
            _hasPrediction = false;
            if (_trace < 0) _trace = ev.code == KeyCode::RIGHT ? 0 : _points - 1;
            else if (ev.code == KeyCode::RIGHT) _trace = std::min(_points - 1, _trace + 1);
            else _trace = std::max(0, _trace - 1);
            refreshGraphInfo(); refreshFooter();
            return;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action == KeyAction::PRESS) openModelList();
            return;
        case KeyCode::FORMAT:
            if (ev.action != KeyAction::PRESS) return;
            _showResid = !_showResid;
            savePrefs();
            if (_plot) lv_obj_invalidate(_plot);
            return;
        case KeyCode::UP:
            if (ev.action != KeyAction::PRESS) return;
            _trace = -1;
            refreshGraphInfo();
            _tabsFocused = true; invalidateAll(); refreshFooter();
            return;
        default: return;
    }
}

void RegressionApp::keyStats(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::UP:
            if (_statsTop > 0) --_statsTop;
            else if (ev.action == KeyAction::PRESS) { _tabsFocused = true; invalidateAll(); refreshFooter(); return; }
            break;
        case KeyCode::DOWN:
            if (_statsTop < statsLineCount() - STAT_VISIBLE) ++_statsTop;
            break;
        case KeyCode::LEFT:  if (ev.action == KeyAction::PRESS) cycleChoice(-1); return;
        case KeyCode::RIGHT: if (ev.action == KeyAction::PRESS) cycleChoice(1); return;
        case KeyCode::ENTER: case KeyCode::EXE: if (ev.action == KeyAction::PRESS) openModelList(); return;
        default: return;
    }
    if (_statsPanel) lv_obj_invalidate(_statsPanel);
}

bool RegressionApp::navigateBack() {
    if (!_screen) return false;
    switch (_overlayKind) {
        case Overlay::CONFIRM_CLEAR:
            _overlayKind = Overlay::MENU;
            if (_overlay) lv_obj_invalidate(_overlay);
            refreshFooter();
            return true;
        case Overlay::AUTO_WARNING:
            _pendingChoice = -1;   // cancel: keep the model in use; warn again next time
            closeOverlay();
            return true;
        case Overlay::MENU: case Overlay::MODELS: case Overlay::LISTS:
            closeOverlay();
            return true;
        case Overlay::NONE: break;
    }
    if (_typing) { cancelTyping(); refreshTable(); refreshFooter(); return true; }
    if (_tab == Tab::GRAPH && _predicting) {
        _predicting = false; _len = 0; _buf[0] = '\0';
        refreshGraphInfo(); refreshFooter();
        return true;
    }
    if (_tab == Tab::GRAPH && (_trace >= 0 || _hasPrediction)) {
        const bool hadPrediction = _hasPrediction;
        _trace = -1;
        _hasPrediction = false;
        if (hadPrediction) { computeViewport(); computeBand(); }
        refreshGraphInfo(); refreshFooter();
        return true;
    }
    if (_tab != Tab::DATA) { _tabsFocused = false; showTab(Tab::DATA); return true; }
    if (_tabsFocused) { _tabsFocused = false; invalidateAll(); refreshTable(); refreshFooter(); return true; }
    if (_onHeader) { _onHeader = false; refreshTable(); refreshFooter(); return true; }
    return false;
}

// ════════════════════════════════════════════════════════════════════════════
// Stats content (shared by the Stats tab and the emulator assertions)
// ════════════════════════════════════════════════════════════════════════════

void RegressionApp::buildStatsLines(std::vector<StatLine>& out) const {
    const Model m = effectiveModel();
    const Result& r = current();
    auto line = [&](LineKind kind, uint32_t color, std::initializer_list<std::string> cells) {
        StatLine l{kind, color, {}};
        int i = 0;
        for (const auto& c : cells) if (i < 5) l.c[i++] = c;
        out.push_back(std::move(l));
    };
    // A note longer than the panel continues on the next line, split between
    // words: the 12 px face, not a smaller one.
    auto note = [&](uint32_t color, const std::string& text) {
        std::string rest = text;
        while (!rest.empty()) {
            size_t cut = rest.size();
            while (textWidth(rest.substr(0, cut).c_str(), prose(12)) > STAT_TEXT_W) {
                const size_t space = rest.rfind(' ', cut - 1);
                if (space == std::string::npos || space == 0) break;
                cut = space;
            }
            line(LineKind::Note, color, {rest.substr(0, cut)});
            const size_t next = rest.find_first_not_of(' ', cut);
            rest = next == std::string::npos ? std::string() : rest.substr(next);
        }
    };
    const std::string dash = "\xE2\x80\x94";
    line(LineKind::Title, ACCENT, {_choice == AUTO ? std::string("Auto: ") + RE::name(m) : RE::name(m),
                                   _choice == AUTO ? "experimental" : ""});
    if (_status != Status::OK) { note(TEXT, statusMessage()); return; }
    const int k = r.params;
    char buf[48];
    std::snprintf(buf, sizeof(buf), "n = %d", r.n);
    std::string n = buf;
    std::snprintf(buf, sizeof(buf), "df = %d", r.n - k);
    line(LineKind::Cells, TEXT, {n, buf, "s = " + (r.hasS ? fmt(r.s) : dash)});
    line(LineKind::Cells, TEXT, {(m == Model::LINEAR ? "r" SUP2 " = " : "R" SUP2 " = ") + fmt(r.r2),
                                 "adj. R" SUP2 " = " + (r.hasAdjR2 ? fmt(r.adjR2) : dash),
                                 r.hasR ? "r = " + fmt(r.r) : ""});
    line(LineKind::Cells, TEXT, {"AIC = " + fmt(r.aic, 5), "AICc = " + (r.hasAicc ? fmt(r.aicc, 5) : dash),
                                 "BIC = " + fmt(r.bic, 5)});
    if (r.shape != RE::Shape::Ok) note(ACCENT, shapeMessage(r.shape));
    if (_incomplete > 0) {
        std::snprintf(buf, sizeof(buf), "%d incomplete row%s ignored", _incomplete, _incomplete == 1 ? "" : "s");
        note(ACCENT, buf);
    }
    if (_excluded > 0) {
        std::snprintf(buf, sizeof(buf), "%d point%s excluded (FORMAT on Data)", _excluded,
                      _excluded == 1 ? "" : "s");
        note(ACCENT, buf);
    }
    if (_listRows > MAX_ROWS) {
        std::snprintf(buf, sizeof(buf), "Uses the first %d of %d rows of %s", MAX_ROWS, _listRows,
                      shownListNames().c_str());
        note(ACCENT, buf);
    }
    line(LineKind::Rule, RULE, {});
    line(LineKind::Head, MUTED, {"", "estimate", "SE", "t", "p"});
    for (int j = 0; j < k; ++j) {
        std::string name(1, static_cast<char>('a' + j));
        double est = _coef[j];
        if (j == 0 && _hasDiag && _diag.lnRow0) { name = "ln a"; est = _diag.est[0]; }
        else if (j == 0 && RE::aExtreme(r)) { name = "ln a"; est = r.lnA; }
        if (_hasDiag)
            line(LineKind::Coef, TEXT, {name, fmt(est), fmt(_diag.se[j], 4), fmt(_diag.t[j], 4), pText(_diag.pval[j])});
        else
            line(LineKind::Coef, TEXT, {name, fmt(est), dash, dash, dash});
    }
    if (m == Model::MEDMED) note(MUTED, "Med-Med is a resistant line: no SE, t or p");
    else if (m == Model::EXP || m == Model::POWER) note(MUTED, "No SE, t, p or bands for this model yet");
    else if (!_hasDiag) note(MUTED, "SE, t and p need more points than coefficients");
    else {
        if (_diag.approximate) note(MUTED, "Linearised (approximate) SE, t and p");
        note(MUTED, "t and p test each coefficient = 0");
        note(MUTED, "95% intervals use the t distribution");
    }
    line(LineKind::Rule, RULE, {});
    line(LineKind::Cells, TEXT, {"Flagged points"});
    int flagged = 0;
    for (int i = 0; i < _points; ++i) {
        const auto& p = _pinfo[i];
        const int reasons = p.outlier + p.highLeverage + p.influential;
        if (!reasons) continue;
        ++flagged;
        std::string why;
        auto add = [&](const char* full, const char* abbr) {
            if (!why.empty()) why += ", ";
            why += reasons > 1 ? abbr : full;
        };
        if (p.outlier) add("outlier", "out.");
        if (p.highLeverage) add("leverage", "lev.");
        if (p.influential) add("influential", "infl.");
        std::snprintf(buf, sizeof(buf), "#%d", _sampleRow[i] + 1);
        line(LineKind::Flag, TEXT, {buf, "e* " + fmt(p.stud, 3), _hasDiag ? "h " + fmt(p.leverage, 2) : "",
                                    _hasDiag ? "D " + fmt(p.cook, 2) : "", why});
    }
    if (!flagged) note(MUTED, "No outliers or influential points");
    note(MUTED, "e*: studentised residual,  h: leverage");
    note(MUTED, "D: Cook's distance");
    note(MUTED, "Flags: |e*| > 2,  h > 2k/n,  D > 4/n");
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator assertions (read-only)
// ════════════════════════════════════════════════════════════════════════════

bool RegressionApp::debugCheck(const std::string& query, std::string& detail) {
    std::istringstream in(query);
    std::string what;
    in >> what;
    char buf[96];
    auto expectFlag = [&](bool value) {
        int f = -1; in >> f;
        detail = value ? "1" : "0";
        return f == (value ? 1 : 0);
    };
    if (what == "tab") {
        std::string want; in >> want;
        static const char* const names[] = {"data", "model", "graph", "stats"};
        detail = names[static_cast<int>(_tab)];
        return want == detail || (want == "equation" && _tab == Tab::MODEL);
    }
    if (what == "model") {
        ensureFits();
        std::string want; in >> want;
        detail = modelKey(effectiveModel());
        return want == detail;
    }
    if (what == "choice") {
        std::string want; in >> want;
        detail = _choice == AUTO ? "auto" : modelKey(static_cast<Model>(_choice - 1));
        return want == detail;
    }
    if (what == "auto-pick") {
        ensureFits();
        std::string want; in >> want;
        detail = _autoPick >= 0 ? modelKey(static_cast<Model>(_autoPick)) : "none";
        return want == detail;
    }
    if (what == "points") { ensureFits(); int n = -1; in >> n; detail = std::to_string(_points); return n == _points; }
    if (what == "rows")   { int n = -1; in >> n; detail = std::to_string(_rows); return n == _rows; }
    if (what == "columns") { int n = -1; in >> n; detail = std::to_string(_nx); return n == _nx; }
    if (what == "list-rows") { int n = -1; in >> n; detail = std::to_string(_listRows); return n == _listRows; }
    if (what == "header") return expectFlag(_onHeader);
    if (what == "excluded") { ensureFits(); int n = -1; in >> n; detail = std::to_string(_excluded); return n == _excluded; }
    if (what == "row-excluded") {
        int r = -1, f = -1; in >> r >> f;
        const bool m = rowMuted(r);
        detail = m ? "1" : "0";
        return f == (m ? 1 : 0);
    }
    if (what == "list") {
        // "list C NAME": the list display column C reads.
        int c = -1; std::string want; in >> c >> want;
        if (c < 0 || c > _nx) { detail = "bad column"; return false; }
        detail = ListStore::instance().name(_bind[storageCol(c)]);
        return want == detail;
    }
    if (what == "equation") {
        ensureFits();
        std::string want; in >> want;
        detail = equationText();
        return want == detail;
    }
    if (what == "status") {
        ensureFits();
        std::string want; in >> want;
        static const char* const names[] = {"ok", "few-points", "same-x", "domain-x", "domain-y", "domain-xy",
                                            "no-convergence", "collinear", "failed", "need-columns", "auto-none"};
        detail = names[static_cast<int>(_status)];
        return want == detail;
    }
    if (what == "cell") {
        int r = -1, c = -1; std::string want; in >> r >> c >> want;
        if (r < 0 || r >= MAX_ROWS || c < 0 || c > _nx) { detail = "bad cell"; return false; }
        const int sc = storageCol(c);
        const bool has = r < _rows && cellHas(sc, r);
        if (!has) { detail = "empty"; return want == "empty"; }
        const double v = cellValue(sc, r);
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
    if (what == "tabs-focused") return expectFlag(_tabsFocused);
    if (what == "trace") { int t = -2; in >> t; detail = std::to_string(_trace); return t == _trace; }
    if (what == "confirm-clear") return expectFlag(_overlayKind == Overlay::CONFIRM_CLEAR);
    if (what == "overlay") {
        std::string want; in >> want;
        static const char* const names[] = {"none", "menu", "confirm-clear", "models", "auto-warning", "lists"};
        detail = names[static_cast<int>(_overlayKind)];
        return want == detail;
    }
    if (what == "auto-enabled") return expectFlag(_autoEnabled);
    if (what == "auto-warned") return expectFlag(_autoWarned);
    if (what == "band") return expectFlag(_showBand);
    if (what == "inference") { ensureFits(); return expectFlag(_hasDiag); }
    if (what == "resid") return expectFlag(_showResid);
    if (what == "r2") {
        ensureFits();
        double w = -1; in >> w;
        std::snprintf(buf, sizeof(buf), "%.9g", current().r2);
        detail = buf;
        return _status == Status::OK && std::fabs(current().r2 - w) <= 1e-6;
    }
    if (what == "flagged") {
        // 1-based table rows the fit flags, "none" when there are none.
        ensureFits();
        std::string want; in >> want;
        detail.clear();
        for (int i = 0; i < _points; ++i) {
            const auto& p = _pinfo[i];
            if (_status != Status::OK || !(p.outlier || p.highLeverage || p.influential)) continue;
            if (!detail.empty()) detail += ",";
            detail += std::to_string(_sampleRow[i] + 1);
        }
        if (detail.empty()) detail = "none";
        return want == detail;
    }
    if (what == "se" || what == "pval") {
        ensureFits();
        int j = -1; double w = 0; in >> j >> w;
        if (!_hasDiag || j < 0 || j >= current().params) { detail = "no inference"; return false; }
        const double v = what == "se" ? _diag.se[j] : _diag.pval[j];
        std::snprintf(buf, sizeof(buf), "%.9g", v);
        detail = buf;
        // Relative: p-values near 1e-11 must still be checked digit by digit.
        return std::fabs(v - w) <= 1e-6 * std::fabs(w) + 1e-300;
    }
    if (what == "prediction") {
        double f = 0, hp = 0; in >> f >> hp;
        std::snprintf(buf, sizeof(buf), "%.9g %.9g", _predFit, _predPred);
        detail = _hasPrediction ? buf : "none";
        return _hasPrediction && std::fabs(_predFit - f) <= 1e-6 * std::max(1.0, std::fabs(f)) &&
               std::fabs(_predPred - hp) <= 1e-6 * std::max(1.0, std::fabs(hp));
    }
    if (what == "stats-lines") { int n = -1; in >> n; detail = std::to_string(statsLineCount()); return n <= statsLineCount(); }
    detail = "unknown query";
    return false;
}
