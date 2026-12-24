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

// ProbabilitySample.cpp — a list of Statistics beside the distribution, and
// random samples of the distribution for such a list. See ProbabilityApp.h.

#include "ProbabilityApp.h"
#include "ProbabilityUi.h"
#include "../data/ListStore.h"
#include "../data/ListStoreFile.h"
#include "../math/stats/StatsSample.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

using namespace numos::probui;
namespace st = numos::stats;
namespace prob = numos::prob;
namespace sui = numos::statsui;
using numos::data::ListKind;
using numos::data::ListStore;
using sui::MUTED;
using sui::TEXT;
using sui::WARN_TEXT;

namespace {
constexpr double MAX_SEED = 999999999;
constexpr int MAX_LEVELS = 100;           // bins of a discrete distribution drawn one by one
constexpr int GO = 3;                     // the row that fills the list

ListStore& lists() { return ListStore::instance(); }
bool numeric(int list) { return lists().kind(list) == ListKind::Numeric; }

// How many numbers a list has; only the ones in use, or also those set aside.
int numbers(int list, bool all) {
    int n = 0;
    for (int r = 0; numeric(list) && r < lists().rows(list); ++r) n += lists().has(list, r) && (all || !lists().muted(list, r));
    return n;
}

std::string values(int n) { return n == 1 ? tr(S_ONE_VALUE) : format(tr(S_MANY_VALUES), n); }
}  // namespace

// ── A list beside the distribution ──────────────────────────────────────────

void ProbabilityApp::openData() {
    numos::data::loadListStoreOnce();
    if (!detour(_view)) _from = _view;
    show(View::DATA);
}

void ProbabilityApp::changeList(int direction) {
    if (_list < 0) return;
    int next = _list;
    do next = (next + direction + ListStore::kMaxLists) % ListStore::kMaxLists; while (next != _list && !numbers(next, false));
    _list = next;
    show(View::DATA);
}

// Bins of the list, whole and centred on the values for a discrete distribution.
// The axis holds the distribution and the list, except for values more than
// three interquartile ranges away from both: those are counted beside it.
void ProbabilityApp::prepareData() {
    _dataReady = _curveReady = false;
    for (int i = 0; (_list < 0 || !numbers(_list, false)) && i <= ListStore::kMaxLists; ++i) _list = i < ListStore::kMaxLists ? i : -1;
    if (!_baseReady) prepareRange();
    const double half = discrete() ? 0.5 : 0;
    _lo = _baseLo - half;
    _hi = _baseHi + half;
    _dataN = _outside = 0;
    _histogram = st::Histogram{};
    if (_list >= 0) {
        std::vector<st::Weighted, cas::PSRAMAllocator<st::Weighted>> data;
        data.reserve(static_cast<size_t>(lists().rows(_list)));
        for (int r = 0; r < lists().rows(_list); ++r) if (lists().has(_list, r) && !lists().muted(_list, r)) data.push_back({lists().value(_list, r), 1});
        const st::Summary s = st::summarize(data.data(), data.size());
        _dataN = s.n;
        _dataMean = s.mean;
        _dataSd = s.s;
        double least = s.min, most = s.max;
        if (s.n >= 2 && s.iqr > 0) {
            least = std::min(_lo, s.q1 - 3 * s.iqr);
            most = std::max(_hi, s.q3 + 3 * s.iqr);
        }
        const auto first = std::find_if(data.begin(), data.end(), [&](const st::Weighted& v) { return v.x >= least; });
        const auto last = std::find_if(first, data.end(), [&](const st::Weighted& v) { return v.x > most; });
        const size_t count = static_cast<size_t>(last - first);
        _outside = static_cast<int>(data.size() - count);
        const st::Weighted* kept = data.data() + (first - data.begin());
        double start, width;
        st::autoBins(kept, count, start, width);
        const double range = kept[count - 1].x - kept[0].x;
        if (range > 0) {   // about √n bins, more than Sturges: here they are held against a curve
            const bool whole = std::all_of(kept, kept + count, [](const st::Weighted& v) { return v.x == std::floor(v.x); });
            width = st::niceStep(range / std::min(std::max(std::sqrt(static_cast<double>(count)), 5.0), 20.0), whole);
            start = std::floor(kept[0].x / width + 1e-9) * width;
        }
        if (discrete()) {
            width = range <= 40 ? 1 : std::max(1.0, std::ceil(width));
            start = std::floor(kept[0].x / width + 1e-9) * width - 0.5;
            if (kept[0].x < start) start -= width;
        }
        double low, high;
        st::probSupport(_model, low, high);
        // A value at the very end of the distribution belongs to the last bin, not to one beyond.
        if (!discrete() && kept[0].x >= low && kept[count - 1].x == high)
            for (st::Weighted& v : data) if (v.x == high) v.x -= width * 1e-6;
        _histogram = st::histogram(kept, count, start, width);
        _lo = std::min(_lo, start);
        _hi = std::max(_hi, start + _histogram.bins * width);
    }
    if (discrete()) {   // whole bins from end to end
        const double w = _histogram.width, start = _histogram.bins ? _histogram.start : -0.5;
        _lo = start + std::floor((_lo - start) / w + 1e-9) * w;
        _hi = start + std::ceil((_hi - start) / w - 1e-9) * w;
        const double levels = std::round((_hi - _lo) / w);
        _levels = levels <= MAX_LEVELS ? static_cast<int>(levels) : 0;
    } else _levels = 0;
    scheduleCurve();
}

