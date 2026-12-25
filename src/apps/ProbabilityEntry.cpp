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

// ProbabilityEntry.cpp — see ProbabilityEntry.h.

#include "ProbabilityEntry.h"
#include "../math/stats/StatsCounting.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace numos::prob {

namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }

// The number being typed at the end of the text: where it starts, and whether
// it already has a point or an exponent.
struct Tail { int start; bool point, exponent; };
Tail tailNumber(const Entry& e) {
    int i = e.len;
    Tail t{i, false, false};
    while (i > 0) {
        const char c = e.text[i - 1];
        if (isDigit(c)) --i;
        else if (c == '.') { t.point = true; --i; }
        else if (c == 'E') { t.exponent = true; --i; }
        else if (c == '-' && i > 1 && e.text[i - 2] == 'E') --i;
        else break;
    }
    t.start = i;
    return t;
}

// Recursive descent over the text. Depth is bounded by its length (22 keys).
struct Parser {
    const char* p;
    EntryError error = EntryError::NONE;

    double fail(EntryError e) { if (error == EntryError::NONE) error = e; return 0; }
    static bool startsValue(char c) { return isDigit(c) || c == '.' || c == '(' || (c && std::strchr("epqng", c)); }

    double sum() {
        double v = product();
        while (*p == '+' || *p == '-') { const char op = *p++; const double w = product(); v = op == '+' ? v + w : v - w; }
        return v;
    }
    double product() {
        double v = signedCount();
        for (;;) {
            if (*p == '*') { ++p; v *= signedCount(); }
            else if (*p == '/') {
                ++p;
                const double w = signedCount();
                if (error == EntryError::NONE && w == 0) return fail(EntryError::UNDEFINED);
                v /= w;
            }
            else if (startsValue(*p)) v *= count();   // 2π, 3(4)
            else return v;
            if (error != EntryError::NONE) return 0;
        }
    }
    double signedCount() {
        if (*p == '-') { ++p; return -signedCount(); }
        if (*p == '+') { ++p; return signedCount(); }
        return count();
    }
    // 10C3 and 10P3 come before × and after powers: 2·5C2 = 20, 4C2² = 4C4.
    double count() {
        double v = power();
        while (*p == 'C' || *p == 'P') {
            const char op = *p++;
            const double k = power();
            if (error != EntryError::NONE) return 0;
            v = op == 'C' ? stats::combinations(v, k) : stats::permutations(v, k);
            if (!std::isfinite(v)) return fail(EntryError::UNDEFINED);
        }
        return v;
    }
    double signedPower() {
        if (*p == '-') { ++p; return -signedPower(); }
        if (*p == '+') { ++p; return signedPower(); }
        return power();
    }
    double power() {
        double v = primary();
        for (; *p == 's' || *p == '%' || *p == '!'; ++p) v = *p == 's' ? v * v : *p == '%' ? v / 100 : stats::factorial(v);
        if (error == EntryError::NONE && !std::isfinite(v)) return fail(EntryError::UNDEFINED);
        if (*p == '^') { ++p; v = std::pow(v, signedPower()); }
        return v;
    }
    double primary() {
        const char c = *p;
        if (isDigit(c) || c == '.') return number();
        if (c == '(') {
            ++p;
            const double v = sum();
            if (*p == ')') ++p;             // a missing last ")" is closed for the user
            else if (*p) return fail(EntryError::UNFINISHED);
            return v;
        }
        if (c == 'e') { ++p; return 2.71828182845904523536; }
        if (c == 'p') { ++p; return 3.14159265358979323846; }
        if (c == 'q') { ++p; return std::sqrt(power()); }
        if (c == 'n') { ++p; return std::log(power()); }
        if (c == 'g') { ++p; return std::log10(power()); }
        return fail(EntryError::UNFINISHED);
    }
    double number() {
        char buf[Entry::CAP + 1];
        int n = 0;
        bool digits = false;
        while (isDigit(*p) || *p == '.') { digits |= isDigit(*p); buf[n++] = *p++; }
        if (!digits) return fail(EntryError::UNFINISHED);
        if (*p == 'E') {
            buf[n++] = 'e'; ++p;
            if (*p == '-') buf[n++] = *p++;
            if (!isDigit(*p)) return fail(EntryError::UNFINISHED);
            while (isDigit(*p)) buf[n++] = *p++;
        }
        buf[n] = '\0';
        return std::strtod(buf, nullptr);
    }
};

}  // namespace

