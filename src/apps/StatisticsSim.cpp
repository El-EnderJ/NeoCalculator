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

// StatisticsSim.cpp — the "Random values" panel of StatisticsApp
// (STATISTICS-REVAMP-01, phase 6): fills the focused list with random whole
// numbers, uniform, normal or binomial values, or a random sample of another
// list (with or without replacement). Everything comes from a seed, so a list
// can be made again exactly; the seed goes up by one after each fill.
// Engine: src/math/stats/StatsRandom.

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

enum RStr : int {
    R_TITLE, R_KIND, R_KIND_INT, R_KIND_UNIFORM, R_KIND_NORMAL, R_KIND_BINOMIAL, R_KIND_SAMPLE,
    R_FROM, R_TO, R_MEAN, R_SD, R_TRIALS, R_P, R_DECIMALS, R_SOURCE, R_REPLACE, R_WITHOUT, R_WITH, R_COUNT, R_SEED,
    R_EXPLAIN_INT, R_EXPLAIN_UNIFORM, R_EXPLAIN_NORMAL, R_EXPLAIN_BINOMIAL, R_EXPLAIN_SAMPLE,
    R_E_BLANK, R_E_COUNT, R_E_SEED, R_E_WHOLE, R_E_ORDER, R_E_BELOW, R_E_SD, R_E_TRIALS, R_E_P, R_E_NO_SOURCE,
    R_E_EMPTY_SOURCE, R_E_FEW_SOURCE,
    R_NOTE_FILLED, R_NONE, R_HINT, R_HINT_NUMBER, R_HINT_TYPING,
    R_COUNT_STR
};

struct RText { const char* en; const char* es; };
const RText RT[R_COUNT_STR] = {
    {"Fill %s with random values", "Llenar %s con valores aleatorios"},
    {"Values", "Valores"},
    {"Whole numbers", "Enteros"},
    {"Uniform", "Uniformes"},
    {"Normal", "Normales"},
    {"Binomial", "Binomiales"},
    {"Sample of a list", "Muestra de una lista"},
    {"From a", "Desde a"},
    {"To b", "Hasta b"},
    {"Mean \xCE\xBC", "Media \xCE\xBC"},
    {"SD \xCF\x83", "Desv. t\xC3\xADpica \xCF\x83"},
    {"Trials n", "Ensayos n"},
    {"Chance p", "Probabilidad p"},
    {"Decimals", "Decimales"},
    {"From list", "De la lista"},
    {"Replacement", "Reemplazo"},
    {"without", "sin"},
    {"with", "con"},
    {"How many", "Cu\xC3\xA1ntos"},
    {"Seed", "Semilla"},
    {"Whole numbers from a to b, all equally likely.", "Enteros de a a b, todos igual de probables."},
    {"Any number from a to b, all equally likely.", "Cualquier n\xC3\xBAmero de a a b, igual de probables."},
    {"Normal values with mean \xCE\xBC and SD \xCF\x83.", "Valores normales de media \xCE\xBC y desviaci\xC3\xB3n \xCF\x83."},
    {"Successes in n trials, each with chance p.", "\xC3\x89xitos en n ensayos, cada uno con probabilidad p."},
    {"Values of another list, drawn at random.", "Valores de otra lista, elegidos al azar."},
    {"Fill in every number.", "Rellena todos los n\xC3\xBAmeros."},
    {"How many: a whole number from 1 to 1000.", "Cu\xC3\xA1ntos: un entero de 1 a 1000."},
    {"Seed: a whole number from 0 to 4294967295.", "Semilla: un entero de 0 a 4294967295."},
    {"a and b: whole numbers, at most 10\xE2\x81\xB9 in size.", "a y b: enteros de tama\xC3\xB1o hasta 10\xE2\x81\xB9."},
    {"a must not be above b.", "a no puede ser mayor que b."},
    {"a must be below b.", "a debe ser menor que b."},
    {"\xCF\x83 must be above 0.", "\xCF\x83 debe ser mayor que 0."},
    {"Trials: a whole number from 1 to 1000.", "Ensayos: un entero de 1 a 1000."},
    {"p must be between 0 and 1.", "p debe estar entre 0 y 1."},
    {"No other list with numbers to draw from.", "No hay otra lista con n\xC3\xBAmeros de la que sacar."},
    {"%s has no values to draw from.", "%s no tiene valores de los que sacar."},
    {"%s has %d values: ask for fewer, or with replacement.", "%s tiene %d valores: pide menos, o con reemplazo."},
    {"%s: %d random values  \xC2\xB7  seed %s", "%s: %d valores aleatorios  \xC2\xB7  semilla %s"},
    {"none", "ninguna"},
    {"\xE2\x86\x91\xE2\x86\x93 Field   \xE2\x86\x90\xE2\x86\x92 Change   EXE Fill   BACK Cancel",
     "\xE2\x86\x91\xE2\x86\x93 Campo   \xE2\x86\x90\xE2\x86\x92 Cambiar   EXE Llenar   BACK Cancelar"},
    {"0\xE2\x80\x93" "9 Type   \xE2\x86\x91\xE2\x86\x93 Field   EXE Fill   BACK Cancel",
     "0\xE2\x80\x93" "9 Escribir   \xE2\x86\x91\xE2\x86\x93 Campo   EXE Llenar   BACK Cancelar"},
    {"EXE Confirm   DEL Erase   (\xE2\x88\x92) Sign   BACK Cancel",
     "EXE Aceptar   DEL Borrar   (\xE2\x88\x92) Signo   BACK Cancelar"},
};