// Both in the same units, probability per unit of x: the share of the list in
// each bin divided by its width, and the density or the mass of the distribution.
void ProbabilityApp::computeHeights() {
    if (_dataReady) return;
    constexpr int SAMPLES = GRAPH_W / 2, H = GRAPH_AXIS - GRAPH_TOP;
    static float value[SAMPLES];
    const double w = _histogram.width, span = _hi - _lo;   // everything times `span`: a density alone may not fit a float
    const int count = _levels ? _levels : SAMPLES;
    // Next to an end where the density has no finite top it does not set the scale.
    double ends[2];
    st::probSupport(_model, ends[0], ends[1]);
    for (double& e : ends) if (discrete() || !std::isfinite(e) || !std::isinf(st::probMass(_model, e))) e = NAN;
    double top = 0;
    for (int i = 0; i < count; ++i) {
        double y;
        bool edge = false;
        if (_levels) {
            const double a = _lo + i * w + 0.5;
            y = st::probAsk(_model, Question::BETWEEN, a, a + w - 1).value / w;
        } else {
            const double x = _lo + span * i / (SAMPLES - 1);
            y = st::probMass(_model, discrete() ? std::round(x) : x);
            if (std::isinf(y)) y = NAN;   // the top, once it is known
            for (double e : ends) edge = edge || std::fabs(x - e) <= 2.5 * span / (SAMPLES - 1);
        }
        value[i] = static_cast<float>(std::min(y * span, 1e30));
        if (!edge && value[i] > top) top = value[i];
    }
    const double unit = _dataN > 0 ? span / (_dataN * w) : 0;
    top = std::max(top, _histogram.maxCount * unit);
    if (!(top > 0)) top = 1;
    const auto height = [&](double y) { return static_cast<uint8_t>(std::isnan(y) ? H : std::lround(std::min(1.0, y / top) * H)); };
    for (int i = 0; i < count; ++i) _second[i] = height(value[i]);
    for (int i = 0; i < _histogram.bins; ++i) _height[i] = height(_histogram.counts[i] * unit);
    _dataReady = true;
}

// The parameters that give the distribution the mean (and σ) of the list.
bool ProbabilityApp::dataFit(st::ProbModel& fit) const {
    if (_list < 0 || !(_dataN > 0)) return false;
    fit = _model;
    switch (_model.kind) {
        case Kind::NORMAL: fit.par[0] = _dataMean; fit.par[1] = _dataSd; if (_dataN < 2) return false; break;
        case Kind::EXPONENTIAL: fit.par[0] = 1 / _dataMean; break;
        case Kind::GEOMETRIC: fit.par[0] = 1 / _dataMean; break;
        case Kind::POISSON: fit.par[0] = _dataMean; break;
        case Kind::BINOMIAL: fit.par[1] = _dataMean / _model.par[0]; break;
        default: return false;
    }
    return st::checkModel(fit).ok();
}

void ProbabilityApp::useData() {
    st::ProbModel fit;
    if (!dataFit(fit)) return;
    for (int i = 0; i < st::probParams(fit.kind); ++i) if (fit.par[i] != _model.par[i]) law().par[i].setNumber(fit.par[i]);
    markChanged();
    readModel();
    show(_modelOk ? View::DATA : View::PARAMS);
}

