// SPDX-License-Identifier: GPL-3.0-or-later
// SequencesGraph.cpp — terms against n, cobweb and phase plot, with trace, zoom
// and an initial term that moves with the arrows. See SequencesApp.h.

#include "SequencesApp.h"
#include "SequencesUi.h"
#include "../math/stats/StatsPlots.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

using namespace vpam;
using namespace numos::seqapp;
namespace sq = numos::seq;
namespace probui = numos::probui;
using probui::put;
using sui::MUTED;
using sui::TEXT;
using sui::WARN_TEXT;

namespace {

constexpr int PX0 = 54, PX1 = 313, PY0 = 30, PY1 = 146;     // the plot, panel coordinates
constexpr int LABEL_Y = 149, INFO_Y = 162, NOTE_Y = 180;
constexpr int16_t GAP = INT16_MIN, PENDING = INT16_MIN + 1;
constexpr double NONE = std::numeric_limits<double>::quiet_NaN();
constexpr double HUGE_Y = 1e300;
constexpr int PHASE_POINTS = 120, COBWEB_LEGS = 150;

// The 12-digit decimal nearest to v, so that 0.1 + 0.2 is 0.3.
double tidy(double v) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.12g", v);
    v = std::strtod(buf, nullptr);
    return v == 0 ? 0.0 : v;
}

std::string plainDecimal(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.10f", v);
    std::string s = buf;
    s.erase(s.find_last_not_of('0') + 1);
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

struct Range {
    double lo = std::numeric_limits<double>::infinity(), hi = -std::numeric_limits<double>::infinity();
    void add(double v) { if (std::fabs(v) <= HUGE_Y) { lo = std::min(lo, v); hi = std::max(hi, v); } }
    bool any() const { return lo <= hi; }
    double size() const { return any() ? hi - lo : 0; }
    // With room around, and never so narrow that its labels could not differ.
    void widen(double margin) {
        if (!any()) { lo = 0; hi = 1; return; }
        const double least = std::max(1e-3 * std::max(std::fabs(lo), std::fabs(hi)), 1e-9), middle = lo / 2 + hi / 2;
        if (hi - lo == 0) { const double half = lo == 0 ? 1 : std::fabs(lo) / 2; lo -= half; hi += half; }
        else if (hi - lo < least) { lo = middle - least / 2; hi = middle + least / 2; }
        const double extra = (hi - lo) * margin;
        lo -= extra;
        hi += extra;
    }
};

}  // namespace

int SequencesApp::px(double x) const { return static_cast<int>(std::lround(std::max(-9000.0, std::min(9000.0, PX0 + (x - _x0) / (_x1 - _x0) * (PX1 - PX0))))); }
int SequencesApp::py(double y) const { return static_cast<int>(std::lround(std::max(-9000.0, std::min(9000.0, PY1 - (y - _y0) / (_y1 - _y0) * (PY1 - PY0))))); }

void SequencesApp::setWindow(double x0, double x1, double y0, double y1) {
    if (x0 != _x0 || x1 != _x1 || y0 != _y0 || y1 != _y1) _curveDone = 0;
    _x0 = x0; _x1 = x1; _y0 = y0; _y1 = y1;
}

void SequencesApp::reveal(double x, double y) {
    double x0 = _x0, x1 = _x1, y0 = _y0, y1 = _y1;
    auto shift = [](double v, double& lo, double& hi) {
        const double w = hi - lo;
        if (!(std::fabs(v) <= HUGE_Y) || (v >= lo && v <= hi)) return;
        if (v < lo) { lo = v - w * 0.15; hi = lo + w; } else { hi = v + w * 0.15; lo = hi - w; }
    };
    shift(x, x0, x1);
    shift(y, y0, y1);
    setWindow(x0, x1, y0, y1);
}

// ════════════════════════════════════════════════════════════════════════════
// What is drawn, from the known terms
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::refreshGraph() {
    _series.clear();
    _info.clear();
    _graphNote.clear();
    _markX = _markY = -1;
    if (!shownCount()) return;
    while (!shown(_seq)) _seq = (_seq + 1) % SEQS;
    _n = std::max(_n, _engine->first(_seq));
    if (_set.plot == static_cast<uint8_t>(Plot::TERMS)) refreshTerms();
    else if (_set.plot == static_cast<uint8_t>(Plot::COBWEB)) refreshCobweb();
    else refreshPhase();
    if (_vary >= 0) _graphNote = at(_seq, _engine->first(_seq) + _vary) + " = " + decimal(_varyValue, 10) + "      " + format(tr(S_STEP_SIZE), decimal(_varyStep, 6).c_str());
}

