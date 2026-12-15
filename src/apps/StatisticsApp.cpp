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

// StatisticsApp.cpp — see StatisticsApp.h and docs/specs/NUMOS_STATISTICS_REVAMP_01.md.

#include "StatisticsApp.h"
#include "../ui/TutorFonts.h"
#include "../fonts/StixMathFont.h"
#include "../data/ListStore.h"
#include "../data/ListStoreFile.h"
#include "../i18n/Locale.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

using numos::data::ListKind;
using numos::data::ListStore;
namespace st = numos::stats;

// ════════════════════════════════════════════════════════════════════════════
// Look, geometry and small draw helpers
// ════════════════════════════════════════════════════════════════════════════

namespace {
constexpr uint32_t ACCENT      = 0xE65100;   // MainMenu Statistics deep orange
constexpr uint32_t ACCENT_DARK = 0xB33F00;
constexpr uint32_t FOCUS_FILL  = 0xFFF3E0;
constexpr uint32_t TYPING_FILL = 0xFFE0B2;
constexpr uint32_t TEXT        = 0x333333;
constexpr uint32_t MUTED       = 0x757575;
constexpr uint32_t FAINT       = 0xBDBDBD;
constexpr uint32_t RULE        = 0xD6D6D6;   // header rule and column lines
constexpr uint32_t GRID        = 0xEDEDED;   // row lines
constexpr uint32_t ZEBRA       = 0xF6F6F6;
constexpr uint32_t WARN_TEXT   = 0xA15C00;

constexpr int SCREEN_W = 320;
constexpr int TAB_Y = 26, TAB_H = 22, TAB_W = 80;
constexpr int CONTENT_Y = 52, CONTENT_H = 168;
constexpr int FOOTER_Y = 224;

// Data table (panel coordinates). Every line sits on a whole pixel and every
// cell's text is laid out inside its own box with padding, so nothing in one
// cell can spill into the next.
constexpr int IDX_W = 30;                         // row numbers: x 0..29
constexpr int COL_X0 = 31, COL_W = 70;            // lists: lines at 31, 101, 171, 241, 311
constexpr int HEAD_H = 18;                        // header: y 0..17, rule at 17
constexpr int ROW_Y0 = 18, ROW_H = 19;            // rows: 18..150
constexpr int TABLE_BOTTOM = ROW_Y0 + 7 * ROW_H;  // 151: the detail line starts here
constexpr int SCROLL_X = 314;

// Stats tab
constexpr int STATS_HEAD_H = 22;
constexpr int LINE_H = 17;
constexpr int LINES_VISIBLE = (CONTENT_H - STATS_HEAD_H - 2) / LINE_H;
constexpr int MAX_LINES = 40;

// Overlays
constexpr int ITEM_H = 21, ITEM_Y0 = 22;

#define MINUS "\xE2\x88\x92"
#define SUP2  "\xC2\xB2"

// LVGL's Montserrat lacks "−", Greek and the subscripts; the Spanish subset
// adds á…ñ, and only what both lack falls back to STIX Two Math (as Regression).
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

void setHidden(lv_obj_t* obj, bool hidden) {
    if (!obj) return;
    if (hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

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

// 1-pixel rules as filled rectangles: exact pixels, no anti-aliased line ends.
void drawHLine(lv_layer_t* layer, int x1, int x2, int y, uint32_t color) { drawBox(layer, x1, y, x2, y, color, 0); }
void drawVLine(lv_layer_t* layer, int x, int y1, int y2, uint32_t color) { drawBox(layer, x, y1, x, y2, color, 0); }

void drawTriangle(lv_layer_t* layer, int ax, int ay, int bx, int by, int cx, int cy, uint32_t color) {
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.opa = LV_OPA_COVER;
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

std::string withMinus(const char* s) {
    std::string out;
    for (const char* p = s; *p; ++p) {
        if (*p == '-') out += MINUS;
        else out += *p;
    }
    return out;
}

// Integers below 10^10 in full, everything else to `digits` significant
// digits; never "-0"; exponents as e−7 (the Regression display rule).
std::string fmt(double v, int digits) {
    if (std::isnan(v)) return "\xE2\x80\x94";   // —
    if (std::isinf(v)) return v < 0 ? MINUS "\xE2\x88\x9E" : "\xE2\x88\x9E";
    if (v == 0.0) v = 0.0;
    char probe[40];
    std::snprintf(probe, sizeof(probe), "%.12g", v);
    v = std::strtod(probe, nullptr);
    const double mag = std::fabs(v);
    const int intDigits = mag >= 1.0 ? static_cast<int>(std::floor(std::log10(mag))) + 1 : 0;
    char buf[40];
    if (mag < 1e10 && v == std::floor(v)) std::snprintf(buf, sizeof(buf), "%.0f", v);
    else if (intDigits > digits && intDigits <= 10) std::snprintf(buf, sizeof(buf), "%.*g", intDigits, v);
    else std::snprintf(buf, sizeof(buf), "%.*g", digits, v);
    if (char* e = std::strchr(buf, 'e')) {
        const int exp = std::atoi(e + 1);
        std::snprintf(e, sizeof(buf) - (e - buf), "e%d", exp);
    }
    return withMinus(buf);
}

// The longest form of `v` (from `digits` down to 3 significant digits) that fits.
std::string fitNumber(double v, int digits, const lv_font_t* font, int maxW) {
    for (int d = digits; d >= 3; --d) {
        std::string s = fmt(v, d);
        if (textWidth(s.c_str(), font) <= maxW) return s;
    }
    return fmt(v, 3);
}

// Drops leading characters (UTF-8 aware) behind an ellipsis until it fits.
std::string fitTail(std::string s, const lv_font_t* font, int maxW) {
    bool cut = false;
    while (!s.empty() && textWidth((cut ? "\xE2\x80\xA6" + s : s).c_str(), font) > maxW) {
        size_t n = 1;
        while (n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) ++n;
        s.erase(0, n);
        cut = true;
    }
    return cut ? "\xE2\x80\xA6" + s : s;
}

std::string entryText(const char* buf, int len) {
    std::string out;
    for (int k = 0; k < len; ++k) {
        if (buf[k] == '-') out += MINUS;
        else if (buf[k] == 'e') out += "E";
        else out += buf[k];
    }
    return out;
}

bool isExe(const KeyEvent& ev) { return ev.code == KeyCode::ENTER || ev.code == KeyCode::EXE; }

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

// ════════════════════════════════════════════════════════════════════════════
// Strings (English, Spanish). One row per text; '%d' / '%s' where noted.
// ════════════════════════════════════════════════════════════════════════════

enum Str : int {
    S_TITLE, S_TAB_DATA, S_TAB_STATS,
    S_HINT_DATA, S_HINT_TYPING, S_HINT_TABS, S_HINT_STATS, S_HINT_MENU, S_HINT_CONFIRM, S_HINT_DATASET,
    S_MENU_TITLE, S_MENU_EXCLUDE, S_MENU_INCLUDE, S_MENU_INSERT, S_MENU_DELETE, S_MENU_CLEAR_LIST, S_MENU_CLEAR_ALL,
    S_CONFIRM_TITLE, S_CONFIRM_BODY, S_CONFIRM_KEEP,
    S_DATASET_TITLE, S_DATASET_VALUES, S_DATASET_FREQ, S_NONE,
    S_COUNT_ONE, S_COUNT_MANY, S_EXCLUDED_ONE, S_EXCLUDED_MANY, S_EXCLUDED_TAG, S_FREQ_TAG,
    S_MEAN, S_MEDIAN, S_MODE, S_TRIMMED, S_SD, S_SIGMA, S_VAR, S_VARPOP, S_SE,
    S_MIN, S_Q1, S_Q3, S_MAX, S_IQR, S_RANGE, S_SUM, S_SUMSQ, S_SKEW, S_KURT,
    S_NO_MODE, S_SKIPPED_ONE, S_SKIPPED_MANY, S_LEFT_OUT_ONE, S_LEFT_OUT_MANY, S_EMPTY, S_BAD_FREQ,
    S_GROUP_CENTRE, S_GROUP_SPREAD, S_GROUP_POSITION, S_GROUP_SHAPE,
    S_COUNT_STR
};

struct Text { const char* en; const char* es; };
const Text TEXTS[S_COUNT_STR] = {
    {"Statistics", "Estad\xC3\xADstica"},
    {"Data", "Datos"},
    {"Stats", "Resumen"},
    {"0\xE2\x80\x93" "9 Type   AC Blank   FORMAT Exclude   TOOLS Menu",
     "0\xE2\x80\x93" "9 Escribir   AC Vaciar   FORMAT Excluir   TOOLS Men\xC3\xBA"},
    {"EXE Confirm   DEL Erase   (\xE2\x88\x92) Sign   BACK Cancel",
     "EXE Aceptar   DEL Borrar   (\xE2\x88\x92) Signo   BACK Cancelar"},
    {"\xE2\x86\x90\xE2\x86\x92 Switch tab   \xE2\x86\x93 Enter   BACK Data",
     "\xE2\x86\x90\xE2\x86\x92 Cambiar   \xE2\x86\x93 Entrar   BACK Datos"},
    {"\xE2\x86\x91\xE2\x86\x93 Scroll   \xE2\x86\x90\xE2\x86\x92 List   EXE Dataset",
     "\xE2\x86\x91\xE2\x86\x93 Desplazar   \xE2\x86\x90\xE2\x86\x92 Lista   EXE Datos"},
    {"\xE2\x86\x91\xE2\x86\x93 Choose   EXE Do it   BACK Close",
     "\xE2\x86\x91\xE2\x86\x93 Elegir   EXE Aplicar   BACK Cerrar"},
    {"EXE Clear all   BACK Keep", "EXE Vaciar todo   BACK Conservar"},
    {"\xE2\x86\x91\xE2\x86\x93 Field   \xE2\x86\x90\xE2\x86\x92 Change   EXE Done",
     "\xE2\x86\x91\xE2\x86\x93 Campo   \xE2\x86\x90\xE2\x86\x92 Cambiar   EXE Listo"},
    {"Data", "Datos"},
    {"Exclude this value", "Excluir este valor"},
    {"Include this value again", "Volver a incluir este valor"},
    {"Insert a blank row here", "Insertar una fila vac\xC3\xAD" "a aqu\xC3\xAD"},
    {"Delete this row of %s", "Eliminar esta fila de %s"},
    {"Clear %s", "Vaciar %s"},
    {"Clear all lists", "Vaciar todas las listas"},
    {"Clear all lists?", "\xC2\xBFVaciar todas las listas?"},
    {"Every value in L1\xE2\x80\xA6L20 is erased.", "Se borran todos los valores de L1\xE2\x80\xA6L20."},
    {"Names and list kinds stay.", "Los nombres y tipos de lista se conservan."},
    {"Dataset", "Datos analizados"},
    {"Values", "Valores"},
    {"Frequencies", "Frecuencias"},
    {"none", "ninguna"},
    {"1 value", "1 valor"},
    {"%d values", "%d valores"},
    {"1 excluded", "1 excluido"},
    {"%d excluded", "%d excluidos"},
    {"excluded", "excluido"},
    {"frequencies %s", "frecuencias %s"},
    {"Mean", "Media"},
    {"Median", "Mediana"},
    {"Mode", "Moda"},
    {"Trimmed mean %d%%", "Media recortada %d%%"},
    {"Standard deviation", "Desviaci\xC3\xB3n t\xC3\xADpica"},
    {"Population SD", "Desv. t\xC3\xADpica poblacional"},
    {"Variance", "Varianza"},
    {"Population variance", "Varianza poblacional"},
    {"Standard error", "Error est\xC3\xA1ndar"},
    {"Minimum", "M\xC3\xADnimo"},
    {"First quartile", "Primer cuartil"},
    {"Third quartile", "Tercer cuartil"},
    {"Maximum", "M\xC3\xA1ximo"},
    {"Interquartile range", "Rango intercuart\xC3\xADlico"},
    {"Range", "Rango"},
    {"Sum", "Suma"},
    {"Sum of squares", "Suma de cuadrados"},
    {"Skewness", "Asimetr\xC3\xAD" "a"},
    {"Excess kurtosis", "Curtosis (exceso)"},
    {"none", "ninguna"},
    {"1 row with a blank skipped", "1 fila con un hueco omitida"},
    {"%d rows with a blank skipped", "%d filas con huecos omitidas"},
    {"1 excluded value left out", "1 valor excluido no se usa"},
    {"%d excluded values left out", "%d valores excluidos no se usan"},
    {"%s has no values yet", "%s a\xC3\xBAn no tiene valores"},
    {"Frequencies must be whole numbers \xE2\x89\xA5 0 (row %d)",
     "Las frecuencias deben ser enteros \xE2\x89\xA5 0 (fila %d)"},
    {"Centre", "Centro"},
    {"Spread", "Dispersi\xC3\xB3n"},
    {"Position", "Posici\xC3\xB3n"},
    {"Shape", "Forma"},
};

bool spanish() { return numos::i18n::isSpanish(numos::i18n::productLocale); }
const char* tr(Str s) { return spanish() ? TEXTS[s].es : TEXTS[s].en; }

std::string trf(Str s, int n) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), tr(s), n);
    return buf;
}

std::string trf(Str s, const char* a) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), tr(s), a);
    return buf;
}

