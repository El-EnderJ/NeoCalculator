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

// StatisticsTestsTab.cpp — the Tests tab of StatisticsApp (STATISTICS-REVAMP-01,
// phase 4A): z and t tests and intervals for one or two means (pooled or
// Welch), paired data, one or two proportions, a variance (χ²) and two
// variances (F). The numbers come from the shared lists or are typed; the
// result shows the sampling distribution with the p-value shaded and the
// critical values dashed. Engine: src/math/stats/StatsInference.

#include "StatisticsApp.h"
#include "StatisticsUi.h"
#include "../data/ListStore.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

using numos::data::ListKind;
using numos::data::ListStore;
namespace st = numos::stats;
using namespace numos::statsui;

namespace {

// ════════════════════════════════════════════════════════════════════════════
// Strings (English, Spanish)
// ════════════════════════════════════════════════════════════════════════════

enum TStr : int {
    T_NAME_Z1, T_NAME_T1, T_NAME_Z2, T_NAME_T2, T_NAME_PAIRED, T_NAME_PROP1, T_NAME_PROP2, T_NAME_VAR1, T_NAME_VAR2,
    T_DESC_Z1, T_DESC_T1, T_DESC_Z2, T_DESC_T2, T_DESC_PAIRED, T_DESC_PROP1, T_DESC_PROP2, T_DESC_VAR1, T_DESC_VAR2,
    T_HEAD_MEANS, T_HEAD_PROPS, T_HEAD_VARS, T_LIST_TITLE, T_INPUTS_TITLE,
    T_F_DATA, T_LISTS, T_SUMMARY, T_F_SAMPLE, T_F_FREQ, T_F_MEAN, T_F_SD, T_F_N, T_F_SIGMA, T_F_X, T_F_H0, T_F_H1,
    T_F_VARIANCES, T_UNEQUAL, T_EQUAL, T_F_ALPHA, T_NONE, T_EXPLAIN_PAIRED, T_EXPLAIN_PROP,
    T_STATISTIC, T_DF, T_DF_SYM, T_P, T_REJECT, T_KEEP, T_INTERVAL, T_BOUND_LOW, T_BOUND_HIGH, T_LOWER, T_UPPER,
    T_SAMPLE_MEAN, T_DIFF, T_MEAN_DIFF, T_SAMPLE_PROP, T_SAMPLE_VAR, T_RATIO, T_SE, T_MARGIN, T_POOLED_SD,
    T_POOLED_P, T_SIZE, T_MEAN, T_SD, T_PROPORTION, T_SAMPLE_HEAD, T_DIFF_HEAD, T_SAMPLES_HEAD, T_LEFT_OUT_ONE,
    T_LEFT_OUT_MANY, T_PAIRS,
    T_E_TEXT_LIST, T_E_FEW, T_E_FEW_N, T_E_BAD_FREQ, T_E_NEED_NUMBERS, T_E_NO_SPREAD, T_E_BAD_COUNTS, T_E_BAD_P0,
    T_E_BAD_SIGMA, T_E_BAD_ALPHA, T_E_NO_PAIRS, T_E_NO_RESULT,
    T_HINT_TESTS, T_HINT_LIST, T_HINT_INPUTS, T_HINT_INPUTS_NUMBER,
    T_COUNT
};

struct TText { const char* en; const char* es; };
const TText TT[T_COUNT] = {
    {"1-sample z", "z de 1 muestra"},
    {"1-sample t", "t de 1 muestra"},
    {"2-sample z", "z de 2 muestras"},
    {"2-sample t", "t de 2 muestras"},
    {"Paired t", "t pareada"},
    {"1-proportion z", "z de 1 proporci\xC3\xB3n"},
    {"2-proportion z", "z de 2 proporciones"},
    {"\xCF\x87\xC2\xB2 variance", "\xCF\x87\xC2\xB2 de varianza"},
    {"2-sample F", "F de 2 varianzas"},
    {"a mean, \xCF\x83 known", "una media, \xCF\x83 conocida"},
    {"a mean", "una media"},
    {"two means, \xCF\x83 known", "dos medias, \xCF\x83 conocidas"},
    {"two means", "dos medias"},
    {"before and after", "antes y despu\xC3\xA9s"},
    {"a proportion", "una proporci\xC3\xB3n"},
    {"two proportions", "dos proporciones"},
    {"a variance", "una varianza"},
    {"two variances", "dos varianzas"},
    {"Means", "Medias"},
    {"Proportions", "Proporciones"},
    {"Variances", "Varianzas"},
    {"Test", "Prueba"},
    {"%s  \xC2\xB7  inputs", "%s  \xC2\xB7  datos"},
    {"Data", "Datos"},
    {"Lists", "Listas"},
    {"Summary", "Resumen"},
    {"Sample%s", "Muestra%s"},
    {"Frequencies%s", "Frecuencias%s"},
    {"Mean%s", "Media%s"},
    {"SD %s", "Desv. t\xC3\xADpica %s"},
    {"Size %s", "Tama\xC3\xB1o %s"},
    {"Known %s", "%s conocida"},
    {"Successes %s", "\xC3\x89xitos %s"},
    {"H\xE2\x82\x80:  %s =", "H\xE2\x82\x80:  %s ="},
    {"H\xE2\x82\x81", "H\xE2\x82\x81"},
    {"Variances", "Varianzas"},
    {"Unequal (Welch)", "Distintas (Welch)"},
    {"Equal (pooled)", "Iguales (agrupada)"},
    {"Significance \xCE\xB1", "Significaci\xC3\xB3n \xCE\xB1"},
    {"none", "ninguna"},
    {"d = %s \xE2\x88\x92 %s on each row with both values.", "d = %s \xE2\x88\x92 %s en cada fila con ambos valores."},
    {"x successes out of n, both whole numbers.", "x \xC3\xA9xitos de n, ambos n\xC3\xBAmeros enteros."},
    {"Statistic", "Estad\xC3\xADstico"},
    {"Degrees of freedom", "Grados de libertad"},
    {"df", "gl"},
    {"p-value", "valor p"},
    {"At \xCE\xB1 = %s: reject H\xE2\x82\x80.", "Con \xCE\xB1 = %s: se rechaza H\xE2\x82\x80."},
    {"At \xCE\xB1 = %s: H\xE2\x82\x80 is not rejected.", "Con \xCE\xB1 = %s: no se rechaza H\xE2\x82\x80."},
    {"%s %% interval for %s", "Intervalo del %s %% para %s"},
    {"%s %% lower bound for %s", "Cota inferior del %s %% para %s"},
    {"%s %% upper bound for %s", "Cota superior del %s %% para %s"},
    {"Lower", "Inferior"},
    {"Upper", "Superior"},
    {"Sample mean", "Media muestral"},
    {"Difference", "Diferencia"},
    {"Mean difference", "Media de diferencias"},
    {"Sample proportion", "Proporci\xC3\xB3n muestral"},
    {"Sample variance", "Varianza muestral"},
    {"Variance ratio", "Raz\xC3\xB3n de varianzas"},
    {"Standard error", "Error est\xC3\xA1ndar"},
    {"Margin of error", "Margen de error"},
    {"Pooled SD", "Desv. t\xC3\xADpica agrupada"},
    {"Pooled proportion", "Proporci\xC3\xB3n agrupada"},
    {"Size", "Tama\xC3\xB1o"},
    {"Mean", "Media"},
    {"SD", "Desv. t\xC3\xADpica"},
    {"Proportion", "Proporci\xC3\xB3n"},
    {"Sample%s", "Muestra%s"},
    {"Differences  \xC2\xB7  %s \xE2\x88\x92 %s", "Diferencias  \xC2\xB7  %s \xE2\x88\x92 %s"},
    {"Samples", "Muestras"},
    {"%s: 1 row left out (blank or excluded).", "%s: 1 fila fuera (vac\xC3\xAD" "a o excluida)."},
    {"%s: %d rows left out (blank or excluded).", "%s: %d filas fuera (vac\xC3\xAD" "as o excluidas)."},
    {"Pairs", "Pares"},
    {"%s holds text, not numbers.", "%s contiene texto, no n\xC3\xBAmeros."},
    {"%s has too few values for this test.", "%s tiene pocos valores para esta prueba."},
    {"n is too small for this test.", "n es demasiado peque\xC3\xB1o para esta prueba."},
    {"Row %d of %s: not a valid frequency.", "Fila %d de %s: frecuencia no v\xC3\xA1lida."},
    {"Some numbers are missing: TOOLS.", "Faltan n\xC3\xBAmeros: TOOLS."},
    {"No spread in the data (s = 0).", "Los datos no var\xC3\xAD" "an (s = 0)."},
    {"x and n: whole numbers, x from 0 to n.", "x y n enteros, con x de 0 a n."},
    {"p\xE2\x82\x80 must be between 0 and 1.", "p\xE2\x82\x80 debe estar entre 0 y 1."},
    {"\xCF\x83 must be above 0.", "\xCF\x83 debe ser mayor que 0."},
    {"\xCE\xB1 must be between 0 and 1.", "\xCE\xB1 debe estar entre 0 y 1."},
    {"Fewer than 2 rows have both values.", "Menos de 2 filas tienen ambos valores."},
    {"No test with these numbers.", "Sin prueba con estos n\xC3\xBAmeros."},
    {"\xE2\x86\x91\xE2\x86\x93 Scroll   \xE2\x86\x90\xE2\x86\x92 H\xE2\x82\x81   EXE Tests   TOOLS Inputs", "\xE2\x86\x91\xE2\x86\x93 Desplazar   \xE2\x86\x90\xE2\x86\x92 H\xE2\x82\x81   EXE Pruebas   TOOLS Datos"},
    {"\xE2\x86\x91\xE2\x86\x93 Choose   EXE Inputs   BACK Close", "\xE2\x86\x91\xE2\x86\x93 Elegir   EXE Datos   BACK Cerrar"},
    {"\xE2\x86\x91\xE2\x86\x93 Field   \xE2\x86\x90\xE2\x86\x92 Change   EXE Done", "\xE2\x86\x91\xE2\x86\x93 Campo   \xE2\x86\x90\xE2\x86\x92 Cambiar   EXE Listo"},
    {"\xE2\x86\x91\xE2\x86\x93 Field   0-9 Type   AC Clear   EXE Done", "\xE2\x86\x91\xE2\x86\x93 Campo   0-9 Escribir   AC Borrar   EXE Listo"},
};

const char* tt(TStr s) { return spanish() ? TT[s].es : TT[s].en; }
std::string ttf(TStr s, const std::string& a, const std::string& b = std::string()) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), tt(s), a.c_str(), b.c_str());
    return buf;
}
std::string ttf(TStr s, const std::string& a, int n) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), tt(s), a.c_str(), n);
    return buf;
}
std::string ttf(TStr s, int n, const std::string& a) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), tt(s), n, a.c_str());
    return buf;
}