void ProbabilityApp::keyData(const KeyEvent& ev) {
    if (ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT) changeList(ev.code == KeyCode::RIGHT ? 1 : -1);
    else if (sui::isExe(ev) && ev.action == KeyAction::PRESS) openSample();
}

void ProbabilityApp::drawData(lv_layer_t* layer, int X, int Y) {
    drawHead(layer, X, Y, "");
    const int left = X + GRAPH_X, base = Y + GRAPH_AXIS;
    if (_list >= 0) {   // ◂ list ▸
        const std::string name = lists().name(_list);
        const int x1 = X + 283 - sui::textWidth(name.c_str(), face(14)), mid = Y + PILL_Y + PILL_H / 2;
        sui::drawBox(layer, x1, Y + PILL_Y - 1, X + 313, Y + PILL_Y + PILL_H, FOCUS_FILL, 4, 2, ACCENT);
        sui::drawTriangle(layer, x1 + 5, mid, x1 + 10, mid - 4, x1 + 10, mid + 4, ACCENT);
        sui::drawTriangle(layer, X + 308, mid, X + 303, mid - 4, X + 303, mid + 4, ACCENT);
        put(layer, name, 14, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, x1 + 12, Y + PILL_Y, X + 301);
    }
    sui::drawHLine(layer, left - 2, left + GRAPH_W + 1, base, sui::AXIS_INK);
    const double scale = (GRAPH_W - 2) / (_hi - _lo), w = _histogram.width;
    const auto px = [&](double v) { return left + static_cast<int>(std::lround((v - _lo) * scale)); };
    if (_dataReady) {
        for (int i = 0; i < _histogram.bins; ++i) {
            const int x1 = px(_histogram.start + i * w), x2 = px(_histogram.start + (i + 1) * w), wide = x2 - x1;
            if (_height[i]) sui::drawBox(layer, x1, base - _height[i], std::max(x1, x2 - (wide >= 9 ? 2 : wide >= 4 ? 1 : 0)), base - 1, REGION, 0, wide >= 5 ? 1 : 0, ACCENT);
        }
        if (_levels) for (int i = 0; i < _levels; ++i) {   // a level across each bar
            const int x1 = px(_lo + i * w), x2 = px(_lo + (i + 1) * w);
            sui::drawBox(layer, x1, base - _second[i] - 1, std::max(x1, x2 - (x2 - x1 >= 9 ? 2 : x2 - x1 >= 4 ? 1 : 0)), base - _second[i], WARN_TEXT, 0);
        } else for (int i = 1; i < GRAPH_W / 2; ++i)
            sui::drawLine(layer, left + 2 * (i - 1), base - _second[i - 1], left + 2 * i, base - _second[i], WARN_TEXT, 2);
    }
    drawAxis(layer, X, Y, left, scale);
    if (_outside) put(layer, format(tr(S_DATA_OUTSIDE), _outside), 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + 180, Y + HEAD_RULE + 2, X + ROW_X2);
    // The numbers of both, in the colours of the graph.
    constexpr int RIGHT[3] = {164, 234, ROW_X2}, HEAD_Y = 154, ROWS_Y[2] = {166, 181};
    const std::string heads[3] = {"n", tr(S_MEAN), "s, σ"};
    for (int c = _list < 0; c < 3; ++c) put(layer, heads[c], 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + (c ? RIGHT[c - 1] + 6 : 124), Y + HEAD_Y, X + RIGHT[c]);
    const st::ProbMoments m = st::probMoments(_model);
    const double cells[2][3] = {{_dataN, _dataMean, _dataSd}, {NAN, m.mean, m.sd}};
    for (int r = 0; r < 2; ++r) {
        const int y = Y + ROWS_Y[r];
        if (!r && _list < 0) { put(layer, tr(S_DATA_NONE), 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + ROW_X1, y, X + ROW_X2); continue; }
        put(layer, r ? pillText() : lists().name(_list), 12, r ? WARN_TEXT : ACCENT_DARK, LV_TEXT_ALIGN_LEFT, X + ROW_X1, y, X + 122);
        for (int c = r; c < 3; ++c) {
            const int x1 = X + (c ? RIGHT[c - 1] + 6 : 124);
            put(layer, std::isfinite(cells[r][c]) ? fitted(cells[r][c], 12, X + RIGHT[c] - x1) : "—", 12, TEXT, LV_TEXT_ALIGN_RIGHT, x1, y, X + RIGHT[c]);
        }
    }
}