bool Entry::add(char c) {
    if (len >= CAP) return false;
    const char last = len ? text[len - 1] : '\0';
    const Tail t = tailNumber(*this);
    const bool inNumber = t.start < len;
    if (c == '.') {
        if (inNumber && (t.point || t.exponent)) return false;
        if (!inNumber) { if (len + 2 > CAP) return false; text[len++] = '0'; }
    } else if (c == 'E') {
        if (!inNumber || t.exponent || !(isDigit(last) || last == '.')) return false;
    } else if (std::strchr("s%!CP^*/", c)) {
        if (!len || std::strchr("+-*/^(EqngCP", last)) return false;   // nothing to act on
    } else if (c == '+') {
        if (!len || std::strchr("+-*/^(ECP", last)) return false;
    } else if (c == '-') {
        if (last == 'C' || last == 'P') return false;
    } else if (c == ')') {
        int open = 0;
        for (int i = 0; i < len; ++i) open += text[i] == '(' ? 1 : text[i] == ')' ? -1 : 0;
        if (open <= 0) return false;
    } else if (c == 'n' || c == 'g') {   // ln( and log(
        if (len + 2 > CAP) return false;
        text[len++] = c;
        c = '(';
    }
    text[len++] = c;
    text[len] = '\0';
    return true;
}

bool Entry::erase() {
    if (!len) return false;
    --len;
    if (len && text[len] == '(' && (text[len - 1] == 'n' || text[len - 1] == 'g')) --len;   // "ln(" is one key
    text[len] = '\0';
    return true;
}

void Entry::set(const char* s) {
    len = 0;
    while (s[len] && len < CAP) { text[len] = s[len]; ++len; }
    text[len] = '\0';
}

void Entry::setNumber(double v) {
    char buf[40];
    if (v == 0) v = 0;   // no "-0"
    if (std::fabs(v) < 1e15 && v == std::floor(v)) std::snprintf(buf, sizeof(buf), "%.0f", v);
    else std::snprintf(buf, sizeof(buf), "%.12g", v);
    if (char* e = std::strchr(buf, 'e')) std::snprintf(e, sizeof(buf) - (e - buf), "E%d", std::atoi(e + 1));
    set(buf);
}

bool Entry::operator==(const Entry& o) const { return len == o.len && std::memcmp(text, o.text, len) == 0; }

EntryError evaluate(const Entry& e, double& value) {
    value = 0;
    if (!e.len) return EntryError::EMPTY;
    Parser parser{e.text};
    const double v = parser.sum();
    if (parser.error != EntryError::NONE) return parser.error;
    if (*parser.p) return EntryError::UNFINISHED;
    if (!std::isfinite(v)) return EntryError::UNDEFINED;
    value = v == 0 ? 0.0 : v;
    return EntryError::NONE;
}

void display(const Entry& e, char* out) {
    for (int i = 0; i < e.len; ++i) {
        const char one[2] = {e.text[i], '\0'};
        const char* s = one;
        switch (e.text[i]) {
            case '-': s = "−"; break;
            case '*': s = "×"; break;
            case 'p': s = "π"; break;
            case 'q': s = "√"; break;
            case 'n': s = "ln"; break;
            case 'g': s = "log"; break;
            case 's': s = "²"; break;
            default: break;
        }
        while (*s) *out++ = *s++;
    }
    *out = '\0';
}

}  // namespace numos::prob