const char* rt(RStr s) { return spanish() ? RT[s].es : RT[s].en; }
std::string rtf(RStr s, const char* a, int n = 0, const char* b = "") {
    char buf[160];
    std::snprintf(buf, sizeof(buf), rt(s), a, n, b);
    return buf;
}

#define ARROWS(v) ("\xE2\x97\x82  " + std::string(v) + "  \xE2\x96\xB8")

constexpr int KIND_SAMPLE = 4;
constexpr double MAX_SEED = 4294967295.0;
constexpr int R_PITCH = ITEM_H + 1;

bool whole(double v) { return std::isfinite(v) && v == std::floor(v); }

// Debug keys, by RandomField.
const char* const FIELD_KEYS[] = {"kind", "a", "b", "decimals", "source", "replace", "count", "seed"};
const char* const KIND_KEYS[] = {"integer", "uniform", "normal", "binomial", "sample"};

}  // namespace

// The rows of the current kind, top to bottom.
int StatisticsApp::randomFields(RandomField* out) const {
    int n = 0;
    out[n++] = RF_KIND;
    if (_rndKind == KIND_SAMPLE) {
        out[n++] = RF_SOURCE;
        out[n++] = RF_REPLACE;
    } else {
        out[n++] = RF_A;
        out[n++] = RF_B;
        if (_rndKind == 1 || _rndKind == 2) out[n++] = RF_DECIMALS;
    }
    out[n++] = RF_COUNT;
    out[n++] = RF_SEED;
    return n;
}

void StatisticsApp::openRandom() {
    const ListStore& s = ListStore::instance();
    // A sample starts from the first other list with numbers in it.
    if (_rndSource < 0 || _rndSource == _list || s.kind(_rndSource) != ListKind::Numeric) {
        _rndSource = -1;
        for (int k = 1; k < ListStore::kMaxLists && _rndSource < 0; ++k) {
            const int l = (_list + k) % ListStore::kMaxLists;
            if (s.kind(l) == ListKind::Numeric && s.rows(l) > 0) _rndSource = l;
        }
    }
    _rndFocus = 0;
    _rndError = 0;
    _fieldTyping = false;
    openOverlay(Overlay::RANDOM);
}

const char* StatisticsApp::randomHint() const {
    if (_fieldTyping) return rt(R_HINT_TYPING);
    RandomField f[8];
    const int n = randomFields(f);
    const RandomField cur = f[std::min(_rndFocus, n - 1)];
    const bool number = cur == RF_A || cur == RF_B || cur == RF_COUNT || cur == RF_SEED;
    return rt(number ? R_HINT_NUMBER : R_HINT);
}

