// SPDX-License-Identifier: GPL-3.0-or-later
#include "config.h"
#include "GiacIntegers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "identificateur.h"
#include "prog.h"
#include "usual.h"
#include "subst.h"
#include "moyal.h"
#include "maple.h"

namespace giac {
extern const unary_function_ptr* const at_sum;
extern const unary_function_ptr* const at_division;
}

namespace numos {
namespace giacinternal {

using giac::gen;
using giac::vecteur;

namespace {

constexpr int MAX_DEPTH = 64;
constexpr int MAX_TERMS = 2000;                      // of a sum that is written out
constexpr double LOG2 = 0.30102999566398119521;

[[noreturn]] void fail(IntegerProblem p) { throw IntegerError{p}; }

// ptr(): the parser marks sum as quoted, and == sees that mark.
bool is(const gen& g, const giac::unary_function_ptr* f) { return g.type == giac::_SYMB && g._SYMBptr->sommet.ptr() == f->ptr(); }

const vecteur* pair(const gen& g) {
    if (g.type != giac::_SYMB) return nullptr;
    const gen& f = g._SYMBptr->feuille;
    return f.type == giac::_VECT && f._VECTptr->size() == 2 ? f._VECTptr : nullptr;
}

// Decimal digits, a little more than exact; 0 for what is not a rational.
double digits(const gen& g) {
    switch (g.type) {
        case giac::_INT_: return g.val ? std::log10(std::fabs(static_cast<double>(g.val))) : 0;
        case giac::_ZINT: return mpz_sizeinbase(*g._ZINTptr, 2) * LOG2;
        case giac::_FRAC: return digits(g._FRACptr->num) + digits(g._FRACptr->den);
        case giac::_CPLX: return digits(*g._CPLXptr) + digits(*(g._CPLXptr + 1));
        default: return 0;
    }
}

double number(const gen& g, giac::context* ctx) {
    const gen d = giac::evalf_double(g, 1, ctx);
    return d.type == giac::_DOUBLE_ ? d._DOUBLE_val : NAN;
}

// A symbol without a value (x, the index of a sum).
bool hasFree(const gen& g, giac::context* ctx, int depth = 0) {
    if (depth > MAX_DEPTH) return true;
    switch (g.type) {
        case giac::_IDNT: {
            const gen v = giac::eval(g, 1, ctx);
            return v.type == giac::_IDNT && number(v, ctx) != number(v, ctx) && !giac::is_inf(v) && !giac::is_undef(v);
        }
        case giac::_SYMB: return hasFree(g._SYMBptr->feuille, ctx, depth + 1);
        case giac::_VECT:
            for (const gen& c : *g._VECTptr) if (hasFree(c, ctx, depth + 1)) return true;
            return false;
        default: return false;
    }
}

double log10Factorial(double n) { return std::lgamma(n + 1) / std::log(10.0); }
double log10Binomial(double n, double k) {           // k <= n / 2
    if (n < 1e6) return log10Factorial(n) - log10Factorial(k) - log10Factorial(n - k);
    return k * std::log10(n) - log10Factorial(k);
}

// from · (from + 1) · … · to, halves first so that the factors are of one size.
gen product(const gen& from, int count) {
    if (count <= 0) return 1;
    if (count <= 8) {
        gen r = from;
        for (int i = 1; i < count; ++i) r = r * (from + i);
        return r;
    }
    return product(from, count / 2) * product(from + count / 2, count - count / 2);
}

void checkCount(const gen& n, const gen& k, giac::context* ctx) {
    if (giac::is_strictly_positive(-n, ctx) || giac::is_strictly_positive(-k, ctx)) fail(IntegerProblem::Negative);
}

// Both are integers here.
gen binomialOf(const gen& n, gen k, giac::context* ctx) {
    checkCount(n, k, ctx);
    if (giac::is_strictly_positive(k - n, ctx)) return 0;
    if (giac::is_strictly_positive(2 * k - n, ctx)) k = n - k;
    if (log10Binomial(number(n, ctx), number(k, ctx)) > MAX_DIGITS || k.type != giac::_INT_) fail(IntegerProblem::TooLarge);
    return giac::iquo(product(n - k + 1, k.val), product(1, k.val));
}

gen permOf(const gen& n, const gen& k, giac::context* ctx) {
    checkCount(n, k, ctx);
    if (giac::is_strictly_positive(k - n, ctx)) return 0;
    const double a = number(n, ctx), b = number(k, ctx);
    if (k.type != giac::_INT_ || (a < 1e6 ? log10Factorial(a) - log10Factorial(a - b) : b * std::log10(a) - LOG2 * b) > MAX_DIGITS) fail(IntegerProblem::TooLarge);
    return product(n - k + 1, k.val);
}

gen factorialOf(const gen& n, giac::context* ctx) {
    if (giac::is_strictly_positive(-n, ctx)) fail(IntegerProblem::Factorial);
    if (n.type != giac::_INT_ || log10Factorial(n.val) > MAX_DIGITS) fail(IntegerProblem::TooLarge);
    return product(1, n.val);
}

gen lcmOf(const gen& a, const gen& b) {
    if (giac::is_zero(a) || giac::is_zero(b)) return 0;
    const gen r = giac::iquo(a, giac::gcd(a, b)) * b;
    return giac::is_positive(r, giac::context0) ? r : -r;
}

struct Preparer {
    giac::context* ctx;

