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

// StatisticsUi.cpp — see StatisticsUi.h.

#include "StatisticsUi.h"
#include "../ui/TutorFonts.h"
#include "../fonts/StixMathFont.h"
#include "../i18n/Locale.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace numos::statsui {

bool spanish() { return numos::i18n::isSpanish(numos::i18n::productLocale); }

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
             int border, uint32_t borderColor) {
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

void drawLine(lv_layer_t* layer, int x1, int y1, int x2, int y2, uint32_t color, int width) {
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.width = width;
    d.round_start = 1;
    d.round_end = 1;
    d.p1 = {static_cast<lv_value_precise_t>(x1), static_cast<lv_value_precise_t>(y1)};
    d.p2 = {static_cast<lv_value_precise_t>(x2), static_cast<lv_value_precise_t>(y2)};
    lv_draw_line(layer, &d);
}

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

// Keeps the start of `s`, ending in "…" when it does not fit (labels).
std::string fitHead(std::string s, const lv_font_t* font, int maxW) {
    if (textWidth(s.c_str(), font) <= maxW) return s;
    while (!s.empty()) {
        size_t n = s.size() - 1;
        while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
        s.erase(n);
        if (textWidth((s + "\xE2\x80\xA6").c_str(), font) <= maxW) break;
    }
    return s + "\xE2\x80\xA6";
}

}  // namespace numos::statsui