// ── A random sample ─────────────────────────────────────────────────────────

void ProbabilityApp::openSample() {
    if (_target < 0) {   // the first empty list, or the first of numbers
        for (int i = ListStore::kMaxLists - 1; i >= 0; --i) if (numeric(i)) _target = i;
        for (int i = ListStore::kMaxLists - 1; i >= 0; --i) if (numeric(i) && !lists().rows(i)) _target = i;
    } else if (!numeric(_target)) _target = -1;
    _sampleRow = 0;
    show(View::SAMPLE);
}

ProbabilityApp::Entry* ProbabilityApp::sampleEntry() {
    return _sampleRow == 0 ? &_events[0].size : _sampleRow == 2 ? &_events[0].seed : nullptr;
}

void ProbabilityApp::recomputeSample() {
    _sampleError[0] = prob::evaluate(_events[0].size, _sampleValue[0]);
    _sampleError[1] = prob::evaluate(_events[0].seed, _sampleValue[1]);
}

// The first problem and its row.
std::string ProbabilityApp::sampleError(int* row) const {
    const double least[2] = {1, 0}, most[2] = {ListStore::kMaxRows, MAX_SEED};
    for (int i = 0; i < 2; ++i) {
        const double v = _sampleValue[i];
        if (row) *row = 2 * i;
        if (_sampleError[i] != EntryError::NONE) return entryError(_sampleError[i]);
        if (v < least[i] || v > most[i]) return format(tr(S_E_RANGE), plain(least[i], 10).c_str(), plain(most[i], 10).c_str());
        if (v != std::floor(v)) return tr(S_E_WHOLE);
    }
    return "";
}

void ProbabilityApp::fillList() {
    if (!sampleError().empty() || _target < 0) return;
    const int n = static_cast<int>(_sampleValue[0]);
    st::PsDoubles sample;
    st::drawSample(_model, n, static_cast<uint32_t>(_sampleValue[1]), sample);
    if (!lists().setValues(_target, sample.data(), n)) return;
    numos::data::saveListStoreIfChanged();
    _events[0].seed.setNumber(_sampleValue[1] < MAX_SEED ? _sampleValue[1] + 1 : 0);   // the next one is another sample
    _list = _target;
    markChanged();
    _notice = values(n) + " → " + lists().name(_list);
    show(View::DATA);
}

void ProbabilityApp::keySample(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::LEFT: case KeyCode::RIGHT:
            if (_typing) stopTyping(true);
            if (_sampleRow != 1 || _target < 0) return;
            do _target = (_target + (ev.code == KeyCode::RIGHT ? 1 : ListStore::kMaxLists - 1)) % ListStore::kMaxLists; while (!numeric(_target));
            refresh();
            return;
        case KeyCode::UP: case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE: {
            if (sui::isExe(ev)) {
                if (ev.action != KeyAction::PRESS) return;
                if (_sampleRow == GO) { fillList(); return; }
            }
            if (_typing) stopTyping(true);
            int wrong = -1;
            if (sui::isExe(ev) && !sampleError(&wrong).empty() && wrong == _sampleRow) return;   // the error is on screen
            const int next = _sampleRow + (ev.code == KeyCode::UP ? -1 : 1);
            if (next >= 0 && next <= GO) _sampleRow = next;
            refresh();
            return;
        }
        default: typeKey(ev);
    }
}