std::string countText(int n, Str one, Str many) { return n == 1 ? std::string(tr(one)) : trf(many, n); }

#define DRAW_CB(fn, method) \
    void fn(lv_event_t* e) { \
        if (auto* app = static_cast<StatisticsApp*>(lv_event_get_user_data(e))) app->method(e); \
    }
DRAW_CB(tabsDrawCb, drawTabs)
DRAW_CB(tableDrawCb, drawTable)
DRAW_CB(statsDrawCb, drawStats)
DRAW_CB(overlayDrawCb, drawOverlay)
#undef DRAW_CB

constexpr uint32_t SAVE_IDLE_MS = 2000;
constexpr int NUM_MENU = 5;
}  // namespace

// One line of the Stats tab.
struct StatisticsApp::Line {
    enum Kind : uint8_t { VALUE, HEADING, NOTE, WARNING };
    Kind kind = VALUE;
    std::string label;
    std::string symbol;    // drawn after the label, muted
    bool bar = false;      // symbol gets an overline (x̄)
    std::string value;     // text instead of `number` (modes)
    const char* key = "";  // emulator assertion name
    double number = NAN;
};

// ════════════════════════════════════════════════════════════════════════════
// Lifecycle
// ════════════════════════════════════════════════════════════════════════════

StatisticsApp::StatisticsApp() = default;
StatisticsApp::~StatisticsApp() { end(); }

