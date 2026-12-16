// SPDX-License-Identifier: GPL-3.0-or-later
// Host checks for the Statistics core (STATISTICS-REVAMP-01): ListStore,
// one-variable summaries and the distributions at a few textbook values.
// The deep numeric validation is scripts/validate-stats-core.py (scipy/mpmath);
// these checks need nothing but a compiler.
// Build/run: python scripts/test-stats-core.py
#include "data/ListStore.h"
#include "math/stats/StatsDescriptive.h"
#include "math/stats/StatsDistributions.h"
#include "math/stats/ListFormula.h"
#include "math/stats/StatsPlots.h"
#include "math/stats/StatsTests.h"
#include "math/stats/StatsInference.h"
#include "math/stats/StatsAnova.h"
#include "math/stats/StatsNonParam.h"
#include "math/stats/StatsPower.h"
#include "math/stats/StatsRandom.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using numos::data::ListKind;
using numos::data::ListStore;
namespace st = numos::stats;

namespace {
int g_pass = 0, g_fail = 0;
const double kNaN = std::numeric_limits<double>::quiet_NaN();

void check(bool ok, const char* name, const char* detail = "") {
    std::printf("%s %s %s\n", ok ? "PASS" : "FAIL", name, detail);
    (ok ? g_pass : g_fail)++;
}
bool near(double a, double b, double rel = 1e-12) { return std::fabs(a - b) <= rel * std::fabs(b) + 1e-300; }
void value(const char* name, double got, double want, double rel = 1e-12) {
    char d[120];
    std::snprintf(d, sizeof d, "got=%.17g want=%.17g", got, want);
    check(near(got, want, rel), name, d);
}
bool same(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
void reseal(std::vector<uint8_t>& b) {
    const uint32_t c = crc32(b.data(), b.size() - 4);
    for (int k = 0; k < 4; ++k) b[b.size() - 4 + k] = static_cast<uint8_t>(c >> (8 * k));
}

void listStoreChecks() {
    ListStore s;
    check(std::strcmp(s.name(0), "L1") == 0 && std::strcmp(s.name(19), "L20") == 0 && s.rows(0) == 0 &&
              s.kind(5) == ListKind::Numeric,
          "store: 20 empty numeric lists L1..L20");

    // Growth, blanks, length.
    check(s.setValue(0, 0, 1.5) && s.setValue(0, 3, -2) && s.rows(0) == 4, "setValue grows to the last row");
    check(!s.has(0, 1) && std::isnan(s.value(0, 2)) && s.value(0, 3) == -2, "rows in between are blank");
    check(!s.setValue(0, 5, kNaN) && !s.setValue(0, 5, INFINITY) && s.rows(0) == 4, "non-finite values refused");
    check(!s.setValue(0, ListStore::kMaxRows, 1) && !s.setValue(0, -1, 1), "row out of range refused");
    check(s.setValue(0, ListStore::kMaxRows - 1, 7) && s.rows(0) == ListStore::kMaxRows, "last row 999 accepted");
    check(s.clearCell(0, ListStore::kMaxRows - 1) && s.rows(0) == 4, "clearing the last value trims trailing blanks");
    check(s.clearCell(0, 3) && s.rows(0) == 1, "trim walks back over every trailing blank");

    // Mutes.
    s.setValues(1, std::vector<double>{10, 20, 30, 40}.data(), 4);
    check(s.setMuted(1, 1, true) && s.muted(1, 1) && s.mutedCount(1) == 1, "mute a value");
    s.clearCell(0, 0);
    check(!s.setMuted(0, 0, true), "a blank cell cannot be muted");
    check(s.insertRow(1, 0) && s.rows(1) == 5 && !s.has(1, 0) && s.value(1, 2) == 20 && s.muted(1, 2),
          "insertRow shifts values and their mutes down");
    check(s.deleteRow(1, 0) && s.rows(1) == 4 && s.value(1, 1) == 20 && s.muted(1, 1), "deleteRow shifts them back up");
    check(s.clearCell(1, 1) && !s.muted(1, 1) && s.mutedCount(1) == 0 && s.rows(1) == 4, "clearCell unmutes");

    // A full list cannot take an insert that would push its last value out.
    std::vector<double> full(ListStore::kMaxRows);
    for (int i = 0; i < ListStore::kMaxRows; ++i) full[i] = i;
    check(s.setValues(2, full.data(), ListStore::kMaxRows) && !s.insertRow(2, 0) && s.value(2, 999) == 999,
          "insert into a full list refused, nothing lost");
    check(!s.setValues(2, full.data(), ListStore::kMaxRows + 1) && s.rows(2) == ListStore::kMaxRows,
          "setValues over the row limit refused");
    const double withBlanks[] = {1, kNaN, 3, kNaN, kNaN};
    check(s.setValues(3, withBlanks, 5) && s.rows(3) == 3 && !s.has(3, 1), "setValues keeps inner blanks, trims the end");
    const double withInf[] = {1, INFINITY};
    check(!s.setValues(3, withInf, 2) && s.rows(3) == 3, "setValues with infinity refused, list unchanged");

    // Names.
    check(s.rename(4, "Height") && s.findList("Height") == 4, "rename and find");
    check(!s.rename(5, "Height") && !s.rename(5, "L1") && std::strcmp(s.name(5), "L6") == 0, "names stay unique");
    check(!s.rename(5, "") && !s.rename(5, "too long!") && !s.rename(5, "a b") && !s.rename(5, "a\tb"),
          "empty, long, spaced and control-character names refused");
    check(s.rename(4, "Height"), "renaming a list to its own name is fine");

    // Categorical lists.
    check(!s.setKind(3, ListKind::Categorical), "kind cannot change while the list has values");
    check(s.setKind(6, ListKind::Categorical) && s.kind(6) == ListKind::Categorical, "empty list becomes categorical");
    const int a = s.addLabel(6, "Group A"), b = s.addLabel(6, "Group B");
    check(a == 0 && b == 1 && s.addLabel(6, "Group A") == 0 && s.labelCount(6) == 2, "labels are added once");
    check(s.setCategory(6, 0, b) && s.setCategory(6, 1, a) && s.value(6, 0) == 1 && s.value(6, 1) == 0,
          "a category reads as its label index");
    check(!s.setCategory(6, 2, 2) && !s.setValue(6, 2, 1.0) && !s.setCategory(5, 0, 0),
          "unknown label, number into a category list, category into a numeric list: refused");
    for (int i = 2; i < ListStore::kMaxLabels; ++i) {
        char t[16];
        std::snprintf(t, sizeof t, "G%d", i);
        s.addLabel(6, t);
    }
    check(s.labelCount(6) == ListStore::kMaxLabels && s.addLabel(6, "one more") == -1, "at most 15 labels");
    check(s.addLabel(5, "x") == -1, "a numeric list takes no labels");

    // Revisions.
    const uint32_t r7 = s.revision(7), r8 = s.revision(8), all = s.revision();
    s.setValue(7, 0, 1);
    check(s.revision(7) > r7 && s.revision(8) == r8 && s.revision() > all, "a change bumps its list and the store only");
    const uint32_t r7b = s.revision(7);
    s.setValue(7, 0, kNaN);   // refused
    check(s.revision(7) == r7b, "a refused change leaves the revision alone");

    check(s.clearList(6) && s.rows(6) == 0 && s.labelCount(6) == 0 && s.kind(6) == ListKind::Categorical,
          "clearList keeps name and kind, drops values and labels");

    // Persistence round trip.
    ListStore src;
    const double tricky[] = {-0.0, 1e-300, 1.7976931348623157e308, kNaN, 0.1, -123456.789};
    src.setValues(0, tricky, 6);
    src.setMuted(0, 4, true);
    src.rename(0, "x");
    src.setKind(9, ListKind::Categorical);
    src.addLabel(9, "Ñandú ü");
    src.addLabel(9, "B");
    src.setCategory(9, 2, 1);
    src.setValue(19, 999, 42);
    const std::vector<uint8_t> bytes = src.serialize();
    ListStore dst;
    dst.setValue(5, 0, 5);
    const bool loaded = dst.deserialize(bytes.data(), bytes.size());
    bool equal = loaded;
    for (int l = 0; l < ListStore::kMaxLists && equal; ++l) {
        equal = dst.rows(l) == src.rows(l) && std::strcmp(dst.name(l), src.name(l)) == 0 &&
                dst.kind(l) == src.kind(l) && dst.labelCount(l) == src.labelCount(l);
        for (int r = 0; r < src.rows(l) && equal; ++r)
            equal = dst.has(l, r) == src.has(l, r) && dst.muted(l, r) == src.muted(l, r) &&
                    (!src.has(l, r) || same(dst.value(l, r), src.value(l, r)));
        for (int k = 0; k < src.labelCount(l) && equal; ++k) equal = std::strcmp(dst.label(l, k), src.label(l, k)) == 0;
    }
    check(equal, "serialize → deserialize restores every list bit for bit");
    check(dst.rows(5) == 0, "loading replaces what was there");
    char d[64];
    std::snprintf(d, sizeof d, "%zu bytes", bytes.size());
    // 1006 stored doubles (8048 bytes) plus names, labels, mute bits, header and CRC.
    check(bytes.size() <= 1006 * 8 + 400, "file size: values plus under 400 bytes of overhead", d);

    auto rejects = [&](std::vector<uint8_t> b, const char* name) {
        ListStore t;
        t.setValue(0, 0, 77);
        const uint32_t rev = t.revision();
        check(!t.deserialize(b.data(), b.size()) && t.value(0, 0) == 77 && t.revision() == rev, name);
    };
    { auto b = bytes; b[20] ^= 1; rejects(b, "a flipped bit is refused (CRC), store untouched"); }
    { auto b = bytes; b.resize(b.size() - 9); reseal(b); rejects(b, "a truncated file is refused"); }
    { auto b = bytes; b[4] = 2; reseal(b); rejects(b, "an unknown version is refused"); }
    { auto b = bytes; b.insert(b.end() - 4, 0); reseal(b); rejects(b, "trailing bytes are refused"); }
    {   // Rename list 2 ("L3") to "L2": duplicate names.
        auto b = bytes;
        for (size_t i = 6; i + 3 < b.size(); ++i)
            if (b[i] == 2 && b[i + 1] == 'L' && b[i + 2] == '3') { b[i + 2] = '2'; break; }
        reseal(b);
        rejects(b, "duplicate list names are refused");
    }
    rejects({}, "an empty file is refused");
}

void summaryChecks() {
    auto run = [](std::vector<st::Weighted> v, double trim = 10) { return st::summarize(v.data(), v.size(), trim); };
    auto raw = [&](std::initializer_list<double> xs, double trim = 10) {
        std::vector<st::Weighted> v;
        for (double x : xs) v.push_back({x, 1});
        return run(v, trim);
    };

    st::Summary e = raw({1, 2, 3, 4, 5, 6, 7, 8});
    check(e.ok && e.n == 8 && e.median == 4.5 && e.q1 == 2.5 && e.q3 == 6.5 && e.iqr == 4,
          "even n: median 4.5, Q1 2.5, Q3 6.5 (calculator rule)");
    value("even n: mean", e.mean, 4.5);
    value("even n: s", e.s, std::sqrt(6.0));
    value("even n: sigma", e.sigma, std::sqrt(5.25));
    value("even n: se", e.se, std::sqrt(6.0 / 8));
    check(e.sum == 36 && e.sumSq == 204 && e.min == 1 && e.max == 8 && e.range == 7, "sums, min, max, range");
    check(e.modeCount == 0, "all values once: no mode");

    st::Summary o = raw({7, 1, 3, 5, 2, 6, 4});
    check(o.median == 4 && o.q1 == 2 && o.q3 == 6, "odd n: median excluded from the halves");

    st::Summary f = run({{2, 3}, {5, 1}, {9, 2}});   // 2 2 2 5 9 9
    check(f.n == 6 && f.distinct == 3 && f.median == 3.5 && f.q1 == 2 && f.q3 == 9, "value + frequency");
    check(f.modeCount == 1 && f.modes[0] == 2 && f.modeFrequency == 3, "mode with its frequency");
    value("value + frequency: mean", f.mean, 29.0 / 6);

    st::Summary m = raw({1, 1, 2, 2, 3});
    check(m.modeCount == 2 && m.modes[0] == 1 && m.modes[1] == 2, "two modes");

    st::Summary t = raw({1, 2, 3, 4, 100, 5, 6, 7, 8, 9}, 10);
    value("trimmed mean drops 1 value at each end", t.trimmedMean, (2 + 3 + 4 + 5 + 6 + 7 + 8 + 9) / 8.0);

    st::Summary sk = raw({1, 2, 3, 10});
    value("skewness G1", sk.skew, 1.763632614803888, 1e-12);
    value("excess kurtosis G2", sk.kurt, 3.228, 1e-12);

    st::Summary off = raw({1e9 + 1, 1e9 + 2, 1e9 + 3, 1e9 + 10});
    value("skewness unaffected by an offset of 1e9", off.skew, 1.763632614803888, 1e-12);
    value("s unaffected by an offset of 1e9", off.s, sk.s, 1e-15);

    st::Summary one = raw({5});
    check(one.ok && one.n == 1 && std::isnan(one.s) && std::isnan(one.q1) && std::isnan(one.skew) && one.sigma == 0,
          "n = 1: s, quartiles and shape are undefined");
    st::Summary flat = raw({3, 3, 3, 3});
    check(std::isnan(flat.skew) && std::isnan(flat.kurt) && flat.s == 0, "equal values: no shape");
    check(!run({}).ok, "no values: not ok");
    st::Summary bad = run({{1, 2.5}});
    check(!bad.ok && bad.badFrequency, "fractional frequency refused");
    check(!run({{1, -1}}).ok, "negative frequency refused");
    st::Summary zero = run({{1, 0}, {4, 2}});
    check(zero.ok && zero.n == 2 && zero.min == 4, "frequency 0 drops the value");
}

void distributionChecks() {
    value("normalCdf(1.96)", st::normalCdf(1.96), 0.9750021048517795);
    value("normalQuantile(0.975)", st::normalQuantile(0.975), 1.959963984540054);
    value("tIsf(0.025, 10)", st::tIsf(0.025, 10), 2.2281388519862753, 1e-11);
    value("tSf(2, 5)", st::tSf(2, 5), 0.050969739414929174);
    value("tPdf(1, 3)", st::tPdf(1, 3), 0.206748335783172);
    value("chi2Isf(0.05, 3)", st::chi2Isf(0.05, 3), 7.814727903251178, 1e-11);
    value("chi2Quantile(0.025, 10)", st::chi2Quantile(0.025, 10), 3.2469727802368413, 1e-11);
    value("chi2Sf(3.84, 1)", st::chi2Sf(3.84, 1), 0.05004352124870519);
    value("fIsf(0.05, 3, 20)", st::fIsf(0.05, 3, 20), 3.098391212140781, 1e-11);
    value("fSf(4, 2, 10)", st::fSf(4, 2, 10), 0.052922149401344654);
    value("tQuantile(1e-300, 1) = -1/(pi p)", st::tQuantile(1e-300, 1), -1.0 / (3.14159265358979323846 * 1e-300), 1e-11);
    value("fIsf(1e-12, 2, 2) = 1/q - 1", st::fIsf(1e-12, 2, 2), 1e12 - 1, 1e-11);
    check(std::isnan(st::tSf(1, -1)) && std::isnan(st::normalQuantile(1.5)) && std::isnan(st::chi2Cdf(1, 0)),
          "bad parameters give NaN");
    check(st::normalQuantile(0) == -INFINITY && st::chi2Quantile(0, 3) == 0 && st::fIsf(0, 2, 3) == INFINITY,
          "p = 0 ends at the support's edge");
}

void sortChecks() {
    ListStore s;
    const double v[] = {3, kNaN, -1, 3, 2};
    s.setValues(0, v, 5);
    s.setMuted(0, 3, true);   // the second 3
    check(s.sort(0, false) && s.rows(0) == 4 && s.value(0, 0) == -1 && s.value(0, 1) == 2 && s.value(0, 2) == 3 &&
              s.value(0, 3) == 3,
          "sort ascending: blanks dropped, values ordered");
    check(!s.muted(0, 2) && s.muted(0, 3), "sort is stable and the exclusion mark moves with its value");
    check(s.sort(0, true) && s.value(0, 0) == 3 && s.muted(0, 1) && s.value(0, 3) == -1, "sort descending");
    s.setKind(1, ListKind::Categorical);
    const int b = s.addLabel(1, "B"), a = s.addLabel(1, "A"), c = s.addLabel(1, "C");
    s.setCategory(1, 0, c); s.setCategory(1, 1, a); s.setCategory(1, 2, b);
    check(s.sort(1, false) && std::strcmp(s.label(1, static_cast<int>(s.value(1, 0))), "A") == 0 &&
              std::strcmp(s.label(1, static_cast<int>(s.value(1, 2))), "C") == 0,
          "a text list sorts by label");
    const uint32_t rev = s.revision(2);
    check(s.sort(2, false) && s.rows(2) == 0 && s.revision(2) == rev + 1, "sorting an empty list is harmless");
}

// Grouped data: [10,20) 5, [20,30) 12, [30,40) 8, [40,60) 5 (the last class
// twice as wide). References: exact fractions and scipy on the class marks.
void groupedChecks() {
    st::ClassData c[] = {{30, 40, 8, 2}, {10, 20, 5, 0}, {40, 60, 5, 3}, {20, 30, 12, 1}};   // unsorted on purpose
    const st::GroupedSummary g = st::summarizeClasses(c, 4);
    check(g.status == st::GroupedSummary::OK && g.classes == 4, "classes: ok");
    value("classes n", g.moments.n, 30);
    value("classes mean (class marks)", g.moments.mean, 30.166666666666668);
    value("classes s", g.moments.s, 11.179054717095543);
    value("classes sigma", g.moments.sigma, 10.991158062531698);
    value("classes sum", g.moments.sum, 905);
    value("classes sum of squares", g.moments.sumSq, 30925);
    value("classes skewness", g.moments.skew, 0.550402030127401, 1e-10);
    value("classes kurtosis", g.moments.kurt, -0.4823038252030152, 1e-10);
    value("classes median (interpolated)", g.median, 28.333333333333332);
    value("classes Q1 (interpolated)", g.q1, 22.083333333333332);
    value("classes Q3 (interpolated)", g.q3, 36.875);
    value("classes mode (densities)", g.mode, 26.363636363636363);
    check(g.modalLower == 20 && g.modalUpper == 30 && g.min == 10 && g.max == 60 && g.range == 50,
          "classes: modal class, min, max, range");

    st::ClassData overlap[] = {{0, 10, 1, 0}, {5, 15, 1, 1}};
    const st::GroupedSummary o = st::summarizeClasses(overlap, 2);
    check(o.status == st::GroupedSummary::OVERLAP && o.badRow == 1, "classes: overlap reported with its row");
    st::ClassData bad[] = {{0, 10, 1, 0}, {20, 10, 1, 1}};
    check(st::summarizeClasses(bad, 2).status == st::GroupedSummary::BAD_CLASS, "classes: lower >= upper refused");
    st::ClassData frac[] = {{0, 10, 1.5, 4}};
    const st::GroupedSummary fr = st::summarizeClasses(frac, 1);
    check(fr.status == st::GroupedSummary::BAD_FREQUENCY && fr.badRow == 4, "classes: fractional frequency refused");
    st::ClassData zero[] = {{0, 10, 0, 0}};
    check(st::summarizeClasses(zero, 1).status == st::GroupedSummary::EMPTY, "classes: all zero is empty");
    // A single modal class with no touching neighbours: the mode is interpolated against 0 on both sides.
    st::ClassData lone[] = {{0, 10, 4, 0}};
    value("classes: lone class mode is its mark", st::summarizeClasses(lone, 1).mode, 5);

    const st::Summary m = st::summaryFromMoments(12.5, 3.2, 25);
    check(m.ok, "summary only: ok");
    value("summary only sigma", m.sigma, 3.135346870762468);
    value("summary only SE", m.se, 0.64);
    value("summary only sum", m.sum, 312.5);
    value("summary only sum of squares", m.sumSq, 4152.01);
    check(!st::summaryFromMoments(1, 1, 1).ok && !st::summaryFromMoments(1, -1, 5).ok &&
              !st::summaryFromMoments(1, 1, 2.5).ok,
          "summary only: n >= 2 whole and s >= 0");
}

// Formula helpers: build token lists the way the editor does.
using FT = st::FormulaToken;
using FK = st::FormulaKind;
FT num(double v) { FT t; t.kind = FK::Number; t.value = v; return t; }
FT lst(int l) { FT t; t.kind = FK::List; t.list = l; return t; }
FT op(FK k) { FT t; t.kind = k; return t; }
FT fn(st::FormulaFunc f) { FT t; t.kind = FK::Func; t.func = f; return t; }

const double kL1[] = {1, 4, kNaN, 9, 0};
const double kL2[] = {2, -3, 5, 0.5, 2};
double lookup(void*, int list, int row) { return row < 5 ? (list == 0 ? kL1 : kL2)[row] : kNaN; }

st::FormulaError compileOf(std::initializer_list<FT> in, std::vector<FT>& rpn) {
    std::vector<FT> t(in);
    return st::compileFormula(t.data(), t.size(), rpn);
}
double eval(std::initializer_list<FT> in, int row, bool degrees = false) {
    std::vector<FT> rpn;
    if (compileOf(in, rpn) != st::FormulaError::None) return -12345.0;
    return st::evaluateFormula(rpn, row, lookup, nullptr, degrees);
}

void formulaChecks() {
    using F = st::FormulaFunc;
    value("formula L1*1.8+32", eval({lst(0), op(FK::Mul), num(1.8), op(FK::Add), num(32)}, 1), 39.2);
    value("formula L1+L2*2 (precedence)", eval({lst(0), op(FK::Add), lst(1), op(FK::Mul), num(2)}, 1), -2);
    value("formula (L1+L2)*2", eval({op(FK::LParen), lst(0), op(FK::Add), lst(1), op(FK::RParen), op(FK::Mul), num(2)}, 1), 2);
    value("formula -L1^2 = -(L1^2)", eval({op(FK::Sub), lst(0), op(FK::Pow), num(2)}, 1), -16);
    value("formula 2^-1 (unary minus after ^)", eval({num(2), op(FK::Pow), op(FK::Neg), num(1), op(FK::Add), lst(0)}, 0), 1.5);
    value("formula 2^3^2 right-associative", eval({num(2), op(FK::Pow), num(3), op(FK::Pow), num(2), op(FK::Mul), lst(0)}, 0), 512);
    value("formula sqrt L1^2... sqrt takes the power", eval({fn(F::Sqrt), lst(0), op(FK::Pow), num(2)}, 1), 4);
    value("formula sqrt L1 + 1", eval({fn(F::Sqrt), lst(0), op(FK::Add), num(1)}, 1), 3);
    value("formula ln(L1+1)^2 squares the log",
          eval({fn(F::Ln), op(FK::LParen), lst(0), op(FK::Add), num(1), op(FK::RParen), op(FK::Pow), num(2)}, 3),
          std::pow(std::log(10.0), 2));
    value("formula 2L1 implicit times", eval({num(2), lst(0)}, 3), 18);
    value("formula L1(L2) implicit times", eval({lst(0), op(FK::LParen), lst(1), op(FK::RParen)}, 1), -12);
    value("formula log L1", eval({fn(F::Log), lst(0)}, 3), std::log10(9.0));
    value("formula exp, abs", eval({fn(F::Exp), op(FK::LParen), fn(F::Abs), lst(1), op(FK::RParen)}, 1), std::exp(3.0));
    value("formula sin in degrees", eval({fn(F::Sin), op(FK::LParen), lst(0), op(FK::Mul), num(30), op(FK::RParen)}, 0, true), 0.5);
    value("formula L1 - (-) L2 reads as minus", eval({lst(0), op(FK::Neg), lst(1)}, 1), 7);
    check(std::isnan(eval({lst(0), op(FK::Add), num(1)}, 2)), "a blank input row gives a blank");
    check(std::isnan(eval({fn(F::Sqrt), lst(1)}, 1)) && std::isnan(eval({fn(F::Ln), lst(0)}, 4)) &&
              std::isnan(eval({num(1), op(FK::Div), lst(0)}, 4)),
          "sqrt(-3), ln 0 and 1/0 give a blank");
    const double negZero = eval({op(FK::Neg), lst(0)}, 4);
    check(negZero == 0.0 && !std::signbit(negZero), "never -0");

    std::vector<FT> rpn;
    check(compileOf({}, rpn) == st::FormulaError::Empty, "formula: empty");
    check(compileOf({lst(0), op(FK::Add)}, rpn) == st::FormulaError::Syntax, "formula: trailing operator");
    check(compileOf({op(FK::Mul), lst(0)}, rpn) == st::FormulaError::Syntax, "formula: leading x");
    check(compileOf({op(FK::LParen), lst(0)}, rpn) == st::FormulaError::Parentheses &&
              compileOf({lst(0), op(FK::RParen)}, rpn) == st::FormulaError::Parentheses,
          "formula: unpaired parentheses");
    check(compileOf({op(FK::LParen), op(FK::RParen), lst(0)}, rpn) == st::FormulaError::Syntax, "formula: empty ()");
    check(compileOf({num(2), op(FK::Add), num(3)}, rpn) == st::FormulaError::NoList, "formula: no list used");
    check(compileOf({lst(1), op(FK::Add), lst(0), op(FK::Mul), lst(1)}, rpn) == st::FormulaError::None &&
              st::formulaLists(rpn) == std::vector<int>({0, 1}),
          "formula: lists used");
}
}  // namespace

// Phase 2: the numbers behind the graphs, worked out by hand.
void plotChecks() {
    // Nice steps and axes
    value("niceStep 0.13 -> 0.2", st::niceStep(0.13), 0.2);
    value("niceStep 2.1 -> 2.5", st::niceStep(2.1), 2.5);
    value("niceStep 7 -> 10", st::niceStep(7), 10);
    value("niceStep 1 -> 1", st::niceStep(1), 1);
    value("niceStep 0.003 -> 0.005", st::niceStep(0.003), 0.005);
    value("niceStep whole 3.17 -> 5", st::niceStep(3.17, true), 5);
    value("niceStep whole 0.4 -> 1", st::niceStep(0.4, true), 1);
    value("niceStep whole 12 -> 20", st::niceStep(12, true), 20);
    st::Axis a = st::niceAxis(0, 12.5, 6);
    check(a.lo == 0 && a.hi == 12.5 && a.step == 2.5, "niceAxis 0..12.5 in 2.5 steps");
    a = st::niceAxis(-3.2, 47, 5);
    check(a.lo == -20 && a.hi == 60 && a.step == 20, "niceAxis -3.2..47 -> -20..60 by 20");
    a = st::niceAxis(5, 5, 4);
    check(near(a.lo, 4.5) && near(a.hi, 5.5) && a.step == 0.25, "niceAxis of one value widens around it");

    // Histogram of 2 4 4 4 5 5 7 9 12.5: Sturges 5 bins, width 2.1 -> 2.5,
    // start 0; 5 and 12.5 sit on edges and start their bins.
    std::vector<st::Weighted> A = {{2, 1}, {4, 1}, {4, 1}, {4, 1}, {5, 1}, {5, 1}, {7, 1}, {9, 1}, {12.5, 1}};
    double start = -1, width = -1;
    st::autoBins(A.data(), A.size(), start, width);
    check(start == 0 && width == 2.5, "autoBins: start 0, width 2.5");
    st::Histogram h = st::histogram(A.data(), A.size(), start, width);
    const double wantA[] = {1, 3, 3, 1, 0, 1};
    bool okA = h.status == st::Histogram::OK && h.bins == 6 && h.total == 9 && h.maxCount == 3 && h.below == 0;
    for (int i = 0; okA && i < 6; ++i) okA = h.counts[i] == wantA[i];
    check(okA, "histogram counts 1 3 3 1 0 1 (edges start their bin)");
    h = st::histogram(A.data(), A.size(), 3, 2);
    const double wantB[] = {3, 2, 1, 1, 1};
    bool okB = h.status == st::Histogram::OK && h.bins == 5 && h.below == 1 && h.total == 8;
    for (int i = 0; okB && i < 5; ++i) okB = h.counts[i] == wantB[i];
    check(okB, "start 3 width 2: 2 is below the bins, counts 3 2 1 1 1");
    std::vector<st::Weighted> tenth = {{0.3, 1}, {0.1, 1}};
    h = st::histogram(tenth.data(), tenth.size(), 0, 0.1);
    check(h.bins == 4 && h.counts[3] == 1 && h.counts[1] == 1, "0.3 / 0.1 rounding noise still lands in bin 3");
    check(st::histogram(A.data(), A.size(), 0, 0.01).status == st::Histogram::TOO_MANY_BINS, "1250 bins refused");
    check(st::histogram(A.data(), A.size(), 0, 0).status == st::Histogram::BAD_WIDTH &&
              st::histogram(A.data(), A.size(), 0, -1).status == st::Histogram::BAD_WIDTH &&
              st::histogram(A.data(), A.size(), kNaN, 1).status == st::Histogram::BAD_WIDTH,
          "width 0, negative or NaN start refused");
    check(st::histogram(A.data(), A.size(), 20, 1).status == st::Histogram::EMPTY &&
              st::histogram(A.data(), A.size(), 20, 1).below == 9,
          "start above every value: empty, all 9 below");
    std::vector<st::Weighted> C;
    for (int i = 1; i <= 20; ++i) C.push_back({double(i), 1});
    st::autoBins(C.data(), C.size(), start, width);
    check(start == 0 && width == 5, "integers 1..20: whole width 5 from 0");
    h = st::histogram(C.data(), C.size(), start, width);
    check(h.bins == 5 && h.counts[0] == 4 && h.counts[1] == 5 && h.counts[4] == 1, "1..20 in 5s: 4 5 5 5 1");
    std::vector<st::Weighted> one = {{7, 3}};
    st::autoBins(one.data(), one.size(), start, width);
    check(start == 7 && width == 1, "one integer value: width 1 from itself");

    // Box plots. 2 4 4 4 5 5 7 9 12.5: Q1 4, median 5, Q3 8, fences -2 and 14.
    st::BoxPlot b = st::boxPlot(A.data(), A.size(), true);
    check(b.ok && b.q1 == 4 && b.median == 5 && b.q3 == 8 && b.lowFence == -2 && b.highFence == 14 &&
              b.outliers == 0 && b.lowWhisker == 2 && b.highWhisker == 12.5,
          "box: quartiles 4 5 8, no outliers, whiskers 2 and 12.5");
    // -20, 1..9, 50 twice: Q1 2.5, Q3 8.5, fences -6.5 and 17.5.
    std::vector<st::Weighted> B = {{50, 2}, {-20, 1}};
    for (int i = 1; i <= 9; ++i) B.push_back({double(i), 1});
    b = st::boxPlot(B.data(), B.size(), true);
    check(b.ok && b.n == 12 && b.q1 == 2.5 && b.median == 5.5 && b.q3 == 8.5 && b.lowFence == -6.5 &&
              b.highFence == 17.5,
          "box with weights: Q1 2.5, median 5.5, Q3 8.5, fences -6.5 17.5");
    check(b.outliers == 2 && b.outlierCount == 3 && b.outlier[0] == -20 && b.outlier[1] == 50 && b.outlierW[1] == 2 &&
              b.lowWhisker == 1 && b.highWhisker == 9,
          "outliers -20 and 50 (x2), whiskers 1 and 9");
    b = st::boxPlot(B.data(), B.size(), false);
    check(b.ok && b.outliers == 0 && b.lowWhisker == -20 && b.highWhisker == 50, "standard box: whiskers to min and max");
    b = st::boxPlot(one.data(), one.size(), true);
    check(b.ok && b.q1 == 7 && b.q3 == 7 && b.lowWhisker == 7 && b.highWhisker == 7, "one value: a flat box");

    // Classes [10,20) 5, [20,30) 12, [30,40) 8, [40,60) 5 (exact fractions).
    st::ClassData cls[] = {{10, 20, 5, 0}, {20, 30, 12, 1}, {30, 40, 8, 2}, {40, 60, 5, 3}};
    const st::GroupedSummary g = st::summarizeClasses(cls, 4);
    b = st::boxPlotFromClasses(g);
    check(b.ok && !b.modified && b.min == 10 && b.max == 60 && near(b.q1, 265.0 / 12) && near(b.median, 85.0 / 3) &&
              near(b.q3, 36.875),
          "box of classes: 10, 265/12, 85/3, 36.875, 60");

    // Dot-plot stacks of A: 2, 4x3, 5x2, 7, 9, 12.5.
    st::summarize(A.data(), A.size(), 10.0);   // sorts
    st::Stack sk[8];
    const size_t ns = st::stacks(A.data(), A.size(), sk, 8);
    check(ns == 6 && sk[1].x == 4 && sk[1].count == 3 && sk[2].count == 2 && sk[5].x == 12.5, "stacks 2 4x3 5x2 7 9 12.5");
    check(st::stacks(A.data(), A.size(), sk, 2) == 6, "stacks counts past the room it was given");
}

// Leaves of one stem line as a string ("2 4 4 4"), for compact checks.
std::string leavesOf(const st::StemPlot& p, int line) {
    std::string t;
    const st::StemLine& l = p.lines[line];
    for (int i = 0; i < l.count; ++i) {
        if (i) t += ' ';
        t += static_cast<char>('0' + p.leaves[l.first + i]);
    }
    return t;
}

void stemQQChecks() {
    // 2 4 4 4 5 5 7 9 12.5: n 9 allows max(5, ⌈2·3⌉) = 6 lines. The data need
    // tenths (12.5); unit 0.1 would take stems 2..12 (11 lines), so unit 1:
    // stems 0..1, split in halves (3 lines): 0|2444, 0|5579, 1|2 (12.5 is cut).
    std::vector<st::Weighted> A = {{2, 1}, {4, 1}, {4, 1}, {4, 1}, {5, 1}, {5, 1}, {7, 1}, {9, 1}, {12.5, 1}};
    value("autoLeafUnit 2..12.5 -> 1", st::autoLeafUnit(A.data(), A.size()), 1);
    st::StemPlot p = st::stemPlot(A.data(), A.size(), NAN);
    check(p.status == st::StemPlot::OK && p.unit == 1 && p.split == 2 && p.lines.size() == 3 && p.total == 9,
          "stem 2..12.5: unit 1, split, 3 lines");
    check(p.lines.size() == 3 && p.lines[0].stem == 0 && !p.lines[0].high && leavesOf(p, 0) == "2 4 4 4" &&
              p.lines[1].stem == 0 && p.lines[1].high && leavesOf(p, 1) == "5 5 7 9" && p.lines[2].stem == 1 &&
              !p.lines[2].high && leavesOf(p, 2) == "2",
          "stem 2..12.5: 0|2 4 4 4, 0|5 5 7 9, 1|2");
    // Unit 0.1 typed: 11 stems; split would need 22 lines, so not split.
    p = st::stemPlot(A.data(), A.size(), 0.1);
    check(p.status == st::StemPlot::OK && p.split == 1 && p.lines.size() == 11 && p.lines[0].stem == 2 &&
              leavesOf(p, 0) == "0" && p.lines[10].stem == 12 && leavesOf(p, 10) == "5" && p.lines[1].count == 0,
          "stem unit 0.1: 2|0 … 12|5, empty lines kept");
    p = st::stemPlot(A.data(), A.size(), 0.001);
    check(p.status == st::StemPlot::TOO_MANY_LINES, "stem unit 0.001: too many lines");

    // Negative values: −27 −22 −7 −2 0 3 15 18, unit 1, 5 lines (split would need 10 > 6).
    std::vector<st::Weighted> B = {{-27, 1}, {-22, 1}, {-7, 1}, {-2, 1}, {0, 1}, {3, 1}, {15, 1}, {18, 1}};
    p = st::stemPlot(B.data(), B.size(), NAN);
    check(p.status == st::StemPlot::OK && p.unit == 1 && p.split == 1 && p.lines.size() == 5, "stem negatives: 5 lines");
    check(p.lines.size() == 5 && p.lines[0].negative && p.lines[0].stem == 2 && leavesOf(p, 0) == "2 7" &&
              p.lines[1].negative && p.lines[1].stem == 1 && p.lines[1].count == 0 && p.lines[2].negative &&
              p.lines[2].stem == 0 && leavesOf(p, 2) == "2 7" && !p.lines[3].negative && p.lines[3].stem == 0 &&
              leavesOf(p, 3) == "0 3" && p.lines[4].stem == 1 && leavesOf(p, 4) == "5 8",
          "stem negatives: -2|2 7, -1|, -0|2 7, 0|0 3, 1|5 8");

    // Tens: 120 130 150 -> unit 10, one stem 1|2 3 5. Equal values: 0|5 5 5.
    std::vector<st::Weighted> C = {{120, 1}, {130, 1}, {150, 1}};
    p = st::stemPlot(C.data(), C.size(), NAN);
    check(p.status == st::StemPlot::OK && p.unit == 10 && p.split == 1 && p.lines.size() == 1 && p.lines[0].stem == 1 &&
              leavesOf(p, 0) == "2 3 5",
          "stem 120 130 150: unit 10, 1|2 3 5");
    std::vector<st::Weighted> D = {{5, 1}, {5, 1}, {5, 1}};
    p = st::stemPlot(D.data(), D.size(), NAN);
    check(p.status == st::StemPlot::OK && p.unit == 1 && p.split == 1 && p.lines.size() == 1 && leavesOf(p, 0) == "5 5 5",
          "stem 5 5 5: 0|5 5 5");
    // Frequencies repeat leaves: 3 (×2), 14 -> split: 0|3 3, 0|, 1|4.
    std::vector<st::Weighted> E = {{3, 2}, {14, 1}};
    p = st::stemPlot(E.data(), E.size(), NAN);
    check(p.status == st::StemPlot::OK && p.split == 2 && p.lines.size() == 3 && leavesOf(p, 0) == "3 3" &&
              p.lines[1].count == 0 && leavesOf(p, 2) == "4",
          "stem frequencies: 0|3 3, 0|, 1|4");
    // 0.3 / 0.1 is 2.9999999999999996: still leaf 3.
    std::vector<st::Weighted> F = {{0.3, 1}, {0.7, 1}, {1.1, 1}};
    p = st::stemPlot(F.data(), F.size(), NAN);
    check(p.status == st::StemPlot::OK && near(p.unit, 0.1) && p.split == 2 && p.lines.size() == 3 &&
              leavesOf(p, 0) == "3" && leavesOf(p, 1) == "7" && leavesOf(p, 2) == "1",
          "stem 0.3 0.7 1.1: unit 0.1, leaves 3 | 7 | 1");

    // Normal Q-Q (Blom), references from scipy.stats.norm.ppf((i - 0.375) / (n + 0.25)).
    st::QQPlot q = st::normalQQ(A.data(), A.size());
    check(q.status == st::QQPlot::OK && q.n == 9, "QQ 9 points");
    value("QQ z1", q.z[0], -1.49415490862, 1e-10);
    value("QQ z4", q.z[3], -0.27439148786, 1e-10);
    check(std::fabs(q.z[4]) < 1e-12, "QQ middle z is 0");
    value("QQ r", q.r, 0.931944660505, 1e-10);
    value("QQ sd", q.sd, 3.20156211872, 1e-10);
    std::vector<st::Weighted> Aw = {{2, 1}, {4, 3}, {5, 2}, {7, 1}, {9, 1}, {12.5, 1}};
    q = st::normalQQ(Aw.data(), Aw.size());
    check(q.n == 9 && q.x[1] == 4 && q.x[3] == 4 && q.x[4] == 5, "QQ frequencies expand to copies");
    value("QQ r with frequencies", q.r, 0.931944660505, 1e-10);
    q = st::normalQQ(B.data(), B.size());
    value("QQ negatives z1", q.z[0], -1.43420015969, 1e-10);
    value("QQ negatives r", q.r, 0.978036047833, 1e-10);
    q = st::normalQQ(D.data(), D.size());
    check(q.status == st::QQPlot::OK && std::isnan(q.r) && q.sd == 0, "QQ equal values: r undefined");
    std::vector<st::Weighted> G = {{1, 1001}};
    q = st::normalQQ(G.data(), G.size());
    check(q.status == st::QQPlot::TOO_MANY, "QQ over 1000 points refused");
}

std::vector<st::Weighted> ones(std::initializer_list<double> xs) {
    std::vector<st::Weighted> v;
    for (double x : xs) v.push_back({x, 1});
    std::sort(v.begin(), v.end(), [](const st::Weighted& a, const st::Weighted& b) { return a.x < b.x; });
    return v;
}

void testChecks() {
    // References: scipy.stats.shapiro, kstest(x, 'norm', (mean, s)) for D,
    // and the Dallal–Wilkinson formula (statsmodels' pval_lf) for its p.
    struct Case { const char* name; std::vector<st::Weighted> x; double w, pW, d, pD; bool above; };
    std::vector<double> dv;
    for (int i = 0; i < 30; ++i) dv.push_back(std::round(std::exp(3.0 * i / 29) * 1000) / 1000);
    std::vector<st::Weighted> D;
    for (double x : dv) D.push_back({x, 1});
    const Case cases[] = {
        {"A n=9", ones({2, 4, 4, 4, 5, 5, 7, 9, 12.5}), 0.879437754953, 0.154894907647, 0.26934647078, 0.058769560285, false},
        {"n=3", ones({1, 2, 4}), 0.964285714286, 0.636886845029, NAN, NAN, false},
        {"n=5", ones({3.1, 2.2, 5.9, 4.4, 1.0}), 0.988892754472, 0.975672629664, 0.145982643058, 0.1, true},
        {"n=11", ones({148, 154, 158, 160, 161, 162, 166, 170, 182, 195, 236}), 0.788814694863, 0.0067038140619,
         0.259215357149, 0.0374076218, false},
        {"n=30 exp", D, 0.863058199155, 0.00117828127582, 0.160210929156, 0.0478141492828, false},
        {"n=12 skewed", ones({1, 1, 1, 1, 2, 2, 3, 10, 20, 40, 80, 160}), 0.624230227251, 0.000172118417607,
         0.305709564126, 0.00283304181021, false},
    };
    for (const Case& c : cases) {
        const st::Normality r = st::normality(c.x.data(), c.x.size());
        char name[80];
        std::snprintf(name, sizeof name, "Shapiro-Wilk W %s", c.name);
        value(name, r.w, c.w, 1e-9);
        std::snprintf(name, sizeof name, "Shapiro-Wilk p %s", c.name);
        value(name, r.pW, c.pW, 1e-7);
        if (std::isnan(c.d)) {
            std::snprintf(name, sizeof name, "Lilliefors needs n >= 5 (%s)", c.name);
            check(!r.lfOk, name);
            continue;
        }
        std::snprintf(name, sizeof name, "Lilliefors D %s", c.name);
        value(name, r.d, c.d, 1e-9);
        std::snprintf(name, sizeof name, "Lilliefors p %s", c.name);
        if (c.above) check(r.pDAbove && r.pD == 0.1, name);
        else { value(name, r.pD, c.pD, 1e-9); check(!r.pDAbove, "Lilliefors p below 0.10 is not capped"); }
    }
    // Frequencies are copies: 4 (×3) and 5 (×2) give the same as listing them.
    std::vector<st::Weighted> Aw = {{2, 1}, {4, 3}, {5, 2}, {7, 1}, {9, 1}, {12.5, 1}};
    st::Normality r = st::normality(Aw.data(), Aw.size());
    value("Shapiro-Wilk W with frequencies", r.w, 0.879437754953, 1e-9);
    std::vector<st::Weighted> same = ones({5, 5, 5, 5, 5});
    r = st::normality(same.data(), same.size());
    check(!r.swOk && !r.lfOk, "normality of equal values: not defined");
    std::vector<st::Weighted> big = {{1, 3000}, {2, 2001}};
    r = st::normality(big.data(), big.size());
    check(!r.swOk && !r.lfOk, "normality over 5000 values: not run");

    // Levene (median) and Bartlett: scipy.stats.levene / bartlett.
    std::vector<st::Weighted> A = ones({2, 4, 5, 7, 12.5}), T = ones({4, 4, 5, 9}), G = ones({1, 3, 8, 9, 15});
    const st::Weighted* g2[] = {A.data(), T.data()};
    const size_t n2[] = {A.size(), T.size()};
    st::Homogeneity h = st::homogeneity(g2, n2, 2);
    check(h.ok && h.bartlettOk && h.k == 2 && h.n == 9 && h.df1 == 1 && h.df2 == 7, "homogeneity of 2 groups");
    value("Levene W 2 groups", h.levene, 0.489082969432, 1e-9);
    value("Levene p 2 groups", h.leveneP, 0.506902597166, 1e-9);
    value("Bartlett T 2 groups", h.bartlett, 0.741522750256, 1e-9);
    value("Bartlett p 2 groups", h.bartlettP, 0.389173523155, 1e-9);
    const st::Weighted* g3[] = {A.data(), T.data(), G.data()};
    const size_t n3[] = {A.size(), T.size(), G.size()};
    h = st::homogeneity(g3, n3, 3);
    value("Levene W 3 groups", h.levene, 0.857679764556, 1e-9);
    value("Levene p 3 groups", h.leveneP, 0.450663332615, 1e-9);
    value("Bartlett T 3 groups", h.bartlett, 1.8474871951, 1e-9);
    value("Bartlett p 3 groups", h.bartlettP, 0.397029935224, 1e-9);
    // A group of one value takes no part; with it, still 2 groups.
    std::vector<st::Weighted> one = ones({42});
    const st::Weighted* gx[] = {A.data(), one.data(), T.data()};
    const size_t nx[] = {A.size(), one.size(), T.size()};
    h = st::homogeneity(gx, nx, 3);
    check(h.k == 2 && near(h.levene, 0.489082969432, 1e-9), "a one-value group is left out");
    // A constant group: Levene still runs, Bartlett cannot.
    std::vector<st::Weighted> flat = ones({3, 3, 3});
    const st::Weighted* gf[] = {A.data(), flat.data()};
    const size_t nf[] = {A.size(), flat.size()};
    h = st::homogeneity(gf, nf, 2);
    check(h.ok && !h.bartlettOk, "constant group: Levene only");

    // Correlation: scipy.stats.pearsonr / spearmanr, numpy.cov.
    struct CCase { const char* name; std::vector<st::Pair> p; double n, r, pR, rho, pRho, sxy, sig; };
    auto pairs = [](std::initializer_list<double> xs, std::initializer_list<double> ys) {
        std::vector<st::Pair> v;
        auto a = xs.begin();
        for (double yv : ys) v.push_back({*a++, yv, 1});
        return v;
    };
    const CCase cc[] = {
        {"5 pairs", pairs({1, 2, 3, 4, 5}, {2, 5, 10, 17, 26}), 5, 0.981104910252, 0.00310901310869, 1, 0, 15, 12},
        {"9 pairs ties", pairs({2, 4, 4, 4, 5, 5, 7, 9, 12.5}, {3, 1, 4, 1, 5, 9, 2, 6, 5}), 9, 0.308070458511,
         0.419944567977, 0.545109563534, 0.129063822298, 2.5625, 2.27777777778},
        {"falling", pairs({10, 20, 30, 40, 50, 60}, {60, 52, 41, 40, 22, 10}), 6, -0.979476703786, 0.000627486266716, -1,
         0, -341, -284.166666667},
        {"frequencies", {{1, 2, 2}, {2, 1, 1}, {3, 4, 1}, {4, 3, 3}}, 7, 0.636396103068, 0.124374291514, 0.647058823529,
         0.116208738447, 0.857142857143, 0.734693877551},
        {"ties both", pairs({1, 2, 2, 3, 4, 4, 4, 5}, {1, 3, 2, 2, 5, 4, 4, 6}), 8, 0.914257827408, 0.00147627935778,
         0.925626545314, 0.000971960210153, 2.08928571429, 1.828125},
    };
    for (const CCase& k : cc) {
        const st::Correlation c = st::correlate(k.p.data(), k.p.size());
        char name[80];
        std::snprintf(name, sizeof name, "correlation %s: n, r, rho", k.name);
        check(c.ok && c.rOk && c.n == k.n, name);
        std::snprintf(name, sizeof name, "Pearson r %s", k.name);
        value(name, c.r, k.r, 1e-10);
        std::snprintf(name, sizeof name, "Pearson p %s", k.name);
        value(name, c.pR, k.pR, 1e-8);
        std::snprintf(name, sizeof name, "Spearman rho %s", k.name);
        value(name, c.rho, k.rho, 1e-10);
        std::snprintf(name, sizeof name, "Spearman p %s", k.name);
        if (k.pRho == 0) check(c.pRho < 1e-10, name);
        else value(name, c.pRho, k.pRho, 1e-8);
        std::snprintf(name, sizeof name, "covariances %s", k.name);
        check(near(c.sxy, k.sxy, 1e-10) && near(c.sigmaXY, k.sig, 1e-10), name);
    }
    std::vector<st::Pair> level = pairs({1, 2, 3}, {4, 4, 4});
    st::Correlation c = st::correlate(level.data(), level.size());
    check(c.ok && !c.rOk && c.sxy == 0, "constant y: covariance 0, no r");
    std::vector<st::Pair> two = pairs({1, 2}, {3, 5});
    c = st::correlate(two.data(), two.size());
    check(c.rOk && near(c.r, 1) && std::isnan(c.pR), "two pairs: r = 1, no p");
}

// Phase 4A: tests and intervals against scipy.stats (ttest_1samp, ttest_ind,
// ttest_rel with confidence_interval; the z, proportion, chi-square and F
// formulas on scipy's distributions). Generated by gen4a.py.
void inferenceChecks() {
    { const st::Inference r = st::tMean(5.35, 0.4503966505838412, 8, 5, st::Tail::TWO, 0.05);
      check(r.ok, "1-sample t two-sided: ok");
      value("1-sample t two-sided: stat", r.stat, 2.197950389679656, 1e-9);
      value("1-sample t two-sided: p", r.p, 0.06392412293886501, 1e-9);
      value("1-sample t two-sided: df1", r.df1, 7.0, 1e-9);
      value("1-sample t two-sided: lo", r.lo, 4.973458977079962, 1e-9);
      value("1-sample t two-sided: hi", r.hi, 5.7265410229200375, 1e-9);
      value("1-sample t two-sided: critHi", r.critHi, 2.364624251592784, 1e-9);
      value("1-sample t two-sided: critLo", r.critLo, -2.364624251592784, 1e-9);
    }
    { const st::Inference r = st::tMean2(5.35, 0.4503966505838412, 8, 4.58, 0.3645392830531283, 10, true, st::Tail::TWO, 0.05);
      check(r.ok, "2-sample t pooled two-sided: ok");
      value("2-sample t pooled two-sided: stat", r.stat, 4.014584353296311, 1e-9);
      value("2-sample t pooled two-sided: p", r.p, 0.0010008662110758506, 1e-9);
      value("2-sample t pooled two-sided: df1", r.df1, 16.0, 1e-9);
      value("2-sample t pooled two-sided: lo", r.lo, 0.36340072676263746, 1e-9);
      value("2-sample t pooled two-sided: hi", r.hi, 1.1765992732373616, 1e-9);
    }
    { const st::Inference r = st::tMean2(5.35, 0.4503966505838412, 8, 4.58, 0.3645392830531283, 10, false, st::Tail::TWO, 0.05);
      check(r.ok, "2-sample t Welch two-sided: ok");
      value("2-sample t Welch two-sided: stat", r.stat, 3.9168620125847466, 1e-9);
      value("2-sample t Welch two-sided: p", r.p, 0.0016756301626253143, 1e-9);
      value("2-sample t Welch two-sided: df1", r.df1, 13.397574967966651, 1e-9);
      value("2-sample t Welch two-sided: lo", r.lo, 0.34657947837115566, 1e-9);
      value("2-sample t Welch two-sided: hi", r.hi, 1.1934205216288434, 1e-9);
    }
    { const st::Inference r = st::tMean(-6.8375, 0.6323143431644016, 8, 0, st::Tail::TWO, 0.05);
      check(r.ok, "paired t two-sided: ok");
      value("paired t two-sided: stat", r.stat, -30.58505737615989, 1e-9);
      value("paired t two-sided: p", r.p, 1.0307096269544029e-08, 1e-9);
      value("paired t two-sided: lo", r.lo, -7.366128019931989, 1e-9);
      value("paired t two-sided: hi", r.hi, -6.3088719800680115, 1e-9);
    }
    { const st::Inference r = st::zMean(5.35, 0.5, 8, 5, st::Tail::TWO, 0.05);
      check(r.ok, "1-sample z two-sided: ok");
      value("1-sample z two-sided: stat", r.stat, 1.9798989873223312, 1e-9);
      value("1-sample z two-sided: p", r.p, 0.047714880237351376, 1e-9);
      value("1-sample z two-sided: lo", r.lo, 5.00352404391258, 1e-9);
      value("1-sample z two-sided: hi", r.hi, 5.696475956087419, 1e-9);
      value("1-sample z two-sided: se", r.se, 0.17677669529663687, 1e-9);
    }
    { const st::Inference r = st::zMean2(5.35, 0.5, 8, 4.58, 0.4, 10, st::Tail::TWO, 0.05);
      check(r.ok, "2-sample z two-sided: ok");
      value("2-sample z two-sided: stat", r.stat, 3.5423365379574165, 1e-9);
      value("2-sample z two-sided: p", r.p, 0.0003965991400154382, 1e-9);
      value("2-sample z two-sided: lo", r.lo, 0.34396135236601144, 1e-9);
      value("2-sample z two-sided: hi", r.hi, 1.1960386476339877, 1e-9);
    }
    { const st::Inference r = st::zProp(38, 60, 0.5, st::Tail::TWO, 0.05);
      check(r.ok, "1-proportion z two-sided: ok");
      value("1-proportion z two-sided: stat", r.stat, 2.065591117977289, 1e-9);
      value("1-proportion z two-sided: p", r.p, 0.03886710381241724, 1e-9);
      value("1-proportion z two-sided: lo", r.lo, 0.5113994643771961, 1e-9);
      value("1-proportion z two-sided: hi", r.hi, 0.7552672022894705, 1e-9);
      value("1-proportion z two-sided: estimate", r.estimate, 0.6333333333333333, 1e-9);
    }
    { const st::Inference r = st::zProp2(45, 80, 30, 75, st::Tail::TWO, 0.05);
      check(r.ok, "2-proportion z two-sided: ok");
      value("2-proportion z two-sided: stat", r.stat, 2.0231086846731685, 1e-9);
      value("2-proportion z two-sided: p", r.p, 0.0430619433595326, 1e-9);
      value("2-proportion z two-sided: lo", r.lo, 0.007227156883725633, 1e-9);
      value("2-proportion z two-sided: hi", r.hi, 0.3177728431162743, 1e-9);
      value("2-proportion z two-sided: pooled", r.pooled, 0.4838709677419355, 1e-9);
    }
    { const st::Inference r = st::chi2Var(0.4503966505838412, 8, 0.3, st::Tail::TWO, 0.05);
      check(r.ok, "chi2 variance two-sided: ok");
      value("chi2 variance two-sided: stat", r.stat, 15.77777777777777, 1e-9);
      value("chi2 variance two-sided: p", r.p, 0.0544519960839324, 1e-9);
      value("chi2 variance two-sided: lo", r.lo, 0.08867925460252056, 1e-9);
      value("chi2 variance two-sided: hi", r.hi, 0.8403017323689025, 1e-9);
    }
    { const st::Inference r = st::fVar2(0.4503966505838412, 8, 0.3645392830531283, 10, st::Tail::TWO, 0.05);
      check(r.ok, "F variances two-sided: ok");
      value("F variances two-sided: stat", r.stat, 1.5265169612995702, 1e-9);
      value("F variances two-sided: p", r.p, 0.5429984887433463, 1e-9);
      value("F variances two-sided: lo", r.lo, 0.3637121750952292, 1e-9);
      value("F variances two-sided: hi", r.hi, 7.362722687706782, 1e-9);
      value("F variances two-sided: critLo", r.critLo, 0.20733049797574601, 1e-9);
      value("F variances two-sided: critHi", r.critHi, 4.197046636945515, 1e-9);
    }
    { const st::Inference r = st::tMean(5.35, 0.4503966505838412, 8, 5, st::Tail::LESS, 0.05);
      check(r.ok, "1-sample t less: ok");
      value("1-sample t less: stat", r.stat, 2.197950389679656, 1e-9);
      value("1-sample t less: p", r.p, 0.9680379385305675, 1e-9);
      value("1-sample t less: df1", r.df1, 7.0, 1e-9);
      check(r.lo == -INFINITY, "1-sample t less: lo infinite");
      value("1-sample t less: hi", r.hi, 5.651691300629468, 1e-9);
      value("1-sample t less: critLo", r.critLo, -1.8945786050900066, 1e-9);
    }
    { const st::Inference r = st::tMean2(5.35, 0.4503966505838412, 8, 4.58, 0.3645392830531283, 10, true, st::Tail::LESS, 0.05);
      check(r.ok, "2-sample t pooled less: ok");
      value("2-sample t pooled less: stat", r.stat, 4.014584353296311, 1e-9);
      value("2-sample t pooled less: p", r.p, 0.9994995668944621, 1e-9);
      value("2-sample t pooled less: df1", r.df1, 16.0, 1e-9);
      check(r.lo == -INFINITY, "2-sample t pooled less: lo infinite");
      value("2-sample t pooled less: hi", r.hi, 1.1048616724490796, 1e-9);
    }
    { const st::Inference r = st::tMean2(5.35, 0.4503966505838412, 8, 4.58, 0.3645392830531283, 10, false, st::Tail::LESS, 0.05);
      check(r.ok, "2-sample t Welch less: ok");
      value("2-sample t Welch less: stat", r.stat, 3.9168620125847466, 1e-9);
      value("2-sample t Welch less: p", r.p, 0.9991621849186874, 1e-9);
      value("2-sample t Welch less: df1", r.df1, 13.397574967966651, 1e-9);
      check(r.lo == -INFINITY, "2-sample t Welch less: lo infinite");
      value("2-sample t Welch less: hi", r.hi, 1.1173522700225809, 1e-9);
    }
    { const st::Inference r = st::tMean(-6.8375, 0.6323143431644016, 8, 0, st::Tail::LESS, 0.05);
      check(r.ok, "paired t less: ok");
      value("paired t less: stat", r.stat, -30.58505737615989, 1e-9);
      value("paired t less: p", r.p, 5.1535481347720145e-09, 1e-9);
      check(r.lo == -INFINITY, "paired t less: lo infinite");
      value("paired t less: hi", r.hi, -6.4139539182326235, 1e-9);
    }
    { const st::Inference r = st::zMean(5.35, 0.5, 8, 5, st::Tail::LESS, 0.05);
      check(r.ok, "1-sample z less: ok");
      value("1-sample z less: stat", r.stat, 1.9798989873223312, 1e-9);
      value("1-sample z less: p", r.p, 0.9761425598813243, 1e-9);
      check(r.lo == -INFINITY, "1-sample z less: lo infinite");
      value("1-sample z less: hi", r.hi, 5.640771788419168, 1e-9);
      value("1-sample z less: se", r.se, 0.17677669529663687, 1e-9);
    }
    { const st::Inference r = st::zMean2(5.35, 0.5, 8, 4.58, 0.4, 10, st::Tail::LESS, 0.05);
      check(r.ok, "2-sample z less: ok");
      value("2-sample z less: stat", r.stat, 3.5423365379574165, 1e-9);
      value("2-sample z less: p", r.p, 0.9998017004299923, 1e-9);
      check(r.lo == -INFINITY, "2-sample z less: lo infinite");
      value("2-sample z less: hi", r.hi, 1.1275429040073486, 1e-9);
    }
    { const st::Inference r = st::zProp(38, 60, 0.5, st::Tail::LESS, 0.05);
      check(r.ok, "1-proportion z less: ok");
      value("1-proportion z less: stat", r.stat, 2.065591117977289, 1e-9);
      value("1-proportion z less: p", r.p, 0.9805664480937913, 1e-9);
      check(r.lo == -INFINITY, "1-proportion z less: lo infinite");
      value("1-proportion z less: hi", r.hi, 0.7356634619391373, 1e-9);
      value("1-proportion z less: estimate", r.estimate, 0.6333333333333333, 1e-9);
    }
    { const st::Inference r = st::zProp2(45, 80, 30, 75, st::Tail::LESS, 0.05);
      check(r.ok, "2-proportion z less: ok");
      value("2-proportion z less: stat", r.stat, 2.0231086846731685, 1e-9);
      value("2-proportion z less: p", r.p, 0.9784690283202337, 1e-9);
      check(r.lo == -INFINITY, "2-proportion z less: lo infinite");
      value("2-proportion z less: hi", r.hi, 0.2928090777082855, 1e-9);
      value("2-proportion z less: pooled", r.pooled, 0.4838709677419355, 1e-9);
    }
    { const st::Inference r = st::chi2Var(0.4503966505838412, 8, 0.3, st::Tail::LESS, 0.05);
      check(r.ok, "chi2 variance less: ok");
      value("chi2 variance less: stat", r.stat, 15.77777777777777, 1e-9);
      value("chi2 variance less: p", r.p, 0.9727740019580338, 1e-9);
      value("chi2 variance less: lo", r.lo, 0.0, 1e-9);
      value("chi2 variance less: hi", r.hi, 0.6551780097473492, 1e-9);
    }
    { const st::Inference r = st::fVar2(0.4503966505838412, 8, 0.3645392830531283, 10, st::Tail::LESS, 0.05);
      check(r.ok, "F variances less: ok");
      value("F variances less: stat", r.stat, 1.5265169612995702, 1e-9);
      value("F variances less: p", r.p, 0.728500755628327, 1e-9);
      value("F variances less: lo", r.lo, 0.0, 1e-9);
      value("F variances less: hi", r.hi, 5.612506289112155, 1e-9);
      value("F variances less: critLo", r.critLo, 0.27198489991198754, 1e-9);
    }
    { const st::Inference r = st::tMean(5.35, 0.4503966505838412, 8, 5, st::Tail::GREATER, 0.05);
      check(r.ok, "1-sample t greater: ok");
      value("1-sample t greater: stat", r.stat, 2.197950389679656, 1e-9);
      value("1-sample t greater: p", r.p, 0.03196206146943251, 1e-9);
      value("1-sample t greater: df1", r.df1, 7.0, 1e-9);
      value("1-sample t greater: lo", r.lo, 5.048308699370532, 1e-9);
      check(r.hi == INFINITY, "1-sample t greater: hi infinite");
      value("1-sample t greater: critHi", r.critHi, 1.8945786050900066, 1e-9);
    }
    { const st::Inference r = st::tMean2(5.35, 0.4503966505838412, 8, 4.58, 0.3645392830531283, 10, true, st::Tail::GREATER, 0.05);
      check(r.ok, "2-sample t pooled greater: ok");
      value("2-sample t pooled greater: stat", r.stat, 4.014584353296311, 1e-9);
      value("2-sample t pooled greater: p", r.p, 0.0005004331055379253, 1e-9);
      value("2-sample t pooled greater: df1", r.df1, 16.0, 1e-9);
      value("2-sample t pooled greater: lo", r.lo, 0.4351383275509194, 1e-9);
      check(r.hi == INFINITY, "2-sample t pooled greater: hi infinite");
    }
    { const st::Inference r = st::tMean2(5.35, 0.4503966505838412, 8, 4.58, 0.3645392830531283, 10, false, st::Tail::GREATER, 0.05);
      check(r.ok, "2-sample t Welch greater: ok");
      value("2-sample t Welch greater: stat", r.stat, 3.9168620125847466, 1e-9);
      value("2-sample t Welch greater: p", r.p, 0.0008378150813126571, 1e-9);
      value("2-sample t Welch greater: df1", r.df1, 13.397574967966651, 1e-9);
      value("2-sample t Welch greater: lo", r.lo, 0.4226477299774183, 1e-9);
      check(r.hi == INFINITY, "2-sample t Welch greater: hi infinite");
    }
    { const st::Inference r = st::tMean(-6.8375, 0.6323143431644016, 8, 0, st::Tail::GREATER, 0.05);
      check(r.ok, "paired t greater: ok");
      value("paired t greater: stat", r.stat, -30.58505737615989, 1e-9);
      value("paired t greater: p", r.p, 0.9999999948464519, 1e-9);
      value("paired t greater: lo", r.lo, -7.261046081767377, 1e-9);
      check(r.hi == INFINITY, "paired t greater: hi infinite");
    }
    { const st::Inference r = st::zMean(5.35, 0.5, 8, 5, st::Tail::GREATER, 0.05);
      check(r.ok, "1-sample z greater: ok");
      value("1-sample z greater: stat", r.stat, 1.9798989873223312, 1e-9);
      value("1-sample z greater: p", r.p, 0.023857440118675688, 1e-9);
      value("1-sample z greater: lo", r.lo, 5.059228211580831, 1e-9);
      check(r.hi == INFINITY, "1-sample z greater: hi infinite");
      value("1-sample z greater: se", r.se, 0.17677669529663687, 1e-9);
    }
    { const st::Inference r = st::zMean2(5.35, 0.5, 8, 4.58, 0.4, 10, st::Tail::GREATER, 0.05);
      check(r.ok, "2-sample z greater: ok");
      value("2-sample z greater: stat", r.stat, 3.5423365379574165, 1e-9);
      value("2-sample z greater: p", r.p, 0.0001982995700077191, 1e-9);
      value("2-sample z greater: lo", r.lo, 0.4124570959926506, 1e-9);
      check(r.hi == INFINITY, "2-sample z greater: hi infinite");
    }
    { const st::Inference r = st::zProp(38, 60, 0.5, st::Tail::GREATER, 0.05);
      check(r.ok, "1-proportion z greater: ok");
      value("1-proportion z greater: stat", r.stat, 2.065591117977289, 1e-9);
      value("1-proportion z greater: p", r.p, 0.01943355190620862, 1e-9);
      value("1-proportion z greater: lo", r.lo, 0.5310032047275293, 1e-9);
      check(r.hi == INFINITY, "1-proportion z greater: hi infinite");
      value("1-proportion z greater: estimate", r.estimate, 0.6333333333333333, 1e-9);
    }
    { const st::Inference r = st::zProp2(45, 80, 30, 75, st::Tail::GREATER, 0.05);
      check(r.ok, "2-proportion z greater: ok");
      value("2-proportion z greater: stat", r.stat, 2.0231086846731685, 1e-9);
      value("2-proportion z greater: p", r.p, 0.0215309716797663, 1e-9);
      value("2-proportion z greater: lo", r.lo, 0.03219092229171444, 1e-9);
      check(r.hi == INFINITY, "2-proportion z greater: hi infinite");
      value("2-proportion z greater: pooled", r.pooled, 0.4838709677419355, 1e-9);
    }
    { const st::Inference r = st::chi2Var(0.4503966505838412, 8, 0.3, st::Tail::GREATER, 0.05);
      check(r.ok, "chi2 variance greater: ok");
      value("chi2 variance greater: stat", r.stat, 15.77777777777777, 1e-9);
      value("chi2 variance greater: p", r.p, 0.0272259980419662, 1e-9);
      value("chi2 variance greater: lo", r.lo, 0.10094446736448172, 1e-9);
      check(r.hi == INFINITY, "chi2 variance greater: hi infinite");
    }
    { const st::Inference r = st::fVar2(0.4503966505838412, 8, 0.3645392830531283, 10, st::Tail::GREATER, 0.05);
      check(r.ok, "F variances greater: ok");
      value("F variances greater: stat", r.stat, 1.5265169612995702, 1e-9);
      value("F variances greater: p", r.p, 0.27149924437167317, 1e-9);
      value("F variances greater: lo", r.lo, 0.46359999707769534, 1e-9);
      check(r.hi == INFINITY, "F variances greater: hi infinite");
      value("F variances greater: critHi", r.critHi, 3.29274583891712, 1e-9);
    }
    { const st::Inference r = st::tMean(10.05, 0.11180339887498908, 5, 0, st::Tail::TWO, 0.01);
      check(r.ok, "far t: ok");
      value("far t: stat", r.stat, 201.00000000000074, 1e-9);
      value("far t: p", r.p, 3.6753217113943524e-09, 1e-9);
    }
    // Inputs that cannot give a test.
    check(!st::tMean(5, 1, 1, 0, st::Tail::TWO, 0.05).ok, "t needs n >= 2");
    check(!st::tMean(5, 0, 8, 0, st::Tail::TWO, 0.05).ok, "t needs s > 0");
    check(!st::zMean(5, 1, 8, 0, st::Tail::TWO, 0).ok && !st::zMean(5, 1, 8, 0, st::Tail::TWO, 1).ok,
          "alpha must be inside (0, 1)");
    check(!st::zProp(61, 60, 0.5, st::Tail::TWO, 0.05).ok, "x above n");
    check(!st::zProp(3.5, 60, 0.5, st::Tail::TWO, 0.05).ok, "x not whole");
    check(!st::zProp(30, 60, 1, st::Tail::TWO, 0.05).ok, "p0 must be inside (0, 1)");
    check(!st::zProp2(0, 10, 0, 12, st::Tail::TWO, 0.05).ok, "two proportions with no successes at all");
    check(!st::tMean2(5, 0, 4, 5, 0, 4, false, st::Tail::TWO, 0.05).ok, "two samples without spread");
    check(!st::chi2Var(1, 1, 1, st::Tail::TWO, 0.05).ok, "chi-square variance needs n >= 2");
    check(!st::fVar2(1, 5, 0, 5, st::Tail::TWO, 0.05).ok, "F needs s2 > 0");
    {   // a proportion of 0: the interval collapses to 0, the test still runs
        const st::Inference r = st::zProp(0, 20, 0.3, st::Tail::TWO, 0.05);
        check(r.ok && r.lo == 0 && r.hi == 0 && r.p < 0.01, "a proportion of zero");
    }
}

void countChecks() {
    {
        const double o[] = {18.0, 22.0, 30.0, 30.0};
        double e[4], c[4];
        const st::Inference r = st::chi2Fit(o, nullptr, 4, 0.05, e, c);
        check(r.ok && r.df1 == 3, "fit 0: ok, df");
        value("fit 0: chi2", r.stat, 4.32, 1e-11);
        value("fit 0: p", r.p, 0.22891886433610517, 1e-9);
        value("fit 0: crit", r.critHi, 7.814727903251178, 1e-9);
        value("fit 0: E0", e[0], 25.0, 1e-12);
        value("fit 0: contrib0", c[0], 1.96, 1e-9);
        value("fit 0: E1", e[1], 25.0, 1e-12);
        value("fit 0: contrib1", c[1], 0.36, 1e-9);
        value("fit 0: E2", e[2], 25.0, 1e-12);
        value("fit 0: contrib2", c[2], 1.0, 1e-9);
        value("fit 0: E3", e[3], 25.0, 1e-12);
        value("fit 0: contrib3", c[3], 1.0, 1e-9);
    }
    {
        const double o[] = {18.0, 22.0, 30.0, 30.0};
        const double w[] = {0.1, 0.2, 0.3, 0.4};
        double e[4], c[4];
        const st::Inference r = st::chi2Fit(o, w, 4, 0.05, e, c);
        check(r.ok && r.df1 == 3, "fit 1: ok, df");
        value("fit 1: chi2", r.stat, 9.100000000000001, 1e-11);
        value("fit 1: p", r.p, 0.027990457932157074, 1e-9);
        value("fit 1: crit", r.critHi, 7.814727903251178, 1e-9);
        value("fit 1: E0", e[0], 10.0, 1e-12);
        value("fit 1: contrib0", c[0], 6.4, 1e-9);
        value("fit 1: E1", e[1], 20.0, 1e-12);
        value("fit 1: contrib1", c[1], 0.2, 1e-9);
        value("fit 1: E2", e[2], 30.0, 1e-12);
        value("fit 1: contrib2", c[2], 0.0, 1e-9);
        value("fit 1: E3", e[3], 40.0, 1e-12);
        value("fit 1: contrib3", c[3], 2.5, 1e-9);
    }
    {
        const double o[] = {5.0, 0.0, 7.0, 12.0, 3.0};
        const double w[] = {1.0, 2.0, 2.0, 3.0, 2.0};
        double e[5], c[5];
        const st::Inference r = st::chi2Fit(o, w, 5, 0.05, e, c);
        check(r.ok && r.df1 == 4, "fit 2: ok, df");
        value("fit 2: chi2", r.stat, 10.777777777777779, 1e-11);
        value("fit 2: p", r.p, 0.029178343132689955, 1e-9);
        value("fit 2: crit", r.critHi, 9.487729036781158, 1e-9);
        value("fit 2: E0", e[0], 2.7, 1e-12);
        value("fit 2: contrib0", c[0], 1.9592592592592588, 1e-9);
        value("fit 2: E1", e[1], 5.4, 1e-12);
        value("fit 2: contrib1", c[1], 5.4, 1e-9);
        value("fit 2: E2", e[2], 5.4, 1e-12);
        value("fit 2: contrib2", c[2], 0.4740740740740738, 1e-9);
        value("fit 2: E3", e[3], 8.1, 1e-12);
        value("fit 2: contrib3", c[3], 1.8777777777777782, 1e-9);
        value("fit 2: E4", e[4], 5.4, 1e-12);
        value("fit 2: contrib4", c[4], 1.0666666666666669, 1e-9);
    }
    {
        const double o[] = {50.0, 50.0};
        double e[2], c[2];
        const st::Inference r = st::chi2Fit(o, nullptr, 2, 0.05, e, c);
        check(r.ok && r.df1 == 1, "fit 3: ok, df");
        value("fit 3: chi2", r.stat, 0.0, 1e-11);
        value("fit 3: p", r.p, 1.0, 1e-9);
        value("fit 3: crit", r.critHi, 3.8414588206941285, 1e-9);
        value("fit 3: E0", e[0], 50.0, 1e-12);
        value("fit 3: contrib0", c[0], 0.0, 1e-9);
        value("fit 3: E1", e[1], 50.0, 1e-12);
        value("fit 3: contrib1", c[1], 0.0, 1e-9);
    }
    {
        const double o[] = {12.0, 5.0, 7.0, 9.0, 3.0, 8.0};
        double e[6], c[6];
        const st::Inference r = st::chi2Table(o, 3, 2, 0.05, e, c);
        check(r.ok && r.df1 == 2, "table 0: ok, df");
        value("table 0: chi2", r.stat, 5.4050802139037435, 1e-11);
        value("table 0: p", r.p, 0.06703502017597888, 1e-9);
        value("table 0: E0", e[0], 8.5, 1e-12);
        value("table 0: E1", e[1], 8.5, 1e-12);
        value("table 0: E2", e[2], 8.0, 1e-12);
        value("table 0: E3", e[3], 8.0, 1e-12);
        value("table 0: E4", e[4], 5.5, 1e-12);
        value("table 0: E5", e[5], 5.5, 1e-12);
    }
    {
        const double o[] = {10.0, 20.0, 30.0, 20.0, 20.0, 20.0};
        double e[6], c[6];
        const st::Inference r = st::chi2Table(o, 2, 3, 0.05, e, c);
        check(r.ok && r.df1 == 2, "table 1: ok, df");
        value("table 1: chi2", r.stat, 5.333333333333334, 1e-11);
        value("table 1: p", r.p, 0.0694834512228015, 1e-9);
        value("table 1: E0", e[0], 15.0, 1e-12);
        value("table 1: E1", e[1], 20.0, 1e-12);
        value("table 1: E2", e[2], 25.0, 1e-12);
        value("table 1: E3", e[3], 15.0, 1e-12);
        value("table 1: E4", e[4], 20.0, 1e-12);
        value("table 1: E5", e[5], 25.0, 1e-12);
    }
    {
        const double o[] = {3.0, 7.0, 9.0, 2.0};
        double e[4], c[4];
        const st::Inference r = st::chi2Table(o, 2, 2, 0.05, e, c);
        check(r.ok && r.df1 == 1, "table 2: ok, df");
        value("table 2: chi2", r.stat, 5.743181818181819, 1e-11);
        value("table 2: p", r.p, 0.016552780261048484, 1e-9);
        value("table 2: E0", e[0], 5.714285714285714, 1e-12);
        value("table 2: E1", e[1], 4.285714285714286, 1e-12);
        value("table 2: E2", e[2], 6.285714285714286, 1e-12);
        value("table 2: E3", e[3], 4.714285714285714, 1e-12);
    }
    {
        const double o[] = {25.0, 15.0, 10.0, 5.0, 10.0, 20.0, 15.0, 30.0, 5.0, 5.0, 10.0, 10.0};
        double e[12], c[12];
        const st::Inference r = st::chi2Table(o, 3, 4, 0.05, e, c);
        check(r.ok && r.df1 == 6, "table 3: ok, df");
        value("table 3: chi2", r.stat, 28.550264550264547, 1e-11);
        value("table 3: p", r.p, 7.399222760464846e-05, 1e-9);
        value("table 3: E0", e[0], 13.75, 1e-12);
        value("table 3: E1", e[1], 13.75, 1e-12);
        value("table 3: E2", e[2], 12.03125, 1e-12);
        value("table 3: E3", e[3], 15.46875, 1e-12);
        value("table 3: E4", e[4], 18.75, 1e-12);
        value("table 3: E5", e[5], 18.75, 1e-12);
        value("table 3: E6", e[6], 16.40625, 1e-12);
        value("table 3: E7", e[7], 21.09375, 1e-12);
        value("table 3: E8", e[8], 7.5, 1e-12);
        value("table 3: E9", e[9], 7.5, 1e-12);
        value("table 3: E10", e[10], 6.5625, 1e-12);
        value("table 3: E11", e[11], 8.4375, 1e-12);
    }
    { const st::Inference r = st::fisherExact(3, 7, 9, 2, st::Tail::TWO, 0.05);
      value("fisher 0 two-sided: p", r.p, 0.02997312285237981, 1e-9);
      value("fisher 0 two-sided: OR", r.estimate, 0.09523809523809523, 1e-12); }
    { const st::Inference r = st::fisherExact(3, 7, 9, 2, st::Tail::LESS, 0.05);
      value("fisher 0 less: p", r.p, 0.024172422005239336, 1e-9);
      value("fisher 0 less: OR", r.estimate, 0.09523809523809523, 1e-12); }
    { const st::Inference r = st::fisherExact(3, 7, 9, 2, st::Tail::GREATER, 0.05);
      value("fisher 0 greater: p", r.p, 0.9982819038546593, 1e-9);
      value("fisher 0 greater: OR", r.estimate, 0.09523809523809523, 1e-12); }
    { const st::Inference r = st::fisherExact(8, 2, 1, 5, st::Tail::TWO, 0.05);
      value("fisher 1 two-sided: p", r.p, 0.034965034965034975, 1e-9);
      value("fisher 1 two-sided: OR", r.estimate, 20.0, 1e-12); }
    { const st::Inference r = st::fisherExact(8, 2, 1, 5, st::Tail::LESS, 0.05);
      value("fisher 1 less: p", r.p, 0.9991258741258742, 1e-9);
      value("fisher 1 less: OR", r.estimate, 20.0, 1e-12); }
    { const st::Inference r = st::fisherExact(8, 2, 1, 5, st::Tail::GREATER, 0.05);
      value("fisher 1 greater: p", r.p, 0.024475524475524483, 1e-9);
      value("fisher 1 greater: OR", r.estimate, 20.0, 1e-12); }
    { const st::Inference r = st::fisherExact(10, 10, 10, 10, st::Tail::TWO, 0.05);
      value("fisher 2 two-sided: p", r.p, 1.0, 1e-9);
      value("fisher 2 two-sided: OR", r.estimate, 1.0, 1e-12); }
    { const st::Inference r = st::fisherExact(10, 10, 10, 10, st::Tail::LESS, 0.05);
      value("fisher 2 less: p", r.p, 0.6238144327180455, 1e-9);
      value("fisher 2 less: OR", r.estimate, 1.0, 1e-12); }
    { const st::Inference r = st::fisherExact(10, 10, 10, 10, st::Tail::GREATER, 0.05);
      value("fisher 2 greater: p", r.p, 0.6238144327180455, 1e-9);
      value("fisher 2 greater: OR", r.estimate, 1.0, 1e-12); }
    { const st::Inference r = st::fisherExact(0, 5, 6, 0, st::Tail::TWO, 0.05);
      value("fisher 3 two-sided: p", r.p, 0.0021645021645021645, 1e-9);
      value("fisher 3 two-sided: OR", r.estimate, 0.0, 1e-12); }
    { const st::Inference r = st::fisherExact(0, 5, 6, 0, st::Tail::LESS, 0.05);
      value("fisher 3 less: p", r.p, 0.0021645021645021645, 1e-9);
      value("fisher 3 less: OR", r.estimate, 0.0, 1e-12); }
    { const st::Inference r = st::fisherExact(0, 5, 6, 0, st::Tail::GREATER, 0.05);
      value("fisher 3 greater: p", r.p, 1.0, 1e-9);
      value("fisher 3 greater: OR", r.estimate, 0.0, 1e-12); }
    { const st::Inference r = st::fisherExact(12, 30, 25, 18, st::Tail::TWO, 0.05);
      value("fisher 4 two-sided: p", r.p, 0.008542952119004818, 1e-9);
      value("fisher 4 two-sided: OR", r.estimate, 0.288, 1e-12); }
    { const st::Inference r = st::fisherExact(12, 30, 25, 18, st::Tail::LESS, 0.05);
      value("fisher 4 less: p", r.p, 0.005457587428898143, 1e-9);
      value("fisher 4 less: OR", r.estimate, 0.288, 1e-12); }
    { const st::Inference r = st::fisherExact(12, 30, 25, 18, st::Tail::GREATER, 0.05);
      value("fisher 4 greater: p", r.p, 0.9986226356818232, 1e-9);
      value("fisher 4 greater: OR", r.estimate, 0.288, 1e-12); }
    { const st::Inference r = st::fisherExact(1, 0, 0, 1, st::Tail::TWO, 0.05);
      value("fisher 5 two-sided: p", r.p, 1.0, 1e-9);
      check(std::isinf(r.estimate), "fisher 5 two-sided: OR infinite"); }
    { const st::Inference r = st::fisherExact(1, 0, 0, 1, st::Tail::LESS, 0.05);
      value("fisher 5 less: p", r.p, 1.0, 1e-9);
      check(std::isinf(r.estimate), "fisher 5 less: OR infinite"); }
    { const st::Inference r = st::fisherExact(1, 0, 0, 1, st::Tail::GREATER, 0.05);
      value("fisher 5 greater: p", r.p, 0.5, 1e-9);
      check(std::isinf(r.estimate), "fisher 5 greater: OR infinite"); }
    {
        // Invalid inputs.
        const double neg[] = {3, -1, 4};
        const double zero[] = {0, 0, 0};
        const double frac[] = {1.5, 2, 3};
        const double w0[] = {1, 0, 1};
        double e[6], c[6];
        check(!st::chi2Fit(neg, nullptr, 3, 0.05, e, c).ok, "fit: negative count rejected");
        check(!st::chi2Fit(zero, nullptr, 3, 0.05, e, c).ok, "fit: zero total rejected");
        check(!st::chi2Fit(frac, w0, 3, 0.05, e, c).ok, "fit: zero expected rejected");
        check(!st::chi2Fit(frac, nullptr, 1, 0.05, e, c).ok, "fit: one category rejected");
        const double emptyRow[] = {0, 0, 3, 4};
        check(!st::chi2Table(emptyRow, 2, 2, 0.05, e, c).ok, "table: empty row rejected");
        const double negT[] = {1, -2, 3, 4};
        check(!st::chi2Table(negT, 2, 2, 0.05, e, c).ok, "table: negative cell rejected");
        check(!st::chi2Table(negT, 1, 4, 0.05, e, c).ok, "table: one row rejected");
        check(!st::fisherExact(0, 0, 0, 0, st::Tail::TWO, 0.05).ok, "fisher: empty table rejected");
        check(!st::fisherExact(-1, 2, 3, 4, st::Tail::TWO, 0.05).ok, "fisher: negative cell rejected");
        check(!st::fisherExact(1.5, 2, 3, 4, st::Tail::TWO, 0.05).ok, "fisher: fractional cell rejected");
    }
}

void anovaChecks() {
    {
        const st::GroupStat g[] = {{5, 27.4, 2.701851217221259}, {6, 33.333333333333336, 2.160246899469287}, {4, 24.25, 2.217355782608345}};
        st::AnovaRow rows[3];
        const st::Inference r = st::anova1(g, 3, 0.05, rows);
        check(r.ok && r.df1 == 2 && r.df2 == 12, "anova1 0: ok, df");
        value("anova1 0: F", r.stat, 19.23061679464948, 1e-11);
        value("anova1 0: p", r.p, 0.00018085907158415956, 1e-9);
        value("anova1 0: SSB", rows[0].ss, 215.65000000000015, 1e-11);
        value("anova1 0: SSW", rows[1].ss, 67.28333333333333, 1e-11);
        value("anova1 0: MSE", rows[1].ms, 5.606944444444444, 1e-11);
        value("anova1 0: SST", rows[2].ss, 282.9333333333335, 1e-11);
        value("anova1 0: crit", r.critHi, 3.8852938346523924, 1e-9);
        st::Comparison c[3];
        check(st::comparePairs(st::PostHoc::TUKEY, g, 3, rows[1].ms, rows[1].df, 0.05, c, 3) == 3, "tukey 0: pairs");
        check(c[0].i == 0 && c[0].j == 1, "tukey 0: pair order 0");
        value("tukey 0: diff 0-1", c[0].diff, -5.933333333333337, 1e-11);
        value("tukey 0: p 0-1", c[0].p, 0.0036343341002671448, 1e-7);
        value("tukey 0: lo 0-1", c[0].lo, -9.75860666319941, 1e-8);
        value("tukey 0: hi 0-1", c[0].hi, -2.1080600034672634, 1e-8);
        check(c[1].i == 0 && c[1].j == 2, "tukey 0: pair order 1");
        value("tukey 0: diff 0-2", c[1].diff, 3.1499999999999986, 1e-11);
        value("tukey 0: p 0-2", c[1].p, 0.1588038153647362, 1e-7);
        value("tukey 0: lo 0-2", c[1].lo, -1.0877273781902286, 1e-8);
        value("tukey 0: hi 0-2", c[1].hi, 7.387727378190226, 1e-8);
        check(c[2].i == 1 && c[2].j == 2, "tukey 0: pair order 2");
        value("tukey 0: diff 1-2", c[2].diff, 9.083333333333336, 1e-11);
        value("tukey 0: p 1-2", c[2].p, 0.00018558910723676103, 1e-7);
        value("tukey 0: lo 1-2", c[2].lo, 5.005578262416045, 1e-8);
        value("tukey 0: hi 1-2", c[2].hi, 13.161088404250627, 1e-8);
        check(st::comparePairs(st::PostHoc::BONFERRONI, g, 3, rows[1].ms, rows[1].df, 0.05, c, 3) == 3, "bonferroni 0: pairs");
        value("bonferroni 0: t 0-1", c[0].stat, 4.1380897513672785, 1e-11);
        value("bonferroni 0: p 0-1", c[0].p, 0.004126504609046975, 1e-9);
        value("bonferroni 0: lo 0-1", c[0].lo, -9.918636068357916, 1e-9);
        value("bonferroni 0: t 0-2", c[1].stat, 1.9830842733165799, 1e-11);
        value("bonferroni 0: p 0-2", c[1].p, 0.2121621191220192, 1e-9);
        value("bonferroni 0: lo 0-2", c[1].lo, -1.2650117009236936, 1e-9);
        value("bonferroni 0: t 1-2", c[2].stat, 5.942753907320454, 1e-11);
        value("bonferroni 0: p 1-2", c[2].p, 0.00020367212896219746, 1e-9);
        value("bonferroni 0: lo 1-2", c[2].lo, 4.834986343327267, 1e-9);
    }
    {
        const st::GroupStat g[] = {{4, 5.35, 0.4203173404306162}, {4, 6.424999999999999, 0.40311288741492757}, {4, 5.075, 0.22173557826083456}, {4, 6.025, 0.2499999999999998}};
        st::AnovaRow rows[3];
        const st::Inference r = st::anova1(g, 4, 0.05, rows);
        check(r.ok && r.df1 == 3 && r.df2 == 12, "anova1 1: ok, df");
        value("anova1 1: F", r.stat, 13.521256931608145, 1e-11);
        value("anova1 1: p", r.p, 0.00037228237527100084, 1e-9);
        value("anova1 1: SSB", rows[0].ss, 4.571874999999995, 1e-11);
        value("anova1 1: SSW", rows[1].ss, 1.3524999999999994, 1e-11);
        value("anova1 1: MSE", rows[1].ms, 0.11270833333333329, 1e-11);
        value("anova1 1: SST", rows[2].ss, 5.924374999999994, 1e-11);
        value("anova1 1: crit", r.critHi, 3.490294819497605, 1e-9);
        st::Comparison c[6];
        check(st::comparePairs(st::PostHoc::TUKEY, g, 4, rows[1].ms, rows[1].df, 0.05, c, 6) == 6, "tukey 1: pairs");
        check(c[0].i == 0 && c[0].j == 1, "tukey 1: pair order 0");
        value("tukey 1: diff 0-1", c[0].diff, -1.0749999999999993, 1e-11);
        value("tukey 1: p 0-1", c[0].p, 0.0033358330630303135, 1e-7);
        value("tukey 1: lo 0-1", c[0].lo, -1.7797884037589924, 1e-8);
        value("tukey 1: hi 0-1", c[0].hi, -0.3702115962410063, 1e-8);
        check(c[1].i == 0 && c[1].j == 2, "tukey 1: pair order 1");
        value("tukey 1: diff 0-2", c[1].diff, 0.27499999999999947, 1e-11);
        value("tukey 1: p 0-2", c[1].p, 0.662534247668383, 1e-7);
        value("tukey 1: lo 0-2", c[1].lo, -0.4297884037589935, 1e-8);
        value("tukey 1: hi 0-2", c[1].hi, 0.9797884037589925, 1e-8);
        check(c[2].i == 0 && c[2].j == 3, "tukey 1: pair order 2");
        value("tukey 1: diff 0-3", c[2].diff, -0.6750000000000007, 1e-11);
        value("tukey 1: p 0-3", c[2].p, 0.06203493862713605, 1e-7);
        value("tukey 1: lo 0-3", c[2].lo, -1.3797884037589938, 1e-8);
        value("tukey 1: hi 0-3", c[2].hi, 0.029788403758992277, 1e-8);
        check(c[3].i == 1 && c[3].j == 2, "tukey 1: pair order 3");
        value("tukey 1: diff 1-2", c[3].diff, 1.3499999999999988, 1e-11);
        value("tukey 1: p 1-2", c[3].p, 0.0005070386073149358, 1e-7);
        value("tukey 1: lo 1-2", c[3].lo, 0.6452115962410058, 1e-8);
        value("tukey 1: hi 1-2", c[3].hi, 2.054788403758992, 1e-8);
        check(c[4].i == 1 && c[4].j == 3, "tukey 1: pair order 4");
        value("tukey 1: diff 1-3", c[4].diff, 0.3999999999999986, 1e-11);
        value("tukey 1: p 1-3", c[4].p, 0.372413663494236, 1e-7);
        value("tukey 1: lo 1-3", c[4].lo, -0.3047884037589944, 1e-8);
        value("tukey 1: hi 1-3", c[4].hi, 1.1047884037589917, 1e-8);
        check(c[5].i == 2 && c[5].j == 3, "tukey 1: pair order 5");
        value("tukey 1: diff 2-3", c[5].diff, -0.9500000000000002, 1e-11);
        value("tukey 1: p 2-3", c[5].p, 0.008235100111932292, 1e-7);
        value("tukey 1: lo 2-3", c[5].lo, -1.6547884037589933, 1e-8);
        value("tukey 1: hi 2-3", c[5].hi, -0.2452115962410072, 1e-8);
        check(st::comparePairs(st::PostHoc::BONFERRONI, g, 4, rows[1].ms, rows[1].df, 0.05, c, 6) == 6, "bonferroni 1: pairs");
        value("bonferroni 1: t 0-1", c[0].stat, 4.52840694957114, 1e-11);
        value("bonferroni 1: p 0-1", c[0].p, 0.004149743967467669, 1e-9);
        value("bonferroni 1: lo 0-1", c[0].lo, -1.8234160430642365, 1e-9);
        value("bonferroni 1: t 0-2", c[1].stat, 1.158429684774011, 1e-11);
        value("bonferroni 1: p 0-2", c[1].p, 1.0, 1e-9);
        value("bonferroni 1: lo 0-2", c[1].lo, -0.4734160430642377, 1e-9);
        value("bonferroni 1: t 0-3", c[2].stat, 2.8434183171725813, 1e-11);
        value("bonferroni 1: p 0-3", c[2].p, 0.08881502547057889, 1e-9);
        value("bonferroni 1: lo 0-3", c[2].lo, -1.423416043064238, 1e-9);
        value("bonferroni 1: t 1-2", c[3].stat, 5.686836634345151, 1e-11);
        value("bonferroni 1: p 1-2", c[3].p, 0.0006072655911596016, 1e-9);
        value("bonferroni 1: lo 1-2", c[3].lo, 0.6015839569357616, 1e-9);
        value("bonferroni 1: t 1-3", c[4].stat, 1.6849886323985588, 1e-11);
        value("bonferroni 1: p 1-3", c[4].p, 0.7067847111273914, 1e-9);
        value("bonferroni 1: lo 1-3", c[4].lo, -0.34841604306423857, 1e-9);
        value("bonferroni 1: t 2-3", c[5].stat, 4.001848001946592, 1e-11);
        value("bonferroni 1: p 2-3", c[5].p, 0.010535089176994096, 1e-9);
        value("bonferroni 1: lo 2-3", c[5].lo, -1.6984160430642374, 1e-9);
    }
    {
        const st::GroupStat g[] = {{3, 2.0, 1.0}, {3, 3.0, 1.0}};
        st::AnovaRow rows[3];
        const st::Inference r = st::anova1(g, 2, 0.05, rows);
        check(r.ok && r.df1 == 1 && r.df2 == 4, "anova1 2: ok, df");
        value("anova1 2: F", r.stat, 1.5, 1e-11);
        value("anova1 2: p", r.p, 0.28786413472669053, 1e-9);
        value("anova1 2: SSB", rows[0].ss, 1.5, 1e-11);
        value("anova1 2: SSW", rows[1].ss, 4.0, 1e-11);
        value("anova1 2: MSE", rows[1].ms, 1.0, 1e-11);
        value("anova1 2: SST", rows[2].ss, 5.5, 1e-11);
        value("anova1 2: crit", r.critHi, 7.708647422176786, 1e-9);
        st::Comparison c[1];
        check(st::comparePairs(st::PostHoc::TUKEY, g, 2, rows[1].ms, rows[1].df, 0.05, c, 1) == 1, "tukey 2: pairs");
        check(c[0].i == 0 && c[0].j == 1, "tukey 2: pair order 0");
        value("tukey 2: diff 0-1", c[0].diff, -1.0, 1e-11);
        value("tukey 2: p 0-1", c[0].p, 0.2878641347266905, 1e-7);
        value("tukey 2: lo 0-1", c[0].lo, -3.266957935527518, 1e-8);
        value("tukey 2: hi 0-1", c[0].hi, 1.2669579355275178, 1e-8);
        check(st::comparePairs(st::PostHoc::BONFERRONI, g, 2, rows[1].ms, rows[1].df, 0.05, c, 1) == 1, "bonferroni 2: pairs");
        value("bonferroni 2: t 0-1", c[0].stat, 1.224744871391589, 1e-11);
        value("bonferroni 2: p 0-1", c[0].p, 0.28786413472669053, 1e-9);
        value("bonferroni 2: lo 0-1", c[0].lo, -3.2669579355275196, 1e-9);
    }
    {
        const st::GroupStat g[] = {{2, 11.0, 1.4142135623730951}, {5, 14.6, 1.140175425099138}, {1, 9.0, NAN}, {3, 12.0, 1.0}};
        st::AnovaRow rows[3];
        const st::Inference r = st::anova1(g, 4, 0.05, rows);
        check(r.ok && r.df1 == 3 && r.df2 == 7, "anova1 3: ok, df");
        value("anova1 3: F", r.stat, 9.886693017127804, 1e-11);
        value("anova1 3: p", r.p, 0.006534214633741503, 1e-9);
        value("anova1 3: SSB", rows[0].ss, 38.98181818181817, 1e-11);
        value("anova1 3: SSW", rows[1].ss, 9.2, 1e-11);
        value("anova1 3: MSE", rows[1].ms, 1.3142857142857143, 1e-11);
        value("anova1 3: SST", rows[2].ss, 48.18181818181817, 1e-11);
        value("anova1 3: crit", r.critHi, 4.346831399907816, 1e-9);
        st::Comparison c[6];
        check(st::comparePairs(st::PostHoc::TUKEY, g, 4, rows[1].ms, rows[1].df, 0.05, c, 6) == 6, "tukey 3: pairs");
        check(c[0].i == 0 && c[0].j == 1, "tukey 3: pair order 0");
        value("tukey 3: diff 0-1", c[0].diff, -3.5999999999999996, 1e-11);
        value("tukey 3: p 0-1", c[0].p, 0.028462862525352794, 1e-7);
        value("tukey 3: lo 0-1", c[0].lo, -6.77499563461094, 1e-8);
        value("tukey 3: hi 0-1", c[0].hi, -0.4250043653890594, 1e-8);
        check(c[1].i == 0 && c[1].j == 2, "tukey 3: pair order 1");
        value("tukey 3: diff 0-2", c[1].diff, 2.0, 1e-11);
        value("tukey 3: p 0-2", c[1].p, 0.5241866437902374, 1e-7);
        value("tukey 3: lo 0-2", c[1].lo, -2.647717707142137, 1e-8);
        value("tukey 3: hi 0-2", c[1].hi, 6.647717707142137, 1e-8);
        check(c[2].i == 0 && c[2].j == 3, "tukey 3: pair order 2");
        value("tukey 3: diff 0-3", c[2].diff, -1.0, 1e-11);
        value("tukey 3: p 0-3", c[2].p, 0.7776146963850212, 1e-7);
        value("tukey 3: lo 0-3", c[2].lo, -4.4642042444664245, 1e-8);
        value("tukey 3: hi 0-3", c[2].hi, 2.464204244466425, 1e-8);
        check(c[3].i == 1 && c[3].j == 2, "tukey 3: pair order 3");
        value("tukey 3: diff 1-2", c[3].diff, 5.6, 1e-11);
        value("tukey 3: p 1-2", c[3].p, 0.012128416787110297, 1e-7);
        value("tukey 3: lo 1-2", c[3].lo, 1.4429549066402885, 1e-8);
        value("tukey 3: hi 1-2", c[3].hi, 9.75704509335971, 1e-8);
        check(c[4].i == 1 && c[4].j == 3, "tukey 3: pair order 4");
        value("tukey 3: diff 1-3", c[4].diff, 2.5999999999999996, 1e-11);
        value("tukey 3: p 1-3", c[4].p, 0.06522310714553803, 1e-7);
        value("tukey 3: lo 1-3", c[4].lo, -0.17136339557314084, 1e-8);
        value("tukey 3: hi 1-3", c[4].hi, 5.37136339557314, 1e-8);
        check(c[5].i == 2 && c[5].j == 3, "tukey 3: pair order 5");
        value("tukey 3: diff 2-3", c[5].diff, -3.0, 1e-11);
        value("tukey 3: p 2-3", c[5].p, 0.1953755566342057, 1e-7);
        value("tukey 3: lo 2-3", c[5].lo, -7.381910277014662, 1e-8);
        value("tukey 3: hi 2-3", c[5].hi, 1.3819102770146623, 1e-8);
        check(st::comparePairs(st::PostHoc::BONFERRONI, g, 4, rows[1].ms, rows[1].df, 0.05, c, 6) == 6, "bonferroni 3: pairs");
        value("bonferroni 3: t 0-1", c[0].stat, 3.7532594530273458, 1e-11);
        value("bonferroni 3: p 0-1", c[0].p, 0.04282564593672008, 1e-9);
        value("bonferroni 3: lo 0-1", c[0].lo, -7.087343969380205, 1e-9);
        value("bonferroni 3: t 0-2", c[1].stat, 1.4244246232238393, 1e-11);
        value("bonferroni 3: p 0-2", c[1].p, 1.0, 1e-9);
        value("bonferroni 3: lo 0-2", c[1].lo, -3.104948851172156, 1e-9);
        value("bonferroni 3: t 0-3", c[2].stat, 0.9555330859059091, 1e-11);
        value("bonferroni 3: p 0-3", c[2].p, 1.0, 1e-9);
        value("bonferroni 3: lo 0-3", c[2].lo, -4.805004217626799, 1e-9);
        value("bonferroni 3: t 1-2", c[3].stat, 4.459154400894242, 1e-11);
        value("bonferroni 3: p 1-2", c[3].p, 0.0176342700093697, 1e-9);
        value("bonferroni 3: lo 1-2", c[3].lo, 1.0339949388478402, 1e-9);
        value("bonferroni 3: t 1-3", c[4].stat, 3.1054825291942043, 1e-11);
        value("bonferroni 3: p 1-3", c[4].p, 0.1031380339833673, 1e-9);
        value("bonferroni 3: lo 1-3", c[4].lo, -0.44400337410143953, 1e-9);
        value("bonferroni 3: t 2-3", c[5].stat, 2.266245698334007, 1e-11);
        value("bonferroni 3: p 2-3", c[5].p, 0.3467794393454547, 1e-9);
        value("bonferroni 3: lo 2-3", c[5].lo, -7.812991933699076, 1e-9);
    }
    value("range cdf q=3.5 k=3 df=12", st::rangeCdf(3.5, 3, 12), 0.9300045147248165, 1e-10);
    value("range sf q=3.5 k=3 df=12", st::rangeSf(3.5, 3, 12), 0.06999548527518351, 1e-8);
    value("range cdf q=2.1 k=4 df=20", st::rangeCdf(2.1, 4, 20), 0.5354601977322994, 1e-10);
    value("range sf q=2.1 k=4 df=20", st::rangeSf(2.1, 4, 20), 0.46453980226770064, 1e-8);
    value("range cdf q=4.9 k=6 df=10", st::rangeCdf(4.9, 6, 10), 0.9493495003563225, 1e-10);
    value("range sf q=4.9 k=6 df=10", st::rangeSf(4.9, 6, 10), 0.050650499643677516, 1e-8);
    value("range cdf q=1.2 k=2 df=5", st::rangeCdf(1.2, 2, 5), 0.5651253729040124, 1e-10);
    value("range sf q=1.2 k=2 df=5", st::rangeSf(1.2, 2, 5), 0.43487462709598756, 1e-8);
    value("range cdf q=6.0 k=10 df=30", st::rangeCdf(6.0, 10, 30), 0.9935927204777955, 1e-10);
    value("range sf q=6.0 k=10 df=30", st::rangeSf(6.0, 10, 30), 0.006407279522204545, 1e-8);
    value("range cdf q=3.0 k=5 df=2", st::rangeCdf(3.0, 5, 2), 0.5575690795646314, 1e-10);
    value("range sf q=3.0 k=5 df=2", st::rangeSf(3.0, 5, 2), 0.4424309204353686, 1e-8);
    value("range cdf q=8.0 k=3 df=1", st::rangeCdf(8.0, 3, 1), 0.8335574758799944, 1e-10);
    value("range sf q=8.0 k=3 df=1", st::rangeSf(8.0, 3, 1), 0.1664425241200056, 1e-8);
    value("range cdf q=2.5 k=8 df=1000", st::rangeCdf(2.5, 8, 1000), 0.35781289669021243, 1e-10);
    value("range sf q=2.5 k=8 df=1000", st::rangeSf(2.5, 8, 1000), 0.6421871033097876, 1e-8);
    value("range quantile p=0.95 k=3 df=12", st::rangeQuantile(0.95, 3, 12), 3.772928965726961, 1e-9);
    value("range quantile p=0.95 k=5 df=20", st::rangeQuantile(0.95, 5, 20), 4.231856748997477, 1e-9);
    value("range quantile p=0.99 k=4 df=10", st::rangeQuantile(0.99, 4, 10), 5.768591433537475, 1e-9);
    value("range quantile p=0.9 k=10 df=60", st::rangeQuantile(0.9, 10, 60), 4.253941735825002, 1e-9);
    value("range quantile p=0.95 k=2 df=1", st::rangeQuantile(0.95, 2, 1), 17.969287064187434, 1e-9);
    value("range quantile p=0.95 k=20 df=5", st::rangeQuantile(0.95, 20, 5), 8.208037996648015, 1e-9);
    {
        const double y[] = {10.0, 10.6, 9.5, 8.2, 9.1, 8.0, 11.1, 13.7, 10.0, 9.8, 12.0, 11.7, 13.2, 11.1, 12.9, 14.4, 10.3, 12.1};
        const int a[] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2};
        const int b[] = {0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1};
        const st::Anova2 r = st::anova2(y, a, b, 18, 3, 2);
        check(r.status == st::Anova2::OK && r.r == 3 && r.interaction == true, "anova2 0: ok");
        value("anova2 0: SS a", r.a.ss, 30.269999999999996, 1e-10);
        check(r.a.df == 2, "anova2 0: df a");
        value("anova2 0: F a", r.a.f, 8.112864800476476, 1e-10);
        value("anova2 0: p a", r.a.p, 0.005904952601362361, 1e-9);
        value("anova2 0: SS b", r.b.ss, 2.347222222222217, 1e-10);
        check(r.b.df == 1, "anova2 0: df b");
        value("anova2 0: F b", r.b.f, 1.2581893984514567, 1e-10);
        value("anova2 0: p b", r.b.p, 0.28393824835778386, 1e-9);
        value("anova2 0: SS ab", r.ab.ss, 1.8011111111111187, 1e-10);
        check(r.ab.df == 2, "anova2 0: df ab");
        value("anova2 0: F ab", r.ab.f, 0.4827278141751064, 1e-10);
        value("anova2 0: p ab", r.ab.p, 0.6285803159545988, 1e-9);
        value("anova2 0: SSE", r.error.ss, 22.38666666666666, 1e-10);
        check(r.error.df == 12, "anova2 0: df error");
        value("anova2 0: SST", r.total.ss, 56.80500000000001, 1e-10);
    }
    {
        const double y[] = {4.1, 5.0, 6.2, 5.5, 3.9, 4.4, 5.8, 5.1, 4.6, 5.6, 6.9, 6.0};
        const int a[] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2};
        const int b[] = {0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3};
        const st::Anova2 r = st::anova2(y, a, b, 12, 3, 4);
        check(r.status == st::Anova2::OK && r.r == 1 && r.interaction == false, "anova2 1: ok");
        value("anova2 1: SS a", r.a.ss, 1.9216666666666655, 1e-10);
        check(r.a.df == 2, "anova2 1: df a");
        value("anova2 1: F a", r.a.f, 67.8235294117648, 1e-10);
        value("anova2 1: p a", r.a.p, 7.600305816811816e-05, 1e-9);
        value("anova2 1: SS b", r.b.ss, 7.042499999999999, 1e-10);
        check(r.b.df == 3, "anova2 1: df b");
        value("anova2 1: F b", r.b.f, 165.7058823529415, 1e-10);
        value("anova2 1: p b", r.b.p, 3.6935324044929555e-06, 1e-9);
        value("anova2 1: SSE", r.error.ss, 0.08499999999999983, 1e-10);
        check(r.error.df == 6, "anova2 1: df error");
        value("anova2 1: SST", r.total.ss, 9.04916666666667, 1e-10);
    }
    {
        // Invalid inputs.
        st::AnovaRow rows[3];
        const st::GroupStat one[] = {{3, 2, 1}};
        check(!st::anova1(one, 1, 0.05, rows).ok, "anova1: one group rejected");
        const st::GroupStat flat[] = {{3, 2, 0}, {3, 5, 0}};
        check(!st::anova1(flat, 2, 0.05, rows).ok, "anova1: no spread rejected");
        const st::GroupStat singles[] = {{1, 2, NAN}, {1, 5, NAN}};
        check(!st::anova1(singles, 2, 0.05, rows).ok, "anova1: no error df rejected");
        const st::GroupStat empty[] = {{3, 2, 1}, {0, NAN, NAN}};
        check(!st::anova1(empty, 2, 0.05, rows).ok, "anova1: empty group rejected");
        st::Comparison c[1];
        check(st::comparePairs(st::PostHoc::TUKEY, empty, 2, 0, 3, 0.05, c, 1) == 0, "pairs: mse 0 rejected");
        check(st::comparePairs(st::PostHoc::NONE, one, 2, 1, 3, 0.05, c, 1) == 0, "pairs: none gives none");
        const double y[] = {1, 2, 3, 4, 5};
        const int ia[] = {0, 0, 1, 1, 1}, ib[] = {0, 1, 0, 1, 1};
        check(st::anova2(y, ia, ib, 5, 2, 2).status == st::Anova2::UNBALANCED, "anova2: unbalanced");
        const int ja[] = {0, 0, 1, 1, 1}, jb[] = {0, 0, 0, 0, 0};
        check(st::anova2(y, ja, jb, 5, 2, 2).status == st::Anova2::EMPTY_CELL, "anova2: empty cell");
        const double z[] = {2, 2, 2, 2};
        const int ka[] = {0, 0, 1, 1}, kb[] = {0, 1, 0, 1};
        check(st::anova2(z, ka, kb, 4, 2, 2).status == st::Anova2::NO_SPREAD, "anova2: no spread");
        const int ma[] = {0, 0, 0, 1, 1}, mb[] = {0, 0, 1, 1, 1};   // (1,0) empty, the rest unequal
        check(st::anova2(y, ma, mb, 5, 2, 2).status == st::Anova2::EMPTY_CELL, "anova2: empty cell before unbalanced");
    }
}