void StatisticsApp::drawRandom(lv_layer_t* layer, int X, int Y) {
    const ListStore& s = ListStore::instance();
    const lv_font_t* item = prose(14);
    const lv_font_t* small = prose(12);
    const int itemLh = lv_font_get_line_height(item), smallLh = lv_font_get_line_height(small);
    const std::string title = rtf(R_TITLE, s.name(_list));
    drawText(layer, title.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
    RandomField fields[8];
    const int n = randomFields(fields);
    for (int i = 0; i < n; ++i) {
        const RandomField f = fields[i];
        const int y = Y + ITEM_Y0 + i * R_PITCH + (i > 0 ? 4 : 0);
        const bool focus = i == _rndFocus;
        const bool typing = focus && _fieldTyping;
        if (i == 1) drawHLine(layer, X + 10, X + 310, y - 3, GRID);
        if (focus) drawBox(layer, X + 4, y, X + 315, y + ITEM_H - 1, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, ACCENT);
        const int ty = y + (ITEM_H - itemLh) / 2;
        std::string label, value;
        double number = NAN;
        bool isNumber = false;
        const int k = std::min(_rndKind, 3);
        switch (f) {
            case RF_KIND: {
                static const RStr kinds[] = {R_KIND_INT, R_KIND_UNIFORM, R_KIND_NORMAL, R_KIND_BINOMIAL, R_KIND_SAMPLE};
                label = rt(R_KIND);
                value = ARROWS(rt(kinds[_rndKind]));
                break;
            }
            case RF_A:
                label = rt(_rndKind == 2 ? R_MEAN : _rndKind == 3 ? R_TRIALS : R_FROM);
                number = _rndA[k];
                isNumber = true;
                break;
            case RF_B:
                label = rt(_rndKind == 2 ? R_SD : _rndKind == 3 ? R_P : R_TO);
                number = _rndB[k];
                isNumber = true;
                break;
            case RF_DECIMALS:
                label = rt(R_DECIMALS);
                value = ARROWS(std::to_string(_rndDecimals[_rndKind == 2 ? 1 : 0]));
                break;
            case RF_SOURCE:
                label = rt(R_SOURCE);
                value = ARROWS(_rndSource < 0 ? std::string(rt(R_NONE)) : std::string(s.name(_rndSource)));
                break;
            case RF_REPLACE: label = rt(R_REPLACE); value = ARROWS(rt(_rndReplace ? R_WITH : R_WITHOUT)); break;
            case RF_COUNT: label = rt(R_COUNT); number = _rndCount; isNumber = true; break;
            case RF_SEED: label = rt(R_SEED); number = _rndSeed; isNumber = true; break;
        }
        if (isNumber) value = typing ? entryText(_buf, _len) : std::isnan(number) ? std::string("\xE2\x80\x94") : fmt(number, 10);
        drawText(layer, label.c_str(), item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, ty, X + 170,
                 ty + itemLh);
        const int right = typing ? X + 296 : X + 306;
        drawText(layer, value.c_str(), item, TEXT, LV_TEXT_ALIGN_RIGHT, X + 110, ty, right, ty + itemLh);
        if (typing) drawBox(layer, X + 299, ty + itemLh - 3, X + 305, ty + itemLh - 2, ACCENT, 0);
    }
    // Under the rows: what the values are, or why they cannot be made.
    static const RStr explain[] = {R_EXPLAIN_INT, R_EXPLAIN_UNIFORM, R_EXPLAIN_NORMAL, R_EXPLAIN_BINOMIAL,
                                   R_EXPLAIN_SAMPLE};
    std::string text = rt(explain[_rndKind]);
    bool warn = false;
    if (_rndError) {
        warn = true;
        const RStr e = static_cast<RStr>(_rndError);
        const char* src = _rndSource >= 0 ? s.name(_rndSource) : "";
        if (e == R_E_EMPTY_SOURCE) text = rtf(e, src);
        else if (e == R_E_FEW_SOURCE) {
            int m = 0;
            for (int r = 0; _rndSource >= 0 && r < s.rows(_rndSource); ++r)
                m += s.has(_rndSource, r) && !s.muted(_rndSource, r) ? 1 : 0;
            text = rtf(e, src, m);
        } else text = rt(e);
    }
    const int ey = Y + ITEM_Y0 + n * R_PITCH + 10;
    drawText(layer, text.c_str(), small, warn ? WARN_TEXT : MUTED, LV_TEXT_ALIGN_LEFT, X + 10, ey, X + 310,
             std::min(Y + CONTENT_H - 2, ey + 2 * smallLh));
}

void StatisticsApp::commitRandomField() {
    if (!_fieldTyping) return;
    _fieldTyping = false;
    RandomField fields[8];
    const int n = randomFields(fields);
    const RandomField f = fields[std::min(_rndFocus, n - 1)];
    double v = 0.0;
    bool empty = false;
    if (!parseEntry(_buf, v, empty)) return;   // unparsable: the old value stays
    const double value = empty ? NAN : v;
    const int k = std::min(_rndKind, 3);
    switch (f) {
        case RF_A: _rndA[k] = value; break;
        case RF_B: _rndB[k] = value; break;
        case RF_COUNT: _rndCount = value; break;
        case RF_SEED: _rndSeed = value; break;
        default: break;
    }
    _rndError = 0;
}

void StatisticsApp::applyRandom() {
    ListStore& s = ListStore::instance();
    const int k = std::min(_rndKind, 3);
    const double a = _rndA[k], b = _rndB[k];
    auto fail = [&](RStr e) {
        _rndError = e;
        if (_overlay) lv_obj_invalidate(_overlay);
    };
    if (std::isnan(_rndCount) || std::isnan(_rndSeed) || (_rndKind != KIND_SAMPLE && (std::isnan(a) || std::isnan(b)))) {
        fail(R_E_BLANK);
        return;
    }
    if (!whole(_rndCount) || _rndCount < 1 || _rndCount > ListStore::kMaxRows) { fail(R_E_COUNT); return; }
    if (!whole(_rndSeed) || _rndSeed < 0 || _rndSeed > MAX_SEED) { fail(R_E_SEED); return; }
    const int count = static_cast<int>(_rndCount);
    const auto seed = static_cast<uint32_t>(_rndSeed);
    st::PsDoubles out;
    bool ok = false;
    switch (_rndKind) {
        case 0:
            if (!whole(a) || !whole(b) || std::fabs(a) > 1e9 || std::fabs(b) > 1e9) { fail(R_E_WHOLE); return; }
            if (a > b) { fail(R_E_ORDER); return; }
            ok = st::randomList(st::RandomKind::INTEGER, a, b, count, -1, seed, out);
            break;
        case 1:
            if (!(a < b)) { fail(R_E_BELOW); return; }
            ok = st::randomList(st::RandomKind::UNIFORM, a, b, count, _rndDecimals[0], seed, out);
            break;
        case 2:
            if (!(b > 0)) { fail(R_E_SD); return; }
            ok = st::randomList(st::RandomKind::NORMAL, a, b, count, _rndDecimals[1], seed, out);
            break;
        case 3:
            if (!whole(a) || a < 1 || a > st::Rng::MAX_TRIALS) { fail(R_E_TRIALS); return; }
            if (!(b >= 0 && b <= 1)) { fail(R_E_P); return; }
            ok = st::randomList(st::RandomKind::BINOMIAL, a, b, count, -1, seed, out);
            break;
        default: {
            if (_rndSource < 0) { fail(R_E_NO_SOURCE); return; }
            st::PsDoubles src;
            for (int r = 0; r < s.rows(_rndSource); ++r)
                if (s.has(_rndSource, r) && !s.muted(_rndSource, r)) src.push_back(s.value(_rndSource, r));
            if (src.empty()) { fail(R_E_EMPTY_SOURCE); return; }
            if (!_rndReplace && static_cast<size_t>(count) > src.size()) { fail(R_E_FEW_SOURCE); return; }
            ok = st::sampleList(src.data(), src.size(), count, _rndReplace, seed, out);
            break;
        }
    }
    if (!ok) { fail(R_E_BLANK); return; }
    if (s.kind(_list) != ListKind::Numeric) s.setKind(_list, ListKind::Numeric);   // an empty text list
    if (!s.setValues(_list, out.data(), count)) { fail(R_E_COUNT); return; }
    const std::string used = fmt(_rndSeed, 10);
    _rndSeed = _rndSeed >= MAX_SEED ? 0.0 : _rndSeed + 1;   // filling again gives new values
    _rndError = 0;
    _row = 0;
    dataChanged();
    closeOverlay();
    setNote(rtf(R_NOTE_FILLED, s.name(_list), count, used.c_str()), false);
}

void StatisticsApp::keyRandom(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    const ListStore& s = ListStore::instance();
    RandomField fields[8];
    int n = randomFields(fields);
    _rndFocus = std::min(_rndFocus, n - 1);
    const RandomField f = fields[_rndFocus];
    const bool number = f == RF_A || f == RF_B || f == RF_COUNT || f == RF_SEED;
    const bool entryKey = keyCodeDigitValue(ev.code) >= 0 || ev.code == KeyCode::DOT || ev.code == KeyCode::EXP ||
                          ev.code == KeyCode::NEGATE || ev.code == KeyCode::SUB;
    const int k = std::min(_rndKind, 3);
    if (number && (entryKey || ev.code == KeyCode::DEL)) {
        if (!_fieldTyping) {
            if (ev.code == KeyCode::EXP && press) return;
            _fieldTyping = true;
            _len = 0;
            _buf[0] = '\0';
            const double v = f == RF_A ? _rndA[k] : f == RF_B ? _rndB[k] : f == RF_COUNT ? _rndCount : _rndSeed;
            if (ev.code == KeyCode::DEL && !std::isnan(v)) {   // edit the value
                std::snprintf(_buf, sizeof(_buf), "%.12g", v);
                _len = static_cast<int>(std::strlen(_buf));
            }
        }
        editBuffer(ev);
    } else if (ev.code == KeyCode::AC && number && press) {
        if (_fieldTyping) { _len = 0; _buf[0] = '\0'; }
    } else if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
        commitRandomField();
        _rndFocus = (_rndFocus + (ev.code == KeyCode::DOWN ? 1 : n - 1)) % n;
    } else if (ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT) {
        if (!press || _fieldTyping) return;
        const int dir = ev.code == KeyCode::RIGHT ? 1 : -1;
        switch (f) {
            case RF_KIND: _rndKind = (_rndKind + dir + RANDOM_KINDS) % RANDOM_KINDS; break;
            case RF_DECIMALS: {
                int& d = _rndDecimals[_rndKind == 2 ? 1 : 0];
                d = (d + dir + 7) % 7;   // 0 … 6
                break;
            }
            case RF_SOURCE: {   // the other lists with numbers
                int pos = _rndSource;
                for (int i = 0; i < ListStore::kMaxLists; ++i) {
                    pos = (pos + dir + ListStore::kMaxLists) % ListStore::kMaxLists;
                    if (pos != _list && s.kind(pos) == ListKind::Numeric && s.rows(pos) > 0) { _rndSource = pos; break; }
                }
                break;
            }
            case RF_REPLACE: _rndReplace = !_rndReplace; break;
            default: return;
        }
        _rndError = 0;
        n = randomFields(fields);
        _rndFocus = std::min(_rndFocus, n - 1);
    } else if (isExe(ev) && press && _fieldTyping) {
        commitRandomField();
    } else if (isExe(ev) && press) {
        applyRandom();
        if (_overlayKind != Overlay::RANDOM) return;   // filled and closed
    } else if (ev.code == KeyCode::TOOLBOX && press) {
        commitRandomField();
        closeOverlay();
        return;
    } else {
        return;
    }
    if (_overlay) lv_obj_invalidate(_overlay);
    refreshFooter();
}