void StatisticsApp::begin() {
    if (_screen) return;
    numos::data::loadListStoreOnce();
    _screen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(_screen, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(_screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(_screen, LV_OBJ_FLAG_SCROLLABLE);
    _statusBar.create(_screen);
    _statusBar.setTitle(tr(S_TITLE));
    _statusBar.setBatteryLevel(100);

    _tabStrip = drawnObject(_screen, 0, TAB_Y, SCREEN_W, TAB_H + 2, tabsDrawCb, this);
    _table = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, tableDrawCb, this);
    _stats = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, statsDrawCb, this);
    _overlay = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, overlayDrawCb, this);
    setHidden(_overlay, true);

    _footer = lv_label_create(_screen);
    lv_obj_set_style_text_font(_footer, prose(10), 0);
    lv_obj_set_style_text_color(_footer, lv_color_hex(MUTED), 0);
    lv_obj_set_pos(_footer, 6, FOOTER_Y);
    lv_obj_set_size(_footer, 308, lv_font_get_line_height(prose(10)));
    lv_label_set_long_mode(_footer, LV_LABEL_LONG_MODE_DOTS);

    // WHY: a write per keystroke would wear the flash, and a write only on
    // exit loses data when the calculator is switched off inside the app.
    // Save once the keypad has been idle for SAVE_IDLE_MS after a change.
    _saveTimer = lv_timer_create(saveTimerCb, SAVE_IDLE_MS, this);
    lv_timer_pause(_saveTimer);

    showTab(Tab::DATA);
}

void StatisticsApp::end() {
    if (!_screen) return;
    numos::data::saveListStoreIfChanged();
    if (_saveTimer) { lv_timer_delete(_saveTimer); _saveTimer = nullptr; }
    _statusBar.destroy();
    lv_obj_delete(_screen);
    _screen = _tabStrip = _table = _stats = _overlay = _footer = nullptr;
    _typing = _tabsFocused = false;
    _overlayKind = Overlay::NONE;
    _tab = Tab::DATA;
}

void StatisticsApp::load() {
    if (!_screen) begin();
    _typing = _tabsFocused = false;
    _overlayKind = Overlay::NONE;
    setHidden(_overlay, true);
    showTab(Tab::DATA);
    _statusBar.update();
    lv_screen_load_anim(_screen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, false);
}

void StatisticsApp::saveTimerCb(lv_timer_t* t) {
    lv_timer_pause(t);
    numos::data::saveListStoreIfChanged();
}

void StatisticsApp::dataChanged() {
    if (!_saveTimer) return;
    lv_timer_reset(_saveTimer);
    lv_timer_resume(_saveTimer);
}

// ════════════════════════════════════════════════════════════════════════════
// Tabs and footer
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::showTab(Tab t) {
    if (t != _tab) _statsTop = 0;
    _tab = t;
    const bool overlay = _overlayKind != Overlay::NONE;
    setHidden(_table, t != Tab::DATA || overlay);
    setHidden(_stats, t != Tab::STATS || overlay);
    if (t == Tab::DATA) scrollIntoView();
    else ensureSummary();
    invalidateAll();
    refreshFooter();
}

void StatisticsApp::invalidateAll() {
    if (_tabStrip) lv_obj_invalidate(_tabStrip);
    if (_table) lv_obj_invalidate(_table);
    if (_stats) lv_obj_invalidate(_stats);
    if (_overlay) lv_obj_invalidate(_overlay);
}

void StatisticsApp::drawTabs(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_tabStrip) return;
    lv_area_t a;
    lv_obj_get_coords(_tabStrip, &a);
    const Str names[NUM_TABS] = {S_TAB_DATA, S_TAB_STATS};
    for (int i = 0; i < NUM_TABS; ++i) {
        const bool active = i == static_cast<int>(_tab);
        const int x1 = a.x1 + 2 + i * TAB_W, x2 = x1 + TAB_W - 5;
        if (active && _tabsFocused) drawBox(layer, x1, a.y1, x2, a.y1 + TAB_H - 1, FOCUS_FILL, 4, 2, ACCENT);
        drawText(layer, tr(names[i]), prose(14), active ? ACCENT : MUTED, LV_TEXT_ALIGN_CENTER, x1, a.y1 + 2, x2,
                 a.y1 + TAB_H - 3);
        if (active && !_tabsFocused) drawBox(layer, x1 + 14, a.y1 + TAB_H - 2, x2 - 14, a.y1 + TAB_H - 1, ACCENT, 1);
    }
    drawHLine(layer, a.x1, a.x2, a.y1 + TAB_H + 1, RULE);
}

void StatisticsApp::refreshFooter() {
    if (!_footer) return;
    Str hint = S_HINT_DATA;
    switch (_overlayKind) {
        case Overlay::MENU: hint = S_HINT_MENU; break;
        case Overlay::CONFIRM_CLEAR_ALL: hint = S_HINT_CONFIRM; break;
        case Overlay::DATASET: hint = S_HINT_DATASET; break;
        case Overlay::NONE:
            if (_tabsFocused) hint = S_HINT_TABS;
            else if (_tab == Tab::STATS) hint = S_HINT_STATS;
            else hint = _typing ? S_HINT_TYPING : S_HINT_DATA;
            break;
    }
    lv_label_set_text(_footer, tr(hint));
}

// ════════════════════════════════════════════════════════════════════════════
// Data tab
// ════════════════════════════════════════════════════════════════════════════

int StatisticsApp::shownRows() const {
    const ListStore& s = ListStore::instance();
    int n = _row + 1;
    for (int c = 0; c < VISIBLE_COLS; ++c) n = std::max(n, s.rows(_left + c) + 1);
    return std::min(n, ListStore::kMaxRows);
}

void StatisticsApp::scrollIntoView() {
    if (_list < _left) _left = _list;
    if (_list >= _left + VISIBLE_COLS) _left = _list - VISIBLE_COLS + 1;
    _left = std::max(0, std::min(_left, ListStore::kMaxLists - VISIBLE_COLS));
    if (_row < _top) _top = _row;
    if (_row >= _top + VISIBLE_ROWS) _top = _row - VISIBLE_ROWS + 1;
    _top = std::max(0, std::min(_top, std::max(0, shownRows() - VISIBLE_ROWS)));
    if (_table) lv_obj_invalidate(_table);
}

