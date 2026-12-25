// SPDX-License-Identifier: GPL-3.0-or-later
// GiacIntegers.h — integer functions and large numbers of Calculation.
//
// Giac's binomial, factorial and integer power compute first and see the size
// afterwards, take a negative argument as a number near 2^32, and lose an error
// that is inside another function. Calculation prepares its tree here, before
// Giac evaluates it: these functions are computed with their rules checked, the
// size of a power is estimated, and a problem leaves as an exception that no
// function of Giac sees. Only for src/math/giac/.
#pragma once

#include <string>

#include "gen.h"

namespace numos {
namespace giacinternal {

enum class IntegerProblem : unsigned char {
    None,
    TooLarge,        // the result
    TooSmall,        // the result, and it is not 0
    LargeNumbers,    // on the way to a result that is not known
    Negative, NotInteger, Factorial,
    // No real value (undefinedBefore, undefinedAfter)
    DivisionByZero, LogarithmOfZero, Tangent, NoValue
};
inline bool isUndefined(IntegerProblem p) { return p >= IntegerProblem::DivisionByZero; }
const char* problemText(IntegerProblem p);           // the diagnostic; "" for None

struct IntegerError { IntegerProblem problem; };     // not a std::exception: nothing may turn it into a value

// Digits of an exact number (numerator and denominator together). Measured on
// the calculator: see docs/CALC_INTEGERS_01.md.
constexpr double MAX_DIGITS = 2000;

// The tree to evaluate. Throws IntegerError.
giac::gen prepare(const giac::gen& parsed, giac::context* ctx);

// Giac answers 1/0, tan(pi/2) and ln(0) with an infinity, and goes on with it:
// 1/(1/0) is 0 there. For a calculation with real numbers they have no value.
// These two give the reason, or None. Both leave alone what is inside a limit,
// an integral or a sum, and an expression where the user wrote an infinity or i.
//   undefinedBefore: the prepared tree, before it is evaluated. Cheap.
//   undefinedAfter:  the same tree, when its value came out infinite.
IntegerProblem undefinedBefore(const giac::gen& prepared, giac::context* ctx);
IntegerProblem undefinedAfter(const giac::gen& prepared, giac::context* ctx);

// True when the exact number has more than MAX_DIGITS digits.
bool tooLong(const giac::gen& value);

// The value in floating point with a wide exponent, for what is too long to be
// exact or too large for a double: "2.71828046932", "1.14813069527e+602".
// False when it cannot be found this way.
struct Decimal { std::string text; bool inRange = false; };   // inRange: a double can hold it
bool decimalOf(const giac::gen& tree, giac::context* ctx, Decimal& out);

}  // namespace giacinternal
}  // namespace numos
