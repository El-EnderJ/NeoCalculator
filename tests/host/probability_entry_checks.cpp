// SPDX-License-Identifier: GPL-3.0-or-later
// Host checks of the Probability app's typed expressions (PROBABILITY-REVAMP-01).
#include "apps/ProbabilityEntry.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace numos::prob;

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) { if (ok) ++g_pass; else { ++g_fail; std::printf("FAIL - %s\n", what); } }

static Entry typed(const char* keys) { Entry e; for (; *keys; ++keys) e.add(*keys); return e; }
static void value(const char* keys, double want) {
    double v = 0;
    const EntryError e = evaluate(typed(keys), v);
    if (e != EntryError::NONE || std::fabs(v - want) > 1e-14 * std::fabs(want)) std::printf("       %s -> error %d, %.17g\n", keys, int(e), v);
    check(e == EntryError::NONE && std::fabs(v - want) <= 1e-14 * std::fabs(want), keys);
}
static void error(const char* keys, EntryError want) { double v; check(evaluate(typed(keys), v) == want, keys); }
static void text(const char* keys, const char* want) {
    char out[DISPLAY_CAP];
    display(typed(keys), out);
    if (std::strcmp(out, want)) std::printf("       %s -> %s\n", keys, out);
    check(std::strcmp(out, want) == 0, want);
}
static void number(double v, const char* want) {
    Entry e; e.setNumber(v);
    if (std::strcmp(e.text, want)) std::printf("       %.17g -> %s\n", v, e.text);
    check(std::strcmp(e.text, want) == 0, want);
}

int main() {
    value("1/6", 1. / 6);        value("0.05/2", .025);      value("1-0.95", 1 - .95);   value("-2", -2);
    value("-2s", -4);            value("2^3^2", 512);        value("2^-1", .5);          value("-1.5E-3", -1.5e-3);
    value("2p", 2 * M_PI);       value("2q3", 2 * std::sqrt(3.)); value("q(9+16)", 5);   value("(1+2)(3)", 9);
    value("5%", .05);            value("n(e)", 1);           value("g(1000)", 3);        value("7/2/7", .5);
    value("1/6*3", .5);          value("(1/3", 1. / 3);      value("10-4-3", 3);         value(".5", .5);
    value("0", 0);               value("6E2", 600);          value("4*-2", -8);          value("e", std::exp(1.));
    value("10C3", 120);          value("10P3", 720);         value("5!", 120);            value("0!", 1);
    value("10C3/2^10", 120. / 1024); value("4C2*48C3/52C5", 6. * 17296 / 2598960); value("2*5C2", 20); value("2(5C2)", 20);
    value("-5C2", -10);          value("1-5C2", -9);         value("3!!", 720);           value("5!/3!", 20);
    value("4C2s", 1);            value("(2+3)C(1+1)", 10);   value("6C3C2", 190);         value("3C5", 0);
    value("2^3!", 64);           value("170!/169!", 170);    value("3!s", 36);            value("1000C2", 499500);
    error("5C", EntryError::UNFINISHED); error("5.5C2", EntryError::UNDEFINED); error("5C1.5", EntryError::UNDEFINED);
    error("(1-2)!", EntryError::UNDEFINED); error("171!", EntryError::UNDEFINED); error("2000C1000", EntryError::UNDEFINED);
    text("C3", "3");  text("10C-3", "10C3");  text("5C*", "5C");  text("!", "");  text("5!", "5!");  text("10P3", "10P3");
    error("", EntryError::EMPTY);     error("-", EntryError::UNFINISHED);   error("12/", EntryError::UNFINISHED);
    error("2E", EntryError::UNFINISHED); error("2E-", EntryError::UNFINISHED); error("1/0", EntryError::UNDEFINED);
    error("q(1-2)", EntryError::UNDEFINED); error("9E999", EntryError::UNDEFINED); error("(", EntryError::UNFINISHED);
    text("-3*2s", "−3×2²");  text("2qp", "2√π");  text("n2", "ln(2");  text(".5", "0.5");
    text("1.2.3", "1.23");   text("*3", "3");     text("2E3E4", "2E34"); text("3)", "3");
    number(0.1 + 0.2, "0.3"); number(-0.0, "0"); number(1e-9, "1E-9"); number(-1234.5, "-1234.5"); number(1e15, "1E15"); number(120, "120");
    Entry e = typed("n2");
    e.erase(); e.erase();
    check(e.len == 0, "ln( is erased as one key");
    e = typed("1234567890123456789012345");
    check(e.len == Entry::CAP && !e.add('1'), "the entry stops at its capacity");
    std::printf("%d checks, %d failed\n", g_pass + g_fail, g_fail);
    return g_fail ? 1 : 0;
}