void StatisticsApp::drawTable(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_table) return;
    const ListStore& s = ListStore::instance();
    lv_area_t a;
    lv_obj_get_coords(_table, &a);
    const int X = a.x1, Y = a.y1;
    const int R = X + COL_X0 + VISIBLE_COLS * COL_W;   // the last column line
    const lv_font_t* cellFont = prose(14);
    const lv_font_t* small = prose(12);
    const int cellLh = lv_font_get_line_height(cellFont), smallLh = lv_font_get_line_height(small);
    const bool focusOn = !_tabsFocused && _overlayKind == Overlay::NONE;
    const int shown = shownRows();

    // 1. Row backgrounds (zebra). Only the rows in the window are touched:
    //    a 1000-row list costs the same as a 7-row one.
    for (int i = 0; i < VISIBLE_ROWS; ++i) {
        const int r = _top + i;
        if (r >= shown) break;
        const int y = Y + ROW_Y0 + i * ROW_H;
        if (r % 2 == 1) drawBox(layer, X, y, R - 1, y + ROW_H - 2, ZEBRA, 0);
    }

    // 2. Grid: column lines, header rule, row lines.
    for (int c = 0; c <= VISIBLE_COLS; ++c) drawVLine(layer, X + COL_X0 + c * COL_W, Y, Y + TABLE_BOTTOM - 1, RULE);
    drawHLine(layer, X, R, Y + HEAD_H - 1, RULE);
    for (int i = 0; i < VISIBLE_ROWS; ++i) drawHLine(layer, X, R - 1, Y + ROW_Y0 + i * ROW_H + ROW_H - 1, GRID);

    // 3. Header: list names (frozen); arrows when more lists lie left / right.
    for (int c = 0; c < VISIBLE_COLS; ++c) {
        const int l = _left + c;
        const int x1 = X + COL_X0 + c * COL_W + 1, x2 = x1 + COL_W - 2;
        const uint32_t color = l == _list && focusOn ? ACCENT : s.rows(l) > 0 ? TEXT : MUTED;
        drawText(layer, s.name(l), small, color, LV_TEXT_ALIGN_CENTER, x1, Y + (HEAD_H - 1 - smallLh) / 2, x2, Y + HEAD_H - 2);
    }
    if (_left > 0) drawTriangle(layer, X + 18, Y + 8, X + 24, Y + 4, X + 24, Y + 12, MUTED);
    if (_left + VISIBLE_COLS < ListStore::kMaxLists)
        drawTriangle(layer, X + SCREEN_W - 2, Y + 8, X + SCREEN_W - 7, Y + 4, X + SCREEN_W - 7, Y + 12, MUTED);

    // 4. Cells of the window.
    for (int i = 0; i < VISIBLE_ROWS; ++i) {
        const int r = _top + i;
        if (r >= shown) break;
        const int y1 = Y + ROW_Y0 + i * ROW_H, y2 = y1 + ROW_H - 2;
        const int ty = y1 + (ROW_H - 1 - cellLh) / 2;
        char idx[8];
        std::snprintf(idx, sizeof(idx), "%d", r + 1);
        drawText(layer, idx, small, r == _row && focusOn ? ACCENT : MUTED, LV_TEXT_ALIGN_RIGHT, X,
                 y1 + (ROW_H - 1 - smallLh) / 2, X + IDX_W - 6, y2);
        for (int c = 0; c < VISIBLE_COLS; ++c) {
            const int l = _left + c;
            const int x1 = X + COL_X0 + c * COL_W + 1, x2 = x1 + COL_W - 2;
            const bool focus = focusOn && l == _list && r == _row;
            const bool typing = focus && _typing;
            if (focus) drawBox(layer, x1, y1, x2, y2, typing ? TYPING_FILL : FOCUS_FILL, 3, 2, ACCENT);
            const int right = x2 - (typing ? 13 : 5);
            const int maxW = right - (x1 + 4);
            std::string text;
            uint32_t color = focus ? ACCENT_DARK : TEXT;
            const bool excluded = !typing && s.muted(l, r);
            if (typing) text = fitTail(entryText(_buf, _len), cellFont, maxW);
            else if (s.has(l, r)) {
                text = fitNumber(s.value(l, r), 10, cellFont, maxW);
                if (excluded) color = FAINT;
            }
            if (!text.empty()) {
                drawText(layer, text.c_str(), cellFont, color, LV_TEXT_ALIGN_RIGHT, x1 + 4, ty, right, ty + cellLh);
                if (excluded) {   // struck through: still visible, not used
                    const int w = std::min(textWidth(text.c_str(), cellFont), maxW);
                    drawHLine(layer, right - w - 1, right, ty + cellLh / 2 + 1, MUTED);
                }
            }
            // Caret: an underline after the entry, which no digit resembles.
            if (typing) drawBox(layer, x2 - 11, ty + cellLh - 3, x2 - 5, ty + cellLh - 2, ACCENT, 0);
        }
    }

    // 5. Vertical position.
    if (shown > VISIBLE_ROWS) {
        const int track = VISIBLE_ROWS * ROW_H - 2;
        const int h = std::max(10, track * VISIBLE_ROWS / shown);
        const int y = Y + ROW_Y0 + (track - h) * _top / std::max(1, shown - VISIBLE_ROWS);
        drawBox(layer, X + SCROLL_X, y, X + SCROLL_X + 2, y + h - 1, FAINT, 1);
    }

    // 6. Detail line: the focused value in full, and the list's size.
    const int dy = Y + TABLE_BOTTOM;
    drawHLine(layer, X, X + SCREEN_W - 1, dy, RULE);
    std::string left = std::string(s.name(_list)) + "(" + std::to_string(_row + 1) + ") = ";
    if (_typing) left += entryText(_buf, _len);
    else if (s.has(_list, _row)) {
        left += fmt(s.value(_list, _row), 12);
        if (s.muted(_list, _row)) left += std::string("  \xC2\xB7 ") + tr(S_EXCLUDED_TAG);
    }
    int values = 0;
    for (int r = 0; r < s.rows(_list); ++r) values += s.has(_list, r) ? 1 : 0;
    std::string right = countText(values, S_COUNT_ONE, S_COUNT_MANY);
    const int excludedCount = s.mutedCount(_list);
    if (excludedCount > 0) right += " \xC2\xB7 " + countText(excludedCount, S_EXCLUDED_ONE, S_EXCLUDED_MANY);
    const int rw = textWidth(right.c_str(), small);
    drawText(layer, right.c_str(), small, MUTED, LV_TEXT_ALIGN_RIGHT, X + SCREEN_W - 6 - rw, dy + 2, X + SCREEN_W - 6,
             dy + 16);
    left = fitTail(left, small, SCREEN_W - 24 - rw);
    drawText(layer, left.c_str(), small, _typing ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 6, dy + 2,
             X + SCREEN_W - 14 - rw, dy + 16);
}

void StatisticsApp::startTyping(const char* initial) {
    _typing = true;
    std::snprintf(_buf, sizeof(_buf), "%s", initial);
    _len = static_cast<int>(std::strlen(_buf));
}