// Read-only emulator assertions: random-field KEY, random-fields N, random-kind KEY, random-error none|KEY,
// random-seed N.
bool StatisticsApp::randomDebugCheck(const std::string& query, std::string& detail, bool& result) {
    std::istringstream in(query);
    std::string what;
    in >> what;
    RandomField fields[8];
    const int n = randomFields(fields);
    if (what == "random-field") {
        std::string want; in >> want;
        detail = FIELD_KEYS[fields[std::min(_rndFocus, n - 1)]];
        result = want == detail;
        return true;
    }
    if (what == "random-fields") {
        int want = -1; in >> want;
        detail = std::to_string(n);
        result = want == n;
        return true;
    }
    if (what == "random-kind") {
        std::string want; in >> want;
        detail = KIND_KEYS[_rndKind];
        result = want == detail;
        return true;
    }
    if (what == "random-error") {   // none, or the English message's first word
        std::string want; in >> want;
        static const char* const keys[] = {"blank", "count", "seed", "whole", "order", "below", "sd", "trials", "p",
                                           "no-source", "empty-source", "few-source"};
        detail = _rndError == 0 ? "none" : keys[_rndError - R_E_BLANK];
        result = want == detail;
        return true;
    }
    if (what == "random-seed") {
        double want = NAN; in >> want;
        detail = fmt(_rndSeed, 12);
        result = want == _rndSeed;
        return true;
    }
    return false;
}