#define SUB1 "\xE2\x82\x81"
#define SUB2 "\xE2\x82\x82"
#define ARROWS(v) ("\xE2\x97\x82  " + std::string(v) + "  \xE2\x96\xB8")

// Why a test cannot run (StatisticsApp::_testError).
enum TestError : int {
    E_NONE, E_TEXT_LIST, E_FEW, E_FEW_N, E_BAD_FREQ, E_NEED_NUMBERS, E_NO_SPREAD, E_BAD_COUNTS, E_BAD_P0,
    E_BAD_SIGMA, E_BAD_ALPHA, E_NO_PAIRS, E_NO_RESULT
};
const char* const ERROR_KEYS[] = {"none",      "text",       "few",    "few",       "bad-frequency", "need-numbers",
                                  "no-spread", "bad-counts", "bad-p0", "bad-sigma", "bad-alpha",     "no-pairs",
                                  "no-result"};

// By StatisticsApp::TestKind (Z1, T1, Z2, T2, PAIRED, PROP1, PROP2, VAR1, VAR2).
const char* const TEST_KEYS[] = {"z1", "t1", "z2", "t2", "paired", "prop1", "prop2", "var1", "var2"};
const char* const STAT_SYMBOLS[] = {"z", "t", "z", "t", "t", "z", "z", "\xCF\x87\xC2\xB2", "F"};
// What the interval is for.
const char* const PARAMS[] = {"\xCE\xBC", "\xCE\xBC", "\xCE\xBC" SUB1 " \xE2\x88\x92 \xCE\xBC" SUB2, "\xCE\xBC" SUB1 " \xE2\x88\x92 \xCE\xBC" SUB2, "\xCE\xBC" "d", "p",
                              "p" SUB1 " \xE2\x88\x92 p" SUB2, "\xCF\x83\xC2\xB2", "\xCF\x83" SUB1 "\xC2\xB2/\xCF\x83" SUB2 "\xC2\xB2"};
// The parameter in H0 / H1: one sample against a number, two samples against each other.
const char* const H_ONE[] = {"\xCE\xBC", "\xCE\xBC", nullptr, nullptr, "\xCE\xBC" "d", "p", nullptr, "\xCF\x83", nullptr};
const char* const H_TWO[][2] = {{"", ""},
                                {"", ""},
                                {"\xCE\xBC" SUB1, "\xCE\xBC" SUB2},
                                {"\xCE\xBC" SUB1, "\xCE\xBC" SUB2},
                                {"", ""},
                                {"", ""},
                                {"p" SUB1, "p" SUB2},
                                {"", ""},
                                {"\xCF\x83" SUB1, "\xCF\x83" SUB2}};

// By StatisticsApp::TestField.
const char* const FIELD_KEYS[] = {"source", "list1",   "freq1",  "list2",  "freq2",  "mean1",  "sd1",  "n1",
                                  "mean2",  "sd2",     "n2",     "sigma1", "sigma2", "x1",     "trials1",
                                  "x2",     "trials2", "mu0",    "p0",     "sigma0", "pooled", "tail", "alpha"};

// "μ ≠ 5", "μ₁ = μ₂": H0 (alternative false) or H1 for tail 0 (≠), 1 (<), 2 (>).
std::string hypothesis(int test, int tail, double value, bool alternative) {
    const char* rel = !alternative ? "=" : tail == 0 ? "\xE2\x89\xA0" : tail == 1 ? "<" : ">";
    if (H_ONE[test]) return std::string(H_ONE[test]) + " " + rel + " " + fmt(value, 8);
    return std::string(H_TWO[test][0]) + " " + rel + " " + H_TWO[test][1];
}

std::string pText(double p) { return p < 1e-10 ? std::string("< 1e-10") : fmt(p, 10); }

// The test list: headings and tests, in this order.
struct PickRow { int heading; int test; };
const PickRow PICK_ROWS[] = {{T_HEAD_MEANS, -1}, {-1, 0}, {-1, 1}, {-1, 2}, {-1, 3}, {-1, 4},
                             {T_HEAD_PROPS, -1}, {-1, 5}, {-1, 6}, {T_HEAD_VARS, -1}, {-1, 7}, {-1, 8}};
constexpr int NUM_PICK_ROWS = sizeof(PICK_ROWS) / sizeof(PICK_ROWS[0]);
constexpr int PICK_PITCH = ITEM_H + 1;
constexpr int PICK_VISIBLE = (CONTENT_H - ITEM_Y0) / PICK_PITCH;     // 7
constexpr int INPUT_PITCH = ITEM_H + 1;
constexpr int INPUTS_VISIBLE = (CONTENT_H - ITEM_Y0) / INPUT_PITCH;  // 7

int pickRowOf(int test) {
    for (int i = 0; i < NUM_PICK_ROWS; ++i)
        if (PICK_ROWS[i].test == test) return i;
    return 1;
}

// The first row on screen so that `row` shows, with its group's heading when
// both fit; `top` is the current first row.
int pickTopFor(int row, int top) {
    int h = row;
    while (h > 0 && PICK_ROWS[h].heading < 0) --h;   // the group's heading
    if (row - h < PICK_VISIBLE && h < top) top = h;
    if (row < top) top = row;
    if (row >= top + PICK_VISIBLE) top = row - PICK_VISIBLE + 1;
    return std::max(0, std::min(top, NUM_PICK_ROWS - PICK_VISIBLE));
}

// Results: the curve (4 line heights), then lines.
constexpr int CURVE_H = 4 * LINE_H;
constexpr int RESULTS_H = CONTENT_H - STATS_HEAD_H - 1;
constexpr uint32_t SHADE = 0xFFCC80;
constexpr uint32_t CURVE_INK = 0xB33F00;