// Digits, '.', ×10ⁿ, sign and DEL on the entry buffer. True when the key was used.
bool StatisticsApp::editBuffer(const KeyEvent& ev) {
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
            const int at = e ? static_cast<int>(e - _buf) + 1 : 0;   // after ×10ⁿ the sign is the exponent's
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

void StatisticsApp::commitTyping() {
    if (!_typing) return;
    _typing = false;
    double value = 0.0;
    bool empty = false;
    if (!parseEntry(_buf, value, empty)) return;   // unparsable: the old value stays
    ListStore& s = ListStore::instance();
    if (empty) {
        if (s.has(_list, _row)) s.clearCell(_list, _row);
    } else {
        s.setValue(_list, _row, value);
    }
    dataChanged();
}

void StatisticsApp::cancelTyping() {
    _typing = false;
    _len = 0;
    _buf[0] = '\0';
}

void StatisticsApp::moveFocus(int dRow, int dList) {
    const ListStore& s = ListStore::instance();
    _list = std::max(0, std::min(ListStore::kMaxLists - 1, _list + dList));
    const int last = std::min(s.rows(_list), ListStore::kMaxRows - 1);   // the waiting row
    _row = std::max(0, std::min(last, _row + dRow));
    scrollIntoView();
}

void StatisticsApp::keyData(const KeyEvent& ev) {
    // Only arrows and DEL repeat while held; every other key acts once.
    const bool repeats = ev.code == KeyCode::UP || ev.code == KeyCode::DOWN || ev.code == KeyCode::LEFT ||
                         ev.code == KeyCode::RIGHT || ev.code == KeyCode::DEL;
    if (ev.action != KeyAction::PRESS && !repeats) return;
    ListStore& s = ListStore::instance();
    const bool numeric = s.kind(_list) == ListKind::Numeric;
    const bool entryKey = keyCodeDigitValue(ev.code) >= 0 || ev.code == KeyCode::DOT || ev.code == KeyCode::EXP;
    if (entryKey) {
        if (!numeric) return;
        if (!_typing) {
            if (ev.code == KeyCode::EXP) return;   // ×10ⁿ needs a mantissa first
            startTyping("");
        }
        editBuffer(ev);
        scrollIntoView();
        refreshFooter();
        return;
    }
    const bool hasValue = s.has(_list, _row);
    switch (ev.code) {
        case KeyCode::NEGATE: case KeyCode::SUB:
            if (ev.action != KeyAction::PRESS || !numeric) return;
            if (_typing) editBuffer(ev);
            else if (hasValue) {
                const double v = s.value(_list, _row);
                s.setValue(_list, _row, v == 0.0 ? 0.0 : -v);
                dataChanged();
            } else startTyping("-");
            break;
        case KeyCode::DEL:
            if (_typing) editBuffer(ev);
            else if (hasValue && numeric) {
                char value[40];
                std::snprintf(value, sizeof(value), "%.12g", s.value(_list, _row));
                startTyping(value);
                if (_len > 0) _buf[--_len] = '\0';
            }
            break;
        case KeyCode::AC:
            if (ev.action != KeyAction::PRESS) return;
            if (_typing) {
                if (_len > 0) { _len = 0; _buf[0] = '\0'; }
                else cancelTyping();
            } else if (hasValue) {
                s.clearCell(_list, _row);
                dataChanged();
            }
            break;
        case KeyCode::FORMAT:
            if (ev.action != KeyAction::PRESS || _typing || !hasValue) return;
            s.setMuted(_list, _row, !s.muted(_list, _row));
            dataChanged();
            break;
        case KeyCode::ENTER: case KeyCode::EXE:
            commitTyping();
            moveFocus(1, 0);
            break;
        case KeyCode::UP:
            commitTyping();
            if (_row == 0) { _tabsFocused = true; invalidateAll(); }
            else moveFocus(-1, 0);
            break;
        case KeyCode::DOWN:  commitTyping(); moveFocus(1, 0); break;
        case KeyCode::LEFT:  commitTyping(); moveFocus(0, -1); break;
        case KeyCode::RIGHT: commitTyping(); moveFocus(0, 1); break;
        default: return;
    }
    scrollIntoView();
    refreshFooter();
}

// ════════════════════════════════════════════════════════════════════════════
// Stats tab
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::ensureSummary() {
    const ListStore& s = ListStore::instance();
    if (_sumRevision == s.revision() && _sumValues == _valuesList && _sumFreq == _freqList) return;
    _sumRevision = s.revision();
    _sumValues = _valuesList;
    _sumFreq = _freqList;
    _skipped = _excluded = 0;
    _badRow = -1;
    const int v = _valuesList, f = _freqList;
    const int rows = std::max(s.rows(v), f >= 0 ? s.rows(f) : 0);
    std::vector<st::Weighted> data;
    data.reserve(static_cast<size_t>(rows));
    for (int r = 0; r < rows; ++r) {
        const bool hv = s.has(v, r), hf = f < 0 || s.has(f, r);
        if (!hv && (f < 0 || !s.has(f, r))) continue;               // a blank row of the dataset
        if (s.muted(v, r) || (f >= 0 && s.muted(f, r))) { ++_excluded; continue; }
        if (!hv || !hf) { ++_skipped; continue; }
        const double w = f < 0 ? 1.0 : s.value(f, r);
        if (!(w >= 0) || w != std::floor(w) || w > 1e9) {
            if (_badRow < 0) _badRow = r;
            continue;
        }
        data.push_back({s.value(v, r), w});
    }
    if (_badRow >= 0) { _sumStatus = SumStatus::BAD_FREQUENCY; _sum = st::Summary(); return; }
    _sum = st::summarize(data.data(), data.size(), 10.0);
    _sumStatus = _sum.ok ? SumStatus::OK : SumStatus::EMPTY;
}

int StatisticsApp::buildLines(Line* out, int max) {
    ensureSummary();
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto heading = [&](Str s) { Line l; l.kind = Line::HEADING; l.label = tr(s); add(l); };
    auto value = [&](const char* key, const std::string& label, const char* sym, double v, bool bar = false) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = sym;
        l.bar = bar;
        l.number = v;
        add(l);
    };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };

    if (_sumStatus == SumStatus::BAD_FREQUENCY) {
        note(trf(S_BAD_FREQ, _badRow + 1), Line::WARNING);
        return n;
    }
    if (_sumStatus == SumStatus::EMPTY) {
        note(trf(S_EMPTY, ListStore::instance().name(_valuesList)), Line::NOTE);
        if (_excluded > 0) note(countText(_excluded, S_LEFT_OUT_ONE, S_LEFT_OUT_MANY), Line::NOTE);
        return n;
    }
    const st::Summary& m = _sum;   // n is in the tab's fixed head
    heading(S_GROUP_CENTRE);
    value("mean", tr(S_MEAN), "x", m.mean, true);
    value("median", tr(S_MEDIAN), "", m.median);
    {
        Line l;
        l.key = "mode";
        l.label = tr(S_MODE);
        if (m.modeCount == 0) l.value = tr(S_NO_MODE);
        else {
            for (int i = 0; i < m.modeCount && i < 3; ++i) l.value += (i ? ", " : "") + fmt(m.modes[i], 6);
            if (m.modeCount > 3) l.value += ", \xE2\x80\xA6";
            l.value += "  (\xC3\x97" + fmt(m.modeFrequency, 6) + ")";
        }
        l.number = m.modeCount ? m.modes[0] : NAN;
        add(l);
    }
    value("trimmed", trf(S_TRIMMED, static_cast<int>(m.trimPercent)), "", m.trimmedMean);
    heading(S_GROUP_SPREAD);
    value("s", tr(S_SD), "s", m.s);
    value("sigma", tr(S_SIGMA), "\xCF\x83", m.sigma);
    value("var", tr(S_VAR), "s" SUP2, m.var);
    value("varpop", tr(S_VARPOP), "\xCF\x83" SUP2, m.varPop);
    value("se", tr(S_SE), "SE", m.se);
    value("range", tr(S_RANGE), "", m.range);
    value("iqr", tr(S_IQR), spanish() ? "RIC" : "IQR", m.iqr);
    heading(S_GROUP_POSITION);
    value("min", tr(S_MIN), "", m.min);
    value("q1", tr(S_Q1), "Q\xE2\x82\x81", m.q1);
    value("q3", tr(S_Q3), "Q\xE2\x82\x83", m.q3);
    value("max", tr(S_MAX), "", m.max);
    value("sum", tr(S_SUM), "\xCE\xA3x", m.sum);
    value("sumsq", tr(S_SUMSQ), "\xCE\xA3x" SUP2, m.sumSq);
    heading(S_GROUP_SHAPE);
    value("skew", tr(S_SKEW), "G\xE2\x82\x81", m.skew);
    value("kurt", tr(S_KURT), "G\xE2\x82\x82", m.kurt);
    if (_skipped > 0) note(countText(_skipped, S_SKIPPED_ONE, S_SKIPPED_MANY), Line::NOTE);
    if (_excluded > 0) note(countText(_excluded, S_LEFT_OUT_ONE, S_LEFT_OUT_MANY), Line::NOTE);
    return n;
}