void ProbabilityApp::drawSample(lv_layer_t* layer, int X, int Y) {
    put(layer, tr(S_SAMPLE_TITLE), 10, MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + TITLE_Y, X + 150);
    put(layer, pillText(), 10, MUTED, LV_TEXT_ALIGN_RIGHT, X + 150, Y + TITLE_Y, X + 302);
    int bad = -1;
    const std::string error = _typing ? "" : sampleError(&bad);
    const int held = _target < 0 ? 0 : numbers(_target, true);
    const std::string name = _target < 0 ? "—" : lists().name(_target);
    constexpr Str LABELS[3] = {S_SAMPLE_SIZE, S_SAMPLE_LIST, S_SAMPLE_SEED};
    for (int i = 0; i < 3; ++i) {
        const int y = Y + ITEMS_Y + i * ITEM_PITCH, mid = y + ITEM_H / 2;
        const bool focus = i == _sampleRow, typing = focus && _typing, wrong = !error.empty() && i == bad;
        if (focus) sui::drawBox(layer, X + 4, y, X + 309, y + ITEM_H - 1, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, wrong ? WARN_TEXT : ACCENT);
        const int w = sui::textWidth(tr(LABELS[i]), face(14)), right = X + (typing ? 294 : i == 1 ? 291 : 302);
        put(layer, tr(LABELS[i]), 14, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, y + 2, X + 13 + w);
        const Entry& e = i ? _events[0].seed : _events[0].size;
        const std::string s = i == 1 ? name + "  ·  " + (held ? values(held) : tr(S_SAMPLE_EMPTY)) : wrong && !e.len ? "—" : shown(e);
        put(layer, sui::fitTail(s, face(14), right - X - 36 - w), 14, wrong ? WARN_TEXT : TEXT, LV_TEXT_ALIGN_RIGHT, X + 35 + w, y + 2, right);
        if (typing) sui::drawBox(layer, X + 297, y + 15, X + 303, y + 16, ACCENT, 0);
        if (i != 1) continue;
        const int x = right - sui::textWidth(s.c_str(), face(14)) - 6;
        const uint32_t arrows = focus ? ACCENT : sui::FAINT;
        sui::drawTriangle(layer, x - 5, mid, x, mid - 4, x, mid + 4, arrows);
        sui::drawTriangle(layer, X + 302, mid, X + 297, mid - 4, X + 297, mid + 4, arrows);
    }
    if (!error.empty()) { put(layer, error, 12, WARN_TEXT, LV_TEXT_ALIGN_LEFT, X + 12, Y + 114, X + ROW_X2); return; }
    put(layer, tr(S_SAMPLE_SAME), 10, MUTED, LV_TEXT_ALIGN_LEFT, X + 12, Y + 113, X + ROW_X2);
    if (_target < 0) return;
    // The action. Replacing numbers is said before it is done.
    const bool go = _sampleRow == GO;
    const uint32_t ink = held ? WARN_TEXT : ACCENT_DARK;
    sui::drawBox(layer, X + 60, Y + 138, X + 259, Y + 161, go ? (held ? 0xFFF3E0 : FOCUS_FILL) : 0xFFFFFF, 5, go ? 2 : 1, go ? (held ? WARN_TEXT : ACCENT) : sui::FAINT);
    put(layer, format(tr(held ? S_SAMPLE_REPLACE : S_SAMPLE_FILL), name.c_str()), 14, go ? ink : MUTED, LV_TEXT_ALIGN_CENTER, X + 62, Y + 142, X + 257);
    if (held) put(layer, format(tr(S_SAMPLE_LOST), name.c_str(), values(held).c_str()), 12, WARN_TEXT, LV_TEXT_ALIGN_CENTER, X + 4, Y + 168, X + 315);
}

// assert_probability data list|n|mean|sd|outside|bins|start|width|count K|row|target|size|seed|error|fit …
bool ProbabilityApp::debugData(std::istream& in, std::string& detail) {
    std::string what, want;
    in >> what;
    const auto expect = [&](const std::string& actual) { in >> want; std::replace(want.begin(), want.end(), '_', ' '); detail = actual; return want == actual; };
    if (what == "list") return expect(_list < 0 ? "none" : lists().name(_list));
    if (what == "target") return expect(_target < 0 ? "none" : lists().name(_target));
    if (what == "row") return expect(std::to_string(_sampleRow + 1));
    if (what == "size") return expect(_events[0].size.text);
    if (what == "seed") return expect(_events[0].seed.text);
    if (what == "error") return expect(sampleError().empty() ? "no" : "yes");
    if (what == "graph") return expect(_dataReady ? "ready" : "pending");
    if (what == "fit") { st::ProbModel fit; return expect(dataFit(fit) ? modelText(fit, 6) : "none"); }
    int k = 0;
    if (what == "count" && !(in >> k && k >= 1 && k <= _histogram.bins)) { detail = "no such bin"; return false; }
    const double v = what == "n" ? _dataN : what == "mean" ? _dataMean : what == "sd" ? _dataSd : what == "outside" ? _outside : what == "bins" ? _histogram.bins
                   : what == "start" ? _histogram.start : what == "width" ? _histogram.width : what == "count" ? _histogram.counts[k - 1] : what == "low" ? _lo : what == "high" ? _hi : NAN;
    in >> want;
    detail = format("%.15g", v);
    return std::fabs(v - std::strtod(want.c_str(), nullptr)) <= 1e-9 * std::max(1.0, std::fabs(v));
}
