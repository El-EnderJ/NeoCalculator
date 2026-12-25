// SPDX-License-Identifier: GPL-3.0-or-later
// SequencesUi.h — look, names and text drawing of the Sequences app.
//
// Text may carry marks: LOW … END is a subscript, HIGH … END an exponent. The
// fonts have no subscript letters, so both are drawn with a smaller face.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ProbabilityUi.h"
#include "SequencesText.h"
#include "StatisticsUi.h"
#include "../math/seq/SeqNumber.h"

namespace numos::seqapp {

namespace sui = numos::statsui;
using probui::format;

inline constexpr uint32_t ACCENT = 0x1B5E20, ACCENT_DARK = 0x14481A, FOCUS_FILL = 0xE8F5E9, TYPING_FILL = 0xC8E6C9;
inline constexpr uint32_t INK[3] = {0x1565C0, 0xD84315, 0x6A1B9A};           // u, v, w
inline constexpr uint32_t PALE[3] = {0xE3F2FD, 0xFBE9E7, 0xF3E5F5};
inline constexpr int PANEL_Y = 26, PANEL_H = 196, BODY = 25;

inline constexpr char LOW = '\x01', HIGH = '\x02', END = '\x03';

std::string letter(int seq);                      // 𝑢
std::string named(int seq, int shift);            // 𝑢ₙ₊₁
std::string at(int seq, int32_t n);               // 𝑢₁₀
std::string sumName(int seq);                     // 𝑆 and a low u
int richWidth(const std::string& s, int px);
void rich(lv_layer_t* layer, const std::string& s, int px, uint32_t color, lv_text_align_t align, int x1, int y, int x2);

std::string decimal(double v, int digits);
std::string fitted(double v, int most, int px, int width);   // decimal(), or a×10ⁿ when that is what fits        // "3.5×10⁻⁷" with marks
std::string exactText(const seq::Rational& r);    // "−7/3"
// The value in at most `width` px: exact when asked and it fits, otherwise a
// decimal, after ≈ in exact mode.
std::string numberText(const seq::Value& v, int px, int width, bool exact);

int missing(const std::string& s, int px);        // characters without a glyph
bool digitKey(const KeyEvent& ev, int& digit);

}  // namespace numos::seqapp