void StatisticsApp::drawStats(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_stats) return;
    lv_area_t a;
    lv_obj_get_coords(_stats, &a);
    const int X = a.x1, Y = a.y1;
    const ListStore& s = ListStore::instance();
    const lv_font_t* label = prose(12);
    const lv_font_t* num = prose(14);
    const int labelLh = lv_font_get_line_height(label), numLh = lv_font_get_line_height(num);

    // Fixed head: which data, and how much of it.
    const std::string chip = s.name(_valuesList);
    const int chipW = textWidth(chip.c_str(), num) + 16;
    drawBox(layer, X + 6, Y + 2, X + 6 + chipW, Y + 19, FOCUS_FILL, 9, 1, ACCENT);
    drawText(layer, chip.c_str(), num, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, X + 6, Y + 2 + (18 - numLh) / 2, X + 6 + chipW,
             Y + 19);
    if (_freqList >= 0) {
        const std::string freq = trf(S_FREQ_TAG, s.name(_freqList));
        drawText(layer, freq.c_str(), label, MUTED, LV_TEXT_ALIGN_LEFT, X + 14 + chipW, Y + 2 + (18 - labelLh) / 2, X + 220,
                 Y + 19);
    }
    if (_sumStatus == SumStatus::OK) {
        const std::string count = "n = " + fmt(_sum.n, 10);
        drawText(layer, count.c_str(), label, TEXT, LV_TEXT_ALIGN_RIGHT, X + 200, Y + 2 + (18 - labelLh) / 2, X + 306, Y + 19);
    }
    drawHLine(layer, X, X + SCREEN_W - 1, Y + STATS_HEAD_H - 1, RULE);

    Line lines[MAX_LINES];
    const int count = buildLines(lines, MAX_LINES);
    _statsTop = std::max(0, std::min(_statsTop, count - LINES_VISIBLE));
    for (int i = 0; i < LINES_VISIBLE; ++i) {
        const int k = _statsTop + i;
        if (k >= count) break;
        const Line& l = lines[k];
        const int y = Y + STATS_HEAD_H + 1 + i * LINE_H;
        const int ly = y + (LINE_H - labelLh) / 2;
        if (l.kind == Line::HEADING) {
            const lv_font_t* f = prose(10);
            const int w = textWidth(l.label.c_str(), f);
            drawText(layer, l.label.c_str(), f, ACCENT, LV_TEXT_ALIGN_LEFT, X + 8, y + 4, X + 12 + w, y + LINE_H);
            drawHLine(layer, X + 14 + w, X + 306, y + 10, GRID);
            continue;
        }
        if (l.kind != Line::VALUE) {
            drawText(layer, l.label.c_str(), label, l.kind == Line::WARNING ? WARN_TEXT : MUTED, LV_TEXT_ALIGN_LEFT,
                     X + 8, ly, X + 306, ly + 2 * labelLh);
            continue;
        }
        const int lw = textWidth(l.label.c_str(), label);
        drawText(layer, l.label.c_str(), label, TEXT, LV_TEXT_ALIGN_LEFT, X + 8, ly, X + 8 + lw, ly + labelLh);
        int sx = X + 8 + lw + 6;
        if (!l.symbol.empty()) {
            const int sw = textWidth(l.symbol.c_str(), label);
            drawText(layer, l.symbol.c_str(), label, MUTED, LV_TEXT_ALIGN_LEFT, sx, ly, sx + sw, ly + labelLh);
            if (l.bar) drawHLine(layer, sx, sx + sw - 1, ly + 2, MUTED);   // x̄
            sx += sw + 6;
        }
        const int valueLeft = std::max(sx, X + 150);
        const std::string v = l.value.empty() ? fitNumber(l.number, 10, num, X + 306 - valueLeft) : l.value;
        const int vy = y + (LINE_H - numLh) / 2;
        drawText(layer, v.c_str(), num, TEXT, LV_TEXT_ALIGN_RIGHT, valueLeft, vy, X + 306, vy + numLh);
    }
    if (count > LINES_VISIBLE) {
        const int track = LINES_VISIBLE * LINE_H - 2;
        const int h = std::max(10, track * LINES_VISIBLE / count);
        const int y = Y + STATS_HEAD_H + 1 + (track - h) * _statsTop / std::max(1, count - LINES_VISIBLE);
        drawBox(layer, X + SCROLL_X, y, X + SCROLL_X + 2, y + h - 1, FAINT, 1);
    }
}

void StatisticsApp::keyStats(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::UP:
            if (_statsTop > 0) --_statsTop;
            else if (ev.action == KeyAction::PRESS) { _tabsFocused = true; invalidateAll(); refreshFooter(); return; }
            break;
        case KeyCode::DOWN: {
            Line lines[MAX_LINES];
            if (_statsTop < buildLines(lines, MAX_LINES) - LINES_VISIBLE) ++_statsTop;
            break;
        }
        case KeyCode::LEFT: case KeyCode::RIGHT: {
            if (ev.action != KeyAction::PRESS) return;
            const int dir = ev.code == KeyCode::RIGHT ? 1 : -1;
            _valuesList = (_valuesList + dir + ListStore::kMaxLists) % ListStore::kMaxLists;
            if (_valuesList == _freqList) _freqList = -1;
            _statsTop = 0;
            ensureSummary();
            break;
        }
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action == KeyAction::PRESS) { _datasetFocus = 0; openOverlay(Overlay::DATASET); }
            return;
        default: return;
    }
    if (_stats) lv_obj_invalidate(_stats);
}