// The first item (0 the curve, k the result line k − 1) from which the rest fits.
int resultsMaxTop(int lines, bool curve) {
    const int items = lines + (curve ? 1 : 0);
    int h = 0, top = items;
    while (top > 0) {
        const int ih = curve && top - 1 == 0 ? CURVE_H : LINE_H;
        if (h + ih > RESULTS_H) break;
        h += ih;
        --top;
    }
    return top;
}

}  // namespace

// ════════════════════════════════════════════════════════════════════════════
// Inputs
// ════════════════════════════════════════════════════════════════════════════

bool StatisticsApp::testNumberField(TestField f) { return (f >= TF_MEAN1 && f <= TF_SIGMA0) || f == TF_ALPHA; }

double StatisticsApp::testDefault(TestField f) {
    switch (f) {
        case TF_MU0: return 0.0;
        case TF_P0: return 0.5;
        case TF_SIGMA0: case TF_SIGMA1: case TF_SIGMA2: return 1.0;
        case TF_ALPHA: return 0.05;
        default: return NAN;
    }
}

std::string StatisticsApp::testName(TestKind k) const { return tt(static_cast<TStr>(T_NAME_Z1 + static_cast<int>(k))); }

bool StatisticsApp::testTwoSamples() const {
    switch (_test) {
        case TestKind::Z2: case TestKind::T2: case TestKind::PAIRED: case TestKind::PROP2: case TestKind::VAR2: return true;
        default: return false;
    }
}

bool StatisticsApp::testUsesLists() const {
    if (_test == TestKind::PAIRED) return true;
    if (_test == TestKind::PROP1 || _test == TestKind::PROP2) return false;
    return !_testSummary;
}

// The input rows of the current test, top to bottom.
int StatisticsApp::testFields(TestField* out) const {
    int n = 0;
    auto add = [&](TestField f) { if (n < MAX_TEST_FIELDS) out[n++] = f; };
    const bool two = testTwoSamples();
    switch (_test) {
        case TestKind::PAIRED: add(TF_LIST1); add(TF_LIST2); add(TF_MU0); break;
        case TestKind::PROP1: add(TF_X1); add(TF_TRIALS1); add(TF_P0); break;
        case TestKind::PROP2: add(TF_X1); add(TF_TRIALS1); add(TF_X2); add(TF_TRIALS2); break;
        default: {
            add(TF_SOURCE);
            if (!_testSummary) {
                add(TF_LIST1); add(TF_FREQ1);
                if (two) { add(TF_LIST2); add(TF_FREQ2); }
            } else {
                const bool mean = _test != TestKind::VAR1 && _test != TestKind::VAR2;
                const bool sd = _test != TestKind::Z1 && _test != TestKind::Z2;
                for (int k = 0; k < (two ? 2 : 1); ++k) {
                    if (mean) add(k ? TF_MEAN2 : TF_MEAN1);
                    if (sd) add(k ? TF_SD2 : TF_SD1);
                    add(k ? TF_N2 : TF_N1);
                }
            }
            if (_test == TestKind::Z1) add(TF_SIGMA1);
            if (_test == TestKind::Z2) { add(TF_SIGMA1); add(TF_SIGMA2); }
            if (_test == TestKind::Z1 || _test == TestKind::T1) add(TF_MU0);
            if (_test == TestKind::T2) add(TF_POOLED);
            if (_test == TestKind::VAR1) add(TF_SIGMA0);
            break;
        }
    }
    add(TF_TAIL);
    add(TF_ALPHA);
    return n;
}

// n, mean and s of a list (frequencies optional); blank and excluded rows are
// counted and left out. False, with _testError set, for a text list or a bad
// frequency.
bool StatisticsApp::sampleFromList(int list, int freq, TestSample& out) {
    const ListStore& s = ListStore::instance();
    out = TestSample();
    if (s.kind(list) != ListKind::Numeric) { _testError = E_TEXT_LIST; _testErrorList = list; return false; }
    if (freq >= 0 && s.kind(freq) != ListKind::Numeric) { _testError = E_TEXT_LIST; _testErrorList = freq; return false; }
    const int rows = s.rows(list);
    // Calls fn(x, w) for every row that counts.
    auto visit = [&](auto fn) -> bool {
        for (int r = 0; r < rows; ++r) {
            if (!s.has(list, r) || (freq >= 0 && !s.has(freq, r))) { ++out.skipped; continue; }
            if (s.muted(list, r) || (freq >= 0 && s.muted(freq, r))) { ++out.excluded; continue; }
            double w = 1.0;
            if (freq >= 0) {
                w = s.value(freq, r);
                if (!(w >= 0.0) || w != std::floor(w) || w > 1e9) {
                    _testError = E_BAD_FREQ;
                    _testErrorList = freq;
                    _testErrorRow = r;
                    return false;
                }
            }
            fn(s.value(list, r), w);
        }
        return true;
    };
    double n = 0, sum = 0;
    if (!visit([&](double x, double w) { n += w; sum += w * x; })) return false;
    const int skipped = out.skipped, excluded = out.excluded;
    out.n = n;
    if (n > 0) {
        out.mean = sum / n;
        double ss = 0;
        out.skipped = out.excluded = 0;
        visit([&](double x, double w) { ss += w * (x - out.mean) * (x - out.mean); });
        out.skipped = skipped;
        out.excluded = excluded;
        if (n > 1) out.s = std::sqrt(ss / (n - 1));
    }
    return true;
}

