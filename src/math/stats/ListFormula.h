// SPDX-License-Identifier: GPL-3.0-or-later
// ListFormula: fill a list from a formula over other lists, row by row
// (STATISTICS-REVAMP-01, phase 1A-2), e.g. ln(L1), √L2, L1×1.8+32, (L1−L2)².
//
// The editor produces tokens, not text: a function key gives a function token
// and letters give a list name, so a list called "LOG" can never be read as
// log. Pure C++ (no LVGL, no Arduino) so it is checked on the PC.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace numos::stats {

enum class FormulaKind : uint8_t {
    Number,   // value
    List,     // list index
    Add, Sub, Mul, Div, Pow,
    Neg,      // the (−) key; Sub in a unary position also reads as Neg
    LParen, RParen,
    Func,     // func
};

enum class FormulaFunc : uint8_t { Sqrt, Ln, Log, Exp, Abs, Sin, Cos, Tan };

struct FormulaToken {
    FormulaKind kind = FormulaKind::Number;
    double value = 0.0;
    int list = -1;
    FormulaFunc func = FormulaFunc::Sqrt;
};

enum class FormulaError : uint8_t {
    None,
    Empty,         // nothing typed
    Syntax,        // an operator or a value is missing
    Parentheses,   // they do not pair up
    NoList,        // the formula uses no list, so the length is unknown
    TooLong,
};

// Infix tokens to postfix. A value directly followed by a list, a function or
// "(" multiplies (2L1 = 2×L1); a function takes the factor after it (√L1, ln(L1+1)).
FormulaError compileFormula(const FormulaToken* tokens, size_t count, std::vector<FormulaToken>& rpn);

// Lists the compiled formula reads (ascending, no repeats).
std::vector<int> formulaLists(const std::vector<FormulaToken>& rpn);

// One row. `listValue(list, row)` returns NaN for a blank (or excluded) cell,
// which makes the result blank. Non-finite results (√−1, ln 0, 1/0) are NaN.
using FormulaLookup = double (*)(void* ctx, int list, int row);
double evaluateFormula(const std::vector<FormulaToken>& rpn, int row, FormulaLookup lookup, void* ctx,
                       bool degrees);

}  // namespace numos::stats