// ════════════════════════════════════════════════════════════════════════════
// Overlays
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::openOverlay(Overlay kind) {
    _overlayKind = kind;
    setHidden(_overlay, false);
    setHidden(_table, true);
    setHidden(_stats, true);
    invalidateAll();
    refreshFooter();
}

void StatisticsApp::closeOverlay() {
    _overlayKind = Overlay::NONE;
    setHidden(_overlay, true);
    showTab(_tab);
}

int StatisticsApp::menuCount() const { return NUM_MENU; }

void StatisticsApp::menuActivate() {
    ListStore& s = ListStore::instance();
    switch (_menuFocus) {
        case 0:
            if (!s.has(_list, _row)) return;
            s.setMuted(_list, _row, !s.muted(_list, _row));
            break;
        case 1: if (!s.insertRow(_list, _row) || _row >= s.rows(_list)) return; break;
        case 2: if (!s.deleteRow(_list, _row)) return; break;
        case 3: if (!s.clearList(_list)) return; _row = 0; break;
        case 4: openOverlay(Overlay::CONFIRM_CLEAR_ALL); return;
        default: return;
    }
    dataChanged();
    closeOverlay();
}

void StatisticsApp::drawOverlay(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_overlay) return;
    lv_area_t a;
    lv_obj_get_coords(_overlay, &a);
    const int X = a.x1, Y = a.y1;
    const ListStore& s = ListStore::instance();
    const lv_font_t* item = prose(14);
    const int itemLh = lv_font_get_line_height(item);
    drawBox(layer, a.x1, a.y1, a.x2, a.y2, 0xFFFFFF, 0);
    switch (_overlayKind) {
        case Overlay::MENU: {
            const std::string head = std::string(tr(S_MENU_TITLE)) + "  \xC2\xB7  " + s.name(_list) + "(" +
                                     std::to_string(_row + 1) + ")";
            drawText(layer, head.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
            for (int i = 0; i < NUM_MENU; ++i) {
                const int y = Y + ITEM_Y0 + i * ITEM_H + (i == 4 ? 8 : 0);
                const bool focus = i == _menuFocus;
                std::string text;
                bool enabled = true;
                switch (i) {
                    case 0: text = tr(s.muted(_list, _row) ? S_MENU_INCLUDE : S_MENU_EXCLUDE); enabled = s.has(_list, _row); break;
                    case 1: text = tr(S_MENU_INSERT); enabled = _row < s.rows(_list); break;
                    case 2: text = trf(S_MENU_DELETE, s.name(_list)); enabled = _row < s.rows(_list); break;
                    case 3: text = trf(S_MENU_CLEAR_LIST, s.name(_list)); enabled = s.rows(_list) > 0; break;
                    default: text = tr(S_MENU_CLEAR_ALL); break;
                }
                if (i == 4) drawHLine(layer, X + 10, X + 310, y - 5, GRID);
                if (focus) drawBox(layer, X + 4, y, X + 315, y + ITEM_H - 2, FOCUS_FILL, 4, 2, ACCENT);
                const int ty = y + (ITEM_H - 1 - itemLh) / 2;
                drawText(layer, text.c_str(), item, !enabled ? FAINT : focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT,
                         X + 12, ty, X + 308, ty + itemLh);
            }
            break;
        }
        case Overlay::CONFIRM_CLEAR_ALL:
            drawText(layer, tr(S_CONFIRM_TITLE), item, TEXT, LV_TEXT_ALIGN_CENTER, X + 10, Y + 46, X + 310, Y + 64);
            drawText(layer, tr(S_CONFIRM_BODY), prose(12), MUTED, LV_TEXT_ALIGN_CENTER, X + 10, Y + 74, X + 310, Y + 90);
            drawText(layer, tr(S_CONFIRM_KEEP), prose(12), MUTED, LV_TEXT_ALIGN_CENTER, X + 10, Y + 92, X + 310, Y + 108);
            break;
        case Overlay::DATASET: {
            drawText(layer, tr(S_DATASET_TITLE), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
            const Str labels[2] = {S_DATASET_VALUES, S_DATASET_FREQ};
            for (int i = 0; i < 2; ++i) {
                const int y = Y + ITEM_Y0 + i * (ITEM_H + 4);
                const bool focus = i == _datasetFocus;
                if (focus) drawBox(layer, X + 4, y, X + 315, y + ITEM_H - 2, FOCUS_FILL, 4, 2, ACCENT);
                const int ty = y + (ITEM_H - 1 - itemLh) / 2;
                drawText(layer, tr(labels[i]), item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, ty, X + 200,
                         ty + itemLh);
                const int l = i == 0 ? _valuesList : _freqList;
                const std::string value =
                    std::string("\xE2\x97\x82  ") + (l < 0 ? tr(S_NONE) : s.name(l)) + "  \xE2\x96\xB8";
                drawText(layer, value.c_str(), item, TEXT, LV_TEXT_ALIGN_RIGHT, X + 150, ty, X + 306, ty + itemLh);
            }
            break;
        }
        case Overlay::NONE: break;
    }
}

void StatisticsApp::keyOverlay(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    ListStore& s = ListStore::instance();
    switch (_overlayKind) {
        case Overlay::MENU:
            if (ev.code == KeyCode::UP) _menuFocus = (_menuFocus + NUM_MENU - 1) % NUM_MENU;
            else if (ev.code == KeyCode::DOWN) _menuFocus = (_menuFocus + 1) % NUM_MENU;
            else if (isExe(ev) && press) { menuActivate(); return; }
            else if (ev.code == KeyCode::TOOLBOX && press) { closeOverlay(); return; }
            else return;
            break;
        case Overlay::CONFIRM_CLEAR_ALL:
            if (!press || !isExe(ev)) return;
            for (int l = 0; l < ListStore::kMaxLists; ++l) s.clearList(l);
            _row = 0;
            dataChanged();
            closeOverlay();
            return;
        case Overlay::DATASET: {
            if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) _datasetFocus = 1 - _datasetFocus;
            else if (ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT) {
                const int dir = ev.code == KeyCode::RIGHT ? 1 : -1;
                const int n = ListStore::kMaxLists;
                if (_datasetFocus == 0) {
                    _valuesList = (_valuesList + dir + n) % n;
                    if (_valuesList == _freqList) _freqList = -1;
                } else {
                    // none, L1 … L20 as positions 0 … 20, skipping the values list
                    int pos = _freqList + 1;
                    do { pos = (pos + dir + n + 1) % (n + 1); } while (pos - 1 == _valuesList);
                    _freqList = pos - 1;
                }
            } else if ((isExe(ev) || ev.code == KeyCode::TOOLBOX) && press) { closeOverlay(); return; }
            else return;
            break;
        }
        case Overlay::NONE: return;
    }
    if (_overlay) lv_obj_invalidate(_overlay);
    refreshFooter();
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::handleKey(const KeyEvent& ev) {
    if (!_screen) return;
    if (ev.action != KeyAction::PRESS && ev.action != KeyAction::REPEAT) return;
    if (_overlayKind != Overlay::NONE) { keyOverlay(ev); return; }
    if (ev.action == KeyAction::PRESS) {
        // SHIFT+1 / SHIFT+2 (soft keys F1, F2) open a tab directly, even
        // mid-entry (the entry is kept, as with EXE); GRAPH cycles the tabs.
        int target = -1;
        if (ev.code == KeyCode::F1) target = 0;
        else if (ev.code == KeyCode::F2) target = 1;
        else if (ev.code == KeyCode::GRAPH && !_typing) target = (static_cast<int>(_tab) + 1) % NUM_TABS;
        if (target >= 0) {
            commitTyping();
            _tabsFocused = false;
            showTab(static_cast<Tab>(target));
            return;
        }
        if (ev.code == KeyCode::TOOLBOX && !_typing) {
            if (_tab == Tab::DATA) {
                const ListStore& s = ListStore::instance();
                // The first item that applies here: exclude needs a value,
                // row edits need a row inside the list.
                _menuFocus = s.has(_list, _row) ? 0 : _row < s.rows(_list) ? 1 : s.rows(_list) > 0 ? 3 : 4;
                openOverlay(Overlay::MENU);
            }
            else { _datasetFocus = 0; openOverlay(Overlay::DATASET); }
            return;
        }
    }
    if (_tabsFocused) { keyTabs(ev); return; }
    if (_tab == Tab::DATA) keyData(ev);
    else keyStats(ev);
}

void StatisticsApp::keyTabs(const KeyEvent& ev) {
    const int t = static_cast<int>(_tab);
    switch (ev.code) {
        case KeyCode::LEFT:  if (t > 0) showTab(static_cast<Tab>(t - 1)); return;
        case KeyCode::RIGHT: if (t < NUM_TABS - 1) showTab(static_cast<Tab>(t + 1)); return;
        case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS && ev.code != KeyCode::DOWN) return;
            _tabsFocused = false;
            invalidateAll();
            refreshFooter();
            return;
        default: return;
    }
}