void StatisticsApp::ensureTests() {
    const ListStore& s = ListStore::instance();
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    if (!_testsReady) {   // first visit: the Stats dataset's lists
        _testsReady = true;
        for (int f = 0; f < TF_COUNT; ++f) _testNum[f] = testDefault(static_cast<TestField>(f));
        int first = _mode == Mode::VALUES && numeric(_valuesList) ? _valuesList : -1;
        for (int l = 0; first < 0 && l < ListStore::kMaxLists; ++l)
            if (numeric(l)) first = l;
        if (first < 0) first = 0;
        _testList[0] = first;
        _testFreq[0] = _mode == Mode::VALUES && first == _valuesList ? _freqList : -1;
        int second = pairList();
        if (second < 0 || second == first) {
            second = first;
            for (int k = 1; k < ListStore::kMaxLists; ++k) {
                const int l = (first + k) % ListStore::kMaxLists;
                if (numeric(l) && l != _testFreq[0]) { second = l; break; }
            }
        }
        _testList[1] = second;
    }
    if (!_testDirty && _testRevision == s.revision()) return;
    _testDirty = false;
    _testRevision = s.revision();
    _inf = st::Inference();
    _sample[0] = _sample[1] = TestSample();
    _testError = E_NONE;
    _testErrorRow = _testErrorList = -1;
    auto fail = [&](int e, int list = -1) { _testError = e; _testErrorList = list; };
    auto num = [&](TestField f) { return _testNum[f]; };
    const bool two = testTwoSamples();

    // 1. The samples.
    if (_test == TestKind::PAIRED) {
        const int l1 = _testList[0], l2 = _testList[1];
        if (!numeric(l1)) { fail(E_TEXT_LIST, l1); return; }
        if (!numeric(l2)) { fail(E_TEXT_LIST, l2); return; }
        const int rows = std::max(s.rows(l1), s.rows(l2));
        TestSample& d = _sample[0];
        auto visit = [&](auto fn) {
            for (int r = 0; r < rows; ++r) {
                if (!s.has(l1, r) || !s.has(l2, r)) continue;
                if (s.muted(l1, r) || s.muted(l2, r)) continue;
                fn(s.value(l1, r) - s.value(l2, r));
            }
        };
        for (int r = 0; r < rows; ++r) {
            if (!s.has(l1, r) || !s.has(l2, r)) ++d.skipped;
            else if (s.muted(l1, r) || s.muted(l2, r)) ++d.excluded;
        }
        double n = 0, sum = 0;
        visit([&](double v) { n += 1; sum += v; });
        d.n = n;
        if (n > 0) {
            d.mean = sum / n;
            double ss = 0;
            visit([&](double v) { ss += (v - d.mean) * (v - d.mean); });
            if (n > 1) d.s = std::sqrt(ss / (n - 1));
        }
    } else if (_test == TestKind::PROP1 || _test == TestKind::PROP2) {
        for (int k = 0; k < (two ? 2 : 1); ++k) {
            _sample[k].n = num(k ? TF_TRIALS2 : TF_TRIALS1);
            _sample[k].mean = num(k ? TF_X2 : TF_X1) / _sample[k].n;
        }
    } else if (testUsesLists()) {
        if (!sampleFromList(_testList[0], _testFreq[0], _sample[0])) return;
        if (two && !sampleFromList(_testList[1], _testFreq[1], _sample[1])) return;
    } else {
        for (int k = 0; k < (two ? 2 : 1); ++k) {
            _sample[k].n = num(k ? TF_N2 : TF_N1);
            _sample[k].mean = num(k ? TF_MEAN2 : TF_MEAN1);
            _sample[k].s = num(k ? TF_SD2 : TF_SD1);
        }
    }

    // 2. Every number shown in the inputs is needed.
    TestField fields[MAX_TEST_FIELDS];
    const int nf = testFields(fields);
    for (int i = 0; i < nf; ++i)
        if (testNumberField(fields[i]) && !std::isfinite(_testNum[fields[i]])) { fail(E_NEED_NUMBERS); return; }
    const double alpha = num(TF_ALPHA);
    if (!(alpha > 0.0 && alpha < 1.0)) { fail(E_BAD_ALPHA); return; }

    // 3. The test.
    const st::Tail tail = _testTail;
    const TestSample& a = _sample[0];
    const TestSample& b = _sample[1];
    auto few = [&](int k, double need) {
        if (_sample[k].n >= need) return false;
        if (testUsesLists()) fail(E_FEW, _testList[k]);
        else fail(E_FEW_N);
        return true;
    };
    auto counts = [&](double x, double n) {
        return x == std::floor(x) && n == std::floor(n) && n >= 1 && x >= 0 && x <= n;
    };
    switch (_test) {
        case TestKind::Z1:
            if (few(0, 1)) return;
            if (!(num(TF_SIGMA1) > 0)) { fail(E_BAD_SIGMA); return; }
            _inf = st::zMean(a.mean, num(TF_SIGMA1), a.n, num(TF_MU0), tail, alpha);
            break;
        case TestKind::T1:
            if (few(0, 2)) return;
            if (!(a.s > 0)) { fail(E_NO_SPREAD); return; }
            _inf = st::tMean(a.mean, a.s, a.n, num(TF_MU0), tail, alpha);
            break;
        case TestKind::Z2:
            if (few(0, 1) || few(1, 1)) return;
            if (!(num(TF_SIGMA1) > 0) || !(num(TF_SIGMA2) > 0)) { fail(E_BAD_SIGMA); return; }
            _inf = st::zMean2(a.mean, num(TF_SIGMA1), a.n, b.mean, num(TF_SIGMA2), b.n, tail, alpha);
            break;
        case TestKind::T2:
            if (few(0, 2) || few(1, 2)) return;
            if (!(a.s > 0) && !(b.s > 0)) { fail(E_NO_SPREAD); return; }
            _inf = st::tMean2(a.mean, a.s, a.n, b.mean, b.s, b.n, _testPooled, tail, alpha);
            break;
        case TestKind::PAIRED:
            if (a.n < 2) { fail(E_NO_PAIRS); return; }
            if (!(a.s > 0)) { fail(E_NO_SPREAD); return; }
            _inf = st::tMean(a.mean, a.s, a.n, num(TF_MU0), tail, alpha);
            break;
        case TestKind::PROP1:
            if (!counts(num(TF_X1), num(TF_TRIALS1))) { fail(E_BAD_COUNTS); return; }
            if (!(num(TF_P0) > 0 && num(TF_P0) < 1)) { fail(E_BAD_P0); return; }
            _inf = st::zProp(num(TF_X1), num(TF_TRIALS1), num(TF_P0), tail, alpha);
            break;
        case TestKind::PROP2:
            if (!counts(num(TF_X1), num(TF_TRIALS1)) || !counts(num(TF_X2), num(TF_TRIALS2))) { fail(E_BAD_COUNTS); return; }
            _inf = st::zProp2(num(TF_X1), num(TF_TRIALS1), num(TF_X2), num(TF_TRIALS2), tail, alpha);
            break;
        case TestKind::VAR1:
            if (few(0, 2)) return;
            if (!(num(TF_SIGMA0) > 0)) { fail(E_BAD_SIGMA); return; }
            _inf = st::chi2Var(a.s, a.n, num(TF_SIGMA0), tail, alpha);
            break;
        case TestKind::VAR2:
            if (few(0, 2) || few(1, 2)) return;
            if (!(b.s > 0)) { fail(E_NO_SPREAD); return; }
            _inf = st::fVar2(a.s, a.n, b.s, b.n, tail, alpha);
            break;
    }
    if (!_inf.ok) fail(E_NO_RESULT);
}

// ════════════════════════════════════════════════════════════════════════════
// Result lines
// ════════════════════════════════════════════════════════════════════════════