    // The value of an argument without free symbols.
    gen value(const gen& g) { return giac::eval(g, giac::eval_level(ctx), ctx); }

    // Something in it can be a long number.
    bool canBeLong(const gen& g, int depth = 0) {
        if (depth > MAX_DEPTH) return true;
        switch (g.type) {
            case giac::_INT_: return false;
            case giac::_ZINT: return digits(g) > 60;
            case giac::_FRAC: return canBeLong(g._FRACptr->num, depth + 1) || canBeLong(g._FRACptr->den, depth + 1);
            case giac::_IDNT: { const gen v = value(g); return v.type != giac::_IDNT && canBeLong(v, depth + 1); }
            case giac::_VECT:
                for (const gen& c : *g._VECTptr) if (canBeLong(c, depth + 1)) return true;
                return false;
            case giac::_SYMB:
                if (is(g, giac::at_pow) || is(g, giac::at_sum)) return true;
                return canBeLong(g._SYMBptr->feuille, depth + 1);
            default: return false;
        }
    }

    // sqrt(2)^1000000 becomes an integer, pi^1000000 does not.
    static bool hasRadical(const gen& g, int depth = 0) {
        if (depth > MAX_DEPTH) return true;
        if (g.type == giac::_SYMB) return is(g, giac::at_pow) || is(g, giac::at_sqrt) || hasRadical(g._SYMBptr->feuille, depth + 1);
        if (g.type == giac::_VECT) for (const gen& c : *g._VECTptr) if (hasRadical(c, depth + 1)) return true;
        return false;
    }
    static double leafDigits(const gen& g, int depth = 0) {
        if (depth > MAX_DEPTH) return 0;
        if (g.type == giac::_SYMB) return leafDigits(g._SYMBptr->feuille, depth + 1);
        if (g.type != giac::_VECT) return digits(g);
        double d = 0;
        for (const gen& c : *g._VECTptr) d += leafDigits(c, depth + 1);
        return d;
    }

    // Digits of base^exponent, both already values.
    static double powerDigits(const gen& base, const gen& exponent, giac::context* ctx) {
        const double d = base.type == giac::_SYMB ? (hasRadical(base) ? leafDigits(base) : 0) : digits(base);
        if (d == 0) return 0;                         // 0, 1, -1; pi and e stay as they are
        const double e = number(exponent, ctx);
        return e == e ? d * std::fabs(e) : 0;
    }