void SequencesApp::refreshTerms() {
    const int32_t low = lowest();
    if (!_windowReady) {
        const int32_t from = _n <= low + 20 ? low : _n - 10;
        if (!_frozen) { setWindow(from - 0.7, from + 20.7, 0, 1); _autoY = _fitY = true; }
        _windowReady = true;
    }
    if (_n < _x0 || _n > _x1) {
        const double w = _x1 - _x0;
        const double x0 = _n < _x0 ? std::max(low - 0.7, _n - 0.15 * w) : _n - 0.85 * w;
        setWindow(x0, x0 + w, _y0, _y1);
        _fitY |= _autoY;
    }
    _g0 = static_cast<int32_t>(std::max<double>(low, std::ceil(_x0)));
    _g1 = static_cast<int32_t>(std::min<double>(sq::INDEX_MAX, std::floor(_x1)));
    const int32_t stride = std::max(1, (_g1 - _g0) / (PX1 - PX0) + 1);
    struct Values { int8_t seq; bool sum; std::vector<double, cas::PSRAMAllocator<double>> v; Range range; };
    std::vector<Values> all;
    // The chosen one last: it is drawn over the others. Its own terms before.
    for (int k = 1; k <= SEQS; ++k) {
        const int8_t i = static_cast<int8_t>((_seq + k) % SEQS);
        if (!shown(i)) continue;
        if (i == _seq && _set.overlay) all.push_back({i, true, {}, {}});
        all.push_back({i, false, {}, {}});
    }
    bool known = true;
    for (Values& s : all) {
        for (int32_t n = _g0; n <= _g1; n += stride) {
            Value v = Value::undefined(sq::Why::BeforeFirst);
            const bool ready = n < _engine->first(s.seq) || (s.sum ? _engine->sum(s.seq, n, v) : _engine->term(s.seq, n, v));
            known &= ready;
            s.v.push_back(ready && v.defined() ? v.number() : NONE);
            s.range.add(s.v.back());
        }
    }
    Range every;
    for (const Values& s : all) if (!_fitOne || (s.seq == _seq && !s.sum)) { every.add(s.range.lo); every.add(s.range.hi); }
    if (_fitY && !_frozen && every.any()) {
        Range y = every;
        y.widen(0.08);
        setWindow(_x0, _x1, y.lo, y.hi);
        if (known) _fitY = false;
    }
    Value v;
    const bool have = _engine->term(_seq, _n, v);
    const double here = have && v.defined() ? v.number() : NONE;
    if (!_autoY && !_frozen) reveal(_n, here);
    for (const Values& s : all) {
        Series out;
        out.seq = s.seq;
        out.sum = s.sum;
        int32_t n = _g0;
        for (double y : s.v) {
            out.x.push_back(static_cast<int16_t>(px(n)));
            out.y.push_back(std::isnan(y) ? GAP : static_cast<int16_t>(py(y)));
            n += stride;
        }
        _series.push_back(std::move(out));
    }
    if (!std::isnan(here)) { _markX = px(_n); _markY = py(here); }
    _info = "n = " + std::to_string(_n) + "    " + at(_seq, _n) + " = ";
    Value sum;
    std::string total = _set.overlay && _engine->sum(_seq, _n, sum) && sum.defined() ? "    " + sumName(_seq) + " = " : "";
    const int room = 308 - richWidth(_info, 14) - richWidth(total, 14);
    if (total.empty()) _info += !have ? "…" : v.defined() ? numberText(v, 14, room, false) : tr(S_UNDEFINED);
    else {                                                   // half each, or more when the other needs less
        const std::string a = numberText(v, 14, room, false), b = numberText(sum, 14, room, false);
        const int aw = richWidth(a, 14), bw = richWidth(b, 14);
        _info += aw + bw <= room ? a : numberText(v, 14, std::max(room / 2, room - bw), false);
        total += aw + bw <= room ? b : numberText(sum, 14, std::max(room / 2, room - aw), false);
    }
    if (have && !v.defined()) _graphNote = reasonText(v);
    _info += total;
    if (_markY >= 0 && (_markY < PY0 || _markY > PY1)) _graphNote = tr(S_LEAVES);
    if (_fitOne && _autoY && all.size() > 1) _graphNote = format(tr(S_WINDOW_ONE), letter(_seq).c_str());
    if (!known || _fitOne) return;
    // A sequence that would look like a line although it is not constant.
    const Values* tall = nullptr;
    for (const Values& s : all) if (!tall || s.range.size() > tall->range.size()) tall = &s;
    for (const Values& s : all) {                            // the chosen one is the last: its note stays
        if (&s == tall || !s.range.any() || s.range.size() <= 1e-9 * std::max(1.0, std::fabs(s.range.hi))) continue;
        if (s.range.size() / (_y1 - _y0) * (PY1 - PY0) >= 6) continue;
        const std::string name = s.sum ? sumName(s.seq) : letter(s.seq), other = tall->sum ? sumName(tall->seq) : letter(tall->seq);
        const bool own = tall->sum && tall->seq == s.seq;
        _graphNote = own && s.seq == _seq ? format(tr(S_FLAT_SUM), name.c_str()) : format(tr(s.seq == _seq ? S_FLAT : S_FLAT_OTHER), name.c_str(), other.c_str());
    }
}

