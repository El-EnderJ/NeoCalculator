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

// StatisticsUi.h — look, geometry and draw helpers shared by the Statistics
// app's translation units (StatisticsApp.cpp, StatisticsTestsTab.cpp).

#pragma once

#include <lvgl.h>
#include <cstdint>
#include <string>
#include "../input/KeyCodes.h"

namespace numos::statsui {

inline constexpr uint32_t ACCENT      = 0xE65100;   // MainMenu Statistics deep orange
inline constexpr uint32_t ACCENT_DARK = 0xB33F00;
inline constexpr uint32_t FOCUS_FILL  = 0xFFF3E0;
inline constexpr uint32_t TYPING_FILL = 0xFFE0B2;
inline constexpr uint32_t TEXT        = 0x333333;
inline constexpr uint32_t MUTED       = 0x757575;
inline constexpr uint32_t FAINT       = 0xBDBDBD;
inline constexpr uint32_t RULE        = 0xD6D6D6;   // header rule and column lines
inline constexpr uint32_t GRID        = 0xEDEDED;   // row lines
inline constexpr uint32_t ZEBRA       = 0xF6F6F6;
inline constexpr uint32_t WARN_TEXT   = 0xA15C00;

inline constexpr int SCREEN_W = 320;
inline constexpr int TAB_Y = 26, TAB_H = 22, TAB_W = 80;
inline constexpr int CONTENT_Y = 52, CONTENT_H = 168;
inline constexpr int FOOTER_Y = 224;

// Data table (panel coordinates). Every line sits on a whole pixel and every
// cell's text is laid out inside its own box with padding, so nothing in one
// cell can spill into the next.
inline constexpr int IDX_W = 30;                         // row numbers: x 0..29
inline constexpr int COL_X0 = 31, COL_W = 70;            // lists: lines at 31, 101, 171, 241, 311
inline constexpr int HEAD_H = 18;                        // header: y 0..17, rule at 17
inline constexpr int ROW_Y0 = 18, ROW_H = 19;            // rows: 18..150
inline constexpr int TABLE_BOTTOM = ROW_Y0 + 7 * ROW_H;  // 151: the detail line starts here
inline constexpr int SCROLL_X = 314;

// Stats tab
inline constexpr int STATS_HEAD_H = 22;
inline constexpr int LINE_H = 17;
inline constexpr int LINES_VISIBLE = (CONTENT_H - STATS_HEAD_H - 2) / LINE_H;
inline constexpr int MAX_LINES = 56;

// Overlays
inline constexpr int ITEM_H = 20, ITEM_Y0 = 20;

// Graph tab (panel coordinates): head 0..20, plot 28..134 (x axis at 134),
// x labels 137..149, the info line 151..167.
inline constexpr int G_HEAD_H = 21;
inline constexpr int G_TOP = 30, G_AXIS = 134, G_LABEL_Y = 137, G_INFO_Y = 151;
inline constexpr int G_LEFT_Y = 36;     // with y-axis labels
inline constexpr int G_LEFT = 14;       // without
inline constexpr int G_LEFT_GROUPS = 54;
inline constexpr int G_RIGHT = 306;
inline constexpr int DOT_R = 3, DOT_PITCH = 7;
inline constexpr uint32_t BAR_FILL  = 0xFFE0B2;
inline constexpr uint32_t BAR_PICK  = 0xFFB74D;
inline constexpr uint32_t BOX_FILL  = 0xFFF3E0;
inline constexpr uint32_t DOT_FILL  = 0xFB8C00;
inline constexpr uint32_t AXIS_INK  = 0x8A8A8A;

#define MINUS "\xE2\x88\x92"
#define SUP2  "\xC2\xB2"

bool spanish();   // the system language is Spanish

// LVGL's Montserrat lacks "−", Greek and the subscripts; the Spanish subset
// adds á…ñ, and only what both lack falls back to STIX Two Math (as Regression).
const lv_font_t* prose(int px);
void setHidden(lv_obj_t* obj, bool hidden);
void drawText(lv_layer_t* layer, const char* value, const lv_font_t* font, uint32_t color,
              lv_text_align_t align, int x1, int y1, int x2, int y2);
int textWidth(const char* value, const lv_font_t* font);
void drawBox(lv_layer_t* layer, int x1, int y1, int x2, int y2, uint32_t fill, int radius,
             int border = 0, uint32_t borderColor = 0);
// 1-pixel rules as filled rectangles: exact pixels, no anti-aliased line ends.
void drawHLine(lv_layer_t* layer, int x1, int x2, int y, uint32_t color);
void drawVLine(lv_layer_t* layer, int x, int y1, int y2, uint32_t color);
void drawLine(lv_layer_t* layer, int x1, int y1, int x2, int y2, uint32_t color, int width);
void drawTriangle(lv_layer_t* layer, int ax, int ay, int bx, int by, int cx, int cy, uint32_t color);
lv_obj_t* drawnObject(lv_obj_t* parent, int x, int y, int w, int h, lv_event_cb_t cb, void* app);
std::string withMinus(const char* s);
// Integers below 10^10 in full, everything else to `digits` significant
// digits; never "-0"; exponents as e−7 (the Regression display rule).
std::string fmt(double v, int digits);
// The longest form of `v` (from `digits` down to 3 significant digits) that fits.
std::string fitNumber(double v, int digits, const lv_font_t* font, int maxW);
// Drops leading characters (UTF-8 aware) behind an ellipsis until it fits.
std::string fitTail(std::string s, const lv_font_t* font, int maxW);
std::string entryText(const char* buf, int len);
bool isExe(const KeyEvent& ev);
// The entry as a number: a trailing "e" or "e−" counts as ×10⁰.
bool parseEntry(const char* buf, double& value, bool& empty);
// Keeps the start of `s`, ending in "…" when it does not fit (labels).
std::string fitHead(std::string s, const lv_font_t* font, int maxW);

}  // namespace numos::statsui