    gen power(const gen& node, const vecteur& v, int depth) {
        gen base = prepare(v[0], depth + 1), exponent = prepare(v[1], depth + 1);
        const bool small = exponent.type == giac::_INT_ && std::abs(exponent.val) <= 200 && !canBeLong(base);
        if (!small && !hasFree(base, ctx) && !hasFree(exponent, ctx)) {
            // The base only when it matters: it can be an integral.
            const gen e = value(exponent);
            const double x = number(e, ctx);
            if (x == x && std::fabs(x) > 1) {
                const gen b = value(base);
                if (powerDigits(b, e, ctx) > MAX_DIGITS) fail(IntegerProblem::TooLarge);
                base = b;
                exponent = e;
            }
        }
        return giac::symbolic(node._SYMBptr->sommet, gen(giac::makevecteur(base, exponent), giac::_SEQ__VECT));
    }

    // Has an integer function that depends on the index.
    bool dependsOn(const gen& g, const gen& index, int depth = 0) {
        if (depth > MAX_DEPTH) return false;
        if (g == index) return true;
        if (g.type == giac::_SYMB) return dependsOn(g._SYMBptr->feuille, index, depth + 1);
        if (g.type != giac::_VECT) return false;
        for (const gen& c : *g._VECTptr) if (dependsOn(c, index, depth + 1)) return true;
        return false;
    }
    bool integerFunctionOf(const gen& g, const gen& index, int depth = 0) {
        if (depth > MAX_DEPTH) return false;
        if (g.type == giac::_SYMB) {
            if ((is(g, giac::at_binomial) || is(g, giac::at_factorial) || is(g, giac::at_lcm) || is(g, giac::at_irem)) && dependsOn(g, index)) return true;
            return integerFunctionOf(g._SYMBptr->feuille, index, depth + 1);
        }
        if (g.type != giac::_VECT) return false;
        for (const gen& c : *g._VECTptr) if (integerFunctionOf(c, index, depth + 1)) return true;
        return false;
    }

    // The powers of a term at one value of the index: only their size.
    void checkPowers(const gen& term, int depth) {
        if (depth > MAX_DEPTH) return;
        if (const vecteur* v = is(term, giac::at_pow) ? pair(term) : nullptr) {
            if (!hasFree(term, ctx)) {
                const gen e = value((*v)[1]);
                if (std::fabs(number(e, ctx)) > 200 && powerDigits(value((*v)[0]), e, ctx) > MAX_DIGITS) fail(IntegerProblem::TooLarge);
            }
        }
        if (term.type == giac::_SYMB) checkPowers(term._SYMBptr->feuille, depth + 1);
        else if (term.type == giac::_VECT) for (const gen& c : *term._VECTptr) checkPowers(c, depth + 1);
    }

    gen sum(const gen& node, const vecteur& v, int depth) {
        const gen &index = v[1], from = prepare(v[2], depth + 1), to = prepare(v[3], depth + 1);
        const auto at = [&](const gen& i) { return giac::subst(v[0], index, i, true, ctx); };
        const bool closed = !hasFree(from, ctx) && !hasFree(to, ctx);
        const gen a = closed ? value(from) : from, b = closed ? value(to) : to;
        if (closed && a.is_integer() && b.is_integer() && giac::is_positive(b - a, ctx)) {
            const gen last = b - a;
            if (integerFunctionOf(v[0], index)) {
                // Written out: every term has its rules checked. Giac's own sum
                // turns binomial into factorials first.
                if (last.type == giac::_INT_ && last.val < MAX_TERMS) {
                    gen total = 0;
                    for (int i = 0; i <= last.val; ++i) {
                        total = total + value(prepare(at(a + i), depth + 1));
                        if (tooLong(total)) fail(IntegerProblem::TooLarge);
                    }
                    return total;
                }
                prepare(at(a), depth + 1);
                prepare(at(b), depth + 1);
            } else {
                checkPowers(at(a), depth + 1);
                checkPowers(at(b), depth + 1);
            }
        } else if (closed && a.is_integer() && integerFunctionOf(v[0], index)) prepare(at(a), depth + 1);
        ++_inSum;
        const gen body = prepare(v[0], depth + 1);
        --_inSum;
        return giac::symbolic(node._SYMBptr->sommet, gen(giac::makevecteur(body, index, from, to), giac::_SEQ__VECT));
    }