int StatisticsApp::buildTestLines(Line* out, int max) {
    ensureTests();
    const ListStore& s = ListStore::instance();
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto heading = [&](const std::string& t) { Line l; l.kind = Line::HEADING; l.label = t; add(l); };
    auto value = [&](const char* key, const std::string& label, const std::string& symbol, double v, bool bar = false) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = symbol;
        l.bar = bar;
        l.number = v;
        add(l);
    };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };
    const int test = static_cast<int>(_test);
    const bool two = testTwoSamples();
    const bool lists = testUsesLists();
    auto leftOut = [&]() {
        if (!lists) return;
        if (_test == TestKind::PAIRED) {
            const int k = _sample[0].skipped + _sample[0].excluded;
            const std::string name = std::string(s.name(_testList[0])) + ", " + s.name(_testList[1]);
            if (k == 1) note(ttf(T_LEFT_OUT_ONE, name), Line::NOTE);
            else if (k > 1) note(ttf(T_LEFT_OUT_MANY, name, k), Line::NOTE);
            return;
        }
        for (int i = 0; i < (two ? 2 : 1); ++i) {
            const int k = _sample[i].skipped + _sample[i].excluded;
            if (k == 1) note(ttf(T_LEFT_OUT_ONE, s.name(_testList[i])), Line::NOTE);
            else if (k > 1) note(ttf(T_LEFT_OUT_MANY, s.name(_testList[i]), k), Line::NOTE);
        }
    };

    if (_testError != E_NONE) {
        const std::string list = _testErrorList >= 0 ? std::string(s.name(_testErrorList)) : std::string();
        switch (_testError) {
            case E_TEXT_LIST: note(ttf(T_E_TEXT_LIST, list), Line::WARNING); break;
            case E_FEW: note(ttf(T_E_FEW, list), Line::WARNING); break;
            case E_FEW_N: note(tt(T_E_FEW_N), Line::WARNING); break;
            case E_BAD_FREQ: note(ttf(T_E_BAD_FREQ, _testErrorRow + 1, list), Line::WARNING); break;
            case E_NEED_NUMBERS: note(tt(T_E_NEED_NUMBERS), Line::NOTE); break;
            case E_NO_SPREAD: note(tt(T_E_NO_SPREAD), Line::WARNING); break;
            case E_BAD_COUNTS: note(tt(T_E_BAD_COUNTS), Line::WARNING); break;
            case E_BAD_P0: note(tt(T_E_BAD_P0), Line::WARNING); break;
            case E_BAD_SIGMA: note(tt(T_E_BAD_SIGMA), Line::WARNING); break;
            case E_BAD_ALPHA: note(tt(T_E_BAD_ALPHA), Line::WARNING); break;
            case E_NO_PAIRS: note(tt(T_E_NO_PAIRS), Line::WARNING); break;
            default: note(tt(T_E_NO_RESULT), Line::WARNING); break;
        }
        leftOut();
        return n;
    }

    const st::Inference& r = _inf;
    const int tail = static_cast<int>(_testTail);
    const double h0 = _test == TestKind::PROP1 ? _testNum[TF_P0]
                    : _test == TestKind::VAR1  ? _testNum[TF_SIGMA0]
                                               : _testNum[TF_MU0];
    note("H\xE2\x82\x80: " + hypothesis(test, tail, h0, false) + "     H\xE2\x82\x81: " + hypothesis(test, tail, h0, true), Line::NOTE);
    value("stat", tt(T_STATISTIC), STAT_SYMBOLS[test], r.stat);
    if (r.dist == st::Dist::F) {
        value("df", tt(T_DF), std::string(tt(T_DF_SYM)) + SUB1, r.df1);
        value("df2", tt(T_DF), std::string(tt(T_DF_SYM)) + SUB2, r.df2);
    } else if (r.dist != st::Dist::NORMAL) {
        value("df", tt(T_DF), tt(T_DF_SYM), r.df1);
    }
    {
        Line l;
        l.key = "p";
        l.label = tt(T_P);
        l.symbol = "p";
        l.number = r.p;
        if (r.p < 1e-10) l.value = "< 1e-10";
        add(l);
    }
    const double alpha = _testNum[TF_ALPHA];
    note(ttf(r.p < alpha ? T_REJECT : T_KEEP, fmt(alpha, 6)), Line::NOTE);

    // The interval, one-sided with the alternative.
    const std::string conf = fmt((1.0 - alpha) * 100.0, 6);
    const TStr intervalHead = _testTail == st::Tail::TWO ? T_INTERVAL
                            : _testTail == st::Tail::GREATER ? T_BOUND_LOW : T_BOUND_HIGH;
    heading(ttf(intervalHead, conf, PARAMS[test]));
    switch (_test) {
        case TestKind::Z1: case TestKind::T1: value("est", tt(T_SAMPLE_MEAN), "x", r.estimate, true); break;
        case TestKind::PAIRED: value("est", tt(T_MEAN_DIFF), "d", r.estimate, true); break;
        case TestKind::PROP1: value("est", tt(T_SAMPLE_PROP), "", r.estimate); break;
        case TestKind::VAR1: value("est", tt(T_SAMPLE_VAR), "s\xC2\xB2", r.estimate); break;
        case TestKind::VAR2: value("est", tt(T_RATIO), "s" SUB1 "\xC2\xB2/s" SUB2 "\xC2\xB2", r.estimate); break;
        default: value("est", tt(T_DIFF), "", r.estimate); break;
    }
    const bool location = r.dist == st::Dist::NORMAL || r.dist == st::Dist::T;
    if (location) value("se", tt(T_SE), "SE", r.se);
    if (location && _testTail == st::Tail::TWO) value("margin", tt(T_MARGIN), "", r.margin);
    const std::string boundSym = _test == TestKind::VAR1 ? "\xCF\x83\xC2\xB2" : "";
    if (_testTail != st::Tail::LESS) value("lo", tt(T_LOWER), boundSym, r.lo);
    if (_testTail != st::Tail::GREATER) value("hi", tt(T_UPPER), boundSym, r.hi);
    if (_test == TestKind::VAR1) {   // the same interval for σ
        if (_testTail != st::Tail::LESS) value("sd-lo", tt(T_LOWER), "\xCF\x83", std::sqrt(r.lo));
        if (_testTail != st::Tail::GREATER) value("sd-hi", tt(T_UPPER), "\xCF\x83", std::sqrt(r.hi));
    }

    // What went in.
    if (_test == TestKind::PROP1 || _test == TestKind::PROP2) {
        heading(two ? std::string(tt(T_SAMPLES_HEAD)) : ttf(T_SAMPLE_HEAD, ""));
        for (int k = 0; k < (two ? 2 : 1); ++k) {
            const std::string sub = two ? (k ? SUB2 : SUB1) : "";
            value(k ? "n2" : "n1", tt(T_SIZE), "n" + sub, _sample[k].n);
            value(k ? "phat2" : "phat1", tt(T_PROPORTION), "x" + sub + "/n" + sub, _sample[k].mean);
        }
        if (_test == TestKind::PROP2) value("pooled", tt(T_POOLED_P), "", r.pooled);
    } else if (_test == TestKind::PAIRED) {
        heading(ttf(T_DIFF_HEAD, s.name(_testList[0]), s.name(_testList[1])));
        value("n1", tt(T_PAIRS), "n", _sample[0].n);
        value("mean1", tt(T_MEAN), "d", _sample[0].mean, true);
        value("s1", tt(T_SD), "s", _sample[0].s);
    } else {
        for (int k = 0; k < (two ? 2 : 1); ++k) {
            const std::string sub = two ? (k ? SUB2 : SUB1) : "";
            std::string head = ttf(T_SAMPLE_HEAD, two ? (k ? " 2" : " 1") : "");
            if (lists) head += std::string("  \xC2\xB7  ") + s.name(_testList[k]);
            heading(head);
            const char* keys[2][3] = {{"n1", "mean1", "s1"}, {"n2", "mean2", "s2"}};
            value(keys[k][0], tt(T_SIZE), "n" + sub, _sample[k].n);
            if (std::isfinite(_sample[k].mean)) value(keys[k][1], tt(T_MEAN), "x" + sub, _sample[k].mean, true);
            if (std::isfinite(_sample[k].s)) value(keys[k][2], tt(T_SD), "s" + sub, _sample[k].s);
        }
        if (_test == TestKind::T2 && _testPooled) value("sp", tt(T_POOLED_SD), "sp", r.pooled);
    }
    leftOut();
    return n;
}

// ════════════════════════════════════════════════════════════════════════════
// Drawing
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::drawTests(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_tests) return;
    lv_area_t a;
    lv_obj_get_coords(_tests, &a);
    const int X = a.x1, Y = a.y1;
    const lv_font_t* label = prose(12);
    const lv_font_t* num = prose(14);
    const int labelLh = lv_font_get_line_height(label), numLh = lv_font_get_line_height(num);
    ensureTests();

    // Fixed head: the test, and its p-value.
    const std::string chip = testName(_test);
    const int chipW = textWidth(chip.c_str(), num) + 16;
    drawBox(layer, X + 6, Y + 2, X + 6 + chipW, Y + 19, FOCUS_FILL, 9, 1, ACCENT);
    drawText(layer, chip.c_str(), num, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, X + 6, Y + 2 + (18 - numLh) / 2, X + 6 + chipW,
             Y + 19);
    if (_testError == E_NONE) {
        const std::string p = "p = " + (_inf.p < 1e-10 ? std::string("< 1e-10") : fmt(_inf.p, 4));
        drawText(layer, p.c_str(), label, TEXT, LV_TEXT_ALIGN_RIGHT, X + 150, Y + 2 + (18 - labelLh) / 2, X + 306, Y + 19);
    }
    drawHLine(layer, X, X + SCREEN_W - 1, Y + STATS_HEAD_H - 1, RULE);

    Line lines[MAX_LINES];
    const int count = buildTestLines(lines, MAX_LINES);
    const bool curve = _testError == E_NONE;
    _resultsTop = std::max(0, std::min(_resultsTop, resultsMaxTop(count, curve)));
    int y = Y + STATS_HEAD_H + 1;
    const int bottom = Y + CONTENT_H;
    int k = _resultsTop;
    if (curve && k == 0) {
        drawTestCurve(layer, X, y, SCREEN_W, CURVE_H);
        y += CURVE_H;
        k = 1;
    }
    for (int i = curve ? k - 1 : k; i < count && y + LINE_H <= bottom; ++i, y += LINE_H) drawLineRow(layer, lines[i], X, y);

    const int maxTop = resultsMaxTop(count, curve);
    if (maxTop > 0) {
        const int items = count + (curve ? 1 : 0);
        const int track = RESULTS_H - 2;
        const int h = std::max(10, track * (items - maxTop) / items);
        const int ty = Y + STATS_HEAD_H + 1 + (track - h) * _resultsTop / maxTop;
        drawBox(layer, X + SCROLL_X, ty, X + SCROLL_X + 2, ty + h - 1, FAINT, 1);
    }
}

