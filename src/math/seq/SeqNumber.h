// SPDX-License-Identifier: GPL-3.0-or-later
// SeqNumber.h — the numbers of the Sequences engine (SEQUENCES-REVAMP-01).
//
// Rational  exact fraction: two 64-bit integers, libtommath beyond them.
// Value     a term: exact, a rational multiple of π (only inside a
//           calculation), a decimal approximation, or undefined with a reason.
//
// Exactness is never lost silently: an operation that cannot stay exact
// answers a decimal value that says why. Numerator and denominator are limited
// to MAX_BITS bits each. No LVGL, no Giac: checked on the PC.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace numos::seq {

constexpr int MAX_BITS = 1000;        // about 301 digits, just inside a double

struct BigPair;                       // two mp_int
extern uint32_t bigOperations;        // so that the engine can charge for them

class Rational {
public:
    Rational() noexcept;
    Rational(int64_t n) noexcept;
    Rational(int64_t n, int64_t d);   // d ≠ 0
    Rational(const Rational& o);
    Rational(Rational&& o) noexcept;
    Rational& operator=(const Rational& o);
    Rational& operator=(Rational&& o) noexcept;
    ~Rational();

    bool isInteger() const;
    bool isZero() const { return !_big && _n == 0; }
    int sign() const;
    bool small() const { return !_big; }
    bool fits(int64_t& out) const;    // an integer inside 64 bits
    int64_t num64() const { return _n; }
    int64_t den64() const { return _d; }
    int bits() const;                 // of the larger of both parts
    bool even() const;                // only for integers
    double toDouble() const;          // correctly rounded

    // False when the result does not fit in MAX_BITS (or in memory).
    static bool add(const Rational& a, const Rational& b, Rational& out);
    static bool sub(const Rational& a, const Rational& b, Rational& out);
    static bool mul(const Rational& a, const Rational& b, Rational& out);
    static bool div(const Rational& a, const Rational& b, Rational& out);   // b ≠ 0
    static bool pow(const Rational& a, int64_t e, Rational& out);           // not 0^negative
    static bool root(const Rational& a, int n, Rational& out);              // false when it is not rational
    static bool gcd(const Rational& a, const Rational& b, Rational& out);   // integers
    static int compare(const Rational& a, const Rational& b);
    static bool divFloor(const Rational& a, const Rational& b, Rational& out);
    bool floor(Rational& out) const;
    void negate();

    std::string numText() const;
    std::string denText() const;
    std::string text() const;         // "-7/3", "12"
    // Accepts "12", "-7/3", "0.25".
    static bool parse(const std::string& text, Rational& out);

    // Compact storage of the terms.
    size_t packedSize() const;
    void pack(uint8_t* out) const;
    static Rational unpack(const uint8_t* in);

private:
    friend struct BigPair;
    static bool fromBig(std::unique_ptr<BigPair> b, bool reduce, Rational& out);
    int64_t _n = 0, _d = 1;
    std::unique_ptr<BigPair> _big;
};

enum class Kind : uint8_t { Undefined, Approx, Exact, ExactPi };

enum class Why : uint8_t {
    None,
    // Decimal, because…
    Irrational,        // √2, sin 1, or something computed from them
    SizeLimit,         // the exact fraction passed MAX_BITS or the memory for exact terms
    // Undefined, because…
    DivZero,
    NotReal,           // √ of a negative number, ln of a negative number
    Domain,            // ln 0, tan 90°, asin 2
    NotInteger,        // gcd(1.5, 2)
    IndexNotInteger,   // u(n/2) with an odd n
    BeforeFirst,       // u(−1)
    Depends,           // uses an undefined term: `seq`, `index`
    NoCase,            // no condition holds
    Circular,
    TooFar,            // past the last index the engine computes
    TooMuchWork,
    TooLarge,          // past ±1.8·10^308
    Parity,            // too many digits lost to know whether it is even
    Engine,            // Calculation could not evaluate it
    AskEngine,         // internal: leave the whole term to Calculation
    COUNT
};

struct Value {
    Kind kind = Kind::Exact;
    Why why = Why::None;
    int8_t seq = -1;          // Why::Depends
    int32_t index = 0;
    double d = 0;             // Approx
    Rational r;               // Exact, ExactPi

    static Value exact(Rational v) { Value x; x.r = std::move(v); return x; }
    static Value approx(double v, Why why = Why::Irrational);
    static Value undefined(Why why) { Value x; x.kind = Kind::Undefined; x.why = why; return x; }
    static Value depends(int seq, int32_t index) { Value x = undefined(Why::Depends); x.seq = static_cast<int8_t>(seq); x.index = index; return x; }
    static Value piTimes(Rational v);

    bool defined() const { return kind != Kind::Undefined; }
    bool isExact() const { return kind == Kind::Exact; }
    double number() const;    // NaN when undefined
    void settle();            // the value of a finished term: kπ becomes a decimal
};

enum class Fn : uint8_t {
    Abs, Sqrt, Exp, Factorial, Sin, Cos, Tan, Asin, Acos, Atan, Ln, Log10,
    Sinh, Cosh, Tanh, Asinh, Acosh, Atanh, Floor, Ceil, Round,
    // two arguments
    Root, LogBase, Gcd, Lcm, Remainder, Binomial, Perm
};
constexpr bool twoArguments(Fn f) { return f >= Fn::Root; }

Value neg(Value a);
Value add(const Value& a, const Value& b);
Value sub(const Value& a, const Value& b);
Value mul(const Value& a, const Value& b);
Value div(const Value& a, const Value& b);
Value power(const Value& a, const Value& b);
Value call(Fn f, const Value& a, bool degrees);
Value call(Fn f, const Value& a, const Value& b);
int compare(const Value& a, const Value& b);          // both defined
// 1 yes, 0 no, −1 it cannot be known.
int isEven(const Value& v);
int isOdd(const Value& v);

}  // namespace numos::seq