    // One of the functions below with the arguments already prepared.
    gen function(const gen& node, int depth) {
        const gen f = prepare(node._SYMBptr->feuille, depth + 1);
        const gen kept = giac::symbolic(node._SYMBptr->sommet, f);
        const bool remainder = is(node, giac::at_irem);
        if (hasFree(f, ctx)) {
            // WHY: Giac answers irem(x,5) with x.
            if (remainder && f.type == giac::_VECT && f._VECTptr->size() == 2 && !_inSum) fail(IntegerProblem::NotInteger);
            return kept;
        }
        const gen args = value(f);
        if (giac::is_undef(args)) return kept;
        if (is(node, giac::at_factorial)) {
            if (args.is_integer()) return factorialOf(args, ctx);
            const double x = number(args, ctx);
            if (x > 0 && log10Factorial(x) > MAX_DIGITS) fail(IntegerProblem::TooLarge);
            return giac::symbolic(node._SYMBptr->sommet, args);
        }
        if (args.type != giac::_VECT || args._VECTptr->size() != 2) return kept;
        const gen &a = (*args._VECTptr)[0], &b = (*args._VECTptr)[1];
        if (giac::is_undef(a) || giac::is_undef(b)) return kept;
        const bool whole = a.is_integer() && b.is_integer();
        if (is(node, giac::at_binomial)) {
            if (whole) return binomialOf(a, b, ctx);
            checkCount(a, b, ctx);
        } else if (is(node, giac::at_lcm)) {
            if (whole) return lcmOf(a, b);
        } else if (remainder && !whole && !giac::is_zero(b, ctx)) fail(IntegerProblem::NotInteger);
        return giac::symbolic(node._SYMBptr->sommet, args);
    }

    gen prepare(const gen& g, int depth) {
        if (depth > MAX_DEPTH) return g;
        if (g.type == giac::_VECT) {
            vecteur r;
            r.reserve(g._VECTptr->size());
            for (const gen& c : *g._VECTptr) r.push_back(prepare(c, depth + 1));
            return gen(r, g.subtype);
        }
        if (g.type != giac::_SYMB) return g;
        if (is(g, giac::at_binomial) || is(g, giac::at_factorial) || is(g, giac::at_lcm) || is(g, giac::at_irem)) return function(g, depth);
        if (is(g, giac::at_pow)) if (const vecteur* v = pair(g)) return power(g, *v, depth);
        if (is(g, giac::at_sum) && g._SYMBptr->feuille.type == giac::_VECT && g._SYMBptr->feuille._VECTptr->size() == 4) {
            // A copy: the terms are evaluated while it is read.
            const vecteur v = *g._SYMBptr->feuille._VECTptr;
            return sum(g, v, depth);
        }
        if (is(g, giac::at_prod) && g._SYMBptr->feuille.type == giac::_VECT) {
            // Permutations arrive as binomial(n,k)*factorial(k), which would
            // make perm(5,1000000) too large instead of 0.
            vecteur v = *g._SYMBptr->feuille._VECTptr;
            for (size_t i = 0; i + 1 < v.size(); ++i) {
                const vecteur* c = is(v[i], giac::at_binomial) ? pair(v[i]) : nullptr;
                if (!c || !is(v[i + 1], giac::at_factorial) || !(v[i + 1]._SYMBptr->feuille == (*c)[1]) || hasFree(v[i], ctx)) continue;
                const gen args = value(prepare(v[i]._SYMBptr->feuille, depth + 1));
                if (args.type != giac::_VECT || args._VECTptr->size() != 2 || !(*args._VECTptr)[0].is_integer() || !(*args._VECTptr)[1].is_integer()) continue;
                v[i] = permOf((*args._VECTptr)[0], (*args._VECTptr)[1], ctx);
                v.erase(v.begin() + static_cast<long>(i) + 1);
            }
            return giac::symbolic(g._SYMBptr->sommet, prepare(gen(v, g._SYMBptr->feuille.subtype), depth + 1));
        }
        return giac::symbolic(g._SYMBptr->sommet, prepare(g._SYMBptr->feuille, depth + 1));
    }