bool SequencesApp::cobwebAllowed(std::string& why) const {
    if (_engine->type(_seq) != sq::Type::First) why = format(tr(S_COB_ORDER), (named(_seq, 1) + " = f(" + named(_seq, 0) + ")").c_str());
    else if (_engine->usesOthers(_seq)) why = tr(S_COB_OTHER);
    else if (!_engine->autonomous(_seq)) why = tr(S_COB_INDEX);
    else return true;
    return false;
}

void SequencesApp::refreshCobweb() {
    std::string why;
    if (!cobwebAllowed(why)) { _graphNote = why; return; }
    const int32_t first = _engine->first(_seq), step = _n - first;
    Range r;
    bool known = true;
    for (int32_t k = 0; k <= std::max(12, std::min(step + 1, 60)); ++k) {
        Value v;
        if (!_engine->term(_seq, first + k, v)) { known = false; break; }
        // One that runs away would hide the start.
        if (!v.defined() || (k > step + 3 && std::fabs(v.number()) > 50 * (1 + std::max(std::fabs(r.lo), std::fabs(r.hi))))) break;
        r.add(v.number());
    }
    Value start, here;
    const bool ready = _engine->term(_seq, first, start) && _engine->term(_seq, _n, here);
    if (ready && !start.defined()) { _graphNote = format(tr(S_COB_NONE), at(_seq, first).c_str()); return; }
    const double at_ = ready && here.defined() ? here.number() : NONE;
    if (!_windowReady && !_frozen && r.any()) {
        r.widen(0.12);
        setWindow(r.lo, r.hi, r.lo, r.hi);
        _curveDone = 0;      // another rule can have the same window
        _autoY = true;
        _windowReady = known;
    } else if (!_frozen && !std::isnan(at_) && (at_ < _x0 || at_ > _x1)) {
        if (_autoY) { r.widen(0.12); setWindow(r.lo, r.hi, r.lo, r.hi); }
        else reveal(at_, at_);
    }
    // y = f(x), one value per pixel, a few at a time.
    const int width = PX1 - PX0 + 1;
    if (static_cast<int>(_curve.size()) != width) { _curve.assign(static_cast<size_t>(width), PENDING); _curveDone = 0; }
    if (!_curveDone) std::fill(_curve.begin(), _curve.end(), PENDING);
    const bool whole = _engine->testsParity(_seq);
    const uint32_t since = lv_tick_get();
    for (int i = 0; !_halted && _curveDone < width && (i < 1 || (i < 8 && lv_tick_elaps(since) < 60) || (i < 70 && lv_tick_elaps(since) < 10)); ++i, ++_curveDone) {
        const double pixel = (_x1 - _x0) / (width - 1), x = _x0 + pixel * _curveDone;
        Value in = Value::approx(x);
        if (whole) {      // the whole number of this pixel; even and odd in turn when there are several
            double k = std::round(x);
            if (pixel >= 1) { k = std::floor(x); if (std::fabs(std::fmod(k, 2)) != (_curveDone & 1)) k += 1; }
            else if (std::fabs(x - k) > pixel / 2) { _curve[static_cast<size_t>(_curveDone)] = GAP; continue; }
            in = std::fabs(k) < 1e15 ? Value::exact(numos::seq::Rational(static_cast<int64_t>(k))) : Value::approx(k);
        }
        const Value y = _engine->at(_seq, in, first);
        _curve[static_cast<size_t>(_curveDone)] = y.defined() ? static_cast<int16_t>(py(y.number())) : GAP;
    }
    // The path: up to the curve, across to y = x, and again.
    Series path;
    path.seq = static_cast<int8_t>(_seq);
    auto add = [&](double x, double y) { path.x.push_back(static_cast<int16_t>(px(x))); path.y.push_back(static_cast<int16_t>(py(y))); };
    const int32_t from = std::max(0, step - COBWEB_LEGS);
    double x = NONE;
    for (int32_t k = from; k <= step; ++k) {
        Value v;
        if (!_engine->term(_seq, first + k, v) || !v.defined()) break;
        const double y = v.number();
        if (k == from) add(y, from ? y : _y0);
        else { add(x, y); add(y, y); }
        x = y;
    }
    _series.push_back(std::move(path));
    if (!std::isnan(at_)) { _markX = px(at_); _markY = step ? py(at_) : PY1 - 6; }
    const std::string name = at(_seq, _n) + " = ";
    _info = format(tr(S_COB_STEP), static_cast<int>(step), (name + (ready && here.defined() ? numberText(here, 14, 170, false) : ready ? std::string(tr(S_UNDEFINED)) : std::string("…"))).c_str());
    if (ready && !here.defined()) _graphNote = reasonText(here);
    if (_graphNote.empty() && whole) _graphNote = tr(S_COB_WHOLE);
    if (_markX >= 0 && (_markX < PX0 || _markX > PX1)) _graphNote = tr(S_LEAVES);
}

