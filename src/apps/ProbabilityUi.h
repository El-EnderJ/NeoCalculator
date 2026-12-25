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
#include "ProbabilityEntry.h"
#include "../math/stats/StatsCounting.h"
#include "../math/stats/StatsProbability.h"
#include "../ui/MathRenderer.h"
#include <cstdio>
#include <string>

namespace numos::probui {

inline constexpr uint32_t ACCENT      = 0x00897B;   // MainMenu Probability teal
inline constexpr uint32_t ACCENT_DARK = 0x00695C;
inline constexpr uint32_t FOCUS_FILL  = 0xE0F2F1;
inline constexpr uint32_t TYPING_FILL = 0xB2DFDB;
inline constexpr uint32_t REGION      = 0x80CBC4;   // the part of the graph being asked about
inline constexpr uint32_t REST        = 0xF1F5F5;   // the rest of it
inline constexpr uint32_t REST_EDGE   = 0xB0BEC5;

// Panel: y 26..221 of the screen, everything below in panel coordinates. The
// tabs, the head with its pill, lists, tables and result lines have the places
// and sizes of Statistics.
inline constexpr int PANEL_Y = 26, PANEL_H = 196;
inline constexpr int PILL_X = 6, PILL_Y = 29, PILL_H = 18, PILL_MAX = 126, HEAD_RULE = 50;
inline constexpr int ASK_Y = 25, ASK_H = 26, ASK_X2 = 300;   // the question, at the right of the head
inline constexpr int GRAPH_X = 10, GRAPH_TOP = 58, GRAPH_AXIS = 138, GRAPH_LABELS = 142;
inline constexpr int ROW_X1 = 8, ROW_X2 = 306;               // label … value lines
inline constexpr int ANSWER_Y = 155, NOTE_Y = 180, NOTE_Y1 = 173, NOTE_Y2 = 184;
inline constexpr int TITLE_Y = 30, ITEMS_Y = 46, ITEM_PITCH = 21, ITEM_H = 20;
// The list has no tabs: two columns, each distribution with its shape.
inline constexpr int FIRST_CONTINUOUS = 5, SECOND_PAGE = 11, LIST_ROWS = 6;   // rows of a page
inline constexpr int LIST_NOTE_Y = 146;                      // what the chosen one is for, on the second page
inline constexpr int LIST_Y = 22, LIST_ROW_H = 28, LIST_X[2] = {3, 163}, LIST_W = 154;
inline constexpr int PARAM_PITCH = 37;                       // a field and the line for its error
inline constexpr int FIND_ASK_Y = 41, FIND_ASK_X1 = 14, FIND_ASK_X2 = 305, FIND_Y = 70, FIND_ANSWER_Y = 141;
inline constexpr int TABLE_Y = 44, TABLE_BOTTOM = 177;       // rows of statsui::ROW_H; the detail line below
inline constexpr int TABLE_X[4] = {0, 82, 197, 311};
// Events: the fields and the diagram, the tree, the bars of Bayes.
inline constexpr int EV_FIELD_Y = 54, EV_FIELD_X2 = 158, EV_NOTE_Y = 119;
inline constexpr int VENN_X1 = 166, VENN_X2 = 306, VENN_Y1 = 55, VENN_Y2 = 149, VENN_R = 34, VENN_CX[2] = {217, 255};
inline constexpr int TREE_TOP = 46, TREE_BOTTOM = 136, TREE_PRIOR = 48, TREE_GIVEN = 146, TREE_BOX = 44;
inline constexpr int BAYES_Y = 70, BAYES_PITCH = 22, BAYES_X = 36, BAYES_W = 205;
inline constexpr int SUM_Y = 135;
inline constexpr int COUNT_FIELD_Y = 27, COUNT_RULE = 71, COUNT_Y = 74, COUNT_PITCH = 15;
// Multinomial: no tabs; the outcomes as a table with two columns to fill.
inline constexpr int MULTI_TITLE = 3, MULTI_HEAD = 26, MULTI_Y = 43, MULTI_PITCH = 18, MULTI_X[5] = {4, 34, 136, 226, 312};
inline constexpr int ALL_Y = 44, ALL_PITCH = 17, ALL_X[2] = {10, 168}, ALL_X2[2] = {150, 306};
inline constexpr int FORMULA_Y[2] = {65, 137}, FORMULA_H = 58;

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

// "P(A_1|~B)" in the letters of a formula: ~ puts a line over the next letter,
// _ makes a subscript. For the names of events, which need no layout.
int mathWidth(const char* s, int px);  // 12, 14 or 18
void drawMath(lv_layer_t* layer, const char* s, int px, uint32_t color, int x, int y);

template <class... A>
std::string format(const char* pattern, A... a) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), pattern, a...);
    return buf;
}
void drawRing(lv_layer_t* layer, int cx, int cy, int r, uint32_t color);
std::string fitted(double v, int px, int width, int most = 6);          // fewer digits until it fits
std::string countText(const stats::Count& c, int px, int width);        // all its digits, or mantissa and exponent
std::string entryError(prob::EntryError e);
std::string modelText(const stats::ProbModel& m, int digits);           // N(170, 25)
std::string shown(const prob::Entry& e);   // as the user sees it
std::string percent(double p);             // "24.6 %"; more digits when tiny or nearly 100

// Puts an expression between x1 and x2 (centred, or at the right) in the largest
// faces that fit: 0, 1 or 2 for 18, 14 or 12 px, 3 when none does.
int fitCanvas(vpam::MathCanvas& c, vpam::MathNode* root, int x1 = 14, int x2 = 305, bool right = false);

#ifdef NATIVE_SIM
void auditReset(int panelTop);         // start recording what is drawn
int auditProblems(std::string& detail);
void auditBox(const char* what, int x1, int y1, int x2, int y2);
#endif

}  // namespace numos::probui
