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

// ProbabilityUi.h — look, geometry and text drawing of the Probability app,
// shared by ProbabilityApp.cpp and ProbabilityDraw.cpp.

#pragma once

#include "StatisticsUi.h"
#include "ProbabilityText.h"
#include "../ui/MathRenderer.h"
#include <string>

namespace numos::probui {

inline constexpr uint32_t ACCENT      = 0x00897B;   // MainMenu Probability teal
inline constexpr uint32_t ACCENT_DARK = 0x00695C;
inline constexpr uint32_t FOCUS_FILL  = 0xE0F2F1;
inline constexpr uint32_t REGION      = 0x4DB6AC;   // the part of the graph being asked about
inline constexpr uint32_t REST        = 0xDDE3E6;   // the rest of it
inline constexpr uint32_t CURVE       = 0x455A64;

// Panel: y 26..221 of the screen, everything below in panel coordinates.
inline constexpr int TITLE_W = 112;                     // of the status bar, up to the clock
inline constexpr int PANEL_Y = 26, PANEL_H = 196;
inline constexpr int BODY_Y = 26;                       // under the tabs
inline constexpr int ASK_Y = 26, ASK_H = 30;            // the question
inline constexpr int GRAPH_X = 10, GRAPH_TOP = 62, GRAPH_AXIS = 138, GRAPH_LABELS = 142;
inline constexpr int ANSWER_Y = 155, NOTE_Y = 180, NOTE_Y1 = 173, NOTE_Y2 = 184;
inline constexpr int LIST_Y = 22, LIST_ROW_H = 28, LIST_X[2] = {3, 163}, LIST_W = 154;
inline constexpr int PARAM_Y = 26, PARAM_H = 44, BOX_X = 190, BOX_W = 122, BOX_H = 24;
inline constexpr int FIND_Y = 60, FIND_H = 27, FIND_BOX_H = 22;   // the fields of a missing parameter
inline constexpr int MENU_Y = 26, MENU_H = 21;
inline constexpr int TABLE_HEAD_Y = 27, TABLE_Y = 46, TABLE_ROW_H = 18;
inline constexpr int TABLE_X[4] = {6, 92, 200, 308};
inline constexpr int FORMULA_Y[2] = {44, 126}, FORMULA_H = 60;

int digits();                          // significant digits, from Settings
const lv_font_t* face(int px);         // 10, 12, 14 or 20
const lv_font_t* formulaFace14();

// A number inside a sentence: "1E−9" for exponents.
std::string plain(double v, int digits = 6);

// A number for display: fmt() with exponents drawn as ×10ⁿ.
int numberWidth(const std::string& s, int px);
void drawNumber(lv_layer_t* layer, const std::string& s, int px, uint32_t color, int x, int y);

// Text on one line (or wrapped to the box when `lines` > 1). Every text of the
// app goes through here, so the emulator can check that none overlaps another,
// leaves its box or lacks a glyph.
void put(lv_layer_t* layer, const std::string& s, int px, uint32_t color, lv_text_align_t align,
         int x1, int y, int x2, int lines = 1);

// Centres an expression in the largest faces that fit: 0, 1 or 2 for 18, 14 or
// 12 px, 3 when none does.
int fitCanvas(vpam::MathCanvas& c, vpam::MathNode* root);

#ifdef NATIVE_SIM
void auditReset(int panelTop);         // start recording what is drawn
int auditProblems(std::string& detail);
void auditBox(const char* what, int x1, int y1, int x2, int y2);
#endif

}  // namespace numos::probui