void SequencesApp::phasePair(int& a, int& b) const {
    int pairs[6][2], count = 0;
    for (int i = 0; i < SEQS; ++i) for (int j = 0; j < SEQS; ++j) if (i < j && shown(i) && shown(j)) { pairs[count][0] = i; pairs[count++][1] = j; }
    for (int k = 0, half = count; k < half; ++k) { pairs[count][0] = pairs[k][1]; pairs[count++][1] = pairs[k][0]; }
    const int k = _set.phase % std::max(1, count);
    a = pairs[k][0];
    b = pairs[k][1];
}

void SequencesApp::refreshPhase() {
    if (shownCount() < 2) { _graphNote = tr(S_PHASE_TWO); return; }
    int a, b;
    phasePair(a, b);
    const int32_t from = std::max(_engine->first(a), _engine->first(b));
    _n = std::max(_n, from);
    const int32_t begin = std::max(from, _n - POINTS + 1), end = std::max(_n, begin + PHASE_POINTS);
    std::vector<double, cas::PSRAMAllocator<double>> xs, ys;
    Range rx, ry;
    bool known = true;
    double hx = NONE, hy = NONE;
    Value vx, vy;
    for (int32_t n = begin; n <= end; ++n) {
        Value x, y;
        const bool ready = _engine->term(a, n, x) & _engine->term(b, n, y);
        known &= ready;
        const bool good = ready && x.defined() && y.defined();
        xs.push_back(good ? x.number() : NONE);
        ys.push_back(good ? y.number() : NONE);
        if (good) { rx.add(xs.back()); ry.add(ys.back()); }
        if (n == _n) { hx = xs.back(); hy = ys.back(); vx = ready ? x : Value::undefined(sq::Why::None); vy = ready ? y : Value::undefined(sq::Why::None); }
    }
    if (!_windowReady && !_frozen && rx.any()) {
        rx.widen(0.08);
        ry.widen(0.08);
        setWindow(rx.lo, rx.hi, ry.lo, ry.hi);
        _autoY = true;
        _windowReady = known;
    } else if (!_frozen) reveal(hx, hy);
    Series s;
    s.seq = static_cast<int8_t>(b);
    for (size_t i = 0; i < xs.size(); ++i) {
        s.x.push_back(std::isnan(xs[i]) ? GAP : static_cast<int16_t>(px(xs[i])));
        s.y.push_back(std::isnan(ys[i]) || std::isnan(xs[i]) ? GAP : static_cast<int16_t>(py(ys[i])));
    }
    _series.push_back(std::move(s));
    if (!std::isnan(hx)) { _markX = px(hx); _markY = py(hy); }
    auto text = [&](const Value& v) { return v.defined() ? numberText(v, 14, 68, false) : v.why == sq::Why::None ? std::string("…") : std::string(tr(S_UNDEFINED)); };
    _info = "n = " + std::to_string(_n) + "    " + at(a, _n) + " = " + text(vx) + "    " + at(b, _n) + " = " + text(vy);
}