// The statistic's distribution under H0: the p-value shaded, the critical
// values dashed, the statistic as a solid line.
void StatisticsApp::drawTestCurve(lv_layer_t* layer, int X, int Y, int W, int H) {
    const st::Inference& r = _inf;
    const st::Dist d = r.dist;
    const double a = r.df1, b = r.df2, x = r.stat;
    const bool symmetric = d == st::Dist::NORMAL || d == st::Dist::T;

    // x range: ±4 at least for z and t, the bulk of the distribution for χ² and
    // F; widened to the critical values and (within reason) the statistic.
    double lo = 0, hi = 1;
    if (symmetric) {
        double span = 4.0;
        if (std::isfinite(r.critHi)) span = std::max(span, std::fabs(r.critHi) * 1.15);
        if (std::isfinite(r.critLo)) span = std::max(span, std::fabs(r.critLo) * 1.15);
        if (std::isfinite(x)) span = std::max(span, std::min(std::fabs(x) * 1.15, 8.0));
        span = std::min(span, 20.0);
        lo = -span;
        hi = span;
    } else {
        hi = st::distQuantile(d, d == st::Dist::CHI2 ? 0.995 : 0.99, a, b);
        if (std::isfinite(r.critHi)) hi = std::max(hi, r.critHi * 1.1);
        if (std::isfinite(x) && x > hi) hi = std::min(x * 1.1, st::distQuantile(d, 0.999999, a, b));
        if (!(hi > 0) || !std::isfinite(hi)) hi = 1;
    }
    const int L = X + 16, R = X + W - 16;
    const int labelY = Y + 1, top = Y + 15, base = Y + H - 15;
    auto px = [&](double v) { return L + static_cast<int>(std::lround((v - lo) / (hi - lo) * (R - L))); };

    // The pdf every 2 px. The height scale ignores the first 2 % of χ² and F,
    // where the density can grow without bound (df ≤ 2): it is clipped there.
    constexpr int MAX_SAMPLES = 200;
    double ys[MAX_SAMPLES];
    const int samples = std::min(MAX_SAMPLES, (R - L) / 2 + 1);
    const double from = symmetric ? lo : st::distQuantile(d, 0.02, a, b);
    double ymax = 0;
    for (int i = 0; i < samples; ++i) {
        double v = lo + (hi - lo) * (2.0 * i) / (R - L);
        if (!symmetric && i == 0) v = (hi - lo) * 0.5 / (R - L);
        const double y = st::distPdf(d, v, a, b);
        ys[i] = std::isfinite(y) ? y : 0.0;
        if (v >= from) ymax = std::max(ymax, ys[i]);
    }
    if (!(ymax > 0)) ymax = 1;
    auto py = [&](double p) { return base - static_cast<int>(std::lround(std::min(1.0, p / ymax) * (base - top))); };

    // The p-value: v ≤ cutLo or v ≥ cutHi. Two-sided χ² and F: the statistic's
    // tail and the opposite tail of the same probability.
    double cutLo = -INFINITY, cutHi = INFINITY;
    switch (_testTail) {
        case st::Tail::GREATER: cutHi = x; break;
        case st::Tail::LESS: cutLo = x; break;
        case st::Tail::TWO:
            if (symmetric) { cutHi = std::fabs(x); cutLo = -std::fabs(x); }
            else {
                const double pl = st::distCdf(d, x, a, b);
                if (pl <= 0.5) { cutLo = x; cutHi = st::distQuantile(d, 1.0 - pl, a, b); }
                else { cutHi = x; cutLo = st::distQuantile(d, 1.0 - pl, a, b); }
            }
            break;
    }
    for (int i = 0; i < samples; ++i) {
        const double v = lo + (hi - lo) * (2.0 * i) / (R - L);
        if (!(v <= cutLo || v >= cutHi)) continue;
        const int cx = L + 2 * i, cy = py(ys[i]);
        if (cy < base) drawBox(layer, cx, cy, std::min(cx + 1, R), base - 1, SHADE, 0);
    }
    // Axis and ticks.
    drawHLine(layer, L - 4, R + 4, base, AXIS_INK);
    const st::Axis ax = st::niceAxis(lo, hi, symmetric ? 7 : 5);
    const lv_font_t* small = prose(10);
    const int smallLh = lv_font_get_line_height(small);
    if (ax.step > 0) {
        for (double v = ax.lo; v <= hi + ax.step * 1e-6; v += ax.step) {
            if (v < lo - ax.step * 1e-6) continue;
            const int tx = px(v);
            drawVLine(layer, tx, base + 1, base + 3, AXIS_INK);
            const std::string t = fmt(std::fabs(v) < ax.step * 1e-9 ? 0.0 : v, 4);
            drawText(layer, t.c_str(), small, MUTED, LV_TEXT_ALIGN_CENTER, tx - 20, base + 3, tx + 20, base + 3 + smallLh);
        }
    }
    // Critical values, dashed.
    bool dashed = false;
    for (double c : {r.critLo, r.critHi}) {
        if (!std::isfinite(c) || c < lo || c > hi) continue;
        dashed = true;
        const int cx = px(c);
        for (int yy = top; yy < base; yy += 5) drawVLine(layer, cx, yy, std::min(yy + 2, base - 1), MUTED);
    }
    // The curve.
    for (int i = 1; i < samples; ++i) drawLine(layer, L + 2 * (i - 1), py(ys[i - 1]), L + 2 * i, py(ys[i]), CURVE_INK, 2);
    // The statistic: a solid line; past the edge, an arrow at the edge.
    std::string label;
    int mx = -1;
    if (std::isfinite(x)) {
        const bool left = x < lo, right = x > hi;
        mx = px(std::max(lo, std::min(hi, x)));
        drawBox(layer, mx, top - 2, std::min(mx + 1, R + 4), base - 1, ACCENT, 0);
        label = std::string(left ? "\xE2\x97\x82 " : "") + STAT_SYMBOLS[static_cast<int>(_test)] + " = " + fmt(x, 4) +
                (right ? " \xE2\x96\xB8" : "");
        const int w = textWidth(label.c_str(), small);
        const int lx = std::max(X + 4, std::min(mx - w / 2, X + W - 4 - w));
        drawText(layer, label.c_str(), small, ACCENT_DARK, LV_TEXT_ALIGN_LEFT, lx, labelY, lx + w, labelY + smallLh);
    }
    // Legend on the side away from the statistic: shaded p, dashed α.
    const bool legendLeft = mx < 0 || mx > (L + R) / 2;
    const std::string alpha = "\xCE\xB1 = " + fmt(_testNum[TF_ALPHA], 4);
    const int pw = textWidth("p", small), aw = textWidth(alpha.c_str(), small);
    const int legendW = 10 + 3 + pw + (dashed ? 10 + 6 + aw : 0);
    int lx = legendLeft ? X + 6 : X + 306 - legendW;   // clear of the scroll bar
    drawBox(layer, lx, labelY + 3, lx + 9, labelY + smallLh - 3, SHADE, 1);
    lx += 13;
    drawText(layer, "p", small, MUTED, LV_TEXT_ALIGN_LEFT, lx, labelY, lx + pw, labelY + smallLh);
    lx += pw + 10;
    if (dashed) {
        for (int yy = labelY + 1; yy < labelY + smallLh - 1; yy += 5) drawVLine(layer, lx + 2, yy, yy + 2, MUTED);
        lx += 6;
        drawText(layer, alpha.c_str(), small, MUTED, LV_TEXT_ALIGN_LEFT, lx, labelY, lx + aw, labelY + smallLh);
    }
}