    int _inSum = 0;                                  // the index has no value yet
};

// ── Floating point with a wide exponent ─────────────────────────────────────

constexpr int BITS = 160;
struct Cannot {};

struct Big {                                         // m · 2^e
    gen m = 0;
    int64_t e = 0;
    bool rough = false;                              // only its size is known
};

gen shifted(const gen& g, int bits) { return bits >= 0 ? g * giac::pow(gen(2), bits) : giac::iquo(g, giac::pow(gen(2), -bits)); }
int bitsOf(const gen& g) { return g.type == giac::_ZINT ? mpz_sizeinbase(*g._ZINTptr, 2) : g.val ? 1 + std::ilogb(std::fabs(static_cast<double>(g.val))) : 0; }

Big trimmed(gen m, int64_t e, bool rough = false) {
    const int over = bitsOf(m) - BITS;
    if (over > 0) { m = shifted(m, -over); e += over; }
    if (std::llabs(e) > 1000000000000LL) throw Cannot();
    return {m, giac::is_zero(m) ? 0 : e, rough};
}
Big times(const Big& a, const Big& b) { return trimmed(a.m * b.m, a.e + b.e, a.rough || b.rough); }
Big over(const Big& a, const Big& b) {
    if (giac::is_zero(b.m)) throw Cannot();
    const int up = 2 * BITS;
    return trimmed(giac::iquo(shifted(a.m, up), b.m), a.e - b.e - up, a.rough || b.rough);
}
Big plus(const Big& a, const Big& b) {
    if (giac::is_zero(a.m)) return b;
    if (giac::is_zero(b.m)) return a;
    const Big &hi = a.e >= b.e ? a : b, &lo = a.e >= b.e ? b : a;
    if (hi.e - lo.e > 3 * BITS) return hi;
    return trimmed(shifted(hi.m, static_cast<int>(hi.e - lo.e)) + lo.m, lo.e, a.rough || b.rough);
}
Big powered(Big a, int64_t n) {
    if (n < 0) { a = over({1, 0}, a); n = -n; }
    Big r{1, 0};
    for (; n; n >>= 1) { if (n & 1) r = times(r, a); if (n > 1) a = times(a, a); }
    return r;
}
Big fromDouble(double x) {
    if (!std::isfinite(x)) throw Cannot();
    int e = 0;
    const double f = std::frexp(x, &e);
    const long long m = static_cast<long long>(std::ldexp(f, 53));
    return {gen(static_cast<longlong>(m)), e - 53, false};
}
double log2Of(const Big& a) {                        // of |a|, not 0
    const int bits = bitsOf(a.m);
    const gen top = shifted(a.m, 53 - bits);
    return std::log2(std::fabs(giac::evalf_double(top, 1, giac::context0)._DOUBLE_val)) + (bits - 53) + static_cast<double>(a.e);
}

Big wide(const gen& g, giac::context* ctx, int depth);

constexpr int MAX_PRODUCT = 5000;                    // factors
Big roughly(double log10) {
    if (!(std::fabs(log10) < 1e11)) throw Cannot();
    const double bits = log10 / LOG2, whole = std::floor(bits);
    Big r = fromDouble(std::exp2(bits - whole));
    r.e += static_cast<int64_t>(whole);
    r.rough = true;
    return r;
}

Big wide(const gen& g, giac::context* ctx, int depth) {
    if (depth > MAX_DEPTH) throw Cannot();
    switch (g.type) {
        case giac::_INT_: case giac::_ZINT: return trimmed(g, 0);
        case giac::_FRAC: return over(wide(g._FRACptr->num, ctx, depth + 1), wide(g._FRACptr->den, ctx, depth + 1));
        case giac::_DOUBLE_: return fromDouble(g._DOUBLE_val);
        case giac::_IDNT: {
            const gen v = giac::eval(g, 1, ctx);
            return v.type == giac::_IDNT ? fromDouble(number(v, ctx)) : wide(v, ctx, depth + 1);
        }
        case giac::_SYMB: break;
        default: throw Cannot();
    }
    const gen& f = g._SYMBptr->feuille;
    if ((is(g, giac::at_plus) || is(g, giac::at_prod)) && f.type == giac::_VECT) {
        const bool sum = is(g, giac::at_plus);
        Big r{sum ? 0 : 1, 0};
        for (const gen& c : *f._VECTptr) r = sum ? plus(r, wide(c, ctx, depth + 1)) : times(r, wide(c, ctx, depth + 1));
        return r;
    }
    if (is(g, giac::at_neg)) { Big r = wide(f, ctx, depth + 1); r.m = -r.m; return r; }
    if (const vecteur* v = is(g, giac::at_division) ? pair(g) : nullptr) return over(wide((*v)[0], ctx, depth + 1), wide((*v)[1], ctx, depth + 1));
    if (is(g, giac::at_inv)) return over({1, 0}, wide(f, ctx, depth + 1));
    const auto exponential = [](double bits) {       // 2^bits; the integer part takes no digits
        if (!(std::fabs(bits) < 1e9)) throw Cannot();
        const double whole = std::floor(bits);
        Big r = fromDouble(std::exp2(bits - whole));
        r.e += static_cast<int64_t>(whole);
        return r;
    };
    if (is(g, giac::at_exp)) {
        const double x = number(f, ctx);
        // Past this a double has not 12 correct digits of the result.
        if (!(std::fabs(x) < 20000)) throw Cannot();
        return exponential(x / 0.69314718055994530942);
    }
    if (const vecteur* v = is(g, giac::at_pow) ? pair(g) : nullptr) {
        const Big base = wide((*v)[0], ctx, depth + 1);
        const double x = number((*v)[1], ctx);
        if (!(std::fabs(x) < 2e9)) throw Cannot();
        if (x == std::floor(x)) return powered(base, static_cast<int64_t>(x));
        if (!giac::is_strictly_positive(base.m, ctx)) throw Cannot();
        const double bits = log2Of(base) * x;
        if (std::fabs(bits) > 30000) throw Cannot();
        return exponential(bits);
    }
    if (is(g, giac::at_factorial)) {
        const gen n = giac::eval(f, 1, ctx);
        if (!n.is_integer() || giac::is_strictly_positive(-n, ctx)) throw Cannot();
        if (n.type != giac::_INT_ || n.val > MAX_PRODUCT) return roughly(log10Factorial(number(n, ctx)));
        Big r{1, 0};
        for (int i = n.val; i > 1; --i) r = times(r, {i, 0});
        return r;
    }
    if (const vecteur* v = is(g, giac::at_binomial) ? pair(g) : nullptr) {
        const gen n = giac::eval((*v)[0], 1, ctx);
        gen k = giac::eval((*v)[1], 1, ctx);
        if (!n.is_integer() || !k.is_integer()) throw Cannot();
        if (giac::is_strictly_positive(2 * k - n, ctx)) k = n - k;
        Big r{1, 0};
        if (giac::is_strictly_positive(-k, ctx)) throw Cannot();
        if (k.type != giac::_INT_ || k.val > MAX_PRODUCT) return roughly(log10Binomial(number(n, ctx), number(k, ctx)));
        for (int i = 1; i <= k.val; ++i) r = over(times(r, trimmed(n - k + i, 0)), {i, 0});
        return r;
    }
    const gen v = giac::evalf_double(g, 1, ctx);
    if (v.type != giac::_DOUBLE_) throw Cannot();
    return fromDouble(v._DOUBLE_val);
}

}  // namespace

const char* problemText(IntegerProblem p) {
    switch (p) {
        case IntegerProblem::None: return "";
        case IntegerProblem::TooLarge: return "integer: too large";
        case IntegerProblem::TooSmall: return "integer: too small";
        case IntegerProblem::LargeNumbers: return "integer: large numbers";
        case IntegerProblem::Negative: return "integer: negative argument";
        case IntegerProblem::NotInteger: return "integer: integers only";
        case IntegerProblem::Factorial: return "integer: factorial of a negative integer";
        case IntegerProblem::DivisionByZero: return "undefined: division by zero";
        case IntegerProblem::LogarithmOfZero: return "undefined: logarithm of zero";
        case IntegerProblem::Tangent: return "undefined: tangent";
        case IntegerProblem::NoValue: return "undefined: no real value";
    }
    return "";
}

// ── Where a real expression has no value ────────────────────────────────────

namespace {

struct UndefinedFinder {
    giac::context* ctx;
    bool wide;                                       // after: every function, and what costs more to look at