// ════════════════════════════════════════════════════════════════════════════
// Drawing
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::drawGraph(lv_layer_t* layer, int top) {
    if (_series.empty()) {
        put(layer, _graphNote.empty() ? tr(S_NOTHING) : "", 14, TEXT, LV_TEXT_ALIGN_CENTER, 6, top + 82, 313);
        if (_graphNote.empty()) put(layer, tr(S_NOTHING2), 12, MUTED, LV_TEXT_ALIGN_CENTER, 6, top + 104, 313);
        else rich(layer, _graphNote, 12, TEXT, LV_TEXT_ALIGN_CENTER, 6, top + 92, 313);
        return;
    }
    const auto plot = static_cast<Plot>(_set.plot);
    const lv_area_t clip = layer->_clip_area;
    auto visible = [&](int y1, int y2) { return y2 + top >= clip.y1 - 4 && y1 + top <= clip.y2 + 4; };
    // Which sequences, beside the tabs
    int a = _seq, b = _seq;
    if (plot == Plot::PHASE) {
        phasePair(a, b);
        rich(layer, named(b, 0), 14, INK[b], LV_TEXT_ALIGN_LEFT, 240, top + 2, 262);
        put(layer, "↑", 14, MUTED, LV_TEXT_ALIGN_LEFT, 261, top + 2, 276);
        rich(layer, named(a, 0), 14, INK[a], LV_TEXT_ALIGN_LEFT, 279, top + 2, 300);
        put(layer, "→", 14, MUTED, LV_TEXT_ALIGN_LEFT, 300, top + 2, 318);
    } else if (plot == Plot::TERMS) {
        int x = 318;
        for (int i = SEQS - 1; i >= 0; --i) {
            if (!shown(i)) continue;
            x -= 25;
            if (i == _seq && shownCount() > 1) sui::drawBox(layer, x, top + 1, x + 23, top + 20, PALE[i], 4, 1, INK[i]);
            rich(layer, named(i, 0), 14, INK[i], LV_TEXT_ALIGN_CENTER, x + 1, top + 2, x + 23);
        }
    } else rich(layer, "y = f(" + letter(_seq) + ")", 12, INK[_seq], LV_TEXT_ALIGN_RIGHT, 246, top + 3, 315);
    // Axes
    const numos::stats::Axis ax = numos::stats::niceAxis(_x0, _x1, 6), ay = numos::stats::niceAxis(_y0, _y1, 4);
    const double sx = plot == Plot::TERMS ? std::max(1.0, std::ceil(ax.step)) : ax.step;
    int last = -100;
    for (double x = std::ceil(_x0 / sx) * sx; x <= _x1; x += sx) {
        const int p = px(x);
        const std::string s = decimal(std::fabs(x) < sx * 1e-6 ? 0 : x, 6);
        const int w = richWidth(s, 10);
        sui::drawVLine(layer, p, top + PY0, top + PY1, sui::GRID);
        sui::drawVLine(layer, p, top + PY1, top + PY1 + 2, sui::AXIS_INK);
        const int lx = std::max(PX0 - 10, std::min(p - w / 2, 316 - w));
        if (lx < last + 6) continue;
        rich(layer, s, 10, MUTED, LV_TEXT_ALIGN_LEFT, lx, top + LABEL_Y, lx + w + 1);
        last = lx + w;
    }
    int above = 1000;
    for (double y = std::ceil(_y0 / ay.step) * ay.step; y <= _y1; y += ay.step) {
        const int p = py(y);
        const double v = std::fabs(y) < ay.step * 1e-6 ? 0 : y;
        const std::string s = fitted(v, 6, 10, PX0 - 6);
        sui::drawHLine(layer, PX0, PX1, top + p, v == 0 ? sui::FAINT : sui::GRID);
        if (above - p < 12) continue;
        rich(layer, s, 10, MUTED, LV_TEXT_ALIGN_RIGHT, 2, top + std::min(PY1 - 8, std::max(PY0 - 5, p - 6)), PX0 - 4);
        above = p;
    }
    sui::drawVLine(layer, PX0, top + PY0, top + PY1, sui::AXIS_INK);
    sui::drawHLine(layer, PX0, PX1, top + PY1, sui::AXIS_INK);
    // Lines leave the plot at its edge: keep both ends inside.
    auto segment = [&](double x1, double y1, double x2, double y2, uint32_t color, int width) {
        double t0 = 0, t1 = 1;
        const double dx = x2 - x1, dy = y2 - y1, p[4] = {-dx, dx, -dy, dy}, q[4] = {x1 - PX0, PX1 - x1, y1 - PY0, PY1 - y1};
        for (int i = 0; i < 4; ++i) {
            if (p[i] == 0) { if (q[i] < 0) return; continue; }
            const double t = q[i] / p[i];
            if (p[i] < 0) t0 = std::max(t0, t); else t1 = std::min(t1, t);
        }
        if (t0 > t1) return;
        const int ax1 = static_cast<int>(std::lround(x1 + t0 * dx)), ay1 = static_cast<int>(std::lround(y1 + t0 * dy)), ax2 = static_cast<int>(std::lround(x1 + t1 * dx)), ay2 = static_cast<int>(std::lround(y1 + t1 * dy));
        if (!visible(std::min(ay1, ay2), std::max(ay1, ay2))) return;
        if (width == 1 && ax1 == ax2) sui::drawVLine(layer, ax1, top + std::min(ay1, ay2), top + std::max(ay1, ay2), color);
        else if (width == 1 && ay1 == ay2) sui::drawHLine(layer, std::min(ax1, ax2), std::max(ax1, ax2), top + ay1, color);
        else sui::drawLine(layer, ax1, top + ay1, ax2, top + ay2, color, width);
    };
    auto inside = [](int x, int y) { return x >= PX0 && x <= PX1 && y >= PY0 && y <= PY1; };
    auto marker = [&](int x, int y, int seq, bool sum, int r) {
        if (!inside(x, y) || !visible(y - r, y + r)) return;
        const uint32_t ink = INK[seq];
        if (sum) sui::drawBox(layer, x - r, top + y - r, x + r, top + y + r, 0xFFFFFF, r, 1, ink);
        else if (seq == 0) sui::drawBox(layer, x - r, top + y - r, x + r, top + y + r, ink, r);
        else if (seq == 1) sui::drawBox(layer, x - r + 1, top + y - r + 1, x + r - 1, top + y + r - 1, ink, 0);
        else sui::drawTriangle(layer, x, top + y - r, x - r, top + y + r, x + r, top + y + r, ink);
    };
    if (plot == Plot::COBWEB) {
        segment(px(_x0), py(_x0), px(_x1), py(_x1), 0x9E9E9E, 1);                                    // y = x
        // Eight pixels at a time: shorter strokes would look like stairs.
        const int count = static_cast<int>(_curve.size());
        auto known = [&](int i) { return _curve[static_cast<size_t>(i)] != GAP && _curve[static_cast<size_t>(i)] != PENDING; };
        const bool whole = _engine->testsParity(_seq);
        const int r = (_x1 - _x0) * 3 > count ? 1 : 2;
        for (int i = 0; whole && i < count; ++i) {
            const int y = _curve[static_cast<size_t>(i)];
            if (known(i) && inside(PX0 + i, y) && visible(y - r, y + r)) sui::drawBox(layer, PX0 + i - r, top + y - r, PX0 + i + r, top + y + r, ACCENT, r);
        }
        for (int i = 0, to; !whole && i + 1 < count; i = to) {
            to = i + 1;
            if (!known(i) || !known(to) || std::abs(_curve[static_cast<size_t>(i)] - _curve[static_cast<size_t>(to)]) > 2 * (PY1 - PY0)) continue;   // a jump, not the curve
            while (to < i + 8 && to + 1 < count && known(to + 1) && std::abs(_curve[static_cast<size_t>(to)] - _curve[static_cast<size_t>(to) + 1]) < 8) ++to;
            segment(PX0 + i, _curve[static_cast<size_t>(i)], PX0 + to, _curve[static_cast<size_t>(to)], ACCENT, 2);
        }
    }
    for (const Series& s : _series) {
        const size_t count = s.x.size();
        const bool path = plot == Plot::COBWEB;
        if (path || _set.join)
            for (size_t i = 1; i < count; ++i)
                if (s.y[i - 1] != GAP && s.y[i] != GAP) segment(s.x[i - 1], s.y[i - 1], s.x[i], s.y[i], INK[s.seq], 1);
        if (path) continue;
        const int r = plot == Plot::PHASE || count > 45 ? 2 : 3;
        for (size_t i = 0; i < count; ++i) if (s.y[i] != GAP) marker(s.x[i], s.y[i], s.seq, s.sum, r);
    }
    if (_markX >= 0 && inside(_markX, _markY)) {
        const uint32_t ink = plot == Plot::PHASE ? TEXT : INK[_seq];
        if (plot != Plot::COBWEB) sui::drawVLine(layer, _markX, top + std::min(PY1, _markY + 5), top + PY1, ink);
        sui::drawBox(layer, _markX - 5, top + _markY - 5, _markX + 5, top + _markY + 5, 0xFFFFFF, 5, 2, ink);
        sui::drawBox(layer, _markX - 1, top + _markY - 1, _markX + 1, top + _markY + 1, ink, 0);
    }
    if (_typing) {
        put(layer, format(tr(S_GOTO), (_typed + "_").c_str()), 14, ACCENT_DARK, LV_TEXT_ALIGN_LEFT, 6, top + INFO_Y + 4, 313);
        return;
    }
    rich(layer, _info, 14, plot == Plot::PHASE ? TEXT : INK[_seq], LV_TEXT_ALIGN_LEFT, 6, top + INFO_Y, 316);
    rich(layer, _graphNote, 12, _vary >= 0 ? ACCENT_DARK : WARN_TEXT, LV_TEXT_ALIGN_LEFT, 6, top + NOTE_Y, 316);
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::zoom(double factor) {
    if (_series.empty() || _fitY) return;
    const auto plot = static_cast<Plot>(_set.plot);
    double x0 = _x0, x1 = _x1, y0 = _y0, y1 = _y1;
    // Around the traced point, or the middle when it is outside.
    const bool marked = _markX >= PX0 && _markX <= PX1 && _markY >= PY0 && _markY <= PY1;
    const double fx = marked ? static_cast<double>(_markX - PX0) / (PX1 - PX0) : 0.5, fy = marked ? static_cast<double>(PY1 - _markY) / (PY1 - PY0) : 0.5;
    const double cx = x0 + (x1 - x0) * fx, cy = y0 + (y1 - y0) * fy;
    x0 = cx - (cx - x0) * factor; x1 = cx + (x1 - cx) * factor;
    y0 = cy - (cy - y0) * factor; y1 = cy + (y1 - cy) * factor;
    if (plot == Plot::COBWEB) {                              // one scale for both: y = x stays the diagonal
        const double half = (x1 - x0) / 2, c = std::max(x0 + half * 0.2, std::min(cx, x1 - half * 0.2));
        x0 = c - half; x1 = c + half;
        y0 = x0; y1 = x1;
    }
    if (plot == Plot::TERMS) {                               // the indices stop at 5 and at 20000
        if (x1 - x0 < 5 || x1 - x0 > 20000) { x0 = _x0; x1 = _x1; }
        if (x0 < lowest() - 0.7) { x1 += lowest() - 0.7 - x0; x0 = lowest() - 0.7; }
    }
    // Closer than this the labels of the axes could not tell two values apart.
    if (y1 - y0 < 1e-4 * std::max(std::fabs(y0), std::fabs(y1)) || (plot != Plot::TERMS && x1 - x0 < 1e-4 * std::max(std::fabs(x0), std::fabs(x1))) || !(y1 - y0 < HUGE_Y) || !(x1 - x0 < HUGE_Y)) return;
    _autoY = false;
    setWindow(x0, x1, y0, y1);
}

void SequencesApp::keyGraph(const KeyEvent& ev) {
    if (!shownCount()) { if (ev.code == KeyCode::UP) { _tabs = true; refresh(); } return; }
    int digit;
    if (_vary >= 0) {
        switch (ev.code) {
            case KeyCode::LEFT: nudge(-1); break;
            case KeyCode::RIGHT: nudge(1); break;
            case KeyCode::UP: if (_varyStep < 1e5) _varyStep = tidy(_varyStep * 10); break;
            case KeyCode::DOWN: if (_varyStep > 1e-6) _varyStep = tidy(_varyStep / 10); break;
            case KeyCode::ENTER: case KeyCode::EXE: stopVary(true); return;
            default: return;
        }
        refresh();
        return;
    }
    if (_typing) {
        int32_t value = 0;
        if (!typeNumber(ev, value, 0, sq::INDEX_MAX)) {
            if (!sui::isExe(ev)) return;
            if (!_typed.empty()) { _n = std::max(static_cast<int32_t>(std::atoll(_typed.c_str())), _engine->first(_seq)); _top = 0; }
            _typing = false;
        }
        refresh();
        return;
    }
    const bool empty = _series.empty();
    const int32_t stride = _set.plot == 0 ? std::max<int32_t>(1, (_g1 - _g0) / (PX1 - PX0) + 1) : 1;
    switch (ev.code) {
        case KeyCode::LEFT: if (empty) return; _n = std::max(_n - stride, _engine->first(_seq)); _top = 0; break;
        case KeyCode::RIGHT: if (empty || _n >= sq::INDEX_MAX - stride) return; _n += stride; _top = 0; break;
        case KeyCode::UP: case KeyCode::DOWN: {
            if (ev.action != KeyAction::PRESS) return;
            const bool up = ev.code == KeyCode::UP;
            if (_set.plot == 2) {
                if (shownCount() < 2) { if (up) _tabs = true; break; }
                const int pairs = shownCount() == 3 ? 6 : 2;
                if (up && _set.phase % pairs == 0) { _tabs = true; break; }
                _set.phase = static_cast<uint8_t>((_set.phase % pairs + (up ? -1 : 1)) % pairs);
                _windowReady = false;
                break;
            }
            // Up from the first one reaches the tabs, as in the other views.
            int to = _seq + (up ? -1 : 1);
            while (to >= 0 && to < SEQS && !shown(to)) to += up ? -1 : 1;
            if (to < 0) { _tabs = true; break; }
            if (to >= SEQS) return;
            _seq = to;
            if (_set.plot == 1 || _fitOne) _windowReady = false;
            break;
        }
        case KeyCode::ADD: zoom(0.5); break;
        case KeyCode::SUB: zoom(2); break;
        case KeyCode::AC:
            _fitOne = _set.plot == 0 && _autoY && !_fitOne && (shownCount() > 1 || _set.overlay);
            _windowReady = false;
            break;
        default:
            if (!digitKey(ev, digit) || empty) return;
            _typing = true;
            _typingStep = false;
            _typed = std::to_string(digit);
            break;
    }
    markChanged();
    refresh();
}

// ── The initial term with the arrows ────────────────────────────────────────

void SequencesApp::startVary(int which) {
    Value v;
    const int32_t n = _engine->first(_seq) + which;
    if (which >= sq::order(_engine->type(_seq)) || !_engine->term(_seq, n, v) || !v.defined() || std::fabs(v.number()) > 1e9) {
        _notice = format(tr(S_NO_START), letter(_seq).c_str());
        refresh();
        return;
    }
    _vary = static_cast<int8_t>(which);
    _varyValue = tidy(v.number());
    const double size = std::fabs(_varyValue);
    _varyStep = size == 0 ? 0.1 : std::max(1e-6, tidy(std::pow(10.0, std::floor(std::log10(size)) - 1)));
    if (_varyValue == std::floor(_varyValue) && size >= 2) _varyStep = std::max(1.0, _varyStep);
    _frozen = true;                                        // the window stays, so that the change is seen
    refresh();
}

void SequencesApp::nudge(int direction) {
    const double to = tidy(_varyValue + direction * _varyStep);
    if (std::fabs(to) > 1e9) return;
    _varyValue = to;
    sq::Rational r;
    if (sq::Rational::parse(plainDecimal(to), r)) _engine->setInitial(_seq, _vary, Value::exact(r));
}

void SequencesApp::stopVary(bool keep) {
    const int which = _vary;
    _vary = -1;
    _frozen = false;
    if (keep) {
        _w[_seq].initial[which] = numberRow(plainDecimal(_varyValue));
        _notice = format(tr(S_CHANGED), at(_seq, _engine->first(_seq) + which).c_str(), decimal(_varyValue, 10).c_str());
        markChanged();
    }
    define(_seq);
    refresh();
}