void StatisticsApp::drawTestList(lv_layer_t* layer, int X, int Y) {
    const lv_font_t* item = prose(14);
    const lv_font_t* desc = prose(12);
    const int itemLh = lv_font_get_line_height(item), descLh = lv_font_get_line_height(desc);
    drawText(layer, tt(T_LIST_TITLE), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
    for (int i = 0; i < PICK_VISIBLE; ++i) {
        const int row = _testPickTop + i;
        if (row >= NUM_PICK_ROWS) break;
        const int y = Y + ITEM_Y0 + i * PICK_PITCH;
        const PickRow& pr = PICK_ROWS[row];
        if (pr.heading >= 0) {
            const lv_font_t* f = prose(10);
            const char* t = tt(static_cast<TStr>(pr.heading));
            const int w = textWidth(t, f);
            drawText(layer, t, f, ACCENT, LV_TEXT_ALIGN_LEFT, X + 10, y + 6, X + 14 + w, y + PICK_PITCH);
            drawHLine(layer, X + 16 + w, X + 306, y + 12, GRID);
            continue;
        }
        const bool focus = pr.test == _testPick;
        if (focus) drawBox(layer, X + 4, y, X + 309, y + ITEM_H - 1, FOCUS_FILL, 4, 2, ACCENT);
        const int ty = y + (ITEM_H - itemLh) / 2;
        const char* name = tt(static_cast<TStr>(T_NAME_Z1 + pr.test));
        drawText(layer, name, item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, ty, X + 175, ty + itemLh);
        const int sy = y + (ITEM_H - descLh) / 2;
        drawText(layer, tt(static_cast<TStr>(T_DESC_Z1 + pr.test)), desc, MUTED, LV_TEXT_ALIGN_RIGHT, X + 140, sy, X + 302,
                 sy + descLh);
    }
    if (NUM_PICK_ROWS > PICK_VISIBLE) {
        const int track = PICK_VISIBLE * PICK_PITCH - 2;
        const int h = std::max(10, track * PICK_VISIBLE / NUM_PICK_ROWS);
        const int ty = Y + ITEM_Y0 + (track - h) * _testPickTop / (NUM_PICK_ROWS - PICK_VISIBLE);
        drawBox(layer, X + SCROLL_X, ty, X + SCROLL_X + 2, ty + h - 1, FAINT, 1);
    }
}

void StatisticsApp::drawTestInputs(lv_layer_t* layer, int X, int Y) {
    const ListStore& s = ListStore::instance();
    const lv_font_t* item = prose(14);
    const int itemLh = lv_font_get_line_height(item);
    const std::string title = ttf(T_INPUTS_TITLE, testName(_test));
    drawText(layer, title.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
    TestField fields[MAX_TEST_FIELDS];
    const int n = testFields(fields);
    const bool two = testTwoSamples();
    const std::string s1 = two ? " 1" : "", sub1 = two ? SUB1 : "";
    const int test = static_cast<int>(_test);
    for (int i = 0; i < INPUTS_VISIBLE; ++i) {
        const int idx = _testTop + i;
        if (idx >= n) break;
        const TestField f = fields[idx];
        const int y = Y + ITEM_Y0 + i * INPUT_PITCH;
        const bool focus = idx == _testFocus;
        const bool typing = focus && _fieldTyping;
        if (focus) drawBox(layer, X + 4, y, X + 309, y + ITEM_H - 1, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, ACCENT);
        const int ty = y + (ITEM_H - itemLh) / 2;
        std::string label, value;
        switch (f) {
            case TF_SOURCE: label = tt(T_F_DATA); value = ARROWS(tt(_testSummary ? T_SUMMARY : T_LISTS)); break;
            case TF_LIST1: label = ttf(T_F_SAMPLE, s1); value = ARROWS(s.name(_testList[0])); break;
            case TF_LIST2: label = ttf(T_F_SAMPLE, " 2"); value = ARROWS(s.name(_testList[1])); break;
            case TF_FREQ1: case TF_FREQ2: {
                const int k = f == TF_FREQ1 ? 0 : 1;
                label = ttf(T_F_FREQ, k ? std::string(" 2") : s1);
                value = ARROWS(_testFreq[k] < 0 ? std::string(tt(T_NONE)) : std::string(s.name(_testFreq[k])));
                break;
            }
            case TF_MEAN1: label = ttf(T_F_MEAN, s1); break;
            case TF_MEAN2: label = ttf(T_F_MEAN, " 2"); break;
            case TF_SD1: label = ttf(T_F_SD, "s" + sub1); break;
            case TF_SD2: label = ttf(T_F_SD, "s" SUB2); break;
            case TF_N1: case TF_TRIALS1: label = ttf(T_F_N, "n" + sub1); break;
            case TF_N2: case TF_TRIALS2: label = ttf(T_F_N, "n" SUB2); break;
            case TF_SIGMA1: label = ttf(T_F_SIGMA, "\xCF\x83" + sub1); break;
            case TF_SIGMA2: label = ttf(T_F_SIGMA, "\xCF\x83" SUB2); break;
            case TF_X1: label = ttf(T_F_X, "x" + sub1); break;
            case TF_X2: label = ttf(T_F_X, "x" SUB2); break;
            case TF_MU0: label = ttf(T_F_H0, _test == TestKind::PAIRED ? "\xCE\xBC" "d" : "\xCE\xBC"); break;
            case TF_P0: label = ttf(T_F_H0, "p"); break;
            case TF_SIGMA0: label = ttf(T_F_H0, "\xCF\x83"); break;
            case TF_POOLED: label = tt(T_F_VARIANCES); value = ARROWS(tt(_testPooled ? T_EQUAL : T_UNEQUAL)); break;
            case TF_TAIL: {
                const double h0 = _test == TestKind::PROP1 ? _testNum[TF_P0]
                                : _test == TestKind::VAR1  ? _testNum[TF_SIGMA0]
                                                           : _testNum[TF_MU0];
                label = tt(T_F_H1);
                value = ARROWS(hypothesis(test, static_cast<int>(_testTail), h0, true));
                break;
            }
            case TF_ALPHA: label = tt(T_F_ALPHA); break;
            default: break;
        }
        if (testNumberField(f)) {
            const double v = _testNum[f];
            value = typing ? entryText(_buf, _len) : std::isnan(v) ? std::string("\xE2\x80\x94") : fmt(v, 10);
        }
        drawText(layer, label.c_str(), item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, ty, X + 200,
                 ty + itemLh);
        const int right = typing ? X + 294 : X + 304;
        drawText(layer, value.c_str(), item, TEXT, LV_TEXT_ALIGN_RIGHT, X + 110, ty, right, ty + itemLh);
        if (typing) drawBox(layer, X + 297, ty + itemLh - 3, X + 303, ty + itemLh - 2, ACCENT, 0);
    }
    // A short explanation when it fits under the rows.
    const int shown = std::min(n - _testTop, INPUTS_VISIBLE);
    const int ey = Y + ITEM_Y0 + shown * INPUT_PITCH + 8;
    std::string explain;
    if (_test == TestKind::PAIRED) explain = ttf(T_EXPLAIN_PAIRED, s.name(_testList[0]), s.name(_testList[1]));
    else if (_test == TestKind::PROP1 || _test == TestKind::PROP2) explain = tt(T_EXPLAIN_PROP);
    if (!explain.empty() && ey + 2 * lv_font_get_line_height(prose(12)) <= Y + CONTENT_H)
        drawText(layer, explain.c_str(), prose(12), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, ey, X + 310, Y + CONTENT_H - 2);
    if (n > INPUTS_VISIBLE) {
        const int track = INPUTS_VISIBLE * INPUT_PITCH - 2;
        const int h = std::max(10, track * INPUTS_VISIBLE / n);
        const int ty = Y + ITEM_Y0 + (track - h) * _testTop / (n - INPUTS_VISIBLE);
        drawBox(layer, X + SCROLL_X, ty, X + SCROLL_X + 2, ty + h - 1, FAINT, 1);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

const char* StatisticsApp::testsHint() const {
    if (_overlayKind == Overlay::TEST_LIST) return tt(T_HINT_LIST);
    if (_overlayKind == Overlay::TEST_INPUTS) {
        TestField fields[MAX_TEST_FIELDS];
        const int n = testFields(fields);
        const TestField f = fields[std::min(_testFocus, n - 1)];
        return tt(testNumberField(f) ? T_HINT_INPUTS_NUMBER : T_HINT_INPUTS);
    }
    return tt(T_HINT_TESTS);
}

void StatisticsApp::keyTests(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::UP:
            if (_resultsTop > 0) --_resultsTop;
            else if (ev.action == KeyAction::PRESS) { _tabsFocused = true; invalidateAll(); refreshFooter(); return; }
            break;
        case KeyCode::DOWN: {
            Line lines[MAX_LINES];
            const int count = buildTestLines(lines, MAX_LINES);
            if (_resultsTop < resultsMaxTop(count, _testError == E_NONE)) ++_resultsTop;
            break;
        }
        case KeyCode::LEFT: case KeyCode::RIGHT:
            if (ev.action != KeyAction::PRESS) return;
            changeTestField(TF_TAIL, ev.code == KeyCode::RIGHT ? 1 : -1);
            break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action == KeyAction::PRESS) openTestList();
            return;
        default: return;
    }
    if (_tests) lv_obj_invalidate(_tests);
    refreshFooter();
}

void StatisticsApp::openTestList() {
    _testPick = static_cast<int>(_test);
    _testPickTop = pickTopFor(pickRowOf(_testPick), NUM_PICK_ROWS);
    openOverlay(Overlay::TEST_LIST);
}

void StatisticsApp::openTestInputs() {
    ensureTests();
    _testFocus = 0;
    _testTop = 0;
    _fieldTyping = false;
    openOverlay(Overlay::TEST_INPUTS);
}

void StatisticsApp::keyTestList(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
        _testPick = (_testPick + (ev.code == KeyCode::DOWN ? 1 : NUM_TESTS - 1)) % NUM_TESTS;
        _testPickTop = pickTopFor(pickRowOf(_testPick), _testPickTop);
    } else if (isExe(ev) && press) {
        if (_testPick != static_cast<int>(_test)) {
            _test = static_cast<TestKind>(_testPick);
            _testDirty = true;
            _resultsTop = 0;
        }
        // Straight on to the inputs of the chosen test.
        _testFocus = 0;
        _testTop = 0;
        _fieldTyping = false;
        _overlayKind = Overlay::TEST_INPUTS;
    } else if (ev.code == KeyCode::TOOLBOX && press) {
        closeOverlay();
        return;
    } else {
        return;
    }
    if (_overlay) lv_obj_invalidate(_overlay);
    refreshFooter();
}

void StatisticsApp::changeTestField(TestField f, int dir) {
    const ListStore& s = ListStore::instance();
    const int n = ListStore::kMaxLists;
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    // The next list after `cur` (none = −1 when allowed) that `ok` accepts.
    auto next = [&](int cur, bool allowNone, auto ok) {
        int pos = cur + 1;   // none, L1 … L20 as 0 … 20
        for (int k = 0; k <= n; ++k) {
            pos = (pos + dir + n + 1) % (n + 1);
            if (pos == 0 ? allowNone : ok(pos - 1)) return pos - 1;
        }
        return cur;
    };
    switch (f) {
        case TF_SOURCE: _testSummary = !_testSummary; break;
        case TF_LIST1: case TF_LIST2: {
            const int k = f == TF_LIST1 ? 0 : 1;
            _testList[k] = next(_testList[k], false, numeric);
            if (_testFreq[k] == _testList[k]) _testFreq[k] = -1;
            break;
        }
        case TF_FREQ1: case TF_FREQ2: {
            const int k = f == TF_FREQ1 ? 0 : 1;
            _testFreq[k] = next(_testFreq[k], true, [&](int l) { return l != _testList[k] && numeric(l); });
            break;
        }
        case TF_POOLED: _testPooled = !_testPooled; break;
        case TF_TAIL: _testTail = static_cast<st::Tail>((static_cast<int>(_testTail) + dir + 3) % 3); break;
        default: return;
    }
    _testDirty = true;
}

void StatisticsApp::commitTestField() {
    if (!_fieldTyping) return;
    _fieldTyping = false;
    TestField fields[MAX_TEST_FIELDS];
    const int n = testFields(fields);
    const TestField f = fields[std::min(_testFocus, n - 1)];
    double v = 0.0;
    bool empty = false;
    if (!parseEntry(_buf, v, empty)) return;   // unparsable: the old value stays
    _testNum[f] = empty ? NAN : v;
    _testDirty = true;
}

void StatisticsApp::keyTestInputs(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    TestField fields[MAX_TEST_FIELDS];
    int n = testFields(fields);
    _testFocus = std::min(_testFocus, n - 1);
    const TestField f = fields[_testFocus];
    const bool number = testNumberField(f);
    const bool entryKey = keyCodeDigitValue(ev.code) >= 0 || ev.code == KeyCode::DOT || ev.code == KeyCode::EXP ||
                          ev.code == KeyCode::NEGATE || ev.code == KeyCode::SUB;
    if (number && (entryKey || ev.code == KeyCode::DEL)) {
        if (!_fieldTyping) {
            if (ev.code == KeyCode::EXP && press) return;
            _fieldTyping = true;
            _len = 0;
            _buf[0] = '\0';
            const double v = _testNum[f];
            if (ev.code == KeyCode::DEL && !std::isnan(v)) {   // edit the value
                std::snprintf(_buf, sizeof(_buf), "%.12g", v);
                _len = static_cast<int>(std::strlen(_buf));
            }
        }
        editBuffer(ev);
    } else if (ev.code == KeyCode::AC && number && press) {
        if (_fieldTyping) { _len = 0; _buf[0] = '\0'; }
        else { _testNum[f] = testDefault(f); _testDirty = true; }
    } else if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
        commitTestField();
        _testFocus = (_testFocus + (ev.code == KeyCode::DOWN ? 1 : n - 1)) % n;
    } else if (ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT) {
        if (!press || _fieldTyping) return;
        changeTestField(f, ev.code == KeyCode::RIGHT ? 1 : -1);
        n = testFields(fields);   // Data: lists ↔ summary changes the rows
        _testFocus = std::min(_testFocus, n - 1);
    } else if (isExe(ev) && press && _fieldTyping) {
        commitTestField();
    } else if ((isExe(ev) || ev.code == KeyCode::TOOLBOX) && press) {
        commitTestField();
        closeOverlay();
        return;
    } else {
        return;
    }
    if (_testFocus < _testTop) _testTop = _testFocus;
    if (_testFocus >= _testTop + INPUTS_VISIBLE) _testTop = _testFocus - INPUTS_VISIBLE + 1;
    _testTop = std::max(0, std::min(_testTop, std::max(0, n - INPUTS_VISIBLE)));
    if (_overlay) lv_obj_invalidate(_overlay);
    refreshFooter();
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator assertions (read-only)
// ════════════════════════════════════════════════════════════════════════════

bool StatisticsApp::testsDebugCheck(const std::string& query, std::string& detail, bool& result) {
    std::istringstream in(query);
    std::string what;
    in >> what;
    char buf[64];
    if (what == "test") {   // test z1|t1|z2|t2|paired|prop1|prop2|var1|var2
        std::string want; in >> want;
        detail = TEST_KEYS[static_cast<int>(_test)];
        result = want == detail;
        return true;
    }
    if (what == "test-pick") {   // the focused row of the test list
        std::string want; in >> want;
        detail = TEST_KEYS[_testPick];
        result = want == detail;
        return true;
    }
    if (what == "test-field") {   // test-field KEY: the focused input row
        std::string want; in >> want;
        TestField fields[MAX_TEST_FIELDS];
        const int n = testFields(fields);
        detail = FIELD_KEYS[fields[std::min(_testFocus, n - 1)]];
        result = want == detail;
        return true;
    }
    if (what == "test-fields") {   // test-fields N: how many input rows
        int want = -1; in >> want;
        TestField fields[MAX_TEST_FIELDS];
        const int n = testFields(fields);
        detail = std::to_string(n);
        result = want == n;
        return true;
    }
    if (what == "tail") {   // tail two|less|greater
        std::string want; in >> want;
        static const char* const tails[] = {"two", "less", "greater"};
        detail = tails[static_cast<int>(_testTail)];
        result = want == detail;
        return true;
    }
    if (what == "test-error") {   // test-error none|text|few|bad-frequency|need-numbers|…
        ensureTests();
        std::string want; in >> want;
        detail = ERROR_KEYS[_testError];
        result = want == detail;
        return true;
    }
    if (what == "results-top") {
        int want = -1; in >> want;
        detail = std::to_string(_resultsTop);
        result = want == _resultsTop;
        return true;
    }
    if (what == "result") {   // result KEY VALUE|nan|inf|-inf (relative 1e-9)
        std::string name, want; in >> name >> want;
        Line lines[MAX_LINES];
        const int count = buildTestLines(lines, MAX_LINES);
        for (int i = 0; i < count; ++i) {
            if (name != lines[i].key) continue;
            const double v = lines[i].number;
            std::snprintf(buf, sizeof(buf), "%.12g", v);
            detail = buf;
            if (want == "nan") result = std::isnan(v);
            else if (want == "inf") result = std::isinf(v) && v > 0;
            else if (want == "-inf") result = std::isinf(v) && v < 0;
            else {
                char* end = nullptr;
                const double w = std::strtod(want.c_str(), &end);
                result = end && *end == '\0' && std::fabs(v - w) <= 1e-9 * std::max(1.0, std::fabs(w));
            }
            return true;
        }
        detail = "no such line";
        result = false;
        return true;
    }
    if (what == "no-result") {   // no-result KEY: the line is not shown
        std::string name; in >> name;
        Line lines[MAX_LINES];
        const int count = buildTestLines(lines, MAX_LINES);
        result = true;
        detail = "absent";
        for (int i = 0; i < count; ++i)
            if (name == lines[i].key) { result = false; detail = "shown"; }
        return true;
    }
    if (what == "test-note") {   // test-note TEXT ('_' for a space)
        std::string want; std::getline(in, want);
        while (!want.empty() && want[0] == ' ') want.erase(0, 1);
        std::replace(want.begin(), want.end(), '_', ' ');
        Line lines[MAX_LINES];
        const int count = buildTestLines(lines, MAX_LINES);
        detail.clear();
        result = false;
        for (int i = 0; i < count; ++i) {
            if (lines[i].kind != Line::NOTE && lines[i].kind != Line::WARNING) continue;
            if (lines[i].label == want) { result = true; return true; }
            detail += lines[i].label + " | ";
        }
        return true;
    }
    return false;
}
