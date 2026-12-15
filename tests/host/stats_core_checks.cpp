// SPDX-License-Identifier: GPL-3.0-or-later
// Host checks for the Statistics core (STATISTICS-REVAMP-01): ListStore,
// one-variable summaries and the distributions at a few textbook values.
// The deep numeric validation is scripts/validate-stats-core.py (scipy/mpmath);
// these checks need nothing but a compiler.
// Build/run: python scripts/test-stats-core.py
#include "data/ListStore.h"
#include "math/stats/StatsDescriptive.h"
#include "math/stats/StatsDistributions.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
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
}  // namespace

int main() {
    listStoreChecks();
    summaryChecks();
    distributionChecks();
    std::printf("stats core checks: pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