    static bool isOperator(const gen& g) {           // with its own variable, or limits of its own
        return is(g, giac::at_limit) || is(g, giac::at_integrate) || is(g, giac::at_int) || is(g, giac::at_sum) || is(g, giac::at_product) || is(g, giac::at_derive);
    }
    // An infinity or i that the user wrote; in the second form, a limit or an integral.
    static bool contains(const gen& g, bool limits, int depth = 0) {
        if (depth > MAX_DEPTH) return true;
        switch (g.type) {
            case giac::_CPLX: return !limits;
            case giac::_IDNT: return !limits && giac::is_inf(g);
            case giac::_VECT:
                for (const gen& c : *g._VECTptr) if (contains(c, limits, depth + 1)) return true;
                return false;
            case giac::_SYMB:
                if (limits && (is(g, giac::at_limit) || is(g, giac::at_integrate) || is(g, giac::at_int))) return true;
                return contains(g._SYMBptr->feuille, limits, depth + 1);
            default: return false;
        }
    }

    gen value(const gen& g) { return giac::eval(g, giac::eval_level(ctx), ctx); }
    bool isZero(const gen& g) {
        if (g.type == giac::_DOUBLE_) return g._DOUBLE_val == 0;
        if (g.type == giac::_INT_) return g.val == 0;
        if (g.type == giac::_ZINT) return false;
        if (contains(g, true)) return wide && giac::is_zero(value(g), ctx);
        const double v = number(g, ctx);
        if (v == v ? std::fabs(v) > 1e-6 : !wide) return false;
        const gen e = value(g);
        return e.type == giac::_DOUBLE_ ? e._DOUBLE_val == 0 : giac::is_zero(e, ctx) || giac::is_zero(giac::_simplify(e, ctx), ctx);
    }
    bool isInfinite(const gen& g) { return giac::is_inf(value(g)); }
    static bool hasDouble(const gen& g, int depth = 0) {
        if (depth > MAX_DEPTH) return false;
        if (g.type == giac::_DOUBLE_) return true;
        if (g.type == giac::_SYMB) return hasDouble(g._SYMBptr->feuille, depth + 1);
        if (g.type == giac::_VECT) for (const gen& c : *g._VECTptr) if (hasDouble(c, depth + 1)) return true;
        return false;
    }