bool StatisticsApp::navigateBack() {
    if (!_screen) return false;
    switch (_overlayKind) {
        case Overlay::CONFIRM_CLEAR_ALL:
            _overlayKind = Overlay::MENU;
            if (_overlay) lv_obj_invalidate(_overlay);
            refreshFooter();
            return true;
        case Overlay::MENU: case Overlay::DATASET:
            closeOverlay();
            return true;
        case Overlay::NONE: break;
    }
    if (_typing) { cancelTyping(); scrollIntoView(); refreshFooter(); return true; }
    if (_tab != Tab::DATA) { _tabsFocused = false; showTab(Tab::DATA); return true; }
    if (_tabsFocused) { _tabsFocused = false; invalidateAll(); refreshFooter(); return true; }
    return false;
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator assertions (read-only)
// ════════════════════════════════════════════════════════════════════════════

bool StatisticsApp::debugCheck(const std::string& query, std::string& detail) {
    std::istringstream in(query);
    std::string what;
    in >> what;
    const ListStore& s = ListStore::instance();
    char buf[96];
    auto near = [](double v, double w) { return std::fabs(v - w) <= 1e-9 * std::max(1.0, std::fabs(w)); };
    auto expectInt = [&](int actual) { int n = -99; in >> n; detail = std::to_string(actual); return n == actual; };
    if (what == "tab") {
        std::string want; in >> want;
        detail = _tab == Tab::DATA ? "data" : "stats";
        return want == detail;
    }
    if (what == "cell") {   // cell LIST ROW VALUE|empty, both 1-based as on screen
        int l = 0, r = 0; std::string want; in >> l >> r >> want;
        --l; --r;
        if (l < 0 || l >= ListStore::kMaxLists || r < 0 || r >= ListStore::kMaxRows) { detail = "bad cell"; return false; }
        if (!s.has(l, r)) { detail = "empty"; return want == "empty"; }
        std::snprintf(buf, sizeof(buf), "%.12g", s.value(l, r));
        detail = buf;
        char* end = nullptr;
        const double w = std::strtod(want.c_str(), &end);
        return end && *end == '\0' && near(s.value(l, r), w);
    }
    if (what == "rows") { int l = 0; in >> l; return expectInt(s.rows(l - 1)); }
    if (what == "muted") { int l = 0, r = 0; in >> l >> r; return expectInt(s.muted(l - 1, r - 1) ? 1 : 0); }
    if (what == "focus") {
        int l = 0, r = 0; in >> l >> r;
        std::snprintf(buf, sizeof(buf), "%d %d", _list + 1, _row + 1);
        detail = buf;
        return l == _list + 1 && r == _row + 1;
    }
    if (what == "left") return expectInt(_left + 1);
    if (what == "top") return expectInt(_top + 1);
    if (what == "typing") {
        std::string want; in >> want;
        detail = _typing ? (_len ? std::string(_buf) : "empty") : "none";
        return want == detail;
    }
    if (what == "tabs-focused") return expectInt(_tabsFocused ? 1 : 0);
    if (what == "overlay") {
        std::string want; in >> want;
        static const char* const names[] = {"none", "menu", "confirm-clear-all", "dataset"};
        detail = names[static_cast<int>(_overlayKind)];
        return want == detail;
    }
    if (what == "dataset") {   // dataset VALUES FREQ (FREQ 0 = none)
        int v = 0, f = -1; in >> v >> f;
        std::snprintf(buf, sizeof(buf), "%d %d", _valuesList + 1, _freqList + 1);
        detail = buf;
        return v == _valuesList + 1 && f == _freqList + 1;
    }
    if (what == "skipped") { ensureSummary(); return expectInt(_skipped); }
    if (what == "excluded") { ensureSummary(); return expectInt(_excluded); }
    if (what == "summary") {
        ensureSummary();
        std::string want; in >> want;
        detail = _sumStatus == SumStatus::OK ? "ok" : _sumStatus == SumStatus::EMPTY ? "empty" : "bad-frequency";
        return want == detail;
    }
    if (what == "stat") {   // stat NAME VALUE|nan (relative 1e-9)
        std::string name, want; in >> name >> want;
        if (name == "n") {
            ensureSummary();
            std::snprintf(buf, sizeof(buf), "%.12g", _sum.n);
            detail = buf;
            return _sumStatus == SumStatus::OK && near(_sum.n, std::strtod(want.c_str(), nullptr));
        }
        Line lines[MAX_LINES];
        const int count = buildLines(lines, MAX_LINES);
        for (int i = 0; i < count; ++i) {
            if (name != lines[i].key) continue;
            std::snprintf(buf, sizeof(buf), "%.12g", lines[i].number);
            detail = buf;
            if (want == "nan") return std::isnan(lines[i].number);
            char* end = nullptr;
            const double w = std::strtod(want.c_str(), &end);
            return end && *end == '\0' && near(lines[i].number, w);
        }
        detail = "no such line";
        return false;
    }
    if (what == "lang") {
        std::string want; in >> want;
        detail = spanish() ? "es" : "en";
        return want == detail;
    }
    detail = "unknown query";
    return false;
}
