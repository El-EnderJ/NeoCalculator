// SPDX-License-Identifier: GPL-3.0-or-later
#include "SeqNumber.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <numeric>
#include <vector>

extern "C" {
#include <tommath.h>
}

namespace numos::seq {
namespace {

constexpr double PI_VALUE = 3.14159265358979323846;

struct Big {
    mp_int v;
    bool ok;
    Big() : ok(mp_init(&v) == MP_OKAY) { if (!ok) throw std::bad_alloc(); }
    explicit Big(int64_t x) : Big() { mp_set_i64(&v, x); }
    Big(const Big& o) : Big() { if (mp_copy(&o.v, &v) != MP_OKAY) { mp_clear(&v); throw std::bad_alloc(); } }
    Big& operator=(const Big&) = delete;
    ~Big() { mp_clear(&v); }
};

inline void must(mp_err e) { if (e != MP_OKAY) throw std::bad_alloc(); }

inline bool fits64(const mp_int* a) { return mp_count_bits(a) <= 62; }

uint64_t magnitude(int64_t v) { return v < 0 ? 0 - static_cast<uint64_t>(v) : static_cast<uint64_t>(v); }

// gcd that first brings a long operand down to the size of a short one: the
// usual case (a long numerator against a small denominator) costs one division.
void bigGcd(const mp_int* a, const mp_int* b, mp_int* out) {
    const mp_int* lo = mp_cmp_mag(a, b) == MP_LT ? a : b;
    const mp_int* hi = lo == a ? b : a;
    if (mp_iszero(lo)) { must(mp_abs(hi, out)); return; }
    if (mp_count_bits(hi) > mp_count_bits(lo) + 32) {
        Big rest;
        must(mp_mod(hi, lo, &rest.v));
        if (mp_iszero(&rest.v)) { must(mp_abs(lo, out)); return; }
        if (fits64(lo)) {
            mp_set_u64(out, std::gcd(mp_get_mag_u64(lo), mp_get_mag_u64(&rest.v)));
            return;
        }
        must(mp_gcd(lo, &rest.v, out));
        return;
    }
    if (fits64(hi)) { mp_set_u64(out, std::gcd(mp_get_mag_u64(lo), mp_get_mag_u64(hi))); return; }
    must(mp_gcd(a, b, out));
}

std::string bigText(const mp_int* a) {
    size_t size = 0;
    must(mp_radix_size(a, 10, &size));
    std::string out(size, '\0');
    must(mp_to_radix(a, &out[0], size, nullptr, 10));
    out.resize(std::strlen(out.c_str()));
    return out;
}

}  // namespace

uint32_t bigOperations = 0;

struct BigPair {
    Big n, d;
    BigPair() { ++bigOperations; }
    explicit BigPair(const Rational& r);
};

BigPair::BigPair(const Rational& r) {
    if (r._big) { must(mp_copy(&r._big->n.v, &n.v)); must(mp_copy(&r._big->d.v, &d.v)); }
    else { mp_set_i64(&n.v, r._n); mp_set_i64(&d.v, r._d); }
}

Rational::Rational() noexcept = default;
Rational::Rational(int64_t n) noexcept : _n(n) {}
Rational::Rational(int64_t n, int64_t d) {
    const uint64_t g = std::gcd(magnitude(n), magnitude(d));
    const uint64_t a = magnitude(n) / (g ? g : 1), b = magnitude(d) / (g ? g : 1);
    _n = (n < 0) != (d < 0) ? -static_cast<int64_t>(a) : static_cast<int64_t>(a);
    _d = static_cast<int64_t>(b);
}
Rational::Rational(const Rational& o) : _n(o._n), _d(o._d), _big(o._big ? new BigPair(*o._big) : nullptr) {}
Rational::Rational(Rational&& o) noexcept = default;
Rational& Rational::operator=(const Rational& o) {
    if (this != &o) { _n = o._n; _d = o._d; _big.reset(o._big ? new BigPair(*o._big) : nullptr); }
    return *this;
}
Rational& Rational::operator=(Rational&& o) noexcept = default;
Rational::~Rational() = default;

bool Rational::isInteger() const { return _big ? mp_cmp_d(&_big->d.v, 1) == MP_EQ : _d == 1; }
int Rational::sign() const { return _big ? (mp_isneg(&_big->n.v) ? -1 : 1) : (_n > 0) - (_n < 0); }
bool Rational::fits(int64_t& out) const { if (_big || _d != 1) return false; out = _n; return true; }
bool Rational::even() const { return _big ? mp_iseven(&_big->n.v) : _n % 2 == 0; }
void Rational::negate() { if (_big) must(mp_neg(&_big->n.v, &_big->n.v)); else _n = -_n; }

int Rational::bits() const {
    if (_big) return std::max(mp_count_bits(&_big->n.v), mp_count_bits(&_big->d.v));
    const uint64_t m = std::max(magnitude(_n), magnitude(_d));
    int b = 0;
    for (uint64_t x = m; x; x >>= 1) ++b;
    return b;
}

double Rational::toDouble() const {
    if (!_big) {
        constexpr int64_t EXACT = int64_t(1) << 53;
        if (_n <= EXACT && _n >= -EXACT && _d <= EXACT) return static_cast<double>(_n) / static_cast<double>(_d);
    }
    // 64 bits or more of quotient, the last one marked when something is left:
    // then the only rounding is the one to 53 bits.
    const BigPair p(*this);
    const int shift = 65 - mp_count_bits(&p.n.v) + mp_count_bits(&p.d.v);
    Big n, d(p.d), q, rest;
    must(mp_abs(&p.n.v, &n.v));
    if (shift > 0) must(mp_mul_2d(&n.v, shift, &n.v));
    else if (shift < 0) must(mp_mul_2d(&d.v, -shift, &d.v));
    must(mp_div(&n.v, &d.v, &q.v, &rest.v));
    const int extra = mp_count_bits(&q.v) - 64;
    Big low;
    if (extra > 0) must(mp_div_2d(&q.v, extra, &q.v, &low.v));
    uint64_t top = mp_get_mag_u64(&q.v);
    if (!mp_iszero(&rest.v) || !mp_iszero(&low.v)) top |= 1;
    // uint64 → double rounds to nearest even on both targets.
    const double v = std::ldexp(static_cast<double>(top), (extra > 0 ? extra : 0) - shift);
    return sign() < 0 ? -v : v;
}

bool Rational::fromBig(std::unique_ptr<BigPair> b, bool reduce, Rational& out) {
    if (mp_isneg(&b->d.v)) { must(mp_neg(&b->d.v, &b->d.v)); must(mp_neg(&b->n.v, &b->n.v)); }
    if (reduce) {
        Big g;
        bigGcd(&b->n.v, &b->d.v, &g.v);
        if (mp_cmp_d(&g.v, 1) != MP_EQ) {
            must(mp_div(&b->n.v, &g.v, &b->n.v, nullptr));
            must(mp_div(&b->d.v, &g.v, &b->d.v, nullptr));
        }
    }
    if (fits64(&b->n.v) && fits64(&b->d.v)) {
        out._big.reset();
        out._n = mp_get_i64(&b->n.v);
        out._d = mp_get_i64(&b->d.v);
        return true;
    }
    if (mp_count_bits(&b->n.v) > MAX_BITS || mp_count_bits(&b->d.v) > MAX_BITS) return false;
    out._n = 0;
    out._d = 1;
    out._big = std::move(b);
    return true;
}

bool Rational::add(const Rational& a, const Rational& b, Rational& out) {
    if (!a._big && !b._big) {
        // Knuth 4.5.1: the common factors come out before multiplying.
        const int64_t g = std::gcd(a._d, b._d);
        int64_t x, y, t, d;
        if (!__builtin_mul_overflow(a._n, b._d / g, &x) && !__builtin_mul_overflow(b._n, a._d / g, &y) &&
            !__builtin_add_overflow(x, y, &t) && t != INT64_MIN) {
            const int64_t g2 = std::gcd(t, g);
            if (!__builtin_mul_overflow(a._d / g, b._d / g2, &d)) { out._big.reset(); out._n = t / g2; out._d = d; return true; }
        }
    }
    const BigPair p(a), q(b);
    std::unique_ptr<BigPair> r(new BigPair());
    if (mp_cmp_d(&p.d.v, 1) == MP_EQ && mp_cmp_d(&q.d.v, 1) == MP_EQ) {
        must(mp_add(&p.n.v, &q.n.v, &r->n.v));
        mp_set(&r->d.v, 1);
        return fromBig(std::move(r), false, out);
    }
    Big g, x, y, t;
    bigGcd(&p.d.v, &q.d.v, &g.v);
    must(mp_div(&q.d.v, &g.v, &x.v, nullptr));          // d₂/g
    must(mp_div(&p.d.v, &g.v, &y.v, nullptr));          // d₁/g
    must(mp_mul(&p.n.v, &x.v, &t.v));
    must(mp_mul(&q.n.v, &y.v, &r->n.v));
    must(mp_add(&t.v, &r->n.v, &t.v));
    if (mp_iszero(&t.v)) { out = Rational(0); return true; }
    bigGcd(&t.v, &g.v, &g.v);
    must(mp_div(&t.v, &g.v, &r->n.v, nullptr));
    must(mp_div(&q.d.v, &g.v, &x.v, nullptr));
    must(mp_mul(&y.v, &x.v, &r->d.v));
    return fromBig(std::move(r), false, out);
}

bool Rational::sub(const Rational& a, const Rational& b, Rational& out) {
    Rational m(b);
    m.negate();
    return add(a, m, out);
}

bool Rational::mul(const Rational& a, const Rational& b, Rational& out) {
    if (!a._big && !b._big) {
        const int64_t g1 = std::gcd(a._n, b._d), g2 = std::gcd(b._n, a._d);
        int64_t n, d;
        if (!__builtin_mul_overflow(a._n / g1, b._n / g2, &n) && !__builtin_mul_overflow(a._d / g2, b._d / g1, &d) && n != INT64_MIN) {
            out._big.reset();
            out._n = n;
            out._d = n ? d : 1;
            return true;
        }
    }
    if (a.isZero() || b.isZero()) { out = Rational(0); return true; }
    const BigPair p(a), q(b);
    std::unique_ptr<BigPair> r(new BigPair());
    Big g1, g2, x, y;
    bigGcd(&p.n.v, &q.d.v, &g1.v);
    bigGcd(&q.n.v, &p.d.v, &g2.v);
    must(mp_div(&p.n.v, &g1.v, &x.v, nullptr));
    must(mp_div(&q.n.v, &g2.v, &y.v, nullptr));
    must(mp_mul(&x.v, &y.v, &r->n.v));
    must(mp_div(&p.d.v, &g2.v, &x.v, nullptr));
    must(mp_div(&q.d.v, &g1.v, &y.v, nullptr));
    must(mp_mul(&x.v, &y.v, &r->d.v));
    return fromBig(std::move(r), false, out);
}

bool Rational::div(const Rational& a, const Rational& b, Rational& out) {
    Rational inverse;
    if (!b._big) {
        inverse._n = b._n < 0 ? -b._d : b._d;
        inverse._d = b._n < 0 ? -b._n : b._n;
    } else {
        std::unique_ptr<BigPair> p(new BigPair());
        must(mp_copy(&b._big->n.v, &p->d.v));
        must(mp_copy(&b._big->d.v, &p->n.v));
        if (!fromBig(std::move(p), false, inverse)) return false;
    }
    return mul(a, inverse, out);
}

bool Rational::pow(const Rational& a, int64_t e, Rational& out) {
    if (e == 0) { out = Rational(1); return true; }
    if (!a._big && a._d == 1 && (a._n == 0 || a._n == 1)) { out = a; return true; }
    if (!a._big && a._d == 1 && a._n == -1) { out = Rational(e % 2 ? -1 : 1); return true; }
    const uint64_t times = magnitude(e);
    // |a|^e has at least (bits − 1)·e bits.
    if (times > static_cast<uint64_t>(2 * MAX_BITS) || static_cast<uint64_t>(a.bits() - 1) * times > static_cast<uint64_t>(MAX_BITS)) return false;
    std::unique_ptr<BigPair> r(new BigPair());
    const BigPair p(a);
    must(mp_expt_n(&p.n.v, static_cast<int>(times), &r->n.v));
    must(mp_expt_n(&p.d.v, static_cast<int>(times), &r->d.v));
    if (e < 0) mp_exch(&r->n.v, &r->d.v);
    return fromBig(std::move(r), false, out);
}

bool Rational::root(const Rational& a, int n, Rational& out) {
    if (n < 1 || (a.sign() < 0 && n % 2 == 0)) return false;
    if (n == 1 || a.isZero()) { out = a; return true; }
    if (n > MAX_BITS) { if (a.isInteger() && a._n == 1) { out = a; return true; } return false; }
    const BigPair p(a);
    std::unique_ptr<BigPair> r(new BigPair());
    Big check, magnitudeOf;
    for (int part = 0; part < 2; ++part) {
        const mp_int* from = part ? &p.d.v : &p.n.v;
        mp_int* to = part ? &r->d.v : &r->n.v;
        must(mp_abs(from, &magnitudeOf.v));
        if (mp_cmp_d(&magnitudeOf.v, 1) == MP_EQ) mp_set(to, 1);
        else if (n >= mp_count_bits(&magnitudeOf.v)) return false;
        else must(n == 2 ? mp_sqrt(&magnitudeOf.v, to) : mp_root_n(&magnitudeOf.v, n, to));
        must(mp_expt_n(to, n, &check.v));
        if (mp_cmp_mag(&check.v, from) != MP_EQ) return false;
    }
    if (a.sign() < 0) must(mp_neg(&r->n.v, &r->n.v));
    return fromBig(std::move(r), false, out);
}

bool Rational::gcd(const Rational& a, const Rational& b, Rational& out) {
    const BigPair p(a), q(b);
    std::unique_ptr<BigPair> r(new BigPair());
    bigGcd(&p.n.v, &q.n.v, &r->n.v);
    mp_set(&r->d.v, 1);
    return fromBig(std::move(r), false, out);
}

int Rational::compare(const Rational& a, const Rational& b) {
    if (!a._big && !b._big) {
        int64_t x, y;
        if (!__builtin_mul_overflow(a._n, b._d, &x) && !__builtin_mul_overflow(b._n, a._d, &y)) return (x > y) - (x < y);
    }
    if (a.sign() != b.sign()) return a.sign() < b.sign() ? -1 : 1;
    const BigPair p(a), q(b);
    Big x, y;
    must(mp_mul(&p.n.v, &q.d.v, &x.v));
    must(mp_mul(&q.n.v, &p.d.v, &y.v));
    const mp_ord c = mp_cmp(&x.v, &y.v);
    return c == MP_GT ? 1 : c == MP_LT ? -1 : 0;
}

bool Rational::floor(Rational& out) const {
    if (!_big) {
        const int64_t q = _n / _d;
        out = Rational(q - (_n % _d < 0 ? 1 : 0));
        return true;
    }
    std::unique_ptr<BigPair> r(new BigPair());
    Big rest;
    must(mp_div(&_big->n.v, &_big->d.v, &r->n.v, &rest.v));
    if (mp_isneg(&rest.v)) must(mp_sub_d(&r->n.v, 1, &r->n.v));
    mp_set(&r->d.v, 1);
    return fromBig(std::move(r), false, out);
}

bool Rational::divFloor(const Rational& a, const Rational& b, Rational& out) {
    Rational q;
    return div(a, b, q) && q.floor(out);
}

std::string Rational::numText() const { return _big ? bigText(&_big->n.v) : std::to_string(_n); }
std::string Rational::denText() const { return _big ? bigText(&_big->d.v) : std::to_string(_d); }
std::string Rational::text() const { return isInteger() ? numText() : numText() + "/" + denText(); }

bool Rational::parse(const std::string& text, Rational& out) {
    const size_t slash = text.find('/');
    if (slash != std::string::npos) {
        Rational n, d;
        return text.find('/', slash + 1) == std::string::npos && parse(text.substr(0, slash), n) && parse(text.substr(slash + 1), d) && !d.isZero() && div(n, d, out);
    }
    size_t i = !text.empty() && text[0] == '-';
    std::string digits;
    int64_t scale = -1;
    for (; i < text.size(); ++i) {
        if (text[i] == '.' && scale < 0) scale = 0;
        else if (text[i] >= '0' && text[i] <= '9') { digits += text[i]; if (scale >= 0) ++scale; }
        else return false;
    }
    if (digits.empty() || digits.size() > 1200) return false;
    std::unique_ptr<BigPair> r(new BigPair());
    must(mp_read_radix(&r->n.v, digits.c_str(), 10));
    if (text[0] == '-') must(mp_neg(&r->n.v, &r->n.v));
    mp_set(&r->d.v, 1);
    if (scale > 0) { Big ten(10); must(mp_expt_n(&ten.v, static_cast<int>(scale), &r->d.v)); }
    return fromBig(std::move(r), true, out);
}

// One header byte: 0 = the two 64-bit integers; otherwise two lengths and the
// magnitudes, with the sign in the header.
size_t Rational::packedSize() const {
    if (!_big) return 17;
    return 5 + mp_ubin_size(&_big->n.v) + mp_ubin_size(&_big->d.v);
}
void Rational::pack(uint8_t* out) const {
    if (!_big) { out[0] = 0; std::memcpy(out + 1, &_n, 8); std::memcpy(out + 9, &_d, 8); return; }
    const uint16_t a = static_cast<uint16_t>(mp_ubin_size(&_big->n.v)), b = static_cast<uint16_t>(mp_ubin_size(&_big->d.v));
    out[0] = mp_isneg(&_big->n.v) ? 2 : 1;
    std::memcpy(out + 1, &a, 2);
    std::memcpy(out + 3, &b, 2);
    must(mp_to_ubin(&_big->n.v, out + 5, a, nullptr));
    must(mp_to_ubin(&_big->d.v, out + 5 + a, b, nullptr));
}
Rational Rational::unpack(const uint8_t* in) {
    Rational r;
    if (in[0] == 0) { std::memcpy(&r._n, in + 1, 8); std::memcpy(&r._d, in + 9, 8); return r; }
    uint16_t a, b;
    std::memcpy(&a, in + 1, 2);
    std::memcpy(&b, in + 3, 2);
    r._big.reset(new BigPair());
    must(mp_from_ubin(&r._big->n.v, in + 5, a));
    must(mp_from_ubin(&r._big->d.v, in + 5 + a, b));
    if (in[0] == 2) must(mp_neg(&r._big->n.v, &r._big->n.v));
    return r;
}

// ── Values ──────────────────────────────────────────────────────────────────

Value Value::approx(double v, Why why) {
    if (std::isnan(v)) return undefined(Why::Domain);
    if (std::isinf(v)) return undefined(Why::TooLarge);
    Value x;
    x.kind = Kind::Approx;
    x.why = why;
    x.d = v == 0 ? 0.0 : v;       // never −0
    return x;
}

Value Value::piTimes(Rational v) {
    if (v.isZero()) return exact(Rational(0));
    Value x;
    x.kind = Kind::ExactPi;
    x.r = std::move(v);
    return x;
}

double Value::number() const {
    switch (kind) {
        case Kind::Exact: return r.toDouble();
        case Kind::ExactPi: return r.toDouble() * PI_VALUE;
        case Kind::Approx: return d;
        default: return std::numeric_limits<double>::quiet_NaN();
    }
}

void Value::settle() { if (kind == Kind::ExactPi) *this = approx(number()); }

namespace {

// Why a decimal result is a decimal: the size limit is the more useful reason.
Why reason(const Value& a, const Value& b) {
    return a.why == Why::SizeLimit || b.why == Why::SizeLimit ? Why::SizeLimit : Why::Irrational;
}

// Runs an exact operation; without room for the result, the decimal one.
template <class Exact, class Double>
Value tryExact(Exact exact, Double decimal) {
    try {
        Rational r;
        if (exact(r)) return Value::exact(std::move(r));
    } catch (const std::bad_alloc&) {}
    return Value::approx(decimal(), Why::SizeLimit);
}

const Value* firstUndefined(const Value& a, const Value& b) {
    return !a.defined() ? &a : !b.defined() ? &b : nullptr;
}

bool integerNear(double v, double& out) {
    out = std::round(v);
    return v == out;
}

Value sinPi(Rational turns) {          // sin(π·turns)
    Rational whole, two(2);
    // Into [0, 2) first, exactly: large indices keep every digit.
    if (!Rational::divFloor(turns, two, whole) || !Rational::mul(whole, two, whole) || !Rational::sub(turns, whole, turns))
        return Value::approx(std::sin(turns.toDouble() * PI_VALUE));
    const int64_t n = turns.num64(), d = turns.den64();
    if (turns.small() && d <= 6 && 6 % d == 0) {
        switch (n * (6 / d)) {
            case 0: case 6: return Value::exact(0);
            case 1: case 5: return Value::exact(Rational(1, 2));
            case 3: return Value::exact(1);
            case 7: case 11: return Value::exact(Rational(-1, 2));
            case 9: return Value::exact(-1);
            default: break;
        }
    }
    double x = turns.toDouble();
    double s = 1;
    if (x >= 1) { x -= 1; s = -1; }
    if (x > 0.5) x = 1 - x;
    return Value::approx(s * (x > 0.25 ? std::cos((0.5 - x) * PI_VALUE) : std::sin(x * PI_VALUE)));
}

Value trig(Fn f, const Value& a, bool degrees) {
    Rational turns;                    // in half turns, when it is known exactly
    bool known = false;
    if (degrees ? a.kind == Kind::Exact : a.kind == Kind::ExactPi || (a.kind == Kind::Exact && a.r.isZero()))
        known = degrees ? Rational::div(a.r, Rational(180), turns) : (turns = a.r, true);
    if (!known) {
        const double x = degrees ? a.number() * PI_VALUE / 180 : a.number();
        return Value::approx(f == Fn::Sin ? std::sin(x) : f == Fn::Cos ? std::cos(x) : std::tan(x), reason(a, a));
    }
    if (f == Fn::Sin) return sinPi(turns);
    Rational shifted;
    if (!Rational::add(turns, Rational(1, 2), shifted)) shifted = turns;
    if (f == Fn::Cos) return sinPi(shifted);
    const Value s = sinPi(turns), c = sinPi(shifted);
    if (c.isExact() && c.r.isZero()) return Value::undefined(Why::Domain);
    Rational quarter;                  // tan is ±1 at the odd quarters
    if (Rational::mul(turns, Rational(4), quarter) && quarter.isInteger() && !quarter.even()) {
        Rational k;
        Rational::divFloor(quarter, Rational(4), k);
        Rational::mul(k, Rational(4), k);
        Rational::sub(quarter, k, k);
        return Value::exact(k.num64() == 1 ? 1 : -1);
    }
    return div(s, c);
}

Value inverseTrig(Fn f, const Value& a, bool degrees) {
    const double x = a.number();
    if (f != Fn::Atan && (x < -1 || x > 1)) return Value::undefined(Why::NotReal);
    if (a.isExact() && a.r.small() && (a.r.den64() == 1 || (f != Fn::Atan && a.r.den64() == 2))) {
        const int64_t halves = 2 * a.r.num64() / a.r.den64();        // −2 … 2
        Rational turns;
        bool ok = halves >= -2 && halves <= 2;
        if (f == Fn::Atan) turns = Rational(halves / 2, 4);
        else {
            static constexpr int SIXTHS[5] = {-3, -1, 0, 1, 3};      // asin in units of π/6
            if (ok) turns = Rational(f == Fn::Asin ? SIXTHS[halves + 2] : 3 - SIXTHS[halves + 2], 6);
        }
        if (ok) {
            if (!degrees) return Value::piTimes(turns);
            Rational deg;
            Rational::mul(turns, Rational(180), deg);
            return Value::exact(deg);
        }
    }
    const double r = f == Fn::Asin ? std::asin(x) : f == Fn::Acos ? std::acos(x) : std::atan(x);
    return Value::approx(degrees ? r * 180 / PI_VALUE : r, reason(a, a));
}

// log of x in base b when it is a whole number.
bool exactLog(const Rational& x, const Rational& b, Rational& out) {
    const double guess = std::log(x.toDouble()) / std::log(b.toDouble());
    if (!std::isfinite(guess) || std::fabs(guess) > 2 * MAX_BITS) return false;
    const int64_t k = std::llround(guess);
    Rational p;
    if (std::fabs(guess - static_cast<double>(k)) > 1e-6 || !Rational::pow(b, k, p) || Rational::compare(p, x) != 0) return false;
    out = Rational(k);
    return true;
}

Value rounded(Fn f, const Value& a) {
    auto shape = [&](const Rational& x, Rational& out) {
        if (f == Fn::Floor) return x.floor(out);
        Rational t(x);
        if (f == Fn::Ceil) { t.negate(); if (!t.floor(out)) return false; out.negate(); return true; }
        return Rational::add(t, Rational(1, 2), t) && t.floor(out);      // halves go up, as in Calculation
    };
    const double x = a.number();
    auto decimal = [&] { return f == Fn::Floor ? std::floor(x) : f == Fn::Ceil ? std::ceil(x) : std::floor(x + 0.5); };
    if (a.isExact()) return tryExact([&](Rational& out) { return shape(a.r, out); }, decimal);
    // A decimal value gives a sure integer unless it is right on the step.
    const double whole = decimal(), step = f == Fn::Round ? std::floor(x) + 0.5 : std::round(x);
    if (std::fabs(x) < 4503599627370496.0 && std::fabs(x - step) > 1e-9 * std::max(1.0, std::fabs(x)))
        return Value::exact(static_cast<int64_t>(whole));
    return Value::approx(whole, reason(a, a));
}

}  // namespace

Value neg(Value a) {
    if (a.kind == Kind::Approx) a.d = a.d == 0 ? 0.0 : -a.d;
    else if (a.defined()) a.r.negate();
    return a;
}

Value add(const Value& a, const Value& b) {
    if (const Value* u = firstUndefined(a, b)) return *u;
    auto decimal = [&] { return a.number() + b.number(); };
    if (a.isExact() && b.isExact()) return tryExact([&](Rational& r) { return Rational::add(a.r, b.r, r); }, decimal);
    if (a.kind == Kind::ExactPi && b.kind == Kind::ExactPi) { Rational r; if (Rational::add(a.r, b.r, r)) return Value::piTimes(r); }
    if (a.isExact() && a.r.isZero()) return b;
    if (b.isExact() && b.r.isZero()) return a;
    return Value::approx(decimal(), reason(a, b));
}
Value sub(const Value& a, const Value& b) { return add(a, neg(b)); }

Value mul(const Value& a, const Value& b) {
    if (const Value* u = firstUndefined(a, b)) return *u;
    auto decimal = [&] { return a.number() * b.number(); };
    if (a.isExact() && b.isExact()) return tryExact([&](Rational& r) { return Rational::mul(a.r, b.r, r); }, decimal);
    if ((a.isExact() && a.r.isZero()) || (b.isExact() && b.r.isZero())) return Value::exact(0);
    if (a.kind != Kind::Approx && b.kind != Kind::Approx && a.kind != b.kind) { Rational r; if (Rational::mul(a.r, b.r, r)) return Value::piTimes(r); }
    return Value::approx(decimal(), reason(a, b));
}

Value div(const Value& a, const Value& b) {
    if (const Value* u = firstUndefined(a, b)) return *u;
    if (b.kind == Kind::Approx ? b.d == 0 : b.r.isZero()) return Value::undefined(Why::DivZero);
    auto decimal = [&] { return a.number() / b.number(); };
    if (a.kind != Kind::Approx && a.kind == b.kind) return tryExact([&](Rational& r) { return Rational::div(a.r, b.r, r); }, decimal);
    if (a.isExact() && a.r.isZero()) return a;
    if (a.kind == Kind::ExactPi && b.isExact()) { Rational r; if (Rational::div(a.r, b.r, r)) return Value::piTimes(r); }
    return Value::approx(decimal(), reason(a, b));
}

Value power(const Value& a, const Value& b) {
    if (const Value* u = firstUndefined(a, b)) return *u;
    const double x = a.number(), y = b.number();
    const bool zero = a.isExact() ? a.r.isZero() : x == 0;
    if (zero) {
        if (y == 0) return Value::undefined(Why::Domain);            // 0⁰, as in Calculation
        return y < 0 ? Value::undefined(Why::DivZero) : a;
    }
    if (b.isExact()) {
        int64_t e;
        if (b.r.fits(e)) {
            if (a.isExact()) return tryExact([&](Rational& r) { return Rational::pow(a.r, e, r); }, [&] { return std::pow(x, y); });
            if (e == 1) return a;
            return e == 0 ? Value::exact(1) : Value::approx(std::pow(x, y), reason(a, a));
        }
        if (a.isExact() && a.r.sign() > 0 && b.r.small() && b.r.den64() <= MAX_BITS) {
            Rational r;                                              // 8^(2/3)
            if (Rational::root(a.r, static_cast<int>(b.r.den64()), r))
                return tryExact([&](Rational& p) { return Rational::pow(r, b.r.num64(), p); }, [&] { return std::pow(x, y); });
        }
        if (x < 0 && !b.r.isInteger()) return Value::undefined(Why::NotReal);
        return Value::approx(std::pow(x, y), b.r.isInteger() ? Why::SizeLimit : reason(a, b));
    }
    double whole;
    if (x < 0 && !integerNear(y, whole)) return Value::undefined(Why::NotReal);
    return Value::approx(std::pow(x, y), reason(a, b));
}

Value call(Fn f, const Value& a, bool degrees) {
    if (!a.defined()) return a;
    const bool exact = a.isExact();
    const bool zero = exact && a.r.isZero();
    const double x = a.number();
    const Why why = reason(a, a);
    switch (f) {
        case Fn::Abs: return x < 0 ? neg(a) : a;
        case Fn::Sqrt: {
            if (x < 0) return Value::undefined(Why::NotReal);
            Rational r;
            if (exact && Rational::root(a.r, 2, r)) return Value::exact(r);
            return Value::approx(std::sqrt(x), why);
        }
        case Fn::Exp: return zero ? Value::exact(1) : Value::approx(std::exp(x), why);
        case Fn::Factorial: {
            int64_t n;
            if (!exact) return Value::undefined(Why::AskEngine);
            if (!a.r.fits(n)) return Value::undefined(a.r.isInteger() && a.r.sign() > 0 ? Why::TooLarge : Why::AskEngine);
            if (n < 0) return Value::undefined(Why::AskEngine);
            if (n > 170) return Value::undefined(Why::TooLarge);
            return tryExact([&](Rational& r) {
                r = Rational(1);
                for (int64_t k = 2; k <= n; ++k) if (!Rational::mul(r, Rational(k), r)) return false;
                return true;
            }, [&] { return std::tgamma(x + 1); });
        }
        case Fn::Sin: case Fn::Cos: case Fn::Tan: return trig(f, a, degrees);
        case Fn::Asin: case Fn::Acos: case Fn::Atan: return inverseTrig(f, a, degrees);
        case Fn::Ln: case Fn::Log10: {
            if (x < 0) return Value::undefined(Why::NotReal);
            if (x == 0) return Value::undefined(Why::Domain);
            if (exact && a.r.isInteger() && a.r.small() && a.r.num64() == 1) return Value::exact(0);
            Rational r;
            if (f == Fn::Log10 && exact && exactLog(a.r, Rational(10), r)) return Value::exact(r);
            return Value::approx(f == Fn::Ln ? std::log(x) : std::log10(x), why);
        }
        case Fn::Sinh: return zero ? a : Value::approx(std::sinh(x), why);
        case Fn::Cosh: return zero ? Value::exact(1) : Value::approx(std::cosh(x), why);
        case Fn::Tanh: return zero ? a : Value::approx(std::tanh(x), why);
        case Fn::Asinh: return zero ? a : Value::approx(std::asinh(x), why);
        case Fn::Acosh: return x < 1 ? Value::undefined(Why::NotReal) : exact && x == 1 ? Value::exact(0) : Value::approx(std::acosh(x), why);
        case Fn::Atanh:
            if (std::fabs(x) == 1) return Value::undefined(Why::Domain);
            return std::fabs(x) > 1 ? Value::undefined(Why::NotReal) : zero ? a : Value::approx(std::atanh(x), why);
        case Fn::Floor: case Fn::Ceil: case Fn::Round: return rounded(f, a);
        default: return Value::undefined(Why::AskEngine);
    }
}

Value call(Fn f, const Value& a, const Value& b) {
    if (const Value* u = firstUndefined(a, b)) return *u;
    const double x = a.number(), y = b.number();
    switch (f) {
        case Fn::Root: {                                             // the n-th root of a, n = b
            int64_t n;
            if (!b.isExact() || !b.r.fits(n) || n < 1 || n > 100000) return Value::undefined(Why::AskEngine);
            if (x < 0 && n % 2 == 0) return Value::undefined(Why::NotReal);
            Rational r;
            if (a.isExact() && Rational::root(a.r, static_cast<int>(n), r)) return Value::exact(r);
            const double m = n == 2 ? std::sqrt(std::fabs(x)) : n == 3 ? std::cbrt(std::fabs(x)) : std::pow(std::fabs(x), 1.0 / static_cast<double>(n));
            return Value::approx(x < 0 ? -m : m, reason(a, a));
        }
        case Fn::LogBase: {                                          // log of a in base b
            if (x < 0 || y < 0) return Value::undefined(Why::NotReal);
            if (x == 0 || y == 0) return Value::undefined(Why::Domain);
            if (y == 1) return Value::undefined(Why::DivZero);
            Rational r;
            if (a.isExact() && b.isExact() && exactLog(a.r, b.r, r)) return Value::exact(r);
            return Value::approx(std::log(x) / std::log(y), reason(a, b));
        }
        default: break;
    }
    if (!a.isExact() || !b.isExact() || !a.r.isInteger() || !b.r.isInteger()) return Value::undefined(Why::AskEngine);
    int64_t n = 0, k = 0;
    const bool small = a.r.fits(n) && b.r.fits(k);
    switch (f) {
        case Fn::Gcd: return tryExact([&](Rational& r) { return Rational::gcd(a.r, b.r, r); }, [] { return NAN; });
        case Fn::Lcm: {
            if (a.r.isZero() || b.r.isZero()) return Value::exact(0);
            return tryExact([&](Rational& r) {
                Rational g;
                return Rational::gcd(a.r, b.r, g) && Rational::div(a.r, g, r) && Rational::mul(r, b.r, r);   // with the sign of a·b, as in Calculation
            }, [&] { return x * y; });
        }
        case Fn::Remainder: {                                        // 0 ≤ r < |b|, as Giac's irem
            if (b.r.isZero()) return Value::undefined(Why::DivZero);
            Rational m(b.r), q;
            if (m.sign() < 0) m.negate();
            if (!Rational::divFloor(a.r, m, q) || !Rational::mul(q, m, q) || !Rational::sub(a.r, q, q)) return Value::undefined(Why::AskEngine);
            return Value::exact(q);
        }
        case Fn::Binomial: case Fn::Perm: {
            // WHY: with a negative number this Giac never comes back, or gives 2^32 − 1.
            if (a.r.sign() < 0 || (f == Fn::Perm && b.r.sign() < 0)) return Value::undefined(Why::Domain);
            if (b.r.sign() < 0) return Value::exact(0);
            if (!small) return Value::undefined(Why::AskEngine);
            if (k > n) return Value::exact(0);
            const int64_t times = f == Fn::Binomial ? std::min(k, n - k) : k;
            Rational r(1);
            double decimal = 1;
            bool exact = true;
            for (int64_t i = 1; i <= times; ++i) {
                // Multiplying first keeps every partial result a whole number.
                if (exact && !(Rational::mul(r, Rational(n - (f == Fn::Binomial ? times - i : i - 1)), r) && (f == Fn::Perm || Rational::div(r, Rational(i), r)))) exact = false;
                decimal *= static_cast<double>(n - (f == Fn::Binomial ? times - i : i - 1));
                if (f == Fn::Binomial) decimal /= static_cast<double>(i);
                if (std::isinf(decimal)) return Value::undefined(Why::TooLarge);
            }
            return exact ? Value::exact(r) : Value::approx(decimal, Why::SizeLimit);
        }
        default: return Value::undefined(Why::AskEngine);
    }
}

int compare(const Value& a, const Value& b) {
    if (a.kind == b.kind && a.kind != Kind::Approx) return Rational::compare(a.r, b.r);
    const double x = a.number(), y = b.number();
    return (x > y) - (x < y);
}

int isEven(const Value& v) {
    if (v.isExact()) return v.r.isInteger() && v.r.even();
    const double x = v.number();
    if (std::fabs(x) >= 9007199254740992.0) return -1;
    return std::fmod(x, 2) == 0;
}
int isOdd(const Value& v) {
    if (v.isExact()) return v.r.isInteger() && !v.r.even();
    const double x = v.number();
    if (std::fabs(x) >= 9007199254740992.0) return -1;
    return std::fabs(std::fmod(x, 2)) == 1;
}

}  // namespace numos::seq