    IntegerProblem at(const gen& g, int depth) {
        if (depth > MAX_DEPTH) return IntegerProblem::None;
        if (g.type == giac::_VECT) {
            for (const gen& c : *g._VECTptr) {
                const IntegerProblem p = at(c, depth + 1);
                if (p != IntegerProblem::None) return p;
            }
            return IntegerProblem::None;
        }
        if (g.type != giac::_SYMB || isOperator(g)) return IntegerProblem::None;
        const gen& f = g._SYMBptr->feuille;
        const IntegerProblem inside = at(f, depth + 1);
        if (inside != IntegerProblem::None) return inside;
        const vecteur* v = pair(g);
        if (is(g, giac::at_inv) && isZero(f)) return IntegerProblem::DivisionByZero;
        if (is(g, giac::at_division) && v && isZero((*v)[1])) return IntegerProblem::DivisionByZero;
        if (is(g, giac::at_pow) && v && isZero((*v)[0]) && number((*v)[1], ctx) < 0) return IntegerProblem::DivisionByZero;
        if ((is(g, giac::at_ln) || is(g, giac::at_log10)) && isZero(f)) return IntegerProblem::LogarithmOfZero;
        if (is(g, giac::at_tan) && !hasFree(f, ctx) && !contains(f, true) && isInfinite(g)) return IntegerProblem::Tangent;
        if (!wide || !isInfinite(g)) return IntegerProblem::None;
        return hasDouble(f) ? IntegerProblem::TooLarge : IntegerProblem::NoValue;
    }
};

}  // namespace

IntegerProblem undefinedBefore(const gen& prepared, giac::context* ctx) {
    if (UndefinedFinder::contains(prepared, false)) return IntegerProblem::None;
    return UndefinedFinder{ctx, false}.at(prepared, 0);
}

IntegerProblem undefinedAfter(const gen& prepared, giac::context* ctx) {
    // A limit or an improper integral is infinite, and that is its answer.
    if (UndefinedFinder::contains(prepared, false) || UndefinedFinder::contains(prepared, true)) return IntegerProblem::None;
    const IntegerProblem p = UndefinedFinder{ctx, true}.at(prepared, 0);
    return p == IntegerProblem::None ? IntegerProblem::NoValue : p;
}

bool tooLong(const gen& value) { return digits(value) > 2 * MAX_DIGITS; }

gen prepare(const gen& parsed, giac::context* ctx) { return Preparer{ctx}.prepare(parsed, 0); }

bool decimalOf(const gen& tree, giac::context* ctx, Decimal& out) {
    try {
        const Big v = wide(tree, ctx, 0);
        if (giac::is_zero(v.m)) return false;        // everything cancelled
        const int64_t exponent = static_cast<int64_t>(std::floor(log2Of(v) * LOG2));
        // Twelve digits, as Giac prints them.
        const Big scaled = times(v, powered({10, 0}, 11 - exponent));
        gen m = scaled.e >= 0 ? shifted(scaled.m, static_cast<int>(scaled.e)) : giac::iquo(shifted(scaled.m, static_cast<int>(scaled.e) + 1) + (giac::is_positive(scaled.m, ctx) ? 1 : -1), 2);
        std::string text = m.print(ctx);
        const bool negative = !text.empty() && text[0] == '-';
        if (negative) text.erase(0, 1);
        // 999999999999.7, or a logarithm off by one
        const int64_t power = exponent + static_cast<int64_t>(text.size()) - 12;
        while (text.size() > 1 && text.back() == '0') text.pop_back();
        if (text.size() > 1) text.insert(1, ".");
        out.text = (negative ? "-" : "") + text;
        if (power) out.text += (power > 0 ? "e+" : "e-") + std::to_string(std::llabs(power));
        out.inRange = power < 308 && power > -300;
        return !(v.rough && std::llabs(power) < 400);     // its size, not its digits
    } catch (const Cannot&) { return false; }
}

}  // namespace giacinternal
}  // namespace numos