// Phase 5A: the non-parametric tests against scipy.stats (binomtest,
// wilcoxon, mannwhitneyu, kruskal), generated with their default settings.
void nonParamChecks() {
    {
        const double d[] = {1.2, -0.4, 3.1, 2.2, 0.0, 0.7, -1.5, 2.8, 0.9, 1.1};
        { const st::RankResult r = st::signTest(d, 10, st::Tail::TWO);
          check(r.ok && r.n == 9 && r.zeros == 1 && r.stat == 7 && r.stat2 == 2 && r.method == st::RankMethod::EXACT, "sign 0 TWO: counts");
          value("sign 0 TWO: p", r.p, 0.1796875, 1e-10); }
        { const st::RankResult r = st::signTest(d, 10, st::Tail::LESS);
          check(r.ok && r.n == 9 && r.zeros == 1 && r.stat == 7 && r.stat2 == 2 && r.method == st::RankMethod::EXACT, "sign 0 LESS: counts");
          value("sign 0 LESS: p", r.p, 0.98046875, 1e-10); }
        { const st::RankResult r = st::signTest(d, 10, st::Tail::GREATER);
          check(r.ok && r.n == 9 && r.zeros == 1 && r.stat == 7 && r.stat2 == 2 && r.method == st::RankMethod::EXACT, "sign 0 GREATER: counts");
          value("sign 0 GREATER: p", r.p, 0.08984375, 1e-10); }
    }
    {
        const double d[] = {-1.0, -2.0, -3.0, 1.0};
        { const st::RankResult r = st::signTest(d, 4, st::Tail::TWO);
          check(r.ok && r.n == 4 && r.zeros == 0 && r.stat == 1 && r.stat2 == 3 && r.method == st::RankMethod::EXACT, "sign 1 TWO: counts");
          value("sign 1 TWO: p", r.p, 0.625, 1e-10); }
        { const st::RankResult r = st::signTest(d, 4, st::Tail::LESS);
          check(r.ok && r.n == 4 && r.zeros == 0 && r.stat == 1 && r.stat2 == 3 && r.method == st::RankMethod::EXACT, "sign 1 LESS: counts");
          value("sign 1 LESS: p", r.p, 0.3125, 1e-10); }
        { const st::RankResult r = st::signTest(d, 4, st::Tail::GREATER);
          check(r.ok && r.n == 4 && r.zeros == 0 && r.stat == 1 && r.stat2 == 3 && r.method == st::RankMethod::EXACT, "sign 1 GREATER: counts");
          value("sign 1 GREATER: p", r.p, 0.9375, 1e-10); }
    }
    {
        const double d[] = {0.5, -0.5, 1.0, -1.0, 2.0, -2.0};
        { const st::RankResult r = st::signTest(d, 6, st::Tail::TWO);
          check(r.ok && r.n == 6 && r.zeros == 0 && r.stat == 3 && r.stat2 == 3 && r.method == st::RankMethod::EXACT, "sign 2 TWO: counts");
          value("sign 2 TWO: p", r.p, 1.0, 1e-10); }
        { const st::RankResult r = st::signTest(d, 6, st::Tail::LESS);
          check(r.ok && r.n == 6 && r.zeros == 0 && r.stat == 3 && r.stat2 == 3 && r.method == st::RankMethod::EXACT, "sign 2 LESS: counts");
          value("sign 2 LESS: p", r.p, 0.65625, 1e-10); }
        { const st::RankResult r = st::signTest(d, 6, st::Tail::GREATER);
          check(r.ok && r.n == 6 && r.zeros == 0 && r.stat == 3 && r.stat2 == 3 && r.method == st::RankMethod::EXACT, "sign 2 GREATER: counts");
          value("sign 2 GREATER: p", r.p, 0.65625, 1e-10); }
    }
    {
        const double d[] = {-0.5, -1.02, 0.05, 0.72, 1.44, 0.41, -0.25, -0.48, 1.05, 1.93, 0.57, -0.93, -0.66, 1.9, 0.5, -1.43, 0.22, -0.86, -0.33, -0.19, -0.41, 0.85, 0.24, -0.29, 0.71, 1.13, -1.34, 0.04, -0.68, 0.13, -0.99, 0.32, 0.26, -0.0, -0.75, -0.1, -0.79, -1.06, 0.52, -0.81, 1.47, 1.02, -1.7, 0.57, -0.8, 0.33, 0.34, -1.69, 0.07, 0.04, 1.26, -0.88, 1.04, -0.8, -0.03, -0.54, 1.75, 0.87, 2.73, 0.94, 1.14, 1.14, -0.31, 0.23, 1.65, -0.1, 0.49, 0.28, 0.91, -0.06, 0.15, 0.54, 0.4, -0.56, 1.2, -1.0, -0.9, -0.98, 1.27, -0.06, -0.67, -0.84, 0.72, -0.75, -0.97, 0.91, -0.9, -0.02, 0.29, -0.15, 0.25, 1.64, -0.22, -0.96, -1.54, 0.1, -0.05, 0.57, -0.16, -0.18, -0.42, -0.22, 0.46, -0.08, 0.4, 2.2, 0.78, -1.28, 2.03, 0.65, -0.64, 1.21, 0.32, -0.32, -0.33, -0.69, 0.35, 1.37, -0.03, 0.72, 2.18, -0.91, 0.56, -0.01, -0.76, -0.73, 0.28, 0.73, -0.23, 0.35, 1.02, 0.6, 1.17, 0.76, 0.79, 2.13, 0.92, 0.43, 1.01, -0.62, -0.04, 1.09, 0.93, 1.85, 0.31, -1.16, 2.25, 1.39, -0.76, 1.68, 0.33, -1.51, -0.12, -0.21, 1.89, -0.49, 0.05, 0.02, -0.08, -0.61, 0.52, 1.38, 0.92, -0.63, -0.85, 0.42, -0.41, -0.33, -1.38, 2.25, 1.22, -0.67, 1.21, 1.64, -2.09, -0.25, -0.09, 0.95, 0.18, 0.07, 0.24, 2.15, 2.46, -0.22, -0.63, 2.99, -0.68, -0.27, 0.34, 0.78, 1.33, 0.69, -0.57, 0.81, 0.55, 2.18, 0.29, -1.04, -0.75, 1.75};
        { const st::RankResult r = st::signTest(d, 200, st::Tail::TWO);
          check(r.ok && r.n == 199 && r.zeros == 1 && r.stat == 111 && r.stat2 == 88 && r.method == st::RankMethod::EXACT, "sign 3 TWO: counts");
          value("sign 3 TWO: p", r.p, 0.11864782596955128, 1e-10); }
        { const st::RankResult r = st::signTest(d, 200, st::Tail::LESS);
          check(r.ok && r.n == 199 && r.zeros == 1 && r.stat == 111 && r.stat2 == 88 && r.method == st::RankMethod::EXACT, "sign 3 LESS: counts");
          value("sign 3 LESS: p", r.p, 0.9556848745469184, 1e-10); }
        { const st::RankResult r = st::signTest(d, 200, st::Tail::GREATER);
          check(r.ok && r.n == 199 && r.zeros == 1 && r.stat == 111 && r.stat2 == 88 && r.method == st::RankMethod::EXACT, "sign 3 GREATER: counts");
          value("sign 3 GREATER: p", r.p, 0.05932391298477564, 1e-10); }
    }
    {
        const double d[] = {1.83, 0.5, 1.62, 2.48, 1.68, 1.88, 1.55, 3.06, 1.3, -0.4};
        { const st::RankResult r = st::wilcoxonSignedRank(d, 10, st::Tail::TWO);
          check(r.ok && r.n == 10 && r.zeros == 0 && r.method == st::RankMethod::EXACT && r.ties == false, "wilcoxon 0 TWO: n, method");
          value("wilcoxon 0 TWO: W+", r.stat, 54.0); value("wilcoxon 0 TWO: W-", r.stat2, 1.0);
          value("wilcoxon 0 TWO: p", r.p, 0.00390625, 1e-9);
          check(std::isnan(r.z), "wilcoxon 0 TWO: no z");
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 10, st::Tail::LESS);
          check(r.ok && r.n == 10 && r.zeros == 0 && r.method == st::RankMethod::EXACT && r.ties == false, "wilcoxon 0 LESS: n, method");
          value("wilcoxon 0 LESS: W+", r.stat, 54.0); value("wilcoxon 0 LESS: W-", r.stat2, 1.0);
          value("wilcoxon 0 LESS: p", r.p, 0.9990234375, 1e-9);
          check(std::isnan(r.z), "wilcoxon 0 LESS: no z");
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 10, st::Tail::GREATER);
          check(r.ok && r.n == 10 && r.zeros == 0 && r.method == st::RankMethod::EXACT && r.ties == false, "wilcoxon 0 GREATER: n, method");
          value("wilcoxon 0 GREATER: W+", r.stat, 54.0); value("wilcoxon 0 GREATER: W-", r.stat2, 1.0);
          value("wilcoxon 0 GREATER: p", r.p, 0.001953125, 1e-9);
          check(std::isnan(r.z), "wilcoxon 0 GREATER: no z");
        }
    }
    {
        const double d[] = {2.0, -1.0, 3.0, 3.0, -2.0, 4.0, 1.0, 0.0, 5.0, -1.0, 2.0};
        { const st::RankResult r = st::wilcoxonSignedRank(d, 11, st::Tail::TWO);
          check(r.ok && r.n == 10 && r.zeros == 1 && r.method == st::RankMethod::PERMUTATION && r.ties == true, "wilcoxon 1 TWO: n, method");
          value("wilcoxon 1 TWO: W+", r.stat, 46.0); value("wilcoxon 1 TWO: W-", r.stat2, 9.0);
          value("wilcoxon 1 TWO: p", r.p, 0.0625, 1e-9);
          check(std::isnan(r.z), "wilcoxon 1 TWO: no z");
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 11, st::Tail::LESS);
          check(r.ok && r.n == 10 && r.zeros == 1 && r.method == st::RankMethod::PERMUTATION && r.ties == true, "wilcoxon 1 LESS: n, method");
          value("wilcoxon 1 LESS: W+", r.stat, 46.0); value("wilcoxon 1 LESS: W-", r.stat2, 9.0);
          value("wilcoxon 1 LESS: p", r.p, 0.978515625, 1e-9);
          check(std::isnan(r.z), "wilcoxon 1 LESS: no z");
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 11, st::Tail::GREATER);
          check(r.ok && r.n == 10 && r.zeros == 1 && r.method == st::RankMethod::PERMUTATION && r.ties == true, "wilcoxon 1 GREATER: n, method");
          value("wilcoxon 1 GREATER: W+", r.stat, 46.0); value("wilcoxon 1 GREATER: W-", r.stat2, 9.0);
          value("wilcoxon 1 GREATER: p", r.p, 0.03125, 1e-9);
          check(std::isnan(r.z), "wilcoxon 1 GREATER: no z");
        }
    }
    {
        const double d[] = {0.1, -0.3, 0.2, 0.4, -0.2, 0.5, 0.3, 0.25, -0.15, 0.35, 0.45, 0.05, -0.05};
        { const st::RankResult r = st::wilcoxonSignedRank(d, 13, st::Tail::TWO);
          check(r.ok && r.n == 13 && r.zeros == 0 && r.method == st::RankMethod::PERMUTATION && r.ties == true, "wilcoxon 2 TWO: n, method");
          value("wilcoxon 2 TWO: W+", r.stat, 71.5); value("wilcoxon 2 TWO: W-", r.stat2, 19.5);
          value("wilcoxon 2 TWO: p", r.p, 0.0712890625, 1e-9);
          check(std::isnan(r.z), "wilcoxon 2 TWO: no z");
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 13, st::Tail::LESS);
          check(r.ok && r.n == 13 && r.zeros == 0 && r.method == st::RankMethod::PERMUTATION && r.ties == true, "wilcoxon 2 LESS: n, method");
          value("wilcoxon 2 LESS: W+", r.stat, 71.5); value("wilcoxon 2 LESS: W-", r.stat2, 19.5);
          value("wilcoxon 2 LESS: p", r.p, 0.96826171875, 1e-9);
          check(std::isnan(r.z), "wilcoxon 2 LESS: no z");
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 13, st::Tail::GREATER);
          check(r.ok && r.n == 13 && r.zeros == 0 && r.method == st::RankMethod::PERMUTATION && r.ties == true, "wilcoxon 2 GREATER: n, method");
          value("wilcoxon 2 GREATER: W+", r.stat, 71.5); value("wilcoxon 2 GREATER: W-", r.stat2, 19.5);
          value("wilcoxon 2 GREATER: p", r.p, 0.03564453125, 1e-9);
          check(std::isnan(r.z), "wilcoxon 2 GREATER: no z");
        }
    }
    {
        const double d[] = {1.0, 2.0, 2.0, -1.0, 3.0, 0.0, 4.0, 4.0, -2.0, 5.0, 1.0, 2.0, 6.0, -3.0, 2.0, 3.0, 1.0, 0.0, 2.0, 4.0};
        { const st::RankResult r = st::wilcoxonSignedRank(d, 20, st::Tail::TWO);
          check(r.ok && r.n == 18 && r.zeros == 2 && r.method == st::RankMethod::NORMAL && r.ties == true, "wilcoxon 3 TWO: n, method");
          value("wilcoxon 3 TWO: W+", r.stat, 149.0); value("wilcoxon 3 TWO: W-", r.stat2, 22.0);
          value("wilcoxon 3 TWO: p", r.p, 0.005386092350221678, 1e-9);
          value("wilcoxon 3 TWO: z", r.z, 2.782987245246173, 1e-10);
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 20, st::Tail::LESS);
          check(r.ok && r.n == 18 && r.zeros == 2 && r.method == st::RankMethod::NORMAL && r.ties == true, "wilcoxon 3 LESS: n, method");
          value("wilcoxon 3 LESS: W+", r.stat, 149.0); value("wilcoxon 3 LESS: W-", r.stat2, 22.0);
          value("wilcoxon 3 LESS: p", r.p, 0.9973069538248892, 1e-9);
          value("wilcoxon 3 LESS: z", r.z, 2.782987245246173, 1e-10);
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 20, st::Tail::GREATER);
          check(r.ok && r.n == 18 && r.zeros == 2 && r.method == st::RankMethod::NORMAL && r.ties == true, "wilcoxon 3 GREATER: n, method");
          value("wilcoxon 3 GREATER: W+", r.stat, 149.0); value("wilcoxon 3 GREATER: W-", r.stat2, 22.0);
          value("wilcoxon 3 GREATER: p", r.p, 0.002693046175110839, 1e-9);
          value("wilcoxon 3 GREATER: z", r.z, 2.782987245246173, 1e-10);
        }
    }
    {
        const double d[] = {-0.3401, -1.9045, -0.3807, 0.2, 1.3888, -0.8145, 0.8667, 0.9953, -0.4994, 0.0124, 1.9695, 1.9205, 1.0555, 0.5319, 1.3383, 0.0593, 0.1049, -0.6604, 0.2056, 0.118, 2.9736, 0.0072, 1.4708, 1.5205, 0.0135, 1.3694, -1.9768, 0.2949, 1.0573, -2.1979, -0.9592, 1.2561, -0.057, -0.8982, -0.1736, -0.3426, 0.9244, 0.6539, -0.0802, -0.4653, 0.1461, 1.5252, 0.549, 0.8389, 0.0493, -1.0918, -0.5108, 0.8512, 0.3032, -0.7038, -1.4179, 0.3107, -0.1395, -0.1505, -0.1294, 0.4839, 0.4944, 1.1621, 1.1284, 1.5321};
        { const st::RankResult r = st::wilcoxonSignedRank(d, 60, st::Tail::TWO);
          check(r.ok && r.n == 60 && r.zeros == 0 && r.method == st::RankMethod::NORMAL && r.ties == false, "wilcoxon 4 TWO: n, method");
          value("wilcoxon 4 TWO: W+", r.stat, 1194.0); value("wilcoxon 4 TWO: W-", r.stat2, 636.0);
          value("wilcoxon 4 TWO: p", r.p, 0.03998660684882879, 1e-9);
          value("wilcoxon 4 TWO: z", r.z, 2.053887237453796, 1e-10);
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 60, st::Tail::LESS);
          check(r.ok && r.n == 60 && r.zeros == 0 && r.method == st::RankMethod::NORMAL && r.ties == false, "wilcoxon 4 LESS: n, method");
          value("wilcoxon 4 LESS: W+", r.stat, 1194.0); value("wilcoxon 4 LESS: W-", r.stat2, 636.0);
          value("wilcoxon 4 LESS: p", r.p, 0.9800066965755856, 1e-9);
          value("wilcoxon 4 LESS: z", r.z, 2.053887237453796, 1e-10);
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 60, st::Tail::GREATER);
          check(r.ok && r.n == 60 && r.zeros == 0 && r.method == st::RankMethod::NORMAL && r.ties == false, "wilcoxon 4 GREATER: n, method");
          value("wilcoxon 4 GREATER: W+", r.stat, 1194.0); value("wilcoxon 4 GREATER: W-", r.stat2, 636.0);
          value("wilcoxon 4 GREATER: p", r.p, 0.019993303424414396, 1e-9);
          value("wilcoxon 4 GREATER: z", r.z, 2.053887237453796, 1e-10);
        }
    }
    {
        const double d[] = {3.0, -1.0, 4.0, -1.0, 5.0, -9.0, 2.0, 6.0, -5.0, 3.0, 5.0, -8.0, 9.0, 7.0};
        { const st::RankResult r = st::wilcoxonSignedRank(d, 14, st::Tail::TWO);
          check(r.ok && r.n == 14 && r.zeros == 0 && r.method == st::RankMethod::NORMAL && r.ties == true, "wilcoxon 5 TWO: n, method");
          value("wilcoxon 5 TWO: W+", r.stat, 68.5); value("wilcoxon 5 TWO: W-", r.stat2, 36.5);
          value("wilcoxon 5 TWO: p", r.p, 0.3143386248471337, 1e-9);
          value("wilcoxon 5 TWO: z", r.z, 1.0061599695526564, 1e-10);
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 14, st::Tail::LESS);
          check(r.ok && r.n == 14 && r.zeros == 0 && r.method == st::RankMethod::NORMAL && r.ties == true, "wilcoxon 5 LESS: n, method");
          value("wilcoxon 5 LESS: W+", r.stat, 68.5); value("wilcoxon 5 LESS: W-", r.stat2, 36.5);
          value("wilcoxon 5 LESS: p", r.p, 0.8428306875764331, 1e-9);
          value("wilcoxon 5 LESS: z", r.z, 1.0061599695526564, 1e-10);
        }
        { const st::RankResult r = st::wilcoxonSignedRank(d, 14, st::Tail::GREATER);
          check(r.ok && r.n == 14 && r.zeros == 0 && r.method == st::RankMethod::NORMAL && r.ties == true, "wilcoxon 5 GREATER: n, method");
          value("wilcoxon 5 GREATER: W+", r.stat, 68.5); value("wilcoxon 5 GREATER: W-", r.stat2, 36.5);
          value("wilcoxon 5 GREATER: p", r.p, 0.15716931242356685, 1e-9);
          value("wilcoxon 5 GREATER: z", r.z, 1.0061599695526564, 1e-10);
        }
    }
    {
        const double x[] = {19.0, 22.0, 16.0, 29.0, 24.0};
        const double y[] = {20.0, 11.0, 17.0, 12.0};
        { const st::RankResult r = st::mannWhitney(x, 5, y, 4, st::Tail::TWO);
          check(r.ok && r.n == 9 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 0 TWO: method");
          value("mwu 0 TWO: U1", r.stat, 17.0); value("mwu 0 TWO: U2", r.stat2, 3.0);
          value("mwu 0 TWO: p", r.p, 0.1111111111111111, 1e-9);
        }
        { const st::RankResult r = st::mannWhitney(x, 5, y, 4, st::Tail::LESS);
          check(r.ok && r.n == 9 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 0 LESS: method");
          value("mwu 0 LESS: U1", r.stat, 17.0); value("mwu 0 LESS: U2", r.stat2, 3.0);
          value("mwu 0 LESS: p", r.p, 0.9682539682539683, 1e-9);
        }
        { const st::RankResult r = st::mannWhitney(x, 5, y, 4, st::Tail::GREATER);
          check(r.ok && r.n == 9 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 0 GREATER: method");
          value("mwu 0 GREATER: U1", r.stat, 17.0); value("mwu 0 GREATER: U2", r.stat2, 3.0);
          value("mwu 0 GREATER: p", r.p, 0.05555555555555555, 1e-9);
        }
    }
    {
        const double x[] = {1.1, 2.3, 3.5, 4.2, 5.0, 6.1, 7.7, 8.4};
        const double y[] = {2.0, 3.1, 4.4, 5.5, 6.6, 7.0, 8.8, 9.9, 10.1, 11.5, 12.0};
        { const st::RankResult r = st::mannWhitney(x, 8, y, 11, st::Tail::TWO);
          check(r.ok && r.n == 19 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 1 TWO: method");
          value("mwu 1 TWO: U1", r.stat, 24.0); value("mwu 1 TWO: U2", r.stat2, 64.0);
          value("mwu 1 TWO: p", r.p, 0.10865020772141516, 1e-9);
        }
        { const st::RankResult r = st::mannWhitney(x, 8, y, 11, st::Tail::LESS);
          check(r.ok && r.n == 19 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 1 LESS: method");
          value("mwu 1 LESS: U1", r.stat, 24.0); value("mwu 1 LESS: U2", r.stat2, 64.0);
          value("mwu 1 LESS: p", r.p, 0.05432510386070758, 1e-9);
        }
        { const st::RankResult r = st::mannWhitney(x, 8, y, 11, st::Tail::GREATER);
          check(r.ok && r.n == 19 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 1 GREATER: method");
          value("mwu 1 GREATER: U1", r.stat, 24.0); value("mwu 1 GREATER: U2", r.stat2, 64.0);
          value("mwu 1 GREATER: p", r.p, 0.9545791325977084, 1e-9);
        }
    }
    {
        const double x[] = {3.0, 4.0, 2.0, 6.0, 2.0, 5.0};
        const double y[] = {9.0, 7.0, 5.0, 10.0, 6.0, 8.0};
        { const st::RankResult r = st::mannWhitney(x, 6, y, 6, st::Tail::TWO);
          check(r.ok && r.n == 12 && r.method == st::RankMethod::NORMAL && r.ties == true, "mwu 2 TWO: method");
          value("mwu 2 TWO: U1", r.stat, 2.0); value("mwu 2 TWO: U2", r.stat2, 34.0);
          value("mwu 2 TWO: p", r.p, 0.012591911490379705, 1e-9);
          value("mwu 2 TWO: z agrees with p", std::min(1.0, 2 * st::normalSf(std::fabs(r.z))), r.p, 1e-12);
        }
        { const st::RankResult r = st::mannWhitney(x, 6, y, 6, st::Tail::LESS);
          check(r.ok && r.n == 12 && r.method == st::RankMethod::NORMAL && r.ties == true, "mwu 2 LESS: method");
          value("mwu 2 LESS: U1", r.stat, 2.0); value("mwu 2 LESS: U2", r.stat2, 34.0);
          value("mwu 2 LESS: p", r.p, 0.006295955745189852, 1e-9);
          value("mwu 2 LESS: z agrees with p", st::normalCdf(r.z), r.p, 1e-12);
        }
        { const st::RankResult r = st::mannWhitney(x, 6, y, 6, st::Tail::GREATER);
          check(r.ok && r.n == 12 && r.method == st::RankMethod::NORMAL && r.ties == true, "mwu 2 GREATER: method");
          value("mwu 2 GREATER: U1", r.stat, 2.0); value("mwu 2 GREATER: U2", r.stat2, 34.0);
          value("mwu 2 GREATER: p", r.p, 0.9960472777460493, 1e-9);
          value("mwu 2 GREATER: z agrees with p", st::normalSf(r.z), r.p, 1e-12);
        }
    }
    {
        const double x[] = {0.806, -0.336, -0.054, 0.494, -0.31, 0.549, 1.154, -0.801, -1.77, 1.194, 0.018, 0.709, -1.332, 1.733, 0.739, -0.126, -0.352, 0.114, -0.167, -0.279, -1.12, 1.263, -0.04, 0.075, 0.093};
        const double y[] = {-1.858, 1.027, 0.171, 0.211, 0.57, -0.472, 1.343, -0.196, -0.404, -0.362, 0.659, 1.246, -0.095, -1.01, 1.562, -0.565, 1.695, 0.446, -0.198, -0.14, 0.962, 1.389, 0.302, 1.447, 2.587, 0.292, -0.649, -0.554, -0.89, -0.14};
        { const st::RankResult r = st::mannWhitney(x, 25, y, 30, st::Tail::TWO);
          check(r.ok && r.n == 55 && r.method == st::RankMethod::NORMAL && r.ties == true, "mwu 3 TWO: method");
          value("mwu 3 TWO: U1", r.stat, 350.0); value("mwu 3 TWO: U2", r.stat2, 400.0);
          value("mwu 3 TWO: p", r.p, 0.678776666102509, 1e-9);
          value("mwu 3 TWO: z agrees with p", std::min(1.0, 2 * st::normalSf(std::fabs(r.z))), r.p, 1e-12);
        }
        { const st::RankResult r = st::mannWhitney(x, 25, y, 30, st::Tail::LESS);
          check(r.ok && r.n == 55 && r.method == st::RankMethod::NORMAL && r.ties == true, "mwu 3 LESS: method");
          value("mwu 3 LESS: U1", r.stat, 350.0); value("mwu 3 LESS: U2", r.stat2, 400.0);
          value("mwu 3 LESS: p", r.p, 0.3393883330512545, 1e-9);
          value("mwu 3 LESS: z agrees with p", st::normalCdf(r.z), r.p, 1e-12);
        }
        { const st::RankResult r = st::mannWhitney(x, 25, y, 30, st::Tail::GREATER);
          check(r.ok && r.n == 55 && r.method == st::RankMethod::NORMAL && r.ties == true, "mwu 3 GREATER: method");
          value("mwu 3 GREATER: U1", r.stat, 350.0); value("mwu 3 GREATER: U2", r.stat2, 400.0);
          value("mwu 3 GREATER: p", r.p, 0.6667790644205926, 1e-9);
          value("mwu 3 GREATER: z agrees with p", st::normalSf(r.z), r.p, 1e-12);
        }
    }
    {
        const double x[] = {5.5};
        const double y[] = {1.0, 2.0, 3.0};
        { const st::RankResult r = st::mannWhitney(x, 1, y, 3, st::Tail::TWO);
          check(r.ok && r.n == 4 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 4 TWO: method");
          value("mwu 4 TWO: U1", r.stat, 3.0); value("mwu 4 TWO: U2", r.stat2, 0.0);
          value("mwu 4 TWO: p", r.p, 0.5, 1e-9);
        }
        { const st::RankResult r = st::mannWhitney(x, 1, y, 3, st::Tail::LESS);
          check(r.ok && r.n == 4 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 4 LESS: method");
          value("mwu 4 LESS: U1", r.stat, 3.0); value("mwu 4 LESS: U2", r.stat2, 0.0);
          value("mwu 4 LESS: p", r.p, 1.0, 1e-9);
        }
        { const st::RankResult r = st::mannWhitney(x, 1, y, 3, st::Tail::GREATER);
          check(r.ok && r.n == 4 && r.method == st::RankMethod::EXACT && r.ties == false, "mwu 4 GREATER: method");
          value("mwu 4 GREATER: U1", r.stat, 3.0); value("mwu 4 GREATER: U2", r.stat2, 0.0);
          value("mwu 4 GREATER: p", r.p, 0.25, 1e-9);
        }
    }
    {
        const double x[] = {-0.72378, -1.3251, 0.53018, -2.61134, -1.3208, 2.01525, 1.0378, 0.52279};
        const double y[] = {0.85726, 2.17094, 0.93563, 0.47758, -0.83016, 0.32633, -0.33388, -0.30618, -0.31424, 0.35535, 0.07029, 1.27111, -0.92618, 0.23053, 2.2595, 0.4389, 1.59862, 1.53686, 1.71665, 1.13812, -0.98045, 0.13261, 0.01966, -1.14886, -0.06388, -0.85008, -1.26555, 0.6109, 0.35641, -0.28781, -0.55059, -0.14127, 0.00591, -0.00811, 0.34729, -0.03554, 0.78697, 0.92287, 0.75787, -0.2631, -0.21651, 0.83486, 0.20296, 0.35685, -2.092, -2.3001, 0.73715, 0.72956, 1.79343, 1.12116, 0.62174, 0.41636, -1.02674, 1.28318, -0.20359, 0.90248, 0.60004, 0.6721, 1.29268, -0.08987, 0.01276, -0.45586, 0.02285, 2.06594, 0.03668, 1.58562, 1.22601, 1.12928, 1.20302, -0.61428, 0.77345, 1.98841, -0.2958, 0.35289, -0.28916, 0.71701, -0.67853, 2.00968, 0.02317, -1.14266, 2.19079, 1.37052, 0.91851, 0.93259, 0.0422, 0.1767, 1.12402, 1.31762, 1.33261, 0.61255, -0.06639, 0.20791, 1.5096, 1.83992, 0.05869, -0.0773, 1.64755, 1.12365, 1.09726, -0.91233, 0.02624, -0.115, 0.6079, -1.28494, 1.67175, 0.70013, 0.83484, -0.78414, 0.37358, 1.73465, -1.1697, 0.70577, 1.0988, -0.29195, 1.21474, 0.06993, 1.62977, 0.92751, 0.62437, 2.40892, 1.2319, 1.70864, -0.78952, -0.24661, 1.23657, 1.30561, 0.34426, 1.17973, -0.65835, 0.61384, -0.74728, 0.74057, -0.08617, -0.241, 0.4563, 2.21746, -0.61176, -0.20175, 1.46766, -0.02357, 2.16926, 0.62253, 0.49063, 0.75688, 2.14118, 1.05536, 0.91671, 0.65186, -1.16242, -0.48527, 1.88334, 1.22188, 0.90606, 1.03706, -0.14359, 0.73796, -0.50079, 0.79136, -0.31414, 0.18618, 0.85341, 0.07321, 1.04758, 0.85604, 0.75946, 1.72441, -1.07388, -1.19628, 1.01624, 1.34079, 2.41164, 1.15626, 1.23021, -0.48308, 1.15262, 1.07384, -0.65587, -0.49632, 0.28897, 0.68825, -2.54479, 0.47031, 0.63085, 0.22316, 0.66682, 0.85591, -0.61164, 0.81618, 0.14869, -0.54588, 0.60914, 1.88764, -1.06012, -1.25311, -1.25317, 2.37731, 0.14842, 0.34051, -0.38658, -0.54045, -1.62686, 0.57041, 0.65956, -1.57653, -0.64315, -0.34411, 0.374, 0.64413, 1.52579, 1.76446, 1.46845, 1.74153, -0.76642, -0.15449, 1.54361, 0.68866, 0.41872, -1.57899, -1.45924, 1.13089, 0.74158, 0.10394, -0.01297, -1.3261, 0.77122, 1.43442, 2.04217, 0.44914, 0.1958, -0.696, 1.62324, 2.10686, -0.21317, 0.69076, 0.49067, -0.17383, -2.09745, 0.034, 1.00744, -1.0433, -0.43888, -2.88356, 1.68453, 0.90028, 0.44548, 0.12953, -0.23728, 0.32119, 0.08969, 0.15164, 0.36619, 0.52565, 1.94898, -1.04943, 0.66197, -0.22456, -0.73948, -1.96817, 1.00689, -0.59038, -0.35969, 0.85988, -0.69347, 0.41605, 0.31512, 1.19184, 1.40064, -0.47685, 1.30718, 0.29325, 0.5128, 0.17749, 1.16554, -0.8222, 0.65008, 1.56578, 0.10633, 2.41777, -0.34591, 0.6037, -0.09261, -0.22875, -0.72577, -0.15007, 0.33776, -0.4131, 1.2724, 1.91033, -1.1389, 1.22484, 0.57806, 0.63332, 2.8505, 1.59432, 0.72431, 0.57311, -1.76572, 1.17239, -0.34869, 0.57573};
        { const st::RankResult r = st::mannWhitney(x, 8, y, 300, st::Tail::TWO);
          check(r.ok && r.n == 308 && r.method == st::RankMethod::NORMAL && r.ties == false, "mwu 5 TWO: method");
          value("mwu 5 TWO: U1", r.stat, 883.0); value("mwu 5 TWO: U2", r.stat2, 1517.0);
          value("mwu 5 TWO: p", r.p, 0.20296492069231065, 1e-9);
          value("mwu 5 TWO: z agrees with p", std::min(1.0, 2 * st::normalSf(std::fabs(r.z))), r.p, 1e-12);
        }
        { const st::RankResult r = st::mannWhitney(x, 8, y, 300, st::Tail::LESS);
          check(r.ok && r.n == 308 && r.method == st::RankMethod::NORMAL && r.ties == false, "mwu 5 LESS: method");
          value("mwu 5 LESS: U1", r.stat, 883.0); value("mwu 5 LESS: U2", r.stat2, 1517.0);
          value("mwu 5 LESS: p", r.p, 0.10148246034615532, 1e-9);
          value("mwu 5 LESS: z agrees with p", st::normalCdf(r.z), r.p, 1e-12);
        }
        { const st::RankResult r = st::mannWhitney(x, 8, y, 300, st::Tail::GREATER);
          check(r.ok && r.n == 308 && r.method == st::RankMethod::NORMAL && r.ties == false, "mwu 5 GREATER: method");
          value("mwu 5 GREATER: U1", r.stat, 883.0); value("mwu 5 GREATER: U2", r.stat2, 1517.0);
          value("mwu 5 GREATER: p", r.p, 0.8992292886571174, 1e-9);
          value("mwu 5 GREATER: z agrees with p", st::normalSf(r.z), r.p, 1e-12);
        }
    }
    {
        const double y[] = {2.9, 3.0, 2.5, 2.6, 3.2, 3.8, 2.7, 4.0, 2.4, 2.8, 3.4, 3.7, 2.2, 2.0};
        const int g[] = {0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 2};
        double mr[3];
        const st::RankResult r = st::kruskalWallis(y, g, 14, 3, mr);
        check(r.ok && r.n == 14 && r.df == 2 && r.method == st::RankMethod::CHI2, "kruskal 0: ok");
        value("kruskal 0: H", r.stat, 0.7714285714285722, 1e-11); value("kruskal 0: p", r.p, 0.6799647735788936, 1e-9);
        value("kruskal 0: mean rank 0", mr[0], 7.2);
        value("kruskal 0: mean rank 1", mr[1], 9.0);
        value("kruskal 0: mean rank 2", mr[2], 6.6);
    }
    {
        const double y[] = {1.0, 2.0, 2.0, 3.0, 2.0, 3.0, 3.0, 4.0, 4.0, 5.0, 5.0, 6.0};
        const int g[] = {0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2};
        double mr[3];
        const st::RankResult r = st::kruskalWallis(y, g, 12, 3, mr);
        check(r.ok && r.n == 12 && r.df == 2 && r.method == st::RankMethod::CHI2, "kruskal 1: ok");
        value("kruskal 1: H", r.stat, 8.214130434782607, 1e-11); value("kruskal 1: p", r.p, 0.016455998506456425, 1e-9);
        value("kruskal 1: mean rank 0", mr[0], 3.25);
        value("kruskal 1: mean rank 1", mr[1], 6.4);
        value("kruskal 1: mean rank 2", mr[2], 11.0);
    }
    {
        const double y[] = {10.0, 20.0, 21.0, 15.0, 16.0, 30.0};
        const int g[] = {0, 1, 1, 2, 2, 2};
        double mr[3];
        const st::RankResult r = st::kruskalWallis(y, g, 6, 3, mr);
        check(r.ok && r.n == 6 && r.df == 2 && r.method == st::RankMethod::CHI2, "kruskal 2: ok");
        value("kruskal 2: H", r.stat, 2.380952380952383, 1e-11); value("kruskal 2: p", r.p, 0.30407643128483297, 1e-9);
        value("kruskal 2: mean rank 0", mr[0], 1.0);
        value("kruskal 2: mean rank 1", mr[1], 4.5);
        value("kruskal 2: mean rank 2", mr[2], 3.6666666666666665);
    }
    {
        const double y[] = {0.1, 0.96, 2.03, 0.98, 1.27, -0.23, 0.46, 0.77, -1.44, 2.04, -0.71, -1.28, 1.63, 2.12, -0.7, -0.61, 3.11, 0.11, -1.98, -0.61, 2.0, 0.66, 0.75, 1.22, 0.68, -0.33, -1.59, 0.45, -1.12, -0.06, 1.76, 0.54, 0.06, 0.07, 0.73, 0.92, -1.32, 0.19, 1.72, 0.75, -0.47, -0.38, -1.76, -0.49, 1.91, 0.23, -0.56, -0.28, 0.19, 0.19, -0.05, -0.47, 0.94, 1.84, -0.27, -0.24, 1.49, -1.16, -0.29, -0.08, 0.47, 0.03, -0.59, 0.61, -0.89, -1.44, -1.73, 1.05, -1.44, 0.75, 0.97, 1.11, 0.13, -0.25, 0.39, 0.01, -0.69, 1.86, -0.29, 2.4, 1.11, 0.15, 1.04, 1.83, -0.78, -0.33, -0.45, 0.77, 1.0, 0.63, -0.13, 0.07, 1.79, 1.72, 0.73, -0.71, 1.23, 0.89, 0.85, 2.33, 1.42, -0.37, -0.36, 1.98, 0.81, 0.89, -0.11, -0.95, 0.32, 1.62, 0.4, -1.07, -0.25, -0.43, 0.25, 1.1, 2.05, 0.31, -0.34, 0.17, 0.11, -0.33, 0.12, 0.1, -1.08};
        const int g[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
        double mr[4];
        const st::RankResult r = st::kruskalWallis(y, g, 125, 4, mr);
        check(r.ok && r.n == 125 && r.df == 3 && r.method == st::RankMethod::CHI2, "kruskal 3: ok");
        value("kruskal 3: H", r.stat, 7.2726617805609495, 1e-11); value("kruskal 3: p", r.p, 0.063696661651838, 1e-9);
        value("kruskal 3: mean rank 0", mr[0], 66.3625);
        value("kruskal 3: mean rank 1", mr[1], 52.07142857142857);
        value("kruskal 3: mean rank 2", mr[2], 74.96666666666667);
        value("kruskal 3: mean rank 3", mr[3], 57.45);
    }
    {
        const double z[] = {0, 0, 0};
        check(!st::signTest(z, 3, st::Tail::TWO).ok && !st::wilcoxonSignedRank(z, 3, st::Tail::TWO).ok, "sign, wilcoxon: all zero refused");
        const double a[] = {1, 1, 1}; const int g[] = {0, 1, 1};
        check(!st::kruskalWallis(a, g, 3, 2, nullptr).ok, "kruskal: all equal refused");
        const int g2[] = {0, 0, 0};
        const double b[] = {1, 2, 3};
        check(!st::kruskalWallis(b, g2, 3, 2, nullptr).ok, "kruskal: empty group refused");
        check(!st::mannWhitney(b, 0, b, 3, st::Tail::TWO).ok, "mwu: empty sample refused");
        const double c[] = {5, 5}; const double e[] = {5, 5, 5};
        check(!st::mannWhitney(c, 2, e, 3, st::Tail::TWO).ok, "mwu: all equal refused");
    }
}

// Phase 5B: power and sample size against scipy.stats (nct, brute-force n,
// brentq for the effect) and the normal formulas for proportions.
void powerChecks() {
    check(std::fabs(st::nctCdf(-2.5, 1, -2) - 0.5450511748065106) <= 1e-12 + 1e-9 * 0.5450511748065106, "nct cdf t=-2.5 df=1 nc=-2");
    check(std::fabs(st::nctSf(-2.5, 1, -2) - 0.45494882519348945) <= 1e-12 + 1e-9 * 0.45494882519348945, "nct sf t=-2.5 df=1 nc=-2");
    check(std::fabs(st::nctCdf(0.4, 1, -2) - 0.988177686714373) <= 1e-12 + 1e-9 * 0.988177686714373, "nct cdf t=0.4 df=1 nc=-2");
    check(std::fabs(st::nctSf(0.4, 1, -2) - 0.011822313285627032) <= 1e-12 + 1e-9 * 0.011822313285627032, "nct sf t=0.4 df=1 nc=-2");
    check(std::fabs(st::nctCdf(1.9, 1, -2) - 0.9965333693019652) <= 1e-12 + 1e-9 * 0.9965333693019652, "nct cdf t=1.9 df=1 nc=-2");
    check(std::fabs(st::nctSf(1.9, 1, -2) - 0.0034666306980348123) <= 1e-12 + 1e-9 * 0.0034666306980348123, "nct sf t=1.9 df=1 nc=-2");
    check(std::fabs(st::nctCdf(6, 1, -2) - 0.9988742287703458) <= 1e-12 + 1e-9 * 0.9988742287703458, "nct cdf t=6 df=1 nc=-2");
    check(std::fabs(st::nctSf(6, 1, -2) - 0.0011257712296542067) <= 1e-12 + 1e-9 * 0.0011257712296542067, "nct sf t=6 df=1 nc=-2");
    check(std::fabs(st::nctCdf(-2.5, 1, 0) - 0.12111894159084341) <= 1e-12 + 1e-9 * 0.12111894159084341, "nct cdf t=-2.5 df=1 nc=0");
    check(std::fabs(st::nctSf(-2.5, 1, 0) - 0.8788810584091566) <= 1e-12 + 1e-9 * 0.8788810584091566, "nct sf t=-2.5 df=1 nc=0");
    check(std::fabs(st::nctCdf(0.4, 1, 0) - 0.6211189415908434) <= 1e-12 + 1e-9 * 0.6211189415908434, "nct cdf t=0.4 df=1 nc=0");
    check(std::fabs(st::nctSf(0.4, 1, 0) - 0.3788810584091566) <= 1e-12 + 1e-9 * 0.3788810584091566, "nct sf t=0.4 df=1 nc=0");
    check(std::fabs(st::nctCdf(1.9, 1, 0) - 0.8457858855496665) <= 1e-12 + 1e-9 * 0.8457858855496665, "nct cdf t=1.9 df=1 nc=0");
    check(std::fabs(st::nctSf(1.9, 1, 0) - 0.15421411445033348) <= 1e-12 + 1e-9 * 0.15421411445033348, "nct sf t=1.9 df=1 nc=0");
    check(std::fabs(st::nctCdf(6, 1, 0) - 0.9474315432887466) <= 1e-12 + 1e-9 * 0.9474315432887466, "nct cdf t=6 df=1 nc=0");
    check(std::fabs(st::nctSf(6, 1, 0) - 0.05256845671125344) <= 1e-12 + 1e-9 * 0.05256845671125344, "nct sf t=6 df=1 nc=0");
    check(std::fabs(st::nctCdf(-2.5, 1, 1.2) - 0.01746217520908804) <= 1e-12 + 1e-9 * 0.01746217520908804, "nct cdf t=-2.5 df=1 nc=1.2");
    check(std::fabs(st::nctSf(-2.5, 1, 1.2) - 0.982537824790912) <= 1e-12 + 1e-9 * 0.982537824790912, "nct sf t=-2.5 df=1 nc=1.2");
    check(std::fabs(st::nctCdf(0.4, 1, 1.2) - 0.19570188002351346) <= 1e-12 + 1e-9 * 0.19570188002351346, "nct cdf t=0.4 df=1 nc=1.2");
    check(std::fabs(st::nctSf(0.4, 1, 1.2) - 0.8042981199764865) <= 1e-12 + 1e-9 * 0.8042981199764865, "nct sf t=0.4 df=1 nc=1.2");
    check(std::fabs(st::nctCdf(1.9, 1, 1.2) - 0.5536468234497175) <= 1e-12 + 1e-9 * 0.5536468234497175, "nct cdf t=1.9 df=1 nc=1.2");
    check(std::fabs(st::nctSf(1.9, 1, 1.2) - 0.4463531765502825) <= 1e-12 + 1e-9 * 0.4463531765502825, "nct sf t=1.9 df=1 nc=1.2");
    check(std::fabs(st::nctCdf(6, 1, 1.2) - 0.8361823172740693) <= 1e-12 + 1e-9 * 0.8361823172740693, "nct cdf t=6 df=1 nc=1.2");
    check(std::fabs(st::nctSf(6, 1, 1.2) - 0.16381768272593067) <= 1e-12 + 1e-9 * 0.16381768272593067, "nct sf t=6 df=1 nc=1.2");
    check(std::fabs(st::nctCdf(-2.5, 1, 3.7) - 8.207444277281967e-06) <= 1e-12 + 1e-9 * 8.207444277281967e-06, "nct cdf t=-2.5 df=1 nc=3.7");
    check(std::fabs(st::nctSf(-2.5, 1, 3.7) - 0.9999917925557227) <= 1e-12 + 1e-9 * 0.9999917925557227, "nct sf t=-2.5 df=1 nc=3.7");
    check(std::fabs(st::nctCdf(0.4, 1, 3.7) - 0.000549845426723082) <= 1e-12 + 1e-9 * 0.000549845426723082, "nct cdf t=0.4 df=1 nc=3.7");
    check(std::fabs(st::nctSf(0.4, 1, 3.7) - 0.9994501545732769) <= 1e-12 + 1e-9 * 0.9994501545732769, "nct sf t=0.4 df=1 nc=3.7");
    check(std::fabs(st::nctCdf(1.9, 1, 3.7) - 0.0848304537113465) <= 1e-12 + 1e-9 * 0.0848304537113465, "nct cdf t=1.9 df=1 nc=3.7");
    check(std::fabs(st::nctSf(1.9, 1, 3.7) - 0.9151695462886534) <= 1e-12 + 1e-9 * 0.9151695462886534, "nct sf t=1.9 df=1 nc=3.7");
    check(std::fabs(st::nctCdf(6, 1, 3.7) - 0.5430008259228376) <= 1e-12 + 1e-9 * 0.5430008259228376, "nct cdf t=6 df=1 nc=3.7");
    check(std::fabs(st::nctSf(6, 1, 3.7) - 0.4569991740771624) <= 1e-12 + 1e-9 * 0.4569991740771624, "nct sf t=6 df=1 nc=3.7");
    check(std::fabs(st::nctCdf(-2.5, 3, -2) - 0.4246905867002458) <= 1e-12 + 1e-9 * 0.4246905867002458, "nct cdf t=-2.5 df=3 nc=-2");
    check(std::fabs(st::nctSf(-2.5, 3, -2) - 0.5753094132997543) <= 1e-12 + 1e-9 * 0.5753094132997543, "nct sf t=-2.5 df=3 nc=-2");
    check(std::fabs(st::nctCdf(0.4, 3, -2) - 0.9904018124869088) <= 1e-12 + 1e-9 * 0.9904018124869088, "nct cdf t=0.4 df=3 nc=-2");
    check(std::fabs(st::nctSf(0.4, 3, -2) - 0.00959818751309115) <= 1e-12 + 1e-9 * 0.00959818751309115, "nct sf t=0.4 df=3 nc=-2");
    check(std::fabs(st::nctCdf(1.9, 3, -2) - 0.9992212498324254) <= 1e-12 + 1e-9 * 0.9992212498324254, "nct cdf t=1.9 df=3 nc=-2");
    check(std::fabs(st::nctSf(1.9, 3, -2) - 0.0007787501675746017) <= 1e-12 + 1e-9 * 0.0007787501675746017, "nct sf t=1.9 df=3 nc=-2");
    check(std::fabs(st::nctCdf(6, 3, -2) - 0.9999665417611875) <= 1e-12 + 1e-9 * 0.9999665417611875, "nct cdf t=6 df=3 nc=-2");
    check(std::fabs(st::nctSf(6, 3, -2) - 3.345823881251448e-05) <= 1e-12 + 1e-9 * 3.345823881251448e-05, "nct sf t=6 df=3 nc=-2");
    check(std::fabs(st::nctCdf(-2.5, 3, 0) - 0.04385332350403278) <= 1e-12 + 1e-9 * 0.04385332350403278, "nct cdf t=-2.5 df=3 nc=0");
    check(std::fabs(st::nctSf(-2.5, 3, 0) - 0.9561466764959672) <= 1e-12 + 1e-9 * 0.9561466764959672, "nct sf t=-2.5 df=3 nc=0");
    check(std::fabs(st::nctCdf(0.4, 3, 0) - 0.6420324230128149) <= 1e-12 + 1e-9 * 0.6420324230128149, "nct cdf t=0.4 df=3 nc=0");
    check(std::fabs(st::nctSf(0.4, 3, 0) - 0.35796757698718507) <= 1e-12 + 1e-9 * 0.35796757698718507, "nct sf t=0.4 df=3 nc=0");
    check(std::fabs(st::nctCdf(1.9, 3, 0) - 0.9231842283470004) <= 1e-12 + 1e-9 * 0.9231842283470004, "nct cdf t=1.9 df=3 nc=0");
    check(std::fabs(st::nctSf(1.9, 3, 0) - 0.07681577165299959) <= 1e-12 + 1e-9 * 0.07681577165299959, "nct sf t=1.9 df=3 nc=0");
    check(std::fabs(st::nctCdf(6, 3, 0) - 0.9953636425538577) <= 1e-12 + 1e-9 * 0.9953636425538577, "nct cdf t=6 df=3 nc=0");
    check(std::fabs(st::nctSf(6, 3, 0) - 0.004636357446142332) <= 1e-12 + 1e-9 * 0.004636357446142332, "nct sf t=6 df=3 nc=0");
    check(std::fabs(st::nctCdf(-2.5, 3, 1.2) - 0.0036349948510009298) <= 1e-12 + 1e-9 * 0.0036349948510009298, "nct cdf t=-2.5 df=3 nc=1.2");
    check(std::fabs(st::nctSf(-2.5, 3, 1.2) - 0.9963650051489991) <= 1e-12 + 1e-9 * 0.9963650051489991, "nct sf t=-2.5 df=3 nc=1.2");
    check(std::fabs(st::nctCdf(0.4, 3, 1.2) - 0.2056249972595981) <= 1e-12 + 1e-9 * 0.2056249972595981, "nct cdf t=0.4 df=3 nc=1.2");
    check(std::fabs(st::nctSf(0.4, 3, 1.2) - 0.7943750027404018) <= 1e-12 + 1e-9 * 0.7943750027404018, "nct sf t=0.4 df=3 nc=1.2");
    check(std::fabs(st::nctCdf(1.9, 3, 1.2) - 0.6659524513626256) <= 1e-12 + 1e-9 * 0.6659524513626256, "nct cdf t=1.9 df=3 nc=1.2");
    check(std::fabs(st::nctSf(1.9, 3, 1.2) - 0.33404754863737435) <= 1e-12 + 1e-9 * 0.33404754863737435, "nct sf t=1.9 df=3 nc=1.2");
    check(std::fabs(st::nctCdf(6, 3, 1.2) - 0.9708558797601613) <= 1e-12 + 1e-9 * 0.9708558797601613, "nct cdf t=6 df=3 nc=1.2");
    check(std::fabs(st::nctSf(6, 3, 1.2) - 0.029144120239838648) <= 1e-12 + 1e-9 * 0.029144120239838648, "nct sf t=6 df=3 nc=1.2");
    check(std::fabs(st::nctCdf(-2.5, 3, 3.7) - 6.176720532057538e-07) <= 1e-12 + 1e-9 * 6.176720532057538e-07, "nct cdf t=-2.5 df=3 nc=3.7");
    check(std::fabs(st::nctSf(-2.5, 3, 3.7) - 0.9999993823279467) <= 1e-12 + 1e-9 * 0.9999993823279467, "nct sf t=-2.5 df=3 nc=3.7");
    check(std::fabs(st::nctCdf(0.4, 3, 3.7) - 0.0005027845845578566) <= 1e-12 + 1e-9 * 0.0005027845845578566, "nct cdf t=0.4 df=3 nc=3.7");
    check(std::fabs(st::nctSf(0.4, 3, 3.7) - 0.9994972154154421) <= 1e-12 + 1e-9 * 0.9994972154154421, "nct sf t=0.4 df=3 nc=3.7");
    check(std::fabs(st::nctCdf(1.9, 3, 3.7) - 0.061285543957993835) <= 1e-12 + 1e-9 * 0.061285543957993835, "nct cdf t=1.9 df=3 nc=3.7");
    check(std::fabs(st::nctSf(1.9, 3, 3.7) - 0.9387144560420061) <= 1e-12 + 1e-9 * 0.9387144560420061, "nct sf t=1.9 df=3 nc=3.7");
    check(std::fabs(st::nctCdf(6, 3, 3.7) - 0.7512108350315846) <= 1e-12 + 1e-9 * 0.7512108350315846, "nct cdf t=6 df=3 nc=3.7");
    check(std::fabs(st::nctSf(6, 3, 3.7) - 0.24878916496841538) <= 1e-12 + 1e-9 * 0.24878916496841538, "nct sf t=6 df=3 nc=3.7");
    check(std::fabs(st::nctCdf(-2.5, 9, -2) - 0.35619215315638314) <= 1e-12 + 1e-9 * 0.35619215315638314, "nct cdf t=-2.5 df=9 nc=-2");
    check(std::fabs(st::nctSf(-2.5, 9, -2) - 0.6438078468436168) <= 1e-12 + 1e-9 * 0.6438078468436168, "nct sf t=-2.5 df=9 nc=-2");
    check(std::fabs(st::nctCdf(0.4, 9, -2) - 0.9913196064641774) <= 1e-12 + 1e-9 * 0.9913196064641774, "nct cdf t=0.4 df=9 nc=-2");
    check(std::fabs(st::nctSf(0.4, 9, -2) - 0.008680393535822627) <= 1e-12 + 1e-9 * 0.008680393535822627, "nct sf t=0.4 df=9 nc=-2");
    check(std::fabs(st::nctCdf(1.9, 9, -2) - 0.999809168013279) <= 1e-12 + 1e-9 * 0.999809168013279, "nct cdf t=1.9 df=9 nc=-2");
    check(std::fabs(st::nctSf(1.9, 9, -2) - 0.0001908319867210094) <= 1e-12 + 1e-9 * 0.0001908319867210094, "nct sf t=1.9 df=9 nc=-2");
    check(std::fabs(st::nctCdf(6, 9, -2) - 0.9999998981994872) <= 1e-12 + 1e-9 * 0.9999998981994872, "nct cdf t=6 df=9 nc=-2");
    check(std::fabs(st::nctSf(6, 9, -2) - 1.018005127659315e-07) <= 1e-12 + 1e-9 * 1.018005127659315e-07, "nct sf t=6 df=9 nc=-2");
    check(std::fabs(st::nctCdf(-2.5, 9, 0) - 0.016930913841492867) <= 1e-12 + 1e-9 * 0.016930913841492867, "nct cdf t=-2.5 df=9 nc=0");
    check(std::fabs(st::nctSf(-2.5, 9, 0) - 0.9830690861585072) <= 1e-12 + 1e-9 * 0.9830690861585072, "nct sf t=-2.5 df=9 nc=0");
    check(std::fabs(st::nctCdf(0.4, 9, 0) - 0.6507579541643174) <= 1e-12 + 1e-9 * 0.6507579541643174, "nct cdf t=0.4 df=9 nc=0");
    check(std::fabs(st::nctSf(0.4, 9, 0) - 0.3492420458356827) <= 1e-12 + 1e-9 * 0.3492420458356827, "nct sf t=0.4 df=9 nc=0");
    check(std::fabs(st::nctCdf(1.9, 9, 0) - 0.9550559554918656) <= 1e-12 + 1e-9 * 0.9550559554918656, "nct cdf t=1.9 df=9 nc=0");
    check(std::fabs(st::nctSf(1.9, 9, 0) - 0.04494404450813433) <= 1e-12 + 1e-9 * 0.04494404450813433, "nct sf t=1.9 df=9 nc=0");
    check(std::fabs(st::nctCdf(6, 9, 0) - 0.9998987503389661) <= 1e-12 + 1e-9 * 0.9998987503389661, "nct cdf t=6 df=9 nc=0");
    check(std::fabs(st::nctSf(6, 9, 0) - 0.00010124966103382043) <= 1e-12 + 1e-9 * 0.00010124966103382043, "nct sf t=6 df=9 nc=0");
    check(std::fabs(st::nctCdf(-2.5, 9, 1.2) - 0.0007122885395429095) <= 1e-12 + 1e-9 * 0.0007122885395429095, "nct cdf t=-2.5 df=9 nc=1.2");
    check(std::fabs(st::nctSf(-2.5, 9, 1.2) - 0.9992877114604571) <= 1e-12 + 1e-9 * 0.9992877114604571, "nct sf t=-2.5 df=9 nc=1.2");
    check(std::fabs(st::nctCdf(0.4, 9, 1.2) - 0.2096974635595351) <= 1e-12 + 1e-9 * 0.2096974635595351, "nct cdf t=0.4 df=9 nc=1.2");
    check(std::fabs(st::nctSf(0.4, 9, 1.2) - 0.7903025364404649) <= 1e-12 + 1e-9 * 0.7903025364404649, "nct sf t=0.4 df=9 nc=1.2");
    check(std::fabs(st::nctCdf(1.9, 9, 1.2) - 0.722772342009596) <= 1e-12 + 1e-9 * 0.722772342009596, "nct cdf t=1.9 df=9 nc=1.2");
    check(std::fabs(st::nctSf(1.9, 9, 1.2) - 0.27722765799040405) <= 1e-12 + 1e-9 * 0.27722765799040405, "nct sf t=1.9 df=9 nc=1.2");
    check(std::fabs(st::nctCdf(6, 9, 1.2) - 0.9980131876141106) <= 1e-12 + 1e-9 * 0.9980131876141106, "nct cdf t=6 df=9 nc=1.2");
    check(std::fabs(st::nctSf(6, 9, 1.2) - 0.0019868123858894217) <= 1e-12 + 1e-9 * 0.0019868123858894217, "nct sf t=6 df=9 nc=1.2");
    check(std::fabs(st::nctCdf(-2.5, 9, 3.7) - 2.4960484116854113e-08) <= 1e-12 + 1e-9 * 2.4960484116854113e-08, "nct cdf t=-2.5 df=9 nc=3.7");
    check(std::fabs(st::nctSf(-2.5, 9, 3.7) - 0.9999999750395159) <= 1e-12 + 1e-9 * 0.9999999750395159, "nct sf t=-2.5 df=9 nc=3.7");
    check(std::fabs(st::nctCdf(0.4, 9, 3.7) - 0.0004896380201980561) <= 1e-12 + 1e-9 * 0.0004896380201980561, "nct cdf t=0.4 df=9 nc=3.7");
    check(std::fabs(st::nctSf(0.4, 9, 3.7) - 0.9995103619798019) <= 1e-12 + 1e-9 * 0.9995103619798019, "nct sf t=0.4 df=9 nc=3.7");
    check(std::fabs(st::nctCdf(1.9, 9, 3.7) - 0.04559020570301641) <= 1e-12 + 1e-9 * 0.04559020570301641, "nct cdf t=1.9 df=9 nc=3.7");
    check(std::fabs(st::nctSf(1.9, 9, 3.7) - 0.9544097942969836) <= 1e-12 + 1e-9 * 0.9544097942969836, "nct sf t=1.9 df=9 nc=3.7");
    check(std::fabs(st::nctCdf(6, 9, 3.7) - 0.8958066537121924) <= 1e-12 + 1e-9 * 0.8958066537121924, "nct cdf t=6 df=9 nc=3.7");
    check(std::fabs(st::nctSf(6, 9, 3.7) - 0.10419334628780762) <= 1e-12 + 1e-9 * 0.10419334628780762, "nct sf t=6 df=9 nc=3.7");
    check(std::fabs(st::nctCdf(-2.5, 30, -2) - 0.3242763010271825) <= 1e-12 + 1e-9 * 0.3242763010271825, "nct cdf t=-2.5 df=30 nc=-2");
    check(std::fabs(st::nctSf(-2.5, 30, -2) - 0.6757236989728175) <= 1e-12 + 1e-9 * 0.6757236989728175, "nct sf t=-2.5 df=30 nc=-2");
    check(std::fabs(st::nctCdf(0.4, 30, -2) - 0.9916565088237621) <= 1e-12 + 1e-9 * 0.9916565088237621, "nct cdf t=0.4 df=30 nc=-2");
    check(std::fabs(st::nctSf(0.4, 30, -2) - 0.008343491176237908) <= 1e-12 + 1e-9 * 0.008343491176237908, "nct sf t=0.4 df=30 nc=-2");
    check(std::fabs(st::nctCdf(1.9, 30, -2) - 0.9999207004252189) <= 1e-12 + 1e-9 * 0.9999207004252189, "nct cdf t=1.9 df=30 nc=-2");
    check(std::fabs(st::nctSf(1.9, 30, -2) - 7.929957478114771e-05) <= 1e-12 + 1e-9 * 7.929957478114771e-05, "nct sf t=1.9 df=30 nc=-2");
    check(std::fabs(st::nctCdf(6, 30, -2) - 0.9999999999615969) <= 1e-12 + 1e-9 * 0.9999999999615969, "nct cdf t=6 df=30 nc=-2");
    check(std::fabs(st::nctSf(6, 30, -2) - 3.8403016942439294e-11) <= 1e-12 + 1e-9 * 3.8403016942439294e-11, "nct sf t=6 df=30 nc=-2");
    check(std::fabs(st::nctCdf(-2.5, 30, 0) - 0.009057824534033346) <= 1e-12 + 1e-9 * 0.009057824534033346, "nct cdf t=-2.5 df=30 nc=0");
    check(std::fabs(st::nctSf(-2.5, 30, 0) - 0.9909421754659666) <= 1e-12 + 1e-9 * 0.9909421754659666, "nct sf t=-2.5 df=30 nc=0");
    check(std::fabs(st::nctCdf(0.4, 30, 0) - 0.654004741742904) <= 1e-12 + 1e-9 * 0.654004741742904, "nct cdf t=0.4 df=30 nc=0");
    check(std::fabs(st::nctSf(0.4, 30, 0) - 0.345995258257096) <= 1e-12 + 1e-9 * 0.345995258257096, "nct sf t=0.4 df=30 nc=0");
    check(std::fabs(st::nctCdf(1.9, 30, 0) - 0.9664585380007016) <= 1e-12 + 1e-9 * 0.9664585380007016, "nct cdf t=1.9 df=30 nc=0");
    check(std::fabs(st::nctSf(1.9, 30, 0) - 0.03354146199929847) <= 1e-12 + 1e-9 * 0.03354146199929847, "nct sf t=1.9 df=30 nc=0");
    check(std::fabs(st::nctCdf(6, 30, 0) - 0.9999993028615617) <= 1e-12 + 1e-9 * 0.9999993028615617, "nct cdf t=6 df=30 nc=0");
    check(std::fabs(st::nctSf(6, 30, 0) - 6.971384383602386e-07) <= 1e-12 + 1e-9 * 6.971384383602386e-07, "nct sf t=6 df=30 nc=0");
    check(std::fabs(st::nctCdf(-2.5, 30, 1.2) - 0.00022410854636418956) <= 1e-12 + 1e-9 * 0.00022410854636418956, "nct cdf t=-2.5 df=30 nc=1.2");
    check(std::fabs(st::nctSf(-2.5, 30, 1.2) - 0.9997758914536358) <= 1e-12 + 1e-9 * 0.9997758914536358, "nct sf t=-2.5 df=30 nc=1.2");
    check(std::fabs(st::nctCdf(0.4, 30, 1.2) - 0.21120128400654498) <= 1e-12 + 1e-9 * 0.21120128400654498, "nct cdf t=0.4 df=30 nc=1.2");
    check(std::fabs(st::nctSf(0.4, 30, 1.2) - 0.788798715993455) <= 1e-12 + 1e-9 * 0.788798715993455, "nct sf t=0.4 df=30 nc=1.2");
    check(std::fabs(st::nctCdf(1.9, 30, 1.2) - 0.7468249835369813) <= 1e-12 + 1e-9 * 0.7468249835369813, "nct cdf t=1.9 df=30 nc=1.2");
    check(std::fabs(st::nctSf(1.9, 30, 1.2) - 0.25317501646301865) <= 1e-12 + 1e-9 * 0.25317501646301865, "nct sf t=1.9 df=30 nc=1.2");
    check(std::fabs(st::nctCdf(6, 30, 1.2) - 0.9999362825691372) <= 1e-12 + 1e-9 * 0.9999362825691372, "nct cdf t=6 df=30 nc=1.2");
    check(std::fabs(st::nctSf(6, 30, 1.2) - 6.37174308627914e-05) <= 1e-12 + 1e-9 * 6.37174308627914e-05, "nct sf t=6 df=30 nc=1.2");
    check(std::fabs(st::nctCdf(-2.5, 30, 3.7) - 1.7722857094246884e-09) <= 1e-12 + 1e-9 * 1.7722857094246884e-09, "nct cdf t=-2.5 df=30 nc=3.7");
    check(std::fabs(st::nctSf(-2.5, 30, 3.7) - 0.9999999982277142) <= 1e-12 + 1e-9 * 0.9999999982277142, "nct sf t=-2.5 df=30 nc=3.7");
    check(std::fabs(st::nctCdf(0.4, 30, 3.7) - 0.0004852688408959728) <= 1e-12 + 1e-9 * 0.0004852688408959728, "nct cdf t=0.4 df=30 nc=3.7");
    check(std::fabs(st::nctSf(0.4, 30, 3.7) - 0.999514731159104) <= 1e-12 + 1e-9 * 0.999514731159104, "nct sf t=0.4 df=30 nc=3.7");
    check(std::fabs(st::nctCdf(1.9, 30, 3.7) - 0.038925549777711475) <= 1e-12 + 1e-9 * 0.038925549777711475, "nct cdf t=1.9 df=30 nc=3.7");
    check(std::fabs(st::nctSf(1.9, 30, 3.7) - 0.9610744502222885) <= 1e-12 + 1e-9 * 0.9610744502222885, "nct sf t=1.9 df=30 nc=3.7");
    check(std::fabs(st::nctCdf(6, 30, 3.7) - 0.9635100752236155) <= 1e-12 + 1e-9 * 0.9635100752236155, "nct cdf t=6 df=30 nc=3.7");
    check(std::fabs(st::nctSf(6, 30, 3.7) - 0.03648992477638448) <= 1e-12 + 1e-9 * 0.03648992477638448, "nct sf t=6 df=30 nc=3.7");
    check(std::fabs(st::nctCdf(-2.5, 200, -2) - 0.31099473386253357) <= 1e-12 + 1e-9 * 0.31099473386253357, "nct cdf t=-2.5 df=200 nc=-2");
    check(std::fabs(st::nctSf(-2.5, 200, -2) - 0.6890052661374664) <= 1e-12 + 1e-9 * 0.6890052661374664, "nct sf t=-2.5 df=200 nc=-2");
    check(std::fabs(st::nctCdf(0.4, 200, -2) - 0.991780524753986) <= 1e-12 + 1e-9 * 0.991780524753986, "nct cdf t=0.4 df=200 nc=-2");
    check(std::fabs(st::nctSf(0.4, 200, -2) - 0.00821947524601401) <= 1e-12 + 1e-9 * 0.00821947524601401, "nct sf t=0.4 df=200 nc=-2");
    check(std::fabs(st::nctCdf(1.9, 200, -2) - 0.9999478313374842) <= 1e-12 + 1e-9 * 0.9999478313374842, "nct cdf t=1.9 df=200 nc=-2");
    check(std::fabs(st::nctSf(1.9, 200, -2) - 5.216866251578703e-05) <= 1e-12 + 1e-9 * 5.216866251578703e-05, "nct sf t=1.9 df=200 nc=-2");
    check(std::fabs(st::nctCdf(6, 200, -2) - 0.9999999999999912) <= 1e-12 + 1e-9 * 0.9999999999999912, "nct cdf t=6 df=200 nc=-2");
    check(std::fabs(st::nctSf(6, 200, -2) - 8.783943154608524e-15) <= 1e-12 + 1e-9 * 8.783943154608524e-15, "nct sf t=6 df=200 nc=-2");
    check(std::fabs(st::nctCdf(-2.5, 200, 0) - 0.006611586320850398) <= 1e-12 + 1e-9 * 0.006611586320850398, "nct cdf t=-2.5 df=200 nc=0");
    check(std::fabs(st::nctSf(-2.5, 200, 0) - 0.9933884136791497) <= 1e-12 + 1e-9 * 0.9933884136791497, "nct sf t=-2.5 df=200 nc=0");
    check(std::fabs(st::nctCdf(0.4, 200, 0) - 0.6552082978369523) <= 1e-12 + 1e-9 * 0.6552082978369523, "nct cdf t=0.4 df=200 nc=0");
    check(std::fabs(st::nctSf(0.4, 200, 0) - 0.34479170216304766) <= 1e-12 + 1e-9 * 0.34479170216304766, "nct sf t=0.4 df=200 nc=0");
    check(std::fabs(st::nctCdf(1.9, 200, 0) - 0.9705641138358929) <= 1e-12 + 1e-9 * 0.9705641138358929, "nct cdf t=1.9 df=200 nc=0");
    check(std::fabs(st::nctSf(1.9, 200, 0) - 0.029435886164107077) <= 1e-12 + 1e-9 * 0.029435886164107077, "nct sf t=1.9 df=200 nc=0");
    check(std::fabs(st::nctCdf(6, 200, 0) - 0.9999999954424398) <= 1e-12 + 1e-9 * 0.9999999954424398, "nct cdf t=6 df=200 nc=0");
    check(std::fabs(st::nctSf(6, 200, 0) - 4.557560174405173e-09) <= 1e-12 + 1e-9 * 4.557560174405173e-09, "nct sf t=6 df=200 nc=0");
    check(std::fabs(st::nctCdf(-2.5, 200, 1.2) - 0.00012195881874776602) <= 1e-12 + 1e-9 * 0.00012195881874776602, "nct cdf t=-2.5 df=200 nc=1.2");
    check(std::fabs(st::nctSf(-2.5, 200, 1.2) - 0.9998780411812522) <= 1e-12 + 1e-9 * 0.9998780411812522, "nct sf t=-2.5 df=200 nc=1.2");
    check(std::fabs(st::nctCdf(0.4, 200, 1.2) - 0.21175695794490035) <= 1e-12 + 1e-9 * 0.21175695794490035, "nct cdf t=0.4 df=200 nc=1.2");
    check(std::fabs(st::nctSf(0.4, 200, 1.2) - 0.7882430420550997) <= 1e-12 + 1e-9 * 0.7882430420550997, "nct sf t=0.4 df=200 nc=1.2");
    check(std::fabs(st::nctCdf(1.9, 200, 1.2) - 0.7563155999733931) <= 1e-12 + 1e-9 * 0.7563155999733931, "nct cdf t=1.9 df=200 nc=1.2");
    check(std::fabs(st::nctSf(1.9, 200, 1.2) - 0.24368440002660682) <= 1e-12 + 1e-9 * 0.24368440002660682, "nct sf t=1.9 df=200 nc=1.2");
    check(std::fabs(st::nctCdf(6, 200, 1.2) - 0.999997832208227) <= 1e-12 + 1e-9 * 0.999997832208227, "nct cdf t=6 df=200 nc=1.2");
    check(std::fabs(st::nctSf(6, 200, 1.2) - 2.167791772972255e-06) <= 1e-12 + 1e-9 * 2.167791772972255e-06, "nct sf t=6 df=200 nc=1.2");
    check(std::fabs(st::nctCdf(-2.5, 200, 3.7) - 3.882230456434075e-10) <= 1e-12 + 1e-9 * 3.882230456434075e-10, "nct cdf t=-2.5 df=200 nc=3.7");
    check(std::fabs(st::nctSf(-2.5, 200, 3.7) - 0.9999999996117769) <= 1e-12 + 1e-9 * 0.9999999996117769, "nct sf t=-2.5 df=200 nc=3.7");
    check(std::fabs(st::nctCdf(0.4, 200, 3.7) - 0.00048369991137077765) <= 1e-12 + 1e-9 * 0.00048369991137077765, "nct cdf t=0.4 df=200 nc=3.7");
    check(std::fabs(st::nctSf(0.4, 200, 3.7) - 0.9995163000886292) <= 1e-12 + 1e-9 * 0.9995163000886292, "nct sf t=0.4 df=200 nc=3.7");
    check(std::fabs(st::nctCdf(1.9, 200, 3.7) - 0.03638350036095131) <= 1e-12 + 1e-9 * 0.03638350036095131, "nct cdf t=1.9 df=200 nc=3.7");
    check(std::fabs(st::nctSf(1.9, 200, 3.7) - 0.9636164996390487) <= 1e-12 + 1e-9 * 0.9636164996390487, "nct sf t=1.9 df=200 nc=3.7");
    check(std::fabs(st::nctCdf(6, 200, 3.7) - 0.9859787994062478) <= 1e-12 + 1e-9 * 0.9859787994062478, "nct cdf t=6 df=200 nc=3.7");
    check(std::fabs(st::nctSf(6, 200, 3.7) - 0.014021200593752172) <= 1e-12 + 1e-9 * 0.014021200593752172, "nct sf t=6 df=200 nc=3.7");
    check(std::fabs(st::nctCdf(-2.5, 50000, -2) - 0.30854744026800596) <= 1e-12 + 1e-9 * 0.30854744026800596, "nct cdf t=-2.5 df=50000 nc=-2");
    check(std::fabs(st::nctSf(-2.5, 50000, -2) - 0.691452559731994) <= 1e-12 + 1e-9 * 0.691452559731994, "nct sf t=-2.5 df=50000 nc=-2");
    check(std::fabs(st::nctCdf(0.4, 50000, -2) - 0.9918023762889603) <= 1e-12 + 1e-9 * 0.9918023762889603, "nct cdf t=0.4 df=50000 nc=-2");
    check(std::fabs(st::nctSf(0.4, 50000, -2) - 0.008197623711039725) <= 1e-12 + 1e-9 * 0.008197623711039725, "nct sf t=0.4 df=50000 nc=-2");
    check(std::fabs(st::nctCdf(1.9, 50000, -2) - 0.9999518877827408) <= 1e-12 + 1e-9 * 0.9999518877827408, "nct cdf t=1.9 df=50000 nc=-2");
    check(std::fabs(st::nctSf(1.9, 50000, -2) - 4.811221725923437e-05) <= 1e-12 + 1e-9 * 4.811221725923437e-05, "nct sf t=1.9 df=50000 nc=-2");
    check(std::fabs(st::nctCdf(6, 50000, -2) - 0.9999999999999993) <= 1e-12 + 1e-9 * 0.9999999999999993, "nct cdf t=6 df=50000 nc=-2");
    check(std::fabs(st::nctSf(6, 50000, -2) - 6.297804679073598e-16) <= 1e-12 + 1e-9 * 6.297804679073598e-16, "nct sf t=6 df=50000 nc=-2");
    check(std::fabs(st::nctCdf(-2.5, 50000, 0) - 0.006211253905555797) <= 1e-12 + 1e-9 * 0.006211253905555797, "nct cdf t=-2.5 df=50000 nc=0");
    check(std::fabs(st::nctSf(-2.5, 50000, 0) - 0.9937887460944442) <= 1e-12 + 1e-9 * 0.9937887460944442, "nct sf t=-2.5 df=50000 nc=0");
    check(std::fabs(st::nctCdf(0.4, 50000, 0) - 0.6554208872260334) <= 1e-12 + 1e-9 * 0.6554208872260334, "nct cdf t=0.4 df=50000 nc=0");
    check(std::fabs(st::nctSf(0.4, 50000, 0) - 0.3445791127739665) <= 1e-12 + 1e-9 * 0.3445791127739665, "nct sf t=0.4 df=50000 nc=0");
    check(std::fabs(st::nctCdf(1.9, 50000, 0) - 0.9712805665243984) <= 1e-12 + 1e-9 * 0.9712805665243984, "nct cdf t=1.9 df=50000 nc=0");
    check(std::fabs(st::nctSf(1.9, 50000, 0) - 0.02871943347560154) <= 1e-12 + 1e-9 * 0.02871943347560154, "nct sf t=1.9 df=50000 nc=0");
    check(std::fabs(st::nctCdf(6, 50000, 0) - 0.9999999990066483) <= 1e-12 + 1e-9 * 0.9999999990066483, "nct cdf t=6 df=50000 nc=0");
    check(std::fabs(st::nctSf(6, 50000, 0) - 9.933517623468953e-10) <= 1e-12 + 1e-9 * 9.933517623468953e-10, "nct sf t=6 df=50000 nc=0");
    check(std::fabs(st::nctCdf(-2.5, 50000, 1.2) - 0.00010785416714612882) <= 1e-12 + 1e-9 * 0.00010785416714612882, "nct cdf t=-2.5 df=50000 nc=1.2");
    check(std::fabs(st::nctSf(-2.5, 50000, 1.2) - 0.9998921458328539) <= 1e-12 + 1e-9 * 0.9998921458328539, "nct sf t=-2.5 df=50000 nc=1.2");
    check(std::fabs(st::nctCdf(0.4, 50000, 1.2) - 0.21185500460375056) <= 1e-12 + 1e-9 * 0.21185500460375056, "nct cdf t=0.4 df=50000 nc=1.2");
    check(std::fabs(st::nctSf(0.4, 50000, 1.2) - 0.7881449953962494) <= 1e-12 + 1e-9 * 0.7881449953962494, "nct sf t=0.4 df=50000 nc=1.2");
    check(std::fabs(st::nctCdf(1.9, 50000, 1.2) - 0.758029436151863) <= 1e-12 + 1e-9 * 0.758029436151863, "nct cdf t=1.9 df=50000 nc=1.2");
    check(std::fabs(st::nctSf(1.9, 50000, 1.2) - 0.24197056384813695) <= 1e-12 + 1e-9 * 0.24197056384813695, "nct sf t=1.9 df=50000 nc=1.2");
    check(std::fabs(st::nctCdf(6, 50000, 1.2) - 0.9999992031241199) <= 1e-12 + 1e-9 * 0.9999992031241199, "nct cdf t=6 df=50000 nc=1.2");
    check(std::fabs(st::nctSf(6, 50000, 1.2) - 7.968758800968845e-07) <= 1e-12 + 1e-9 * 7.968758800968845e-07, "nct sf t=6 df=50000 nc=1.2");
    check(std::fabs(st::nctCdf(-2.5, 50000, 3.7) - 2.8268596118715284e-10) <= 1e-12 + 1e-9 * 2.8268596118715284e-10, "nct cdf t=-2.5 df=50000 nc=3.7");
    check(std::fabs(st::nctSf(-2.5, 50000, 3.7) - 0.999999999717314) <= 1e-12 + 1e-9 * 0.999999999717314, "nct sf t=-2.5 df=50000 nc=3.7");
    check(std::fabs(st::nctCdf(0.4, 50000, 3.7) - 0.00048342524483040877) <= 1e-12 + 1e-9 * 0.00048342524483040877, "nct cdf t=0.4 df=50000 nc=3.7");
    check(std::fabs(st::nctSf(0.4, 50000, 3.7) - 0.9995165747551695) <= 1e-12 + 1e-9 * 0.9995165747551695, "nct sf t=0.4 df=50000 nc=3.7");
    check(std::fabs(st::nctCdf(1.9, 50000, 3.7) - 0.035932134167974) <= 1e-12 + 1e-9 * 0.035932134167974, "nct cdf t=1.9 df=50000 nc=3.7");
    check(std::fabs(st::nctSf(1.9, 50000, 3.7) - 0.964067865832026) <= 1e-12 + 1e-9 * 0.964067865832026, "nct sf t=1.9 df=50000 nc=3.7");
    check(std::fabs(st::nctCdf(6, 50000, 3.7) - 0.9892633101699128) <= 1e-12 + 1e-9 * 0.9892633101699128, "nct cdf t=6 df=50000 nc=3.7");
    check(std::fabs(st::nctSf(6, 50000, 3.7) - 0.010736689830087232) <= 1e-12 + 1e-9 * 0.010736689830087232, "nct sf t=6 df=50000 nc=3.7");
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 10.0;
    s.delta = 2.0; s.sigma = 3.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 9.0, "power 0: ok, df");
        value("power 0 T1 TWO: nc", r.nc, 2.1081851067789197); value("power 0: crit", r.crit, 2.2621571627982053, 1e-10);
        check(std::fabs(r.power - 0.4692343078511545) <= 2e-10, "power 0 T1 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 10.0;
    s.delta = 2.0; s.sigma = 3.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 9.0, "power 1: ok, df");
        value("power 1 T1 TWO: nc", r.nc, 2.1081851067789197); value("power 1: crit", r.crit, 3.2498355415921263, 1e-10);
        check(std::fabs(r.power - 0.20117345576532863) <= 2e-10, "power 1 T1 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 10.0;
    s.delta = 2.0; s.sigma = 3.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 9.0, "power 2: ok, df");
        value("power 2 T1 LESS: nc", r.nc, 2.1081851067789197); value("power 2: crit", r.crit, 1.8331129326562372, 1e-10);
        check(std::fabs(r.power - 0.00015286725600316062) <= 2e-10, "power 2 T1 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 10.0;
    s.delta = 2.0; s.sigma = 3.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 9.0, "power 3: ok, df");
        value("power 3 T1 LESS: nc", r.nc, 2.1081851067789197); value("power 3: crit", r.crit, 2.8214379250258093, 1e-10);
        check(std::fabs(r.power - 1.5093091338671114e-05) <= 2e-10, "power 3 T1 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 10.0;
    s.delta = 2.0; s.sigma = 3.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 9.0, "power 4: ok, df");
        value("power 4 T1 GREATER: nc", r.nc, 2.1081851067789197); value("power 4: crit", r.crit, 1.8331129326562372, 1e-10);
        check(std::fabs(r.power - 0.6184863173855496) <= 2e-10, "power 4 T1 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 10.0;
    s.delta = 2.0; s.sigma = 3.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 9.0, "power 5: ok, df");
        value("power 5 T1 GREATER: nc", r.nc, 2.1081851067789197); value("power 5: crit", r.crit, 2.8214379250258093, 1e-10);
        check(std::fabs(r.power - 0.2990991040809299) <= 2e-10, "power 5 T1 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 34.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 33.0, "power 6: ok, df");
        value("power 6 T1 TWO: nc", r.nc, 2.9154759474226504); value("power 6: crit", r.crit, 2.0345152974493383, 1e-10);
        check(std::fabs(r.power - 0.807777501279274) <= 2e-10, "power 6 T1 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 34.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 33.0, "power 7: ok, df");
        value("power 7 T1 TWO: nc", r.nc, 2.9154759474226504); value("power 7: crit", r.crit, 2.733276642350836, 1e-10);
        check(std::fabs(r.power - 0.5765038584261405) <= 2e-10, "power 7 T1 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 34.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 33.0, "power 8: ok, df");
        value("power 8 T1 LESS: nc", r.nc, 2.9154759474226504); value("power 8: crit", r.crit, 1.6923603090303445, 1e-10);
        check(std::fabs(r.power - 3.356506922173874e-06) <= 2e-10, "power 8 T1 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 34.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 33.0, "power 9: ok, df");
        value("power 9 T1 LESS: nc", r.nc, 2.9154759474226504); value("power 9: crit", r.crit, 2.444794199807806, 1e-10);
        check(std::fabs(r.power - 1.453594332277621e-07) <= 2e-10, "power 9 T1 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 34.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 33.0, "power 10: ok, df");
        value("power 10 T1 GREATER: nc", r.nc, 2.9154759474226504); value("power 10: crit", r.crit, 1.6923603090303445, 1e-10);
        check(std::fabs(r.power - 0.8868653118499608) <= 2e-10, "power 10 T1 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 34.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 33.0, "power 11: ok, df");
        value("power 11 T1 GREATER: nc", r.nc, 2.9154759474226504); value("power 11: crit", r.crit, 2.444794199807806, 1e-10);
        check(std::fabs(r.power - 0.680435442708629) <= 2e-10, "power 11 T1 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 2.0;
    s.delta = 5.0; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 1.0, "power 12: ok, df");
        value("power 12 T1 TWO: nc", r.nc, 7.0710678118654755); value("power 12: crit", r.crit, 12.706204736174705, 1e-10);
        check(std::fabs(r.power - 0.42096140914950353) <= 2e-10, "power 12 T1 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 2.0;
    s.delta = 5.0; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 1.0, "power 13: ok, df");
        value("power 13 T1 TWO: nc", r.nc, 7.0710678118654755); value("power 13: crit", r.crit, 63.65674116287158, 1e-10);
        check(std::fabs(r.power - 0.08843718414944775) <= 2e-10, "power 13 T1 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 2.0;
    s.delta = 5.0; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 1.0, "power 14: ok, df");
        value("power 14 T1 LESS: nc", r.nc, 7.0710678118654755); value("power 14: crit", r.crit, 6.313751514675044, 1e-10);
        check(std::fabs(r.power - 1.3281087780380645e-14) <= 2e-10, "power 14 T1 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 2.0;
    s.delta = 5.0; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 1.0, "power 15: ok, df");
        value("power 15 T1 LESS: nc", r.nc, 7.0710678118654755); value("power 15: crit", r.crit, 31.82051595377396, 1e-10);
        check(std::fabs(r.power - 2.4703132081211032e-15) <= 2e-10, "power 15 T1 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 2.0;
    s.delta = 5.0; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 1.0, "power 16: ok, df");
        value("power 16 T1 GREATER: nc", r.nc, 7.0710678118654755); value("power 16: crit", r.crit, 6.313751514675044, 1e-10);
        check(std::fabs(r.power - 0.7313421692851385) <= 2e-10, "power 16 T1 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 2.0;
    s.delta = 5.0; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 1.0, "power 17: ok, df");
        value("power 17 T1 GREATER: nc", r.nc, 7.0710678118654755); value("power 17: crit", r.crit, 31.82051595377396, 1e-10);
        check(std::fabs(r.power - 0.17576988413569913) <= 2e-10, "power 17 T1 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 120.0;
    s.delta = -0.3; s.sigma = 1.1;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 119.0, "power 18: ok, df");
        value("power 18 T1 TWO: nc", r.nc, -2.987577586391815); value("power 18: crit", r.crit, 1.9800998764569402, 1e-10);
        check(std::fabs(r.power - 0.842171040467754) <= 2e-10, "power 18 T1 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 120.0;
    s.delta = -0.3; s.sigma = 1.1;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 119.0, "power 19: ok, df");
        value("power 19 T1 TWO: nc", r.nc, -2.987577586391815); value("power 19: crit", r.crit, 2.6177759764908592, 1e-10);
        check(std::fabs(r.power - 0.6443314844623548) <= 2e-10, "power 19 T1 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 120.0;
    s.delta = -0.3; s.sigma = 1.1;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 119.0, "power 20: ok, df");
        value("power 20 T1 LESS: nc", r.nc, -2.987577586391815); value("power 20: crit", r.crit, 1.6577592849428335, 1e-10);
        check(std::fabs(r.power - 0.9075257420498033) <= 2e-10, "power 20 T1 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 120.0;
    s.delta = -0.3; s.sigma = 1.1;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 119.0, "power 21: ok, df");
        value("power 21 T1 LESS: nc", r.nc, -2.987577586391815); value("power 21: crit", r.crit, 2.35809255583167, 1e-10);
        check(std::fabs(r.power - 0.7347318271392727) <= 2e-10, "power 21 T1 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 120.0;
    s.delta = -0.3; s.sigma = 1.1;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 119.0, "power 22: ok, df");
        value("power 22 T1 GREATER: nc", r.nc, -2.987577586391815); value("power 22: crit", r.crit, 1.6577592849428335, 1e-10);
        check(std::fabs(r.power - 1.9596946762270775e-06) <= 2e-10, "power 22 T1 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 120.0;
    s.delta = -0.3; s.sigma = 1.1;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 119.0, "power 23: ok, df");
        value("power 23 T1 GREATER: nc", r.nc, -2.987577586391815); value("power 23: crit", r.crit, 2.35809255583167, 1e-10);
        check(std::fabs(r.power - 6.440362483291565e-08) <= 2e-10, "power 23 T1 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 64.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 126.0, "power 24: ok, df");
        value("power 24 T2 TWO: nc", r.nc, 2.8284271247461903); value("power 24: crit", r.crit, 1.9789706019906288, 1e-10);
        check(std::fabs(r.power - 0.8014595579222544) <= 2e-10, "power 24 T2 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 64.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 126.0, "power 25: ok, df");
        value("power 25 T2 TWO: nc", r.nc, 2.8284271247461903); value("power 25: crit", r.crit, 2.615412127078789, 1e-10);
        check(std::fabs(r.power - 0.5852510203720298) <= 2e-10, "power 25 T2 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 64.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 126.0, "power 26: ok, df");
        value("power 26 T2 LESS: nc", r.nc, 2.8284271247461903); value("power 26: crit", r.crit, 1.657036981990713, 1e-10);
        check(std::fabs(r.power - 4.131985367192021e-06) <= 2e-10, "power 26 T2 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 64.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 126.0, "power 27: ok, df");
        value("power 27 T2 LESS: nc", r.nc, 2.8284271247461903); value("power 27: crit", r.crit, 2.3563073587182872, 1e-10);
        check(std::fabs(r.power - 1.4886656084754646e-07) <= 2e-10, "power 27 T2 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 64.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 126.0, "power 28: ok, df");
        value("power 28 T2 GREATER: nc", r.nc, 2.8284271247461903); value("power 28: crit", r.crit, 1.657036981990713, 1e-10);
        check(std::fabs(r.power - 0.8786641914041018) <= 2e-10, "power 28 T2 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 64.0;
    s.delta = 0.5; s.sigma = 1.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 126.0, "power 29: ok, df");
        value("power 29 T2 GREATER: nc", r.nc, 2.8284271247461903); value("power 29: crit", r.crit, 2.3563073587182872, 1e-10);
        check(std::fabs(r.power - 0.6814149345363432) <= 2e-10, "power 29 T2 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 5.0;
    s.delta = 3.0; s.sigma = 2.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 8.0, "power 30: ok, df");
        value("power 30 T2 TWO: nc", r.nc, 2.3717082451262845); value("power 30: crit", r.crit, 2.3060041352041662, 1e-10);
        check(std::fabs(r.power - 0.5493855977623961) <= 2e-10, "power 30 T2 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 5.0;
    s.delta = 3.0; s.sigma = 2.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 8.0, "power 31: ok, df");
        value("power 31 T2 TWO: nc", r.nc, 2.3717082451262845); value("power 31: crit", r.crit, 3.3553873313333953, 1e-10);
        check(std::fabs(r.power - 0.2505331626195354) <= 2e-10, "power 31 T2 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 5.0;
    s.delta = 3.0; s.sigma = 2.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 8.0, "power 32: ok, df");
        value("power 32 T2 LESS: nc", r.nc, 2.3717082451262845); value("power 32: crit", r.crit, 1.859548037530898, 1e-10);
        check(std::fabs(r.power - 6.148626375431475e-05) <= 2e-10, "power 32 T2 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 5.0;
    s.delta = 3.0; s.sigma = 2.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 8.0, "power 33: ok, df");
        value("power 33 T2 LESS: nc", r.nc, 2.3717082451262845); value("power 33: crit", r.crit, 2.896459447709623, 1e-10);
        check(std::fabs(r.power - 6.007364676194785e-06) <= 2e-10, "power 33 T2 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 5.0;
    s.delta = 3.0; s.sigma = 2.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 8.0, "power 34: ok, df");
        value("power 34 T2 GREATER: nc", r.nc, 2.3717082451262845); value("power 34: crit", r.crit, 1.859548037530898, 1e-10);
        check(std::fabs(r.power - 0.6984885333711599) <= 2e-10, "power 34 T2 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 5.0;
    s.delta = 3.0; s.sigma = 2.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 8.0, "power 35: ok, df");
        value("power 35 T2 GREATER: nc", r.nc, 2.3717082451262845); value("power 35: crit", r.crit, 2.896459447709623, 1e-10);
        check(std::fabs(r.power - 0.36421507279651777) <= 2e-10, "power 35 T2 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 40.0;
    s.delta = -4.0; s.sigma = 9.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 78.0, "power 36: ok, df");
        value("power 36 T2 TWO: nc", r.nc, -1.987615979999813); value("power 36: crit", r.crit, 1.9908470688116908, 1e-10);
        check(std::fabs(r.power - 0.5013013602839532) <= 2e-10, "power 36 T2 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 40.0;
    s.delta = -4.0; s.sigma = 9.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 78.0, "power 37: ok, df");
        value("power 37 T2 TWO: nc", r.nc, -1.987615979999813); value("power 37: crit", r.crit, 2.6403400152921273, 1e-10);
        check(std::fabs(r.power - 0.26424677942521724) <= 2e-10, "power 37 T2 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 40.0;
    s.delta = -4.0; s.sigma = 9.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 78.0, "power 38: ok, df");
        value("power 38 T2 LESS: nc", r.nc, -1.987615979999813); value("power 38: crit", r.crit, 1.664624644506615, 1e-10);
        check(std::fabs(r.power - 0.6275900020373052) <= 2e-10, "power 38 T2 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 40.0;
    s.delta = -4.0; s.sigma = 9.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 78.0, "power 39: ok, df");
        value("power 39 T2 LESS: nc", r.nc, -1.987615979999813); value("power 39: crit", r.crit, 2.3751109582285177, 1e-10);
        check(std::fabs(r.power - 0.3545173571550283) <= 2e-10, "power 39 T2 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 40.0;
    s.delta = -4.0; s.sigma = 9.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 78.0, "power 40: ok, df");
        value("power 40 T2 GREATER: nc", r.nc, -1.987615979999813); value("power 40: crit", r.crit, 1.664624644506615, 1e-10);
        check(std::fabs(r.power - 0.00014992819762151) <= 2e-10, "power 40 T2 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 40.0;
    s.delta = -4.0; s.sigma = 9.0;
        const st::PowerResult r = st::power(s);
        check(r.ok && r.df == 78.0, "power 41: ok, df");
        value("power 41 T2 GREATER: nc", r.nc, -1.987615979999813); value("power 41: crit", r.crit, 2.3751109582285177, 1e-10);
        check(std::fabs(r.power - 9.335885277904077e-06) <= 2e-10, "power 41 T2 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 50.0;
    s.pa = 0.5; s.pb = 0.65;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 42: ok"); value("power 42: crit z", r.crit, 1.9599639845400545, 1e-10);
        check(std::fabs(r.power - 0.5671690727638015) <= 2e-10, "power 42 PROP1 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 50.0;
    s.pa = 0.5; s.pb = 0.65;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 43: ok"); value("power 43: crit z", r.crit, 2.575829303548901, 1e-10);
        check(std::fabs(r.power - 0.3168756067786192) <= 2e-10, "power 43 PROP1 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 50.0;
    s.pa = 0.5; s.pb = 0.65;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 44: ok"); value("power 44: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 3.939960700861735e-05) <= 2e-10, "power 44 PROP1 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 50.0;
    s.pa = 0.5; s.pb = 0.65;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 45: ok"); value("power 45: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 1.5625389888698989e-06) <= 2e-10, "power 45 PROP1 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 50.0;
    s.pa = 0.5; s.pb = 0.65;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 46: ok"); value("power 46: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.6912768400288627) <= 2e-10, "power 46 PROP1 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 50.0;
    s.pa = 0.5; s.pb = 0.65;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 47: ok"); value("power 47: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 0.4149120189374739) <= 2e-10, "power 47 PROP1 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 200.0;
    s.pa = 0.3; s.pb = 0.25;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 48: ok"); value("power 48: crit z", r.crit, 1.9599639845400545, 1e-10);
        check(std::fabs(r.power - 0.3296252148177373) <= 2e-10, "power 48 PROP1 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 200.0;
    s.pa = 0.3; s.pb = 0.25;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 49: ok"); value("power 49: crit z", r.crit, 2.575829303548901, 1e-10);
        check(std::fabs(r.power - 0.13720160185865327) <= 2e-10, "power 49 PROP1 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 200.0;
    s.pa = 0.3; s.pb = 0.25;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 50: ok"); value("power 50: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.45709450658004586) <= 2e-10, "power 50 PROP1 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 200.0;
    s.pa = 0.3; s.pb = 0.25;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 51: ok"); value("power 51: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 0.20355729262926353) <= 2e-10, "power 51 PROP1 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 200.0;
    s.pa = 0.3; s.pb = 0.25;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 52: ok"); value("power 52: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.0003707683358561775) <= 2e-10, "power 52 PROP1 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 200.0;
    s.pa = 0.3; s.pb = 0.25;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 53: ok"); value("power 53: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 2.1111304375298574e-05) <= 2e-10, "power 53 PROP1 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 12.0;
    s.pa = 0.1; s.pb = 0.4;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 54: ok"); value("power 54: crit z", r.crit, 1.9599639845400545, 1e-10);
        check(std::fabs(r.power - 0.821946509985025) <= 2e-10, "power 54 PROP1 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 12.0;
    s.pa = 0.1; s.pb = 0.4;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 55: ok"); value("power 55: crit z", r.crit, 2.575829303548901, 1e-10);
        check(std::fabs(r.power - 0.7068716155761507) <= 2e-10, "power 55 PROP1 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 12.0;
    s.pa = 0.1; s.pb = 0.4;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 56: ok"); value("power 56: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.0008782558777869787) <= 2e-10, "power 56 PROP1 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 12.0;
    s.pa = 0.1; s.pb = 0.4;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 57: ok"); value("power 57: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 0.00019562867481068313) <= 2e-10, "power 57 PROP1 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 12.0;
    s.pa = 0.1; s.pb = 0.4;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 58: ok"); value("power 58: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.8673727018880912) <= 2e-10, "power 58 PROP1 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 12.0;
    s.pa = 0.1; s.pb = 0.4;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 59: ok"); value("power 59: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 0.7570138060443679) <= 2e-10, "power 59 PROP1 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 100.0;
    s.pa = 0.6; s.pb = 0.45;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 60: ok"); value("power 60: crit z", r.crit, 1.9599639845400545, 1e-10);
        check(std::fabs(r.power - 0.5658981487946876) <= 2e-10, "power 60 PROP2 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 100.0;
    s.pa = 0.6; s.pb = 0.45;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 61: ok"); value("power 61: crit z", r.crit, 2.575829303548901, 1e-10);
        check(std::fabs(r.power - 0.3238234860544762) <= 2e-10, "power 61 PROP2 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 100.0;
    s.pa = 0.6; s.pb = 0.45;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 62: ok"); value("power 62: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 6.890417352126401e-05) <= 2e-10, "power 62 PROP2 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 100.0;
    s.pa = 0.6; s.pb = 0.45;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 63: ok"); value("power 63: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 3.3756541691461757e-06) <= 2e-10, "power 63 PROP2 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 100.0;
    s.pa = 0.6; s.pb = 0.45;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 64: ok"); value("power 64: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.6860270962134393) <= 2e-10, "power 64 PROP2 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 100.0;
    s.pa = 0.6; s.pb = 0.45;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 65: ok"); value("power 65: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 0.41890614005825555) <= 2e-10, "power 65 PROP2 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 300.0;
    s.pa = 0.2; s.pb = 0.27;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 66: ok"); value("power 66: crit z", r.crit, 1.9599639845400545, 1e-10);
        check(std::fabs(r.power - 0.5248458180932594) <= 2e-10, "power 66 PROP2 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 300.0;
    s.pa = 0.2; s.pb = 0.27;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 67: ok"); value("power 67: crit z", r.crit, 2.575829303548901, 1e-10);
        check(std::fabs(r.power - 0.28919769436308423) <= 2e-10, "power 67 PROP2 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 300.0;
    s.pa = 0.2; s.pb = 0.27;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 68: ok"); value("power 68: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.6474436555623448) <= 2e-10, "power 68 PROP2 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 300.0;
    s.pa = 0.2; s.pb = 0.27;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 69: ok"); value("power 69: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 0.3800307301492737) <= 2e-10, "power 69 PROP2 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 300.0;
    s.pa = 0.2; s.pb = 0.27;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 70: ok"); value("power 70: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.00011689121511756972) <= 2e-10, "power 70 PROP2 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 300.0;
    s.pa = 0.2; s.pb = 0.27;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 71: ok"); value("power 71: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 6.407832075455656e-06) <= 2e-10, "power 71 PROP2 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 20.0;
    s.pa = 0.5; s.pb = 0.1;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 72: ok"); value("power 72: crit z", r.crit, 1.9599639845400545, 1e-10);
        check(std::fabs(r.power - 0.8131279715606183) <= 2e-10, "power 72 PROP2 TWO a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 20.0;
    s.pa = 0.5; s.pb = 0.1;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 73: ok"); value("power 73: crit z", r.crit, 2.575829303548901, 1e-10);
        check(std::fabs(r.power - 0.5812083704563468) <= 2e-10, "power 73 PROP2 TWO a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 20.0;
    s.pa = 0.5; s.pb = 0.1;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 74: ok"); value("power 74: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 4.890041113408617e-07) <= 2e-10, "power 74 PROP2 LESS a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 20.0;
    s.pa = 0.5; s.pb = 0.1;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 75: ok"); value("power 75: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 7.862895168497308e-09) <= 2e-10, "power 75 PROP2 LESS a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 20.0;
    s.pa = 0.5; s.pb = 0.1;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 76: ok"); value("power 76: crit z", r.crit, 1.6448536269514729, 1e-10);
        check(std::fabs(r.power - 0.8924581729659555) <= 2e-10, "power 76 PROP2 GREATER a=0.05: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 20.0;
    s.pa = 0.5; s.pb = 0.1;
        const st::PowerResult r = st::power(s);
        check(r.ok, "power 77: ok"); value("power 77: crit z", r.crit, 2.3263478740408408, 1e-10);
        check(std::fabs(r.power - 0.685192514256056) <= 2e-10, "power 77 PROP2 GREATER a=0.01: power");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.delta = 0.5; s.sigma = 1.0;
        value("solveN 0 T1 TWO", st::solveN(s, 0.8), 34, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 1.0;
    s.delta = 0.5; s.sigma = 1.0;
        value("solveN 1 T1 GREATER", st::solveN(s, 0.9), 36, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 1.0;
    s.delta = -2.0; s.sigma = 5.0;
        value("solveN 2 T1 LESS", st::solveN(s, 0.8), 66, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.delta = 3.0; s.sigma = 1.0;
        value("solveN 3 T1 TWO", st::solveN(s, 0.8), 4, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.delta = 0.5; s.sigma = 1.0;
        value("solveN 4 T2 TWO", st::solveN(s, 0.8), 64, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.delta = 1.0; s.sigma = 1.0;
        value("solveN 5 T2 TWO", st::solveN(s, 0.95), 27, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 1.0;
    s.delta = 0.2; s.sigma = 1.0;
        value("solveN 6 T2 GREATER", st::solveN(s, 0.8), 310, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.01; s.n = 1.0;
    s.delta = 10.0; s.sigma = 4.0;
        value("solveN 7 T2 TWO", st::solveN(s, 0.99), 10, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.pa = 0.5; s.pb = 0.6;
        value("solveN 8 PROP1 TWO", st::solveN(s, 0.8), 194, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 1.0;
    s.pa = 0.3; s.pb = 0.2;
        value("solveN 9 PROP1 LESS", st::solveN(s, 0.9), 161, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.pa = 0.5; s.pb = 0.4;
        value("solveN 10 PROP2 TWO", st::solveN(s, 0.8), 388, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::LESS; s.alpha = 0.01; s.n = 1.0;
    s.pa = 0.15; s.pb = 0.25;
        value("solveN 11 PROP2 LESS", st::solveN(s, 0.8), 320, 0);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 1.0;
    s.delta = -0.5; s.sigma = 1.0;
        check(std::isnan(st::solveN(s, 0.8)), "solveN: effect against H1 refused");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.delta = 0.0; s.sigma = 1.0;
        check(std::isnan(st::solveN(s, 0.8)), "solveN: no effect refused");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.delta = 0.0001; s.sigma = 1.0;
        check(std::isnan(st::solveN(s, 0.9)), "solveN: above ten million refused");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 34.0;
    s.delta = 1.0; s.sigma = 1.0;
        value("solveEffect 0 T1 TWO", st::solveEffect(s, 0.8), 0.4950280979734407, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 10.0;
    s.delta = 1.0; s.sigma = 2.0;
        value("solveEffect 1 T1 LESS", st::solveEffect(s, 0.9), -2.009700599477311, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 2.0;
    s.delta = 1.0; s.sigma = 1.0;
        value("solveEffect 2 T1 TWO", st::solveEffect(s, 0.5), 6.078788848890648, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 64.0;
    s.delta = 1.0; s.sigma = 1.0;
        value("solveEffect 3 T2 TWO", st::solveEffect(s, 0.8), 0.49906917796582084, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::GREATER; s.alpha = 0.01; s.n = 8.0;
    s.delta = 1.0; s.sigma = 3.0;
        value("solveEffect 4 T2 GREATER", st::solveEffect(s, 0.8), 5.272382042590324, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 100.0;
    s.pa = 0.5; s.pb = 0.5;
        value("solveEffect 5 PROP1 TWO", st::solveEffect(s, 0.8), 0.6384341489380091, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 40.0;
    s.pa = 0.3; s.pb = 0.5;
        value("solveEffect 6 PROP1 LESS", st::solveEffect(s, 0.8), 0.13530226726406858, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 60.0;
    s.pa = 0.2; s.pb = 0.5;
        value("solveEffect 7 PROP1 GREATER", st::solveEffect(s, 0.9), 0.3645714212021202, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 100.0;
    s.pa = 0.4; s.pb = 0.5;
        value("solveEffect 8 PROP2 TWO", st::solveEffect(s, 0.8), 0.5969354457729469, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 150.0;
    s.pa = 0.7; s.pb = 0.5;
        value("solveEffect 9 PROP2 TWO", st::solveEffect(s, 0.8), 0.543744668773052, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 80.0;
    s.pa = 0.5; s.pb = 0.5;
        value("solveEffect 10 PROP2 GREATER", st::solveEffect(s, 0.8), 0.3083289090043499, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP2; s.tail = st::Tail::LESS; s.alpha = 0.05; s.n = 80.0;
    s.pa = 0.5; s.pb = 0.5;
        value("solveEffect 11 PROP2 LESS", st::solveEffect(s, 0.8), 0.69167109099565, 1e-8);
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::GREATER; s.alpha = 0.05; s.n = 1.0;
    s.pa = 0.5; s.pb = 0.5;
        check(std::isnan(st::solveEffect(s, 0.99)), "solveEffect: unreachable with n = 1");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 10.0;
    s.delta = 1.0; s.sigma = 1.0;
        check(std::isnan(st::solveEffect(s, 0.04)), "solveEffect: target below alpha refused");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 1.0;
    s.delta = 1.0; s.sigma = 1.0;
        check(!st::power(s).ok, "power: t needs n >= 2");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::PROP1; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 10.0;
    s.pa = 0.0; s.pb = 0.5;
        check(!st::power(s).ok, "power: p0 = 0 refused");
    }
    {
    st::PowerSpec s; s.kind = st::PowerKind::T2; s.tail = st::Tail::TWO; s.alpha = 0.05; s.n = 10.0;
    s.delta = 1.0; s.sigma = 0.0;
        check(!st::power(s).ok, "power: sigma = 0 refused");
    }
}

void randomChecks() {
    { st::Rng r(0u); const uint32_t w[] = {3809008728u, 1133695204u, 53579671u, 2891528803u, 139681546u, 2203266335u};
      bool ok = true; for (uint32_t x : w) ok = ok && r.next() == x; check(ok, "rng words seed 0"); }
    { st::Rng r(1u); const uint32_t w[] = {2442144158u, 3238099751u, 3819917871u, 2104621829u, 2021136066u, 4223536128u};
      bool ok = true; for (uint32_t x : w) ok = ok && r.next() == x; check(ok, "rng words seed 1"); }
    { st::Rng r(42u); const uint32_t w[] = {2837322924u, 544945897u, 479756282u, 3500138142u, 339756180u, 113173290u};
      bool ok = true; for (uint32_t x : w) ok = ok && r.next() == x; check(ok, "rng words seed 42"); }
    { st::Rng r(4294967295u); const uint32_t w[] = {835879718u, 1921286648u, 2356205009u, 1885780724u, 980451116u, 1053911718u};
      bool ok = true; for (uint32_t x : w) ok = ok && r.next() == x; check(ok, "rng words seed 4294967295"); }
    { st::Rng r(7u);
      value("rng uniform 0", r.uniform(), 0.2338277214186818, 0);
      value("rng uniform 1", r.uniform(), 0.44891458133395923, 0);
      value("rng uniform 2", r.uniform(), 0.5656696667785289, 0);
      value("rng uniform 3", r.uniform(), 0.5132114466788618, 0);
    }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::INTEGER, 1.0, 6.0, 20, -1, 1u, out);
      check(ok && out.size() == 20, "random int 1 6 seed 1 ok");
      const double w[] = {3.0, 6.0, 4.0, 6.0, 1.0, 1.0, 5.0, 4.0, 2.0, 3.0, 1.0, 1.0, 2.0, 1.0, 2.0, 3.0, 6.0, 6.0, 6.0, 2.0};
      bool same = ok; for (int i = 0; ok && i < 20; ++i) same = same && out[i] == w[i];
      check(same, "random int 1 6 seed 1 values"); }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::INTEGER, -5.0, 5.0, 15, -1, 99u, out);
      check(ok && out.size() == 15, "random int -5 5 seed 99 ok");
      const double w[] = {2.0, 0.0, 3.0, -5.0, 5.0, -2.0, 0.0, -2.0, -1.0, -4.0, 1.0, -1.0, -1.0, -3.0, -4.0};
      bool same = ok; for (int i = 0; ok && i < 15; ++i) same = same && out[i] == w[i];
      check(same, "random int -5 5 seed 99 values"); }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::INTEGER, 0.0, 1000000.0, 10, -1, 3u, out);
      check(ok && out.size() == 10, "random int 0 1000000 seed 3 ok");
      const double w[] = {714455.0, 600124.0, 470040.0, 997563.0, 543711.0, 430587.0, 882833.0, 170147.0, 867185.0, 467698.0};
      bool same = ok; for (int i = 0; ok && i < 10; ++i) same = same && out[i] == w[i];
      check(same, "random int 0 1000000 seed 3 values"); }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::UNIFORM, 0.0, 1.0, 12, 3, 5u, out);
      check(ok && out.size() == 12, "random uni 0 1 seed 5 ok");
      const double w[] = {0.842, 0.624, 0.472, 0.794, 0.849, 0.412, 0.214, 0.608, 0.968, 0.673, 0.396, 0.444};
      bool same = ok; for (int i = 0; ok && i < 12; ++i) same = same && out[i] == w[i];
      check(same, "random uni 0 1 seed 5 values"); }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::UNIFORM, -2.5, 7.5, 10, -1, 11u, out);
      check(ok && out.size() == 10, "random uni -2.5 7.5 seed 11 ok");
      const double w[] = {-2.4952310369193818, 1.0863466189119544, 0.8837826586820494, 7.1960585630450105, -0.4993278970224746, 1.136006670293658, 6.21846517769613, 3.1636322832913324, 7.307472961207868, -1.15089195840262};
      bool same = ok; for (int i = 0; ok && i < 10; ++i) same = same && out[i] == w[i];
      check(same, "random uni -2.5 7.5 seed 11 values"); }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::NORMAL, 170.0, 8.0, 20, 1, 2026u, out);
      check(ok && out.size() == 20, "random norm 170 8 seed 2026 ok");
      const double w[] = {156.4, 176.2, 172.0, 157.6, 179.9, 170.3, 178.6, 178.1, 172.6, 193.4, 167.3, 163.4, 171.9, 163.4, 170.3, 172.5, 173.4, 158.4, 165.8, 167.9};
      bool same = ok; for (int i = 0; ok && i < 20; ++i) same = same && out[i] == w[i];
      check(same, "random norm 170 8 seed 2026 values"); }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::NORMAL, 0.0, 1.0, 15, -1, 8u, out);
      check(ok && out.size() == 15, "random norm 0 1 seed 8 ok");
      const double w[] = {1.733337510908319, -2.18812807311264, -0.6171307428394958, -0.9888129507212575, -0.6608330165204527, 0.5108888995193152, 1.093848836708557, 0.29936233949931834, 0.8126833065834744, 0.31310171412353666, 0.22613683276919402, -0.8443262188626728, -1.0747933218613033, 0.24842869003380358, 0.4686232907799636};
      bool same = ok; for (int i = 0; ok && i < 15; ++i) same = same && out[i] == w[i];
      check(same, "random norm 0 1 seed 8 values"); }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::BINOMIAL, 10.0, 0.3, 20, -1, 4u, out);
      check(ok && out.size() == 20, "random bin 10 0.3 seed 4 ok");
      const double w[] = {5.0, 2.0, 4.0, 4.0, 2.0, 4.0, 2.0, 3.0, 2.0, 4.0, 3.0, 5.0, 1.0, 3.0, 2.0, 2.0, 2.0, 0.0, 4.0, 2.0};
      bool same = ok; for (int i = 0; ok && i < 20; ++i) same = same && out[i] == w[i];
      check(same, "random bin 10 0.3 seed 4 values"); }
    { st::PsDoubles out; const bool ok = st::randomList(st::RandomKind::BINOMIAL, 1.0, 0.5, 16, -1, 12u, out);
      check(ok && out.size() == 16, "random bin 1 0.5 seed 12 ok");
      const double w[] = {1.0, 1.0, 0.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 1.0, 0.0, 1.0, 1.0};
      bool same = ok; for (int i = 0; ok && i < 16; ++i) same = same && out[i] == w[i];
      check(same, "random bin 1 0.5 seed 12 values"); }
    { st::PsDoubles out; st::randomList(st::RandomKind::NORMAL, 0, 1, 1000, -1, 123u, out);
      double m = 0, ss = 0; for (double v : out) m += v; m /= 1000; for (double v : out) ss += (v - m) * (v - m);
      check(std::fabs(m) < 0.1 && std::fabs(std::sqrt(ss / 999) - 1) < 0.1, "normal 1000 mean 0 sd 1"); }
    { st::PsDoubles out; st::randomList(st::RandomKind::INTEGER, 1, 6, 1000, -1, 77u, out);
      int c[7] = {}; bool range = true; for (double v : out) { range = range && v >= 1 && v <= 6 && v == std::floor(v); if (range) c[int(v)]++; }
      bool even = range; for (int k = 1; k <= 6; ++k) even = even && c[k] > 120 && c[k] < 215; check(even, "dice 1000 roughly even"); }
    { st::PsDoubles out; st::randomList(st::RandomKind::BINOMIAL, 20, 0.25, 1000, -1, 5u, out);
      double m = 0; for (double v : out) m += v; m /= 1000; check(std::fabs(m - 5) < 0.3, "binomial 20 0.25 mean 5"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::INTEGER, 1.5, 6.0, 10, -1, 1u, out) && out.empty(), "random INTEGER 1.5 6 n=10 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::INTEGER, 6.0, 1.0, 10, -1, 1u, out) && out.empty(), "random INTEGER 6 1 n=10 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::UNIFORM, 3.0, 3.0, 10, -1, 1u, out) && out.empty(), "random UNIFORM 3 3 n=10 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::NORMAL, 0.0, 0.0, 10, -1, 1u, out) && out.empty(), "random NORMAL 0 0 n=10 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::NORMAL, 0.0, -1.0, 10, -1, 1u, out) && out.empty(), "random NORMAL 0 -1 n=10 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::BINOMIAL, 0.0, 0.5, 10, -1, 1u, out) && out.empty(), "random BINOMIAL 0 0.5 n=10 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::BINOMIAL, 1001.0, 0.5, 10, -1, 1u, out) && out.empty(), "random BINOMIAL 1001 0.5 n=10 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::BINOMIAL, 10.0, 1.5, 10, -1, 1u, out) && out.empty(), "random BINOMIAL 10 1.5 n=10 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::INTEGER, 1.0, 6.0, 0, -1, 1u, out) && out.empty(), "random INTEGER 1 6 n=0 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::INTEGER, 1.0, 6.0, 1001, -1, 1u, out) && out.empty(), "random INTEGER 1 6 n=1001 refused"); }
    { st::PsDoubles out; check(!st::randomList(st::RandomKind::INTEGER, 0.0, 2000000000.0, 10, -1, 1u, out) && out.empty(), "random INTEGER 0 2000000000.0 n=10 refused"); }
    const double src[] = {3.0, 1.0, 4.0, 1.0, 5.0, 9.0, 2.0, 6.0, 5.0, 3.0};
    { st::PsDoubles out; const bool ok = st::sampleList(src, 10, 10, false, 1u, out);
      const double w[] = {5.0, 1.0, 3.0, 9.0, 5.0, 3.0, 1.0, 6.0, 4.0, 2.0};
      bool same = ok && out.size() == 10; for (int i = 0; same && i < 10; ++i) same = out[i] == w[i];
      check(same, "sample k=10 replace=False seed=1"); }
    { st::PsDoubles out; const bool ok = st::sampleList(src, 10, 5, false, 9u, out);
      const double w[] = {5.0, 6.0, 2.0, 1.0, 1.0};
      bool same = ok && out.size() == 5; for (int i = 0; same && i < 5; ++i) same = out[i] == w[i];
      check(same, "sample k=5 replace=False seed=9"); }
    { st::PsDoubles out; const bool ok = st::sampleList(src, 10, 12, true, 3u, out);
      const double w[] = {1.0, 3.0, 9.0, 9.0, 5.0, 5.0, 3.0, 3.0, 3.0, 9.0, 4.0, 5.0};
      bool same = ok && out.size() == 12; for (int i = 0; same && i < 12; ++i) same = out[i] == w[i];
      check(same, "sample k=12 replace=True seed=3"); }
    { st::PsDoubles out; const bool ok = st::sampleList(src, 10, 4, true, 31u, out);
      const double w[] = {1.0, 3.0, 9.0, 1.0};
      bool same = ok && out.size() == 4; for (int i = 0; same && i < 4; ++i) same = out[i] == w[i];
      check(same, "sample k=4 replace=True seed=31"); }
    { st::PsDoubles out; st::sampleList(src, 10, 10, false, 5u, out); std::vector<double> a(out.begin(), out.end()), b(src, src + 10);
      std::sort(a.begin(), a.end()); std::sort(b.begin(), b.end()); check(a == b, "sample without replacement is a permutation"); }
    { st::PsDoubles out; check(!st::sampleList(src, 10, 11, false, 1u, out), "sample k > n without replacement refused"); }
    { st::PsDoubles out; check(st::sampleList(src, 10, 11, true, 1u, out) && out.size() == 11, "sample k > n with replacement"); }
    const double bx[] = {12.1, 14.3, 9.8, 11.5, 13.0, 15.2, 10.4, 12.8, 11.9, 16.0, 13.7, 12.2};
    { st::PsDoubles d; const auto b = st::bootstrap(bx, 12, st::BootStat::MEAN, 1000, 0.95, 1u, &d);
      check(b.ok && d.size() == 1000, "boot mean B=1000 ok");
    value("boot mean B=1000 est", b.estimate, 12.741666666666667, 1e-12);
    value("boot mean B=1000 lo", b.lo, 11.832916666666668, 1e-12);
    value("boot mean B=1000 hi", b.hi, 13.775208333333333, 1e-12);
    value("boot mean B=1000 se", b.se, 0.51552576460032, 1e-9);
    value("boot mean B=1000 bias", b.bias, -0.0013416666666667965, 1e-9);
    value("boot mean B=1000 dist min", d.front(), 11.333333333333334, 1e-12);
    value("boot mean B=1000 dist max", d.back(), 14.25, 1e-12);
    }
    { st::PsDoubles d; const auto b = st::bootstrap(bx, 12, st::BootStat::MEDIAN, 500, 0.9, 2u, &d);
      check(b.ok && d.size() == 500, "boot median B=500 ok");
    value("boot median B=500 est", b.estimate, 12.5, 1e-12);
    value("boot median B=500 lo", b.lo, 11.9, 1e-12);
    value("boot median B=500 hi", b.hi, 13.652499999999998, 1e-12);
    value("boot median B=500 se", b.se, 0.5534009986715432, 1e-9);
    value("boot median B=500 bias", b.bias, 0.07720000000000127, 1e-9);
    value("boot median B=500 dist min", d.front(), 10.4, 1e-12);
    value("boot median B=500 dist max", d.back(), 14.75, 1e-12);
    }
    { st::PsDoubles d; const auto b = st::bootstrap(bx, 12, st::BootStat::SD, 2000, 0.95, 3u, &d);
      check(b.ok && d.size() == 2000, "boot sd B=2000 ok");
    value("boot sd B=2000 est", b.estimate, 1.8382097680937153, 1e-12);
    value("boot sd B=2000 lo", b.lo, 1.0819384950995754, 1e-12);
    value("boot sd B=2000 hi", b.hi, 2.31824736209691, 1e-12);
    value("boot sd B=2000 se", b.se, 0.3138117327098423, 1e-9);
    value("boot sd B=2000 bias", b.bias, -0.09613274786574988, 1e-9);
    value("boot sd B=2000 dist min", d.front(), 0.6227991553292183, 1e-12);
    value("boot sd B=2000 dist max", d.back(), 2.6686167112410786, 1e-12);
    }
    { st::PsDoubles d; const auto b = st::bootstrap(bx, 12, st::BootStat::MEAN, 10, 0.99, 4u, &d);
      check(b.ok && d.size() == 10, "boot mean B=10 ok");
    value("boot mean B=10 est", b.estimate, 12.741666666666667, 1e-12);
    value("boot mean B=10 lo", b.lo, 12.342041666666667, 1e-12);
    value("boot mean B=10 hi", b.hi, 13.531624999999998, 1e-12);
    value("boot mean B=10 se", b.se, 0.39924794270363634, 1e-9);
    value("boot mean B=10 bias", b.bias, 0.04416666666666558, 1e-9);
    value("boot mean B=10 dist min", d.front(), 12.341666666666667, 1e-12);
    value("boot mean B=10 dist max", d.back(), 13.549999999999999, 1e-12);
    }
    { const auto b = st::bootstrap(bx, 12, st::BootStat::MEAN, 10000, 0.95, 9u, nullptr);
      check(std::fabs(b.se - 0.508054340561089) < 0.03, "boot se near plug-in s/sqrt(n)"); }
    check(!st::bootstrap(bx, 1, st::BootStat::MEAN, 100, 0.95, 1u, nullptr).ok, "boot n=1 refused");
    check(!st::bootstrap(bx, 12, st::BootStat::MEAN, 9, 0.95, 1u, nullptr).ok, "boot B=9 refused");
    check(!st::bootstrap(bx, 12, st::BootStat::MEAN, 10001, 0.95, 1u, nullptr).ok, "boot B=10001 refused");
    check(!st::bootstrap(bx, 12, st::BootStat::MEAN, 100, 1.0, 1u, nullptr).ok, "boot level 1 refused");
    { double v[] = {5.0}; value("median stat [5.0]", st::bootStatistic(st::BootStat::MEDIAN, v, 1), 5.0); }
    { double v[] = {3.0, 1.0}; value("median stat [3.0, 1.0]", st::bootStatistic(st::BootStat::MEDIAN, v, 2), 2.0); }
    { double v[] = {4.0, 1.0, 3.0, 2.0}; value("median stat [4.0, 1.0, 3.0, 2.0]", st::bootStatistic(st::BootStat::MEDIAN, v, 4), 2.5); }
    { double v[] = {7.0, 1.0, 5.0, 3.0, 9.0}; value("median stat [7.0, 1.0, 5.0, 3.0, 9.0]", st::bootStatistic(st::BootStat::MEDIAN, v, 5), 5.0); }
    const double pa[] = {24.0, 27.5, 22.1, 30.2, 26.8, 25.4, 28.9};
    const double pb[] = {21.3, 23.8, 20.5, 24.9, 22.2, 19.8};
    { st::PsDoubles d; const auto r = st::permutationTest(pa, 7, pb, 6, st::Tail::TWO, 1000, 1u, &d);
      check(r.ok && d.size() == 1000, "perm two ok");
    value("perm two observed", r.observed, 4.330952380952382, 1e-12);
      check(r.hits == 21, "perm two hits 21");
    value("perm two p", r.p, 0.02197802197802198, 1e-12);
    value("perm two dist min", d.front(), -5.326190476190476, 1e-9);
    value("perm two dist max", d.back(), 5.19761904761905, 1e-9);
    }
    { st::PsDoubles d; const auto r = st::permutationTest(pa, 7, pb, 6, st::Tail::GREATER, 2000, 2u, &d);
      check(r.ok && d.size() == 2000, "perm greater ok");
    value("perm greater observed", r.observed, 4.330952380952382, 1e-12);
      check(r.hits == 14, "perm greater hits 14");
    value("perm greater p", r.p, 0.0074962518740629685, 1e-12);
    value("perm greater dist min", d.front(), -5.326190476190476, 1e-9);
    value("perm greater dist max", d.back(), 4.857142857142854, 1e-9);
    }
    { st::PsDoubles d; const auto r = st::permutationTest(pa, 7, pb, 6, st::Tail::LESS, 500, 3u, &d);
      check(r.ok && d.size() == 500, "perm less ok");
    value("perm less observed", r.observed, 4.330952380952382, 1e-12);
      check(r.hits == 500, "perm less hits 500");
    value("perm less p", r.p, 1.0, 1e-12);
    value("perm less dist min", d.front(), -4.830952380952379, 1e-9);
    value("perm less dist max", d.back(), 3.866666666666667, 1e-9);
    }
    { const auto r = st::permutationTest(pa, 7, pb, 6, st::Tail::TWO, 10000, 77u, nullptr);
      check(std::fabs(r.p - 0.011655011655011656) < 0.006, "perm two-sided near the exact p 0.01166"); }
    { const double t1[] = {1, 2, 3}, t2[] = {1, 2, 3}; const auto r = st::permutationTest(t1, 3, t2, 3, st::Tail::TWO, 100, 1u, nullptr);
      check(r.ok && r.hits == 100 && r.p == 1.0, "perm identical groups p 1"); }
    check(!st::permutationTest(pa, 1, pb, 6, st::Tail::TWO, 100, 1u, nullptr).ok, "perm n1=1 refused");
    { const double x[] = {0.0, 1.0, 2.0, 3.0}, p[] = {0.1, 0.3, 0.4, 0.2};
      const auto r = st::discreteRV(x, p, 4); check(r.error == st::DiscreteError::NONE, "rv [0, 1, 2, 3] ok");
    value("rv [0, 1, 2, 3] sumP", r.sumP, 1.0, 1e-12);
    value("rv [0, 1, 2, 3] mean", r.mean, 1.7000000000000002, 1e-12);
    value("rv [0, 1, 2, 3] var", r.var, 0.8099999999999996, 1e-12);
    value("rv [0, 1, 2, 3] sd", r.sd, 0.8999999999999998, 1e-12);
    value("rv [0, 1, 2, 3] E(X^2)", r.ex2, 3.7, 1e-12);
    value("rv [0, 1, 2, 3] median", r.median, 2.0, 1e-12);
    value("rv [0, 1, 2, 3] mode", r.mode, 2.0, 1e-12);
    value("rv [0, 1, 2, 3] min", r.min, 0.0, 1e-12);
    value("rv [0, 1, 2, 3] max", r.max, 3.0, 1e-12);
    }
    { const double x[] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0}, p[] = {0.16666666666666666, 0.16666666666666666, 0.16666666666666666, 0.16666666666666666, 0.16666666666666666, 0.16666666666666666};
      const auto r = st::discreteRV(x, p, 6); check(r.error == st::DiscreteError::NONE, "rv [1, 2, 3, 4, 5, 6] ok");
    value("rv [1, 2, 3, 4, 5, 6] sumP", r.sumP, 1.0, 1e-12);
    value("rv [1, 2, 3, 4, 5, 6] mean", r.mean, 3.5, 1e-12);
    value("rv [1, 2, 3, 4, 5, 6] var", r.var, 2.916666666666666, 1e-12);
    value("rv [1, 2, 3, 4, 5, 6] sd", r.sd, 1.707825127659933, 1e-12);
    value("rv [1, 2, 3, 4, 5, 6] E(X^2)", r.ex2, 15.166666666666666, 1e-12);
    value("rv [1, 2, 3, 4, 5, 6] median", r.median, 3.0, 1e-12);
    value("rv [1, 2, 3, 4, 5, 6] mode", r.mode, 1.0, 1e-12);
    value("rv [1, 2, 3, 4, 5, 6] min", r.min, 1.0, 1e-12);
    value("rv [1, 2, 3, 4, 5, 6] max", r.max, 6.0, 1e-12);
    }
    { const double x[] = {10.0, -5.0, 0.0}, p[] = {0.25, 0.5, 0.25};
      const auto r = st::discreteRV(x, p, 3); check(r.error == st::DiscreteError::NONE, "rv [10, -5, 0] ok");
    value("rv [10, -5, 0] sumP", r.sumP, 1.0, 1e-12);
    value("rv [10, -5, 0] mean", r.mean, 0.0, 1e-12);
    value("rv [10, -5, 0] var", r.var, 37.5, 1e-12);
    value("rv [10, -5, 0] sd", r.sd, 6.123724356957945, 1e-12);
    value("rv [10, -5, 0] E(X^2)", r.ex2, 37.5, 1e-12);
    value("rv [10, -5, 0] median", r.median, -5.0, 1e-12);
    value("rv [10, -5, 0] mode", r.mode, -5.0, 1e-12);
    value("rv [10, -5, 0] min", r.min, -5.0, 1e-12);
    value("rv [10, -5, 0] max", r.max, 10.0, 1e-12);
    }
    { const double x[] = {2.0, 4.0, 6.0, 8.0}, p[] = {0.4, 0.1, 0.1, 0.4};
      const auto r = st::discreteRV(x, p, 4); check(r.error == st::DiscreteError::NONE, "rv [2, 4, 6, 8] ok");
    value("rv [2, 4, 6, 8] sumP", r.sumP, 1.0, 1e-12);
    value("rv [2, 4, 6, 8] mean", r.mean, 5.0, 1e-12);
    value("rv [2, 4, 6, 8] var", r.var, 7.400000000000006, 1e-12);
    value("rv [2, 4, 6, 8] sd", r.sd, 2.72029410174709, 1e-12);
    value("rv [2, 4, 6, 8] E(X^2)", r.ex2, 32.4, 1e-12);
    value("rv [2, 4, 6, 8] median", r.median, 4.0, 1e-12);
    value("rv [2, 4, 6, 8] mode", r.mode, 2.0, 1e-12);
    value("rv [2, 4, 6, 8] min", r.min, 2.0, 1e-12);
    value("rv [2, 4, 6, 8] max", r.max, 8.0, 1e-12);
    }
    { const double x[] = {0.0, 1.0, 2.0}, p[] = {0.333, 0.333, 0.333};
      const auto r = st::discreteRV(x, p, 3); check(r.error == st::DiscreteError::NONE, "rv [0, 1, 2] ok");
    value("rv [0, 1, 2] sumP", r.sumP, 0.9990000000000001, 1e-12);
    value("rv [0, 1, 2] mean", r.mean, 1.0, 1e-12);
    value("rv [0, 1, 2] var", r.var, 0.6666666666666665, 1e-12);
    value("rv [0, 1, 2] sd", r.sd, 0.8164965809277259, 1e-12);
    value("rv [0, 1, 2] E(X^2)", r.ex2, 1.6666666666666665, 1e-12);
    value("rv [0, 1, 2] median", r.median, 1.0, 1e-12);
    value("rv [0, 1, 2] mode", r.mode, 0.0, 1e-12);
    value("rv [0, 1, 2] min", r.min, 0.0, 1e-12);
    value("rv [0, 1, 2] max", r.max, 2.0, 1e-12);
    }
    { const double x[] = {1, 2}, p[] = {0.5, -0.1}; const auto r = st::discreteRV(x, p, 2);
      check(r.error == st::DiscreteError::NEGATIVE && r.badIndex == 1, "rv negative p row 2"); }
    { const double x[] = {1, 2}, p[] = {1.2, 0.3}; const auto r = st::discreteRV(x, p, 2);
      check(r.error == st::DiscreteError::ABOVE_ONE && r.badIndex == 0, "rv p above 1 row 1"); }
    { const double x[] = {1, 2}, p[] = {0.5, 0.4}; check(st::discreteRV(x, p, 2).error == st::DiscreteError::SUM, "rv sum 0.9 refused"); }
    { const double x[] = {1, 2}, p[] = {0.5, 0.505}; check(st::discreteRV(x, p, 2).error == st::DiscreteError::NONE, "rv sum 1.005 accepted"); }
    check(st::discreteRV(nullptr, nullptr, 0).error == st::DiscreteError::EMPTY, "rv empty");
}

int main() {
    listStoreChecks();
    summaryChecks();
    distributionChecks();
    sortChecks();
    groupedChecks();
    formulaChecks();
    plotChecks();
    stemQQChecks();
    testChecks();
    inferenceChecks();
    countChecks();
    anovaChecks();
    nonParamChecks();
    powerChecks();
    randomChecks();
    std::printf("stats core checks: pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
