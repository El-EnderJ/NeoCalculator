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

// ProbabilityApp.cpp — state, keys and storage. See ProbabilityApp.h.

#include "ProbabilityApp.h"
#include "ProbabilityUi.h"
#include "../Config.h"
#include "../fonts/StixMathFont.h"
#include "../input/generated/ProductionKeypadMap.generated.h"
#include "../math/CalculationEngine.h"
#include "../math/MathAST.h"
#include "../math/VariableManager.h"
#include "../math/stats/StatsPlots.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#if NUMOS_BOARD_PROD_WROOM1U_N16R8
#if NUMOS_PRODUCTION_DEMO_PROFILE
#include "../demo/DemoBootHealth.h"
#endif
#include <FS.h>
#include <LittleFS.h>
#define PROBABILITY_HAS_FS 1
#elif defined(NATIVE_SIM) || defined(__EMSCRIPTEN__)
#include "../hal/FileSystem.h"
#define PROBABILITY_HAS_FS 1
#else
#define PROBABILITY_HAS_FS 0
#endif

using namespace vpam;
using namespace numos::probui;
namespace st = numos::stats;
namespace prob = numos::prob;
namespace sui = numos::statsui;
using numos::input::SemanticId;

namespace {

constexpr uint32_t SAVE_IDLE_MS = 2000;   // write to flash once the keypad rests
constexpr uint32_t CURVE_DELAY_MS = 20;   // the answer is on screen before the graph is computed

using Q = st::ProbQuestion;
constexpr Q DISCRETE_QUESTIONS[] = {Q::LE, Q::LT, Q::EQUAL, Q::GT, Q::GE, Q::BETWEEN, Q::BETWEEN_OPEN};
constexpr Q CONTINUOUS_QUESTIONS[] = {Q::LE, Q::GE, Q::BETWEEN, Q::EQUAL};   // < and ≤ are the same here
constexpr int DISCRETE_COUNT = 7, CONTINUOUS_COUNT = 4;

const char* const DEFAULTS[15][3] = {{"10", "0.5", ""}, {"0.2", "", ""}, {"50", "5", "10"}, {"4", "", ""},
                                     {"3", "0.5", ""}, {"0", "1", ""}, {"1", "", ""}, {"0", "1", ""},
                                     {"10", "", ""}, {"4", "", ""}, {"5", "10", ""},
                                     {"2", "1", ""}, {"2", "3", ""}, {"2", "10", ""}, {"0", "1", ""}};

bool pressed(const KeyEvent& ev) { return ev.action == KeyAction::PRESS; }

// 1, 2 or 5 × 10ⁿ, the closest below or at v.
double niceStep(double v) {
    if (!(v > 0) || !std::isfinite(v)) return 1;
    const double unit = std::pow(10.0, std::floor(std::log10(v)));
    const double r = v / unit;
    return (r >= 5 ? 5 : r >= 2 ? 2 : 1) * unit;
}

// The 12-digit decimal nearest to v: 1.96 + 3 · 0.1 shows and computes as 2.26.
double tidy(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.12g", v);
    v = std::strtod(buf, nullptr);
    return v == 0 ? 0.0 : v;
}

NodeRow* rowOf(NodePtr& n) { return static_cast<NodeRow*>(n.get()); }

void createCanvas(MathCanvas& c, lv_obj_t* parent, int y, int h) {
    c.create(parent);
    lv_obj_set_pos(c.obj(), 0, y);
    lv_obj_set_size(c.obj(), sui::SCREEN_W, h);
    c.setAutoHeightEnabled(false);
    c.setMathStyle(MathStyle::TEXT);
    lv_obj_set_style_bg_opa(c.obj(), LV_OPA_TRANSP, 0);
    sui::setHidden(c.obj(), true);
}

// WHY: a canvas holds a borrowed pointer to its tree; detach it first.
void detach(MathCanvas& c) {
    c.clearHighlightNode();
    c.setExpression(nullptr, nullptr);
}

void panelCb(lv_event_t* e) { if (auto* a = static_cast<ProbabilityApp*>(lv_event_get_user_data(e))) a->drawPanel(e); }
void overlayCb(lv_event_t* e) { if (auto* a = static_cast<ProbabilityApp*>(lv_event_get_user_data(e))) a->drawOverlay(e); }

}  // namespace

// MathCanvas draws from its left padding: narrow it to the expression to centre
// it between x1 and x2 (or end at x2), with the largest faces that fit (18, 14
// or 12 px).
int numos::probui::fitCanvas(MathCanvas& c, MathNode* root, int x1, int x2, bool right) {
    if (!c.obj() || !root) return 0;
    const lv_font_t* const FACES[3][2] = {{&stix_math_18, &stix_math_12}, {formulaFace14(), &stix_math_12}, {&stix_math_12, &stix_math_8}};
    const int ROOM = x2 - x1 + 1;
    int needed = 0, used = 0;
    for (; used < 3; ++used) {
        const auto& f = FACES[used];
        c.setFontFaces(f[0], f[1], &stix_math_8);
        root->calculateLayout(c.normalMetrics());
        needed = root->layout().width + 2 * 8 + 4;
        if (needed <= ROOM && root->layout().height() <= lv_obj_get_height(c.obj()) - 4) break;
    }
    needed = std::min(needed, ROOM);
    lv_obj_set_width(c.obj(), needed);
    lv_obj_set_x(c.obj(), right ? x2 + 1 - needed : (x1 + x2 + 1 - needed) / 2);
    return used;
}

ProbabilityApp::ProbabilityApp() = default;
ProbabilityApp::~ProbabilityApp() { end(); }

// ════════════════════════════════════════════════════════════════════════════
// Lifecycle
// ════════════════════════════════════════════════════════════════════════════

void ProbabilityApp::begin() {
    if (_screen) return;
    loadState();
    _screen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(_screen, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(_screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(_screen, LV_OBJ_FLAG_SCROLLABLE);
    _statusBar.create(_screen);
    _statusBar.setBatteryLevel(100);

    _panel = sui::drawnObject(_screen, 0, PANEL_Y, sui::SCREEN_W, PANEL_H, panelCb, this);
    createCanvas(_ask, _screen, PANEL_Y + ASK_Y, ASK_H);
    for (int i = 0; i < 2; ++i) createCanvas(_formula[i], _screen, PANEL_Y + FORMULA_Y[i], FORMULA_H);

    _footer = lv_label_create(_screen);
    lv_obj_set_style_text_font(_footer, face(10), 0);
    lv_obj_set_style_text_color(_footer, lv_color_hex(sui::MUTED), 0);
    lv_obj_set_pos(_footer, 6, sui::FOOTER_Y);
    lv_obj_set_size(_footer, 308, lv_font_get_line_height(face(10)));
    lv_label_set_long_mode(_footer, LV_LABEL_LONG_MODE_DOTS);

    _overlay = sui::drawnObject(_screen, 0, PANEL_Y, sui::SCREEN_W, PANEL_H, overlayCb, this);
    sui::setHidden(_overlay, true);

    _curveTimer = lv_timer_create(curveTimerCb, CURVE_DELAY_MS, this);
    lv_timer_pause(_curveTimer);
    _saveTimer = lv_timer_create(saveTimerCb, SAVE_IDLE_MS, this);
    lv_timer_pause(_saveTimer);
}

void ProbabilityApp::end() {
    if (!_screen) return;
    if (_typing) stopTyping(false);
    if (_changed) saveState();
    if (_curveTimer) { lv_timer_delete(_curveTimer); _curveTimer = nullptr; }
    if (_saveTimer) { lv_timer_delete(_saveTimer); _saveTimer = nullptr; }
    for (MathCanvas* c : {&_ask, &_formula[0], &_formula[1]}) { detach(*c); c->destroy(); }
    _askNode.reset();
    _askNumber[0] = _askNumber[1] = nullptr;
    for (auto& n : _formulaNode) n.reset();
    _statusBar.destroy();
    lv_obj_delete(_screen);
    _screen = _panel = _overlay = _footer = nullptr;
    _menuOpen = _typing = _storing = false;
    _notice.clear();
    _curveReady = _baseReady = _tableReady = false;
    _view = View::LIST;
    _focus = Focus::ASK;
}

void ProbabilityApp::load() {
    if (!_screen) begin();
    _menuOpen = _typing = _storing = false;
    _focus = Focus::ASK;
    sui::setHidden(_overlay, true);
    _statusBar.setTitle(sui::spanish() ? "Probabilidad" : "Probability");
    show(View::LIST);
    _statusBar.update();
    lv_screen_load_anim(_screen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, false);
}

void ProbabilityApp::curveTimerCb(lv_timer_t* t) {
    auto* self = static_cast<ProbabilityApp*>(lv_timer_get_user_data(t));
    lv_timer_pause(t);
    if (!self->_screen || !self->_modelOk || (!self->asking() && self->_view != View::INVERSE && self->_view != View::DATA)) return;
    if (self->_view == View::DATA) self->computeHeights();
    else self->computeCurve();
    lv_obj_invalidate(self->_panel);
}

void ProbabilityApp::saveTimerCb(lv_timer_t* t) {
    lv_timer_pause(t);
    auto* self = static_cast<ProbabilityApp*>(lv_timer_get_user_data(t));
    if (self->_changed) self->saveState();
}

void ProbabilityApp::markChanged() {
    _changed = true;
    if (!_saveTimer) return;
    lv_timer_reset(_saveTimer);
    lv_timer_resume(_saveTimer);
}

// ════════════════════════════════════════════════════════════════════════════
// Storage: every distribution's fields and the last one used
// ════════════════════════════════════════════════════════════════════════════

struct ProbabilityApp::Saved {
    char magic[4];
    uint8_t version, kind, laws, lawSize;
    uint32_t sum;
};

namespace {
constexpr const char* STATE_PATH = "/probability.dat";
constexpr const char* STATE_TEMP = "/probability.tmp";
constexpr uint8_t STATE_VERSION = 6;   // 1 had no events after the distributions, 2 no `alpha` in each, 3 no counting in the events, 4 no multinomial, 5 no random samples
constexpr char STATE_MAGIC[4] = {'P', 'R', 'B', '1'};

uint32_t checksum(const void* data, size_t size) {   // FNV-1a
    uint32_t h = 2166136261u;
    for (const auto* p = static_cast<const uint8_t*>(data); size--; ++p) h = (h ^ *p) * 16777619u;
    return h;
}
}  // namespace

void ProbabilityApp::setDefaults() {
    _laws.assign(KINDS, Law{});
    for (int k = 0; k < KINDS; ++k) {
        for (int i = 0; i < 3; ++i) _laws[k].par[i].set(DEFAULTS[k][i]);
        _laws[k].p.set("0.95");
        _laws[k].alpha.set("0.05");
    }
    _events.assign(1, Events{});
    Events& e = _events[0];
    const char* const p[] = {"0.5", "0.4"}, *const known[] = {"0.3", "0.6", "0.75", "0.6"}, *const given[] = {"0.01", "0.02", "0.05"};
    for (int i = 0; i < 2; ++i) e.p[i].set(p[i]);
    for (int i = 0; i < 4; ++i) e.known[i].set(known[i]);
    e.prior[0].set("0.5");
    e.prior[1].set("0.3");
    for (int i = 0; i < 3; ++i) e.given[i].set(given[i]);
    e.n.set("10");
    e.k.set("3");
    const char* const share[] = {"0.5", "0.3"}, *const times[] = {"3", "2", "1"};
    for (int i = 0; i < 2; ++i) e.p_[i].set(share[i]);
    for (int i = 0; i < 3; ++i) e.x_[i].set(times[i]);
    e.size.set("100");
    e.seed.set("1");
}

void ProbabilityApp::loadState() {
    if (_loaded) return;
    _loaded = true;
    setDefaults();
#if PROBABILITY_HAS_FS
    if (!LittleFS.exists(STATE_PATH)) return;   // exists() first: opening a missing file logs an [E] line
    auto file = LittleFS.open(STATE_PATH, "r");
    if (!file) return;
    Saved head{};
    const size_t size = file.size();
    bool good = file.read(reinterpret_cast<uint8_t*>(&head), sizeof(head)) == sizeof(head);
    const size_t body = static_cast<size_t>(head.laws) * head.lawSize;
    std::vector<uint8_t, cas::PSRAMAllocator<uint8_t>> raw(good ? body : 0);
    const size_t eventsSize = head.version > 5 ? sizeof(Events) : head.version > 4 ? offsetof(Events, size) : head.version > 3 ? offsetof(Events, p_) : head.version > 1 ? offsetof(Events, n) : 0;
    good = good && size == sizeof(head) + body + (eventsSize ? eventsSize + sizeof(uint32_t) : 0) &&
                std::memcmp(head.magic, STATE_MAGIC, 4) == 0 && head.version >= 1 && head.version <= STATE_VERSION && head.laws <= KINDS &&
                head.lawSize == (head.version > 2 ? sizeof(Law) : offsetof(Law, alpha)) && head.kind < head.laws &&
                file.read(raw.data(), body) == body && checksum(raw.data(), body) == head.sum;
    // What an older file lacks keeps its default.
    for (int i = 0; good && i < head.laws; ++i) std::memcpy(static_cast<void*>(&_laws[i]), raw.data() + i * head.lawSize, head.lawSize);
    Events events = _events[0];
    uint32_t sum = 0;
    const bool hasEvents = good && eventsSize &&
                           file.read(reinterpret_cast<uint8_t*>(&events), eventsSize) == eventsSize &&
                           file.read(reinterpret_cast<uint8_t*>(&sum), sizeof(sum)) == sizeof(sum) &&
                           checksum(&events, eventsSize) == sum;
    file.close();
    for (const Law& l : _laws) {   // nothing read from flash may index out of bounds
        for (const Entry* e : {&l.par[0], &l.par[1], &l.par[2], &l.bound[0], &l.bound[1], &l.bound[2], &l.p, &l.alpha})
            good = good && e->len <= Entry::CAP && e->text[e->len] == '\0';
        good = good && l.question < DISCRETE_COUNT && l.tail < TAILS && l.method < 3;
    }
    bool goodEvents = hasEvents && events.fact < st::EVENT_FACTS && events.source < st::EVENT_NUMBERS && events.question < st::EVENT_QUESTIONS &&
                      events.branches >= 2 && events.branches <= st::MAX_BRANCHES && events.branch < 2 * events.branches && events.counted < st::COUNT_KINDS &&
                      events.selected <= 2 && events.outcomes >= st::MIN_CATEGORIES && events.outcomes <= st::MAX_CATEGORIES;
    auto fine = [&](const Entry& e) { goodEvents = goodEvents && e.len <= Entry::CAP && e.text[e.len] == '\0'; };
    for (const Entry& e : events.p) fine(e);
    for (const Entry& e : events.known) fine(e);
    for (const Entry& e : events.prior) fine(e);
    for (const Entry& e : events.given) fine(e);
    fine(events.n);
    fine(events.k);
    for (const Entry& e : events.p_) fine(e);
    for (const Entry& e : events.x_) fine(e);
    fine(events.size);
    fine(events.seed);
    if (good) {
        _kind = head.kind;
        if (goodEvents) _events[0] = events;
    } else setDefaults();
#endif
}

void ProbabilityApp::saveState() {
    _changed = false;
#if PROBABILITY_HAS_FS
#if NUMOS_BOARD_PROD_WROOM1U_N16R8 && NUMOS_PRODUCTION_DEMO_PROFILE
    if (numos::demo::safeModeActive()) return;
#endif
    const size_t body = KINDS * sizeof(Law);
    Saved head{};
    std::memcpy(head.magic, STATE_MAGIC, 4);
    head.version = STATE_VERSION;
    head.kind = static_cast<uint8_t>(_kind);
    head.laws = KINDS;
    head.lawSize = sizeof(Law);
    head.sum = checksum(_laws.data(), body);
    const uint32_t sum = checksum(_events.data(), sizeof(Events));
    if (LittleFS.exists(STATE_TEMP)) LittleFS.remove(STATE_TEMP);
    auto file = LittleFS.open(STATE_TEMP, "w");
    if (!file) return;
    const bool complete = file.write(reinterpret_cast<const uint8_t*>(&head), sizeof(head)) == sizeof(head) &&
                          file.write(reinterpret_cast<const uint8_t*>(_laws.data()), body) == body &&
                          file.write(reinterpret_cast<const uint8_t*>(_events.data()), sizeof(Events)) == sizeof(Events) &&
                          file.write(reinterpret_cast<const uint8_t*>(&sum), sizeof(sum)) == sizeof(sum);
    file.close();
    if (!complete) { LittleFS.remove(STATE_TEMP); return; }
    if (LittleFS.exists(STATE_PATH)) LittleFS.remove(STATE_PATH);
    LittleFS.rename(STATE_TEMP, STATE_PATH);
#endif
}

// ════════════════════════════════════════════════════════════════════════════
// Model
// ════════════════════════════════════════════════════════════════════════════

ProbabilityApp::Question ProbabilityApp::question() const {
    const int q = law().question;
    return discrete() ? DISCRETE_QUESTIONS[std::min(q, DISCRETE_COUNT - 1)]
                      : CONTINUOUS_QUESTIONS[std::min(q, CONTINUOUS_COUNT - 1)];
}

bool ProbabilityApp::interval() const { return question() == Q::BETWEEN || question() == Q::BETWEEN_OPEN; }

ProbabilityApp::Entry& ProbabilityApp::activeEntry() {
    Law& l = law();
    switch (_view) {
        case View::PARAMS: return l.par[_row];
        case View::INVERSE: return l.tail == static_cast<uint8_t>(Tail::OUTER) ? l.alpha : l.p;
        case View::TABLE: return _goto;
        case View::SUM: return _sum[_sumRow];
        case View::MULTI: if (Entry* e = multiEntry()) return *e; return _goto;   // typeKey() asks first
        case View::SAMPLE: if (Entry* e = sampleEntry()) return *e; return _goto;
        case View::EVENTS: case View::TREE: case View::COUNT: if (Entry* e = eventEntry()) return *e; return _goto;   // typeKey() asks first
        case View::FIND: return _find[finding().fields[_findRow]];
        default: return l.bound[activeBound()];
    }
}

// The fields of the current distribution as numbers, with the first problem.
void ProbabilityApp::readModel() {
    const Law& l = law();
    const int count = st::probParams(static_cast<Kind>(_kind));
    _model = st::ProbModel{static_cast<Kind>(_kind), {0, 0, 0}};
    bool typed = true;
    for (int i = 0; i < count; ++i) {
        _parError[i] = prob::evaluate(l.par[i], _model.par[i]);
        if (_parError[i] != EntryError::NONE) typed = false;
    }
    _check = typed ? st::checkModel(_model) : st::ProbCheck{};
    _modelOk = typed && _check.ok();
    _baseReady = _curveReady = _tableReady = false;
    if (!_modelOk) return;
    _boundStep = boundStep();
    if (!l.ownBounds) autoBounds();
}

// Bounds that say something about this distribution, until the user picks some:
// the mean (plus one deviation if continuous) and an interval around the mean.
void ProbabilityApp::autoBounds() {
    const st::ProbMoments m = st::probMoments(_model);
    double lo, hi;
    st::probSupport(_model, lo, hi);
    const double step = _boundStep;
    double c = m.mean, s = m.sd;
    if (_model.kind == Kind::STUDENT) { c = 0; s = 1; }
    if (_model.kind == Kind::FISHER) { c = 1; s = 5 * step; }
    auto snap = [&](double v) { return std::min(std::max(tidy(std::round(v / step) * step), lo), hi); };
    Law& l = law();
    if (skewed()) {   // the middle 80 %, and what is below its upper end
        l.bound[A].setNumber(snap(middle(0.1)));
        l.bound[B].setNumber(snap(middle(0.9)));
        l.bound[K] = l.bound[B];
        return;
    }
    l.bound[K].setNumber(snap(discrete() ? std::floor(c) : c + s));
    l.bound[A].setNumber(snap(c - s));
    l.bound[B].setNumber(snap(c + s));
}

// Everything the current view shows as numbers. The graph comes later.
void ProbabilityApp::recompute() {
    if (!_modelOk) return;
    const Law& l = law();
    if (asking() || _view == View::DETAILS) {
        for (int i = 0; i < 3; ++i) _boundError[i] = prob::evaluate(l.bound[i], _bound[i]);
        const int a = interval() ? A : K;
        if (_boundError[a] == EntryError::NONE && (!interval() || _boundError[B] == EntryError::NONE))
            _answer = st::probAsk(_model, question(), _bound[a], _bound[B]);
        if (_view == View::APPROX) _approx = st::approximate(_model, approxMethod(), question(), _bound[a], _bound[B]);
    } else if (_view == View::INVERSE) {
        _pError = prob::evaluate(inverseEntry(), _p);
        if (_pError == EntryError::NONE && _p >= 0 && _p <= 1) {
            switch (tail()) {
                case Tail::LEFT: _inverse = st::probInverseLeft(_model, _p); break;
                case Tail::RIGHT: _inverse = st::probInverseRight(_model, _p); break;
                case Tail::CENTRAL: _inverse = st::probInverseCentral(_model, _p); break;
                case Tail::OUTER: _inverse = st::probInverseOuter(_model, _p); break;
            }
        }
    }
    if (asking() || _view == View::INVERSE)
        if (extendRange() || !_curveReady || _curveMethod != (_view == View::APPROX ? static_cast<int>(approxMethod()) : -1)) scheduleCurve();
}

bool ProbabilityApp::symmetric() const {
    return _model.kind == Kind::STUDENT || (_model.kind == Kind::NORMAL && _model.par[0] == 0);
}

int ProbabilityApp::approxMethods(int kind) {
    return kind == static_cast<int>(Kind::BINOMIAL) ? 3 : kind == static_cast<int>(Kind::HYPERGEOMETRIC) ? 1 : 0;
}

st::ApproxMethod ProbabilityApp::approxMethod() const {
    return binomialLaw() ? static_cast<st::ApproxMethod>(law().method) : st::ApproxMethod::BINOMIAL;
}

double ProbabilityApp::boundStep() const {
    if (discrete()) return 1;
    if (_model.kind == Kind::UNIFORM) return niceStep((_model.par[1] - _model.par[0]) / 20);
    if (_model.kind == Kind::STUDENT) return 0.1;
    if (_model.kind == Kind::FISHER)   // the moments may not exist: from the middle 80 %
        return std::min(0.1, niceStep((st::probInverseRight(_model, 0.1).lo - st::probInverseLeft(_model, 0.1).hi) / 20));
    if (skewed()) return niceStep((middle(0.9) - middle(0.1)) / 20);
    return niceStep(st::probMoments(_model).sd / 10);
}

// The next multiple of the step in that direction, inside the support.
void ProbabilityApp::moveBound(int direction) {
    const int which = activeBound();
    if (_boundError[which] != EntryError::NONE) return;
    double lo, hi;
    st::probSupport(_model, lo, hi);
    const double step = _boundStep, r = _bound[which] / step;
    double v = (direction > 0 ? std::floor(r + 1e-9) + 1 : std::ceil(r - 1e-9) - 1) * step;
    if (v < lo) v = lo;   // the ends themselves are allowed: P(X ≤ 0) is a question
    if (v > hi) v = hi;
    if (std::fabs(v) > 1e100) return;
    law().bound[which].setNumber(tidy(v));
    law().ownBounds = 1;
    markChanged();
    recompute();
    refresh();
}

void ProbabilityApp::moveProbability(int direction) {
    if (_pError != EntryError::NONE) return;
    const double r = _p * 100;
    const double v = (direction > 0 ? std::floor(r + 1e-9) + 1 : std::ceil(r - 1e-9) - 1) / 100;
    if (v < 0 || v > 1) return;
    activeEntry().setNumber(tidy(v));
    markChanged();
    recompute();
    refresh();
}

// ── Graph ───────────────────────────────────────────────────────────────────

// The part of the axis that holds the distribution: all of a small discrete
// support, otherwise all but 0.05 % at each end; for the heavy tails of t and F
// a little less, or the curve would be a needle.
void ProbabilityApp::prepareRange() {
    double lo, hi;
    st::probSupport(_model, lo, hi);
    const double cut = _model.kind == Kind::FISHER || _model.kind == Kind::STUDENT ? 0.01 : 0.0005;
    if (_model.kind == Kind::UNIFORM) {
        const double margin = (hi - lo) * 0.15;
        _baseLo = lo - margin; _baseHi = hi + margin; _centre = (lo + hi) / 2;
    } else if (discrete()) {
        if (!(hi - lo <= 40)) {
            lo = st::probInverseLeft(_model, cut).hi;
            hi = std::max(lo + 1, st::probInverseLeft(_model, 1 - cut).hi);
        }
        _baseLo = lo; _baseHi = std::max(hi, lo + 1);
        _centre = std::min(std::max(st::probMoments(_model).mean, _baseLo), _baseHi);
    } else if (skewed()) {   // up to the last 0.05 %, or less when that tail is far longer than the rest
        const double half = middle(0.5);
        _baseHi = std::min(middle(1 - cut), half + 4.5 * (middle(0.9) - half));
        _baseLo = middle(cut);
        if (_model.kind == Kind::BETA ? _baseHi - _baseLo > 0.3 : _baseLo < _baseHi / 4) _baseLo = 0;
        if (_model.kind == Kind::BETA && _baseLo == 0) _baseHi = 1;
        _centre = (_baseLo + _baseHi) / 2;
    } else if (_model.kind == Kind::STUDENT) {
        _baseHi = std::min(st::probInverseRight(_model, cut).lo, 8.0) * 1.1;
        _baseLo = -_baseHi; _centre = 0;
    } else {
        _baseHi = _model.kind == Kind::NORMAL ? _model.par[0] + 3.8 * _model.par[1] : st::probInverseRight(_model, cut).lo;
        if (_model.kind == Kind::FISHER) _baseHi = std::min(_baseHi, 12.0);
        _baseLo = _model.kind == Kind::NORMAL ? _model.par[0] - 3.8 * _model.par[1] : 0;
        if (_model.kind == Kind::CHI2 || _model.kind == Kind::FISHER) {   // far from 0 when ν is large
            const double low = st::probInverseLeft(_model, cut).hi;
            if (low > _baseHi / 4) _baseLo = low;
        }
        _centre = _model.kind == Kind::NORMAL ? _model.par[0] : (_baseLo + _baseHi) / 2;
    }
    _baseReady = true;
}

// Widens the axis for a bound a little outside it (up to twice as far from the
// centre), in quarter steps so that moving a bound does not rescale every time.
// True when the range changed. Beyond that an arrow marks the bound.
bool ProbabilityApp::extendRange() {
    if (!_baseReady) return false;   // the timer prepares both
    double lo = _baseLo, hi = _baseHi, sLo, sHi;
    st::probSupport(_model, sLo, sHi);
    double marks[2];
    int n = 0;
    if (_view == View::INVERSE) { marks[n++] = _inverse.lo; marks[n++] = _inverse.hi; }
    else if (interval()) { marks[n++] = _bound[A]; marks[n++] = _bound[B]; }
    else marks[n++] = _bound[K];
    const double up = _baseHi - _centre, down = _centre - _baseLo;
    for (int i = 0; i < n; ++i) {
        const double v = marks[i];
        if (!std::isfinite(v)) continue;
        if (v > hi && v <= _centre + 2.2 * up && v <= sHi)
            hi = _centre + up * std::ceil((v - _centre) / up * 4 + 0.2) / 4;
        if (v < lo && v >= _centre - 2.2 * down && v >= sLo)
            lo = _centre - down * std::ceil((_centre - v) / down * 4 + 0.2) / 4;
    }
    if (discrete()) { lo = std::max(std::floor(lo), sLo); hi = std::min(std::ceil(hi), sHi); if (hi <= lo) hi = lo + 1; }
    else lo = std::max(lo, _model.kind == Kind::UNIFORM ? lo : sLo);
    const bool changed = lo != _lo || hi != _hi;
    _lo = lo;
    _hi = hi;
    if (changed) _curveReady = false;
    return changed;
}

void ProbabilityApp::scheduleCurve() {
    if (!_curveTimer) return;
    lv_timer_reset(_curveTimer);
    lv_timer_resume(_curveTimer);
}

// The heights, once per distribution and range: at most 300 evaluations.
void ProbabilityApp::computeCurve() {
    if (!_baseReady) prepareRange();
    extendRange();
    const int method = _view == View::APPROX ? static_cast<int>(approxMethod()) : -1;
    if (_curveReady && _curveMethod == method) return;
    _curveMethod = method;
    const bool second = method >= 0 && _approx.ok;
    const double span = _hi - _lo;
    _bars = discrete() && span < GRAPH_W / 3;
    _samples = _bars ? static_cast<int>(span) + 1 : GRAPH_W / 2;
    static float value[GRAPH_W];   // one app instance: not on the 8 KB LVGL stack
    double top = 0;
    for (int i = 0; i < _samples; ++i) {
        double x = _bars ? _lo + i : _lo + span * i / (_samples - 1);
        if (discrete()) x = std::round(x);
        double y = st::probMass(_model, x);
        if (std::isinf(y)) y = st::probMass(_model, i ? _hi - span * 0.25 / _samples : _lo + span * 0.25 / _samples);
        value[i] = static_cast<float>(std::min(discrete() ? y : y * span, 1e30));   // per axis width: a density alone may not fit a float
    }
    // A density without a finite top (χ² with ν = 1) is cut at its value 2 % in.
    const auto unbounded = [&](double x) { return !discrete() && std::isinf(st::probMass(_model, x)); };
    const int first = unbounded(_lo) ? 3 : 0, last = _samples - (unbounded(_hi) ? 3 : 0);
    for (int i = first; i < last; ++i) top = std::max(top, static_cast<double>(value[i]));
    if (!(top > 0)) top = 1;
    if (second) {   // the simpler law in the same units: a curve, or one height per bar
        const st::ProbModel& simple = _approx.model;
        const bool curve = !st::probDiscrete(simple.kind);
        const int count = _bars && !curve ? _samples : GRAPH_W / 2;
        const int pitch = _bars ? std::min(GRAPH_W / _samples, 26) : 0;
        const int offset = _bars ? (GRAPH_W - pitch * _samples) / 2 + (pitch - 1) / 2 : 0;
        auto height = [&](int i) {
            const double x = !_bars ? _lo + span * i / (count - 1) : curve ? _lo + static_cast<double>(2 * i - offset) / pitch : _lo + i;
            return st::probMass(simple, curve ? x : std::round(x));
        };
        const double middle = st::probMoments(simple).mean;
        top = std::max(top, st::probMass(simple, curve ? middle : std::floor(middle)));
        for (int i = 0; i < count; ++i)
            _second[i] = static_cast<uint8_t>(std::lround(std::min(1.0, height(i) / top) * (GRAPH_AXIS - GRAPH_TOP)));
    }
    const int H = GRAPH_AXIS - GRAPH_TOP;
    for (int i = 0; i < _samples; ++i)
        _height[i] = static_cast<uint8_t>(std::lround(std::min(1.0, value[i] / top) * H));
    _curveReady = true;
}

// ── Table ───────────────────────────────────────────────────────────────────

void ProbabilityApp::prepareTable() {
    if (_tableReady) return;
    double lo, hi;
    st::probSupport(_model, lo, hi);
    st::ProbMoments m = st::probMoments(_model);
    double c = m.mean;
    if (_model.kind == Kind::STUDENT) c = 0;
    if (_model.kind == Kind::FISHER) c = 1;
    if (skewed()) c = middle(0.5);
    _origin = 0;
    _step = discrete() ? 1 : _model.kind == Kind::STUDENT || (_model.kind == Kind::FISHER && _boundStep == 0.1) ? 0.25
            : _model.kind == Kind::FISHER ? 2 * _boundStep
            : _model.kind == Kind::UNIFORM ? niceStep((hi - lo) / 10) : skewed() ? niceStep((middle(0.9) - middle(0.1)) / 8) : niceStep(m.sd / 3);
    if (_model.kind == Kind::NORMAL || _model.kind == Kind::UNIFORM) _origin = _model.kind == Kind::NORMAL ? _model.par[0] : lo;
    auto index = [&](double v) { return static_cast<int32_t>(std::min(std::max(v, -1e9), 1e9)); };
    _first = index(std::ceil((lo - _origin) / _step - 1e-9));
    _last = index(std::floor((hi - _origin) / _step + 1e-9));
    _sel = std::min(std::max(index(std::floor((c - _origin) / _step)), _first), _last);
    _top = _sel;
    _tableReady = true;
    for (TableRow& r : _rows) r.valid = false;
    moveTable(0);
}

// Keeps the selection three rows from the edges where it can.
void ProbabilityApp::moveTable(int32_t rows) {
    const int64_t want = static_cast<int64_t>(_sel) + rows;
    _sel = static_cast<int32_t>(std::min<int64_t>(std::max<int64_t>(want, _first), _last));
    if (_sel - 2 < _top) _top = _sel - 2;
    if (_sel + 2 > _top + TABLE_ROWS - 1) _top = _sel + 2 - (TABLE_ROWS - 1);
    if (_top + TABLE_ROWS - 1 > _last) _top = _last - (TABLE_ROWS - 1);
    if (_top < _first) _top = _first;
    fillRows();
}

// Computes only the rows that were not on screen already.
void ProbabilityApp::fillRows() {
    TableRow next[TABLE_ROWS];
    for (int i = 0; i < TABLE_ROWS; ++i) {
        next[i] = {0, 0, 0, false};
        const int64_t at = static_cast<int64_t>(_top) + i;
        if (at > _last) continue;
        const double x = tidy(_origin + at * _step);
        for (const TableRow& r : _rows) if (r.valid && r.x == x) next[i] = r;
        if (!next[i].valid) next[i] = {x, st::probMass(_model, x), st::probLower(_model, x), true};
    }
    std::copy(next, next + TABLE_ROWS, _rows);
}

// ════════════════════════════════════════════════════════════════════════════
// Views
// ════════════════════════════════════════════════════════════════════════════

void ProbabilityApp::show(View v) {
    _view = v;
    const bool typeset = v == View::CALC || v == View::INVERSE || v == View::FIND || v == View::APPROX;
    sui::setHidden(_ask.obj(), !typeset);
    lv_obj_set_y(_ask.obj(), PANEL_Y + (v == View::FIND ? FIND_ASK_Y : ASK_Y));
    if (eventsView()) recomputeEvents();
    else if (v == View::DETAILS) recompute();
    else if (v == View::TABLE) prepareTable();
    else if (v == View::FIND) { buildQuestion(); solveMissing(); }
    else if (v == View::SUM) recomputeSum();
    else if (v == View::DATA) prepareData();
    else if (v == View::SAMPLE) recomputeSample();
    else if (v == View::MULTI) recomputeMulti();
    else if (typeset) { buildQuestion(); recompute(); }
    if (v == View::DETAILS && _page == 1) buildFormula();
    for (auto& c : _formula) sui::setHidden(c.obj(), v != View::DETAILS || _page != 1);
    refresh();
}

void ProbabilityApp::refresh() {
    if (!_screen) return;
    if (asking() || _view == View::INVERSE || _view == View::FIND) refreshQuestion();
    lv_label_set_text(_footer, _notice.empty() ? hint() : _notice.c_str());
    lv_obj_invalidate(_panel);
    if (_menuOpen) lv_obj_invalidate(_overlay);
}

const char* ProbabilityApp::hint() const {
    double a;
    if (_storing) return tr(_view == View::INVERSE && twoValues() && storable(a) ? S_F_STORE_TWO : S_F_STORE);
    if (_menuOpen) return tr(S_F_MENU);
    if (_typing) return tr(S_F_TYPING);
    if (_focus == Focus::TABS && tab() == _view) return tr(eventsView() ? S_F_EV_TABS : S_F_TABS);
    if (eventsView()) return eventsHint();
    const bool bound = _focus == Focus::BOUND;
    switch (_view) {
        case View::LIST: return tr(S_F_LIST);
        case View::PARAMS: return tr(_row + 1 == st::probParams(static_cast<Kind>(_kind)) ? S_F_PARAMS_LAST : S_F_PARAMS);
        case View::CALC: return tr(!bound ? S_F_CALC : interval() ? S_F_BOUND_TWO : S_F_BOUND);
        case View::INVERSE: return tr(bound ? S_F_INVERSE_P : S_F_INVERSE);
        case View::TABLE: return tr(S_F_TABLE);
        case View::DETAILS: return tr(S_F_DETAILS);
        case View::FIND: return tr(S_F_FIND);
        case View::SUM: return tr(S_F_SUM);
        case View::DATA: return tr(_list < 0 ? S_F_DATA_NONE : S_F_DATA);
        case View::SAMPLE: return tr(_sampleRow == 1 ? S_F_SAMPLE_LIST : _sampleRow == 3 ? S_F_SAMPLE_GO : S_F_SAMPLE);
        case View::MULTI: return tr(S_F_MULTI);
        case View::APPROX: return tr(_focus == Focus::TABS ? S_F_METHOD : !bound ? approxMethods(_kind) > 1 ? S_F_APPROX_MORE : S_F_APPROX : interval() ? S_F_APPROX_TWO : S_F_APPROX_BOUND);
        default: break;
    }
    return "";
}

// The question as in a textbook. Only its shape is built here; the numbers are
// written into the existing nodes by refreshQuestion().
void ProbabilityApp::buildQuestion() {
    detach(_ask);
    _askNumber[0] = _askNumber[1] = nullptr;
    auto number = [&](int slot) {
        auto n = makeNumber("0");
        _askNumber[slot] = static_cast<NodeNumber*>(n.get());
        return n;
    };
    auto inside = makeRow();
    auto add = [&](NodePtr n) { rowOf(inside)->appendChild(std::move(n)); };
    _askNode = makeRow();
    rowOf(_askNode)->appendChild(makeVariable('P'));
    const bool inverse = _view == View::INVERSE;
    const Tail tail = this->tail();
    const char unknown = discrete() ? 'k' : 'x';
    if (_view == View::FIND) {   // P(X ≤ 120) = 0.9, or P(X ≥ 1) ≥ 0.95 for the trials
        const FindShape shape = finding();
        add(makeVariable('X'));
        add(makeRelation(shape.right ? OpKind::Ge : OpKind::Le));
        add(number(0));
        rowOf(_askNode)->appendChild(makeParen(std::move(inside)));
        rowOf(_askNode)->appendChild(makeRelation(shape.trials ? OpKind::Ge : OpKind::Eq));
        rowOf(_askNode)->appendChild(number(1));
        _ask.setExpression(rowOf(_askNode), nullptr);
        return;
    }
    if (inverse && tail == Tail::CENTRAL) {
        add(makeVariable('a')); add(makeRelation(OpKind::Le)); add(makeVariable('X')); add(makeRelation(OpKind::Le)); add(makeVariable('b'));
    } else if (inverse && tail == Tail::OUTER && symmetric()) {   // P(|X| ≥ x) = 0.05
        auto x = makeRow();
        rowOf(x)->appendChild(makeVariable('X'));
        add(makeBar(std::move(x))); add(makeRelation(OpKind::Ge)); add(makeVariable('x'));
    } else if (inverse && tail == Tail::OUTER) {   // P(X ≤ a) + P(X ≥ b) = 0.05
        add(makeVariable('X')); add(makeRelation(OpKind::Le)); add(makeVariable('a'));
        rowOf(_askNode)->appendChild(makeParen(std::move(inside)));
        rowOf(_askNode)->appendChild(makeOperator(OpKind::Add));
        rowOf(_askNode)->appendChild(makeVariable('P'));
        inside = makeRow();
        add(makeVariable('X')); add(makeRelation(OpKind::Ge)); add(makeVariable('b'));
    } else if (inverse) {
        add(makeVariable('X')); add(makeRelation(tail == Tail::LEFT ? OpKind::Le : OpKind::Ge)); add(makeVariable(unknown));
    } else if (interval()) {
        const OpKind op = question() == Q::BETWEEN ? OpKind::Le : OpKind::Lt;
        add(number(0)); add(makeRelation(op)); add(makeVariable('X')); add(makeRelation(op)); add(number(1));
    } else {
        const Q q = question();
        add(makeVariable('X'));
        add(makeRelation(q == Q::LE ? OpKind::Le : q == Q::LT ? OpKind::Lt : q == Q::GE ? OpKind::Ge : q == Q::GT ? OpKind::Gt : OpKind::Eq));
        add(number(0));
    }
    rowOf(_askNode)->appendChild(makeParen(std::move(inside)));
    if (inverse) {
        rowOf(_askNode)->appendChild(makeRelation(OpKind::Eq));
        rowOf(_askNode)->appendChild(number(0));
    }
    _ask.setExpression(rowOf(_askNode), nullptr);
}

void ProbabilityApp::refreshQuestion() {
    if (!_askNode) return;
    const Law& l = law();
    const bool finding = _view == View::FIND, inverse = _view == View::INVERSE, two = finding || (!inverse && interval());
    const FindShape shape = this->finding();
    const int field = finding ? shape.fields[_findRow] : 0;
    // The field being edited, when it is part of the question.
    const int active = finding ? (field == F_X ? 0 : field == F_P ? 1 : -1) : _focus != Focus::BOUND && !_typing ? -1 : two ? _end : 0;
    for (int i = 0; i < (two ? 2 : 1); ++i) {
        const Entry& e = finding ? _find[i ? F_P : F_X] : inverse ? inverseEntry() : l.bound[two ? (i ? B : A) : K];
        char text[prob::DISPLAY_CAP];
        prob::display(e, text);
        if (!_askNumber[i]) continue;
        // Long numbers are shortened once typed; while typing every key shows.
        double v;
        if (!(_typing && i == active) && e.len > 12 && prob::evaluate(e, v) == EntryError::NONE)
            _askNumber[i]->setValue(plain(v, 8));
        else _askNumber[i]->setValue(e.len ? text : " ");
    }
    if (active < 0) _ask.clearHighlightNode();
    else _ask.setHighlightNode(_askNumber[active], lv_color_hex(_typing ? 0x000000 : ACCENT_DARK));
    MathCanvas::HighlightBox box;
    box.enabled = active >= 0;
    box.fill = lv_color_hex(_typing ? TYPING_FILL : FOCUS_FILL);
    box.border = lv_color_hex(ACCENT);
    box.borderWidth = _typing ? 2 : finding ? 0 : 1;
    box.minWidth = 14;
    box.caret = _typing;
    _ask.setHighlightBox(box);
    if (_view == View::FIND) fitCanvas(_ask, _askNode.get(), FIND_ASK_X1, FIND_ASK_X2);
    else {
        _tight = false;
        _tight = fitCanvas(_ask, _askNode.get(), askLeft(), ASK_X2, true) > 2 && _view != View::APPROX;
        if (_tight) fitCanvas(_ask, _askNode.get(), askLeft(), ASK_X2, true);
    }
    _ask.invalidate();
}

void ProbabilityApp::openLaw(int kind) {
    if (kind != _kind) { _row = 0; _end = 0; _page = 0; markChanged(); }
    _kind = kind;
    _focus = Focus::ASK;
    readModel();
    show(View::PARAMS);
}

// Calculate, Inverse, Table and Details need valid parameters; otherwise the
// field with the problem is shown instead.
bool ProbabilityApp::openTab(View v, Focus focus) {
    if (_typing && !stopTyping(true)) return false;
    _focus = focus;
    _end = 0;
    if (!_modelOk) {
        for (int i = st::probParams(static_cast<Kind>(_kind)) - 1; i >= 0; --i)
            if (_parError[i] != EntryError::NONE || _check.param == i) _row = i;
        show(View::PARAMS);
        return false;
    }
    if (v == View::DETAILS && _view != v) _page = 0;
    show(v);
    return true;
}

ProbabilityApp::View ProbabilityApp::tab() const {
    if (eventsView()) return _view == View::ALL ? View::EVENTS : _view;
    auto isTab = [](View v) { return v >= View::CALC && v <= View::DETAILS; };
    return isTab(_view) ? _view : detour(_view) ? (isTab(_from) ? _from : View::CALC) : View::CALC;
}

void ProbabilityApp::setFocus(Focus f, int end) {
    _focus = f;
    _end = end;
    refresh();
}

bool ProbabilityApp::navigateBack() {
    if (!_screen) return false;
    _notice.clear();
    if (_menuOpen) { _menuOpen = _storing = false; sui::setHidden(_overlay, true); show(_view); return true; }
    if (_typing) { stopTyping(false); return true; }
    if ((_view == View::CALC || _view == View::EVENTS) && _focus == Focus::TABS) { setFocus(Focus::ASK); return true; }
    _focus = Focus::ASK;
    _end = 0;
    switch (_view) {
        case View::LIST: return false;
        case View::PARAMS: case View::MULTI: show(View::LIST); return true;
        case View::CALC: show(View::PARAMS); return true;
        case View::INVERSE: case View::TABLE: case View::DETAILS: show(View::CALC); return true;
        case View::EVENTS: show(View::LIST); return true;
        case View::TREE: case View::BAYES: case View::COUNT: case View::ALL: openEvents(View::EVENTS); return true;
        case View::SAMPLE: show(View::DATA); return true;
        case View::FIND: case View::APPROX: case View::SUM: case View::DATA: if (_from == View::PARAMS || !_modelOk) show(View::PARAMS); else show(_from); return true;
    }
    return false;
}

// ════════════════════════════════════════════════════════════════════════════
// Typing
// ════════════════════════════════════════════════════════════════════════════

void ProbabilityApp::startTyping(bool keep) {
    Entry& e = activeEntry();
    _backup = e;
    if (!keep) e.clear();
    _typing = true;
    if (asking() || _view == View::INVERSE || _view == View::EVENTS) _focus = Focus::BOUND;
}

// Every key is live: the field already holds what is on screen, so nothing is
// lost by leaving it. An unfinished text only stops EXE; BACK puts the previous
// value back in its place.
bool ProbabilityApp::stopTyping(bool accept) {
    if (!_typing) return true;
    Entry& e = activeEntry();
    double v = 0;
    const bool good = prob::evaluate(e, v) == EntryError::NONE;
    if (_view == View::TABLE) {
        _typing = false;
        if (good) {
            double lo, hi;
            st::probSupport(_model, lo, hi);
            if (discrete()) v = std::round(v);
            v = std::min(std::max(v, lo), hi);
            if (!discrete()) {   // the grid now passes through the typed value
                _origin = v;
                auto index = [&](double x) { return static_cast<int32_t>(std::min(std::max(x, -1e9), 1e9)); };
                _first = index(std::ceil((lo - _origin) / _step - 1e-9));
                _last = index(std::floor((hi - _origin) / _step + 1e-9));
                _sel = 0;
            } else _sel = static_cast<int32_t>(std::min(v, 2e9));
            _top = _sel - 2;
            moveTable(0);
        }
        _goto.clear();
        refresh();
        return true;
    }
    if (!good && accept && !formView()) return false;   // finish it first
    // A wrong parameter stays, with its error beside it; an emptied one comes back.
    if (!good && (!formView() || (!accept && e.len == 0))) e = _backup;
    _typing = false;
    entryChanged();
    return true;
}

// After any change to the active field: numbers first, then the screen.
void ProbabilityApp::entryChanged() {
    if (_view == View::PARAMS) readModel();
    else if (_view == View::FIND) solveMissing();
    else if (_view == View::SUM) recomputeSum();
    else if (_view == View::MULTI) recomputeMulti();
    else if (_view == View::SAMPLE) recomputeSample();
    else if (eventsView()) eventEntryChanged();
    else if (asking()) { if (!(activeEntry() == _backup)) law().ownBounds = 1; recompute(); }
    else if (_view == View::INVERSE) recompute();
    if (_view != View::TABLE && _view != View::FIND && _view != View::SUM) markChanged();
    refresh();
}

// Digits, operators, DEL and AC go to the active field.
bool ProbabilityApp::typeKey(const KeyEvent& ev) {
    char c = 0;
    const int digit = keyCodeDigitValue(ev.code);
    if (digit >= 0) c = static_cast<char>('0' + digit);
    else if (static_cast<SemanticId>(ev.semanticId) == SemanticId::percent) c = '%';
    else if (static_cast<SemanticId>(ev.semanticId) == SemanticId::combination) c = 'C';
    else if (static_cast<SemanticId>(ev.semanticId) == SemanticId::permutation) c = 'P';
    else switch (ev.code) {
        case KeyCode::DOT: c = '.'; break;
        case KeyCode::EXP: c = 'E'; break;
        case KeyCode::ADD: c = '+'; break;
        case KeyCode::SUB: case KeyCode::NEG: case KeyCode::NEGATE: c = '-'; break;
        case KeyCode::MUL: c = '*'; break;
        case KeyCode::DIV: case KeyCode::DIVIDE: case KeyCode::FRAC: c = '/'; break;
        case KeyCode::POW: c = '^'; break;
        case KeyCode::SQUARE: c = 's'; break;
        case KeyCode::FACT: c = '!'; break;
        case KeyCode::LPAREN: c = '('; break;
        case KeyCode::RPAREN: c = ')'; break;
        case KeyCode::SQRT: c = 'q'; break;
        case KeyCode::LN: c = 'n'; break;
        case KeyCode::LOG: c = 'g'; break;
        case KeyCode::CONST_PI: c = 'p'; break;
        case KeyCode::CONST_E: c = 'e'; break;
        case KeyCode::DEL: case KeyCode::AC: break;
        default: return false;
    }
    if (c && !pressed(ev)) return true;
    if ((eventsView() && !eventEntry()) || (_view == View::MULTI && !multiEntry()) || (_view == View::SAMPLE && !sampleEntry())) return true;   // nothing to type here
    if (!c && _view == View::TABLE && !_typing) return true;   // nothing to erase
    if (!_typing) startTyping(!c && ev.code == KeyCode::DEL);
    Entry& e = activeEntry();
    if (c) e.add(c);
    else if (ev.code == KeyCode::DEL) e.erase();
    else e.clear();
    entryChanged();
    return true;
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

void ProbabilityApp::handleKey(const KeyEvent& ev) {
    if (!_screen || (ev.action != KeyAction::PRESS && ev.action != KeyAction::REPEAT)) return;
    if (!_notice.empty()) { _notice.clear(); refresh(); }
    if (_storing) { keyStore(ev); return; }
    if (_menuOpen) { keyMenu(ev); return; }
    if (_view != View::LIST && pressed(ev)) {
        if (eventsView() && ev.code >= KeyCode::F1 && ev.code <= KeyCode::F4) {
            openEvents(static_cast<View>(static_cast<int>(View::EVENTS) + static_cast<int>(ev.code) - static_cast<int>(KeyCode::F1)));
            return;
        }
        if (_view == View::MULTI && ev.code >= KeyCode::F1 && ev.code <= KeyCode::F4) return;   // it has no tabs
        switch (ev.code) {
            case KeyCode::F1: openTab(View::CALC); return;
            case KeyCode::F2: openTab(View::INVERSE); return;
            case KeyCode::F3: openTab(View::TABLE); return;
            case KeyCode::F4: openTab(View::DETAILS); return;
            case KeyCode::TOOLBOX:
                if (_typing && !stopTyping(true)) return;
                _menuOpen = true;
                _menuRow = 0;
                sui::setHidden(_overlay, false);
                sui::setHidden(_ask.obj(), true);
                for (auto& c : _formula) sui::setHidden(c.obj(), true);
                refresh();
                return;
            case KeyCode::STO: openStore(); return;
            default: break;
        }
    }
    if (_focus == Focus::TABS && tab() == _view) { keyTabs(ev); return; }
    switch (_view) {
        case View::LIST: keyList(ev); break;
        case View::PARAMS: keyParams(ev); break;
        case View::CALC: case View::APPROX: keyCalc(ev); break;
        case View::FIND: keyFind(ev); break;
        case View::SUM: keySum(ev); break;
        case View::DATA: keyData(ev); break;
        case View::SAMPLE: keySample(ev); break;
        case View::MULTI: keyMulti(ev); break;
        case View::INVERSE: keyInverse(ev); break;
        case View::TABLE: keyTable(ev); break;
        case View::EVENTS: keyEvents(ev); break;
        case View::TREE: keyTree(ev); break;
        case View::BAYES: keyBayes(ev); break;
        case View::COUNT: keyCount(ev); break;
        case View::ALL: break;
        case View::DETAILS:
            if (ev.code == KeyCode::UP && _page == 0) { if (pressed(ev)) setFocus(Focus::TABS); }
            else if ((ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) && _page != (ev.code == KeyCode::DOWN)) {
                _page = ev.code == KeyCode::DOWN;
                show(View::DETAILS);
            }
            break;
    }
}

void ProbabilityApp::keyTabs(const KeyEvent& ev) {
    const int t = static_cast<int>(_view);
    auto open = [&](int to) { if (eventsView()) openEvents(static_cast<View>(to), Focus::TABS); else openTab(static_cast<View>(to), Focus::TABS); };
    switch (ev.code) {
        case KeyCode::LEFT: if (_view != View::CALC && _view != View::EVENTS) open(t - 1); return;
        case KeyCode::RIGHT: if (_view != View::DETAILS && _view != View::COUNT) open(t + 1); return;
        case KeyCode::DOWN: setFocus(Focus::ASK); return;
        case KeyCode::ENTER: case KeyCode::EXE: if (pressed(ev)) setFocus(Focus::ASK); return;
        default: return;
    }
}

// Page 1: five discrete distributions and Events on the left, six continuous
// ones on the right. Page 2, below it: the multinomial and four more.
void ProbabilityApp::keyList(const KeyEvent& ev) {
    static_assert(SECOND_PAGE - FIRST_CONTINUOUS == LIST_ROWS && FIRST_CONTINUOUS == LIST_ROWS - 1, "both columns of page 1 have six rows");
    bool right = onLaw() && _kind >= FIRST_CONTINUOUS;
    int row = onEvents() ? LIST_ROWS - 1 : onMulti() ? LIST_ROWS : right ? _kind - FIRST_CONTINUOUS : _kind;   // counted along both pages
    switch (ev.code) {
        case KeyCode::UP: if (row == 0) return; --row; break;
        case KeyCode::DOWN: if (row == (right ? KINDS - FIRST_CONTINUOUS - 1 : LIST_ROWS)) return; ++row; break;
        case KeyCode::LEFT: if (!right) return; right = false; row = std::min(row, LIST_ROWS); break;
        case KeyCode::RIGHT: if (right) return; right = true; break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (!pressed(ev)) return;
            if (onEvents()) openEvents(View::EVENTS);
            else if (onMulti()) { _cell = 0; show(View::MULTI); }
            else openLaw(_kind);
            return;
        default: return;
    }
    _events[0].selected = right || row < LIST_ROWS - 1 ? 0 : row == LIST_ROWS ? 2 : 1;
    if (onLaw()) _kind = right ? FIRST_CONTINUOUS + row : row;
    _row = _end = _page = 0;
    markChanged();
    refresh();
}

void ProbabilityApp::keyParams(const KeyEvent& ev) {
    const int count = st::probParams(static_cast<Kind>(_kind));
    if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
        const int next = _row + (ev.code == KeyCode::DOWN ? 1 : -1);
        if (_typing) stopTyping(true);
        if (next < 0 || next >= count) return;
        _row = next;
        refresh();
        return;
    }
    if (sui::isExe(ev)) {
        if (!pressed(ev)) return;
        if (_typing) stopTyping(true);
        if (_parError[_row] != EntryError::NONE || (!_modelOk && _check.param == _row)) return;   // the error is beside it
        if (_row + 1 < count) { ++_row; refresh(); }
        else openTab(View::CALC);
        return;
    }
    typeKey(ev);
}

// < ≤ = ≥ > pick the question directly.
bool ProbabilityApp::chooseQuestion(const KeyEvent& ev) {
    Q q;
    const auto id = static_cast<SemanticId>(ev.semanticId);
    if (id == SemanticId::less_equal) q = Q::LE;
    else if (id == SemanticId::greater_equal) q = Q::GE;
    else if (ev.code == KeyCode::LESS) q = discrete() ? Q::LT : Q::LE;
    else if (ev.code == KeyCode::GREATER) q = discrete() ? Q::GT : Q::GE;
    else if (ev.code == KeyCode::EQUAL) q = Q::EQUAL;
    else return false;
    if (_typing && !stopTyping(true)) return true;
    const Q* list = discrete() ? DISCRETE_QUESTIONS : CONTINUOUS_QUESTIONS;
    for (int i = 0; i < (discrete() ? DISCRETE_COUNT : CONTINUOUS_COUNT); ++i) if (list[i] == q) law().question = i;
    _end = 0;
    markChanged();
    show(_view);
    return true;
}

void ProbabilityApp::keyCalc(const KeyEvent& ev) {
    if (chooseQuestion(ev)) return;
    switch (ev.code) {
        case KeyCode::LEFT: case KeyCode::RIGHT: {
            if (_typing) { stopTyping(true); return; }   // take the number first
            if (_focus == Focus::TABS) {   // APPROX: another method
                const int count = approxMethods(_kind);
                law().method = static_cast<uint8_t>((law().method + (ev.code == KeyCode::RIGHT ? 1 : count - 1)) % count);
                markChanged();
                show(_view);
                return;
            }
            if (_focus == Focus::BOUND) { moveBound(ev.code == KeyCode::RIGHT ? 1 : -1); return; }
            const int n = discrete() ? DISCRETE_COUNT : CONTINUOUS_COUNT;
            law().question = static_cast<uint8_t>((law().question + (ev.code == KeyCode::RIGHT ? 1 : n - 1)) % n);
            _end = 0;
            markChanged();
            show(_view);
            return;
        }
        // Tabs, question, first bound, second bound.
        case KeyCode::UP:
            if (!pressed(ev) || (_typing && !stopTyping(true))) return;
            if (_focus == Focus::BOUND) setFocus(_end ? Focus::BOUND : Focus::ASK);
            else if (_view == View::CALC || approxMethods(_kind) > 1) setFocus(Focus::TABS);   // the tabs, or the method of APPROX
            return;
        case KeyCode::DOWN:
            if (!pressed(ev) || (_typing && !stopTyping(true))) return;
            if (_focus == Focus::TABS) setFocus(Focus::ASK);
            else if (_focus == Focus::ASK) setFocus(Focus::BOUND);
            else if (interval()) setFocus(Focus::BOUND, 1);
            return;
        case KeyCode::ENTER: case KeyCode::EXE:   // the next one, and after the last back to the question
            if (!pressed(ev) || (_typing && !stopTyping(true))) return;
            if (_focus == Focus::TABS) setFocus(Focus::ASK);
            else if (_focus == Focus::ASK) setFocus(Focus::BOUND);
            else if (interval() && !_end) setFocus(Focus::BOUND, 1);
            else setFocus(Focus::ASK);
            return;
        default: typeKey(ev);
    }
}

void ProbabilityApp::keyInverse(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::LEFT: case KeyCode::RIGHT:
            if (_typing) { stopTyping(true); return; }
            if (_focus == Focus::BOUND) { moveProbability(ev.code == KeyCode::RIGHT ? 1 : -1); return; }
            law().tail = static_cast<uint8_t>((law().tail + (ev.code == KeyCode::RIGHT ? 1 : TAILS - 1)) % TAILS);
            markChanged();
            show(View::INVERSE);
            return;
        case KeyCode::UP: case KeyCode::DOWN:
            if (!pressed(ev) || (_typing && !stopTyping(true))) return;
            setFocus(ev.code == KeyCode::DOWN ? Focus::BOUND : _focus == Focus::BOUND ? Focus::ASK : Focus::TABS);
            return;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (pressed(ev) && (!_typing || stopTyping(true))) setFocus(_focus == Focus::BOUND ? Focus::ASK : Focus::BOUND);
            return;
        default: typeKey(ev);
    }
}

void ProbabilityApp::keyTable(const KeyEvent& ev) {
    int32_t by = 0;
    switch (ev.code) {
        case KeyCode::UP:
            if (!_typing && _sel == _first) { if (pressed(ev)) setFocus(Focus::TABS); return; }
            by = -1;
            break;
        case KeyCode::DOWN: by = 1; break;
        case KeyCode::LEFT: by = -(TABLE_ROWS - 1); break;
        case KeyCode::RIGHT: by = TABLE_ROWS - 1; break;
        case KeyCode::ENTER: case KeyCode::EXE: if (pressed(ev)) stopTyping(true); return;
        default: typeKey(ev); return;
    }
    if (_typing) stopTyping(true);
    moveTable(by);
    refresh();
}

// ── Tools menu ──────────────────────────────────────────────────────────────

int ProbabilityApp::menuItems(MenuItem* out) const {
    int n = 0;
    double v;
    if (eventsView()) {
        if (_view == View::EVENTS && _twoOk) out[n++] = MenuItem::ALL;
        if (_view == View::TREE || _view == View::BAYES) out[n++] = MenuItem::BRANCHES;
        if (storable(v)) out[n++] = MenuItem::STORE;
        out[n++] = MenuItem::LIST;
        return n;
    }
    if (_view == View::MULTI) {
        if (_events[0].outcomes < st::MAX_CATEGORIES) out[n++] = MenuItem::MORE;
        if (_events[0].outcomes > st::MIN_CATEGORIES) out[n++] = MenuItem::FEWER;
        if (storable(v)) out[n++] = MenuItem::STORE;
        out[n++] = MenuItem::LIST;
        return n;
    }
    if (_view == View::DATA || _view == View::SAMPLE) {
        st::ProbModel fit;
        if (_view == View::DATA && dataFit(fit)) out[n++] = MenuItem::USE;
        out[n++] = _view == View::DATA ? MenuItem::SAMPLE : MenuItem::DATA;
        out[n++] = MenuItem::CALC;
        out[n++] = MenuItem::PARAMS;
        out[n++] = MenuItem::LIST;
        return n;
    }
    const bool aside = detour(_view);   // its own actions first
    if ((_view == View::FIND && findProblem().empty()) || (_view == View::SUM && _sumOk && _sumLaw.law == st::SumLaw::KNOWN)) out[n++] = MenuItem::USE;
    if (aside && storable(v)) out[n++] = MenuItem::STORE;
    if (aside || _view == View::PARAMS) out[n++] = MenuItem::CALC;
    if (_view != View::FIND && findModes(_kind)) out[n++] = MenuItem::FIND;
    if (_view != View::APPROX && approxMethods(_kind)) out[n++] = MenuItem::APPROX;
    if (_view != View::SUM && canSum(_kind) && _modelOk) out[n++] = MenuItem::SUM;
    if (!aside && _modelOk) out[n++] = MenuItem::DATA;   // not from another detour: the menu has seven rows
    if (!aside && storable(v)) out[n++] = MenuItem::STORE;
    if (_view != View::PARAMS) out[n++] = MenuItem::PARAMS;
    out[n++] = MenuItem::LIST;
    return n;
}

void ProbabilityApp::keyMenu(const KeyEvent& ev) {
    MenuItem items[MAX_MENU];
    const int n = menuItems(items);
    switch (ev.code) {
        case KeyCode::UP: if (_menuRow > 0) --_menuRow; break;
        case KeyCode::DOWN: if (_menuRow < n - 1) ++_menuRow; break;
        case KeyCode::TOOLBOX: if (pressed(ev)) navigateBack(); return;
        case KeyCode::ENTER: case KeyCode::EXE: if (pressed(ev)) menuActivate(items[_menuRow]); return;
        default: return;
    }
    lv_obj_invalidate(_overlay);
}

void ProbabilityApp::menuActivate(MenuItem item) {
    _menuOpen = false;
    sui::setHidden(_overlay, true);
    switch (item) {
        case MenuItem::PARAMS: show(View::PARAMS); break;
        case MenuItem::CALC: openTab(View::CALC); break;
        case MenuItem::LIST: show(View::LIST); break;
        case MenuItem::FIND: openFind(); break;
        case MenuItem::APPROX: {
            const View from = _view;
            if (openTab(View::APPROX) && !detour(from)) _from = from;
            break;
        }
        case MenuItem::STORE: openStore(); break;
        case MenuItem::USE: if (_view == View::SUM) useSum(); else if (_view == View::DATA) useData(); else useFound(); break;
        case MenuItem::SUM: openSum(); break;
        case MenuItem::DATA: openData(); break;
        case MenuItem::SAMPLE: openSample(); break;
        case MenuItem::ALL: openEvents(View::ALL); break;
        case MenuItem::BRANCHES: toggleBranches(); break;
        case MenuItem::MORE: changeOutcomes(1); break;
        case MenuItem::FEWER: changeOutcomes(-1); break;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// A missing parameter: any but those of the uniform, hypergeometric, t, χ², F
// ════════════════════════════════════════════════════════════════════════════

int ProbabilityApp::findModes(int kind) {
    switch (static_cast<Kind>(kind)) {
        case Kind::NORMAL: return 4;
        case Kind::BINOMIAL: return 3;
        case Kind::GEOMETRIC: case Kind::POISSON: case Kind::NEGBINOMIAL: case Kind::EXPONENTIAL: return 2;
        default: return 0;
    }
}

// Normal: σ, σ, μ, μ from ≤ and ≥. Binomial: n, then p from ≤ and ≥. The
// others: their p or λ from ≤ and ≥.
ProbabilityApp::FindShape ProbabilityApp::findShape(int kind, int mode) {
    const bool normal = kind == static_cast<int>(Kind::NORMAL), binomial = kind == static_cast<int>(Kind::BINOMIAL);
    FindShape s{};
    s.trials = binomial && mode == 0;
    s.right = s.trials || (binomial ? mode == 2 : mode % 2 == 1);
    s.param = normal ? mode < 2 : binomial ? mode > 0 : kind == static_cast<int>(Kind::NEGBINOMIAL);
    if (st::probParams(static_cast<Kind>(kind)) == 2) s.fields[s.count++] = s.param ? F_FIRST : F_SECOND;   // the one that is known
    s.fields[s.count++] = F_X;
    s.fields[s.count++] = F_P;
    return s;
}

void ProbabilityApp::openFind() {
    const Law& l = law();
    if (_findKind != _kind) {
        _findKind = _kind;
        _findMode = 0;
        _find[F_X] = l.bound[K];
        _find[F_P].set("0.9");
        if (binomialLaw()) { _find[F_X].set("1"); _find[F_P].set("0.95"); }
    }
    _find[F_FIRST] = l.par[0];
    _find[F_SECOND] = l.par[1];
    if (!detour(_view)) _from = _view;
    _findRow = 0;
    show(View::FIND);
}

void ProbabilityApp::solveMissing() {
    const FindShape shape = finding();
    bool typed = true;
    for (int i = 0; i < shape.count; ++i) {
        const int f = shape.fields[i];
        _findError[f] = prob::evaluate(_find[f], _findValue[f]);
        typed = typed && _findError[f] == EntryError::NONE;
    }
    if (!typed) return;
    const double* v = _findValue;
    if (shape.trials) _trials = st::solveBinomialN(v[F_X], v[F_SECOND], v[F_P]);
    else if (!normalLaw()) _solved = st::solveParameter(static_cast<Kind>(_kind), v[F_FIRST], v[F_X], v[F_P], shape.right);
    else if (shape.param == 1) _solved = st::solveNormalSigma(v[F_FIRST], v[F_X], v[F_P], shape.right);
    else _solved = st::solveNormalMu(v[F_SECOND], v[F_X], v[F_P], shape.right);
    if (!shape.trials) _solved.value = tidy(_solved.value);
}

// The value found becomes the parameter, together with the one it was found for.
void ProbabilityApp::useFound() {
    if (!findProblem().empty()) return;
    Law& l = law();
    const FindShape shape = finding();
    l.par[shape.param].setNumber(findAnswer());
    if (shape.count == 3) l.par[1 - shape.param] = _find[shape.param ? F_FIRST : F_SECOND];
    l.bound[K] = _find[F_X];   // and the question is the one that was solved
    l.ownBounds = 1;
    const Q* list = discrete() ? DISCRETE_QUESTIONS : CONTINUOUS_QUESTIONS;
    for (int i = 0; i < (discrete() ? DISCRETE_COUNT : CONTINUOUS_COUNT); ++i) if (list[i] == (shape.right ? Q::GE : Q::LE)) l.question = i;
    markChanged();
    readModel();
    openTab(View::CALC);
}

void ProbabilityApp::keyFind(const KeyEvent& ev) {
    const int n = finding().count, modes = findModes(_kind);
    switch (ev.code) {
        case KeyCode::LEFT: case KeyCode::RIGHT:
            if (_typing) stopTyping(true);
            _findMode = static_cast<uint8_t>((_findMode + (ev.code == KeyCode::RIGHT ? 1 : modes - 1)) % modes);
            show(View::FIND);
            return;
        case KeyCode::UP: case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE: {
            const bool exe = ev.code == KeyCode::ENTER || ev.code == KeyCode::EXE;
            if (exe && !pressed(ev)) return;
            if (_typing) stopTyping(true);
            const int next = _findRow + (ev.code == KeyCode::UP ? -1 : 1);
            if (next >= 0 && next < n) _findRow = next;
            refresh();
            return;
        }
        default: typeKey(ev);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// aX + bY: X is the current distribution, Y another normal, binomial or Poisson
// ════════════════════════════════════════════════════════════════════════════

void ProbabilityApp::openSum() {
    if (_sumKind != _kind) {
        _sumKind = _kind;
        for (int i = 0; i < 2; ++i) _sum[i].set("1");
        for (int i = 2; i < sumFields(); ++i) _sum[i] = law().par[i - 2];
    }
    if (!detour(_view)) _from = _view;
    _sumRow = 0;
    show(View::SUM);
}

void ProbabilityApp::recomputeSum() {
    st::ProbModel y{static_cast<Kind>(_kind), {0, 0, 0}};
    _sumOk = true;
    for (int i = 0; i < sumFields(); ++i) {
        _sumError[i] = prob::evaluate(_sum[i], i < 2 ? _sumValue[i] : y.par[i - 2]);
        _sumOk = _sumOk && _sumError[i] == EntryError::NONE;
    }
    _sumCheck = _sumOk ? st::checkModel(y) : st::ProbCheck{};
    _sumOk = _sumOk && _sumCheck.ok();
    if (_sumOk) _sumLaw = st::sumOfTwo(_model, y, _sumValue[0], _sumValue[1]);
}

// The sum becomes the current distribution, with bounds around its own mean.
void ProbabilityApp::useSum() {
    Law& l = law();
    for (int i = 0; i < st::probParams(_sumLaw.model.kind); ++i) l.par[i].setNumber(_sumLaw.model.par[i]);
    l.ownBounds = 0;
    markChanged();
    readModel();
    openTab(View::CALC);
}

void ProbabilityApp::keySum(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::UP: case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE: {
            if ((ev.code == KeyCode::ENTER || ev.code == KeyCode::EXE) && !pressed(ev)) return;
            if (_typing) stopTyping(true);
            const int next = _sumRow + (ev.code == KeyCode::UP ? -1 : 1);
            if (next >= 0 && next < sumFields()) _sumRow = next;
            refresh();
            return;
        }
        default: typeKey(ev);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Storing the result in Ans or A … F
// ════════════════════════════════════════════════════════════════════════════

bool ProbabilityApp::storable(double& v) const {
    if (eventsView()) return eventResult(v);
    if (_view == View::MULTI) { v = _multi.probability; return _multiOk; }
    if (_view == View::FIND) { v = findAnswer(); return findProblem().empty(); }
    if (!_modelOk) return false;
    if (_view == View::INVERSE) {
        v = tail() == Tail::RIGHT || (twoValues() && !_storeWhich) ? _inverse.lo : _inverse.hi;
        return _pError == EntryError::NONE && _p >= 0 && _p <= 1 && std::isfinite(v);
    }
    if (!asking()) return false;
    v = _answer.value;
    return _boundError[interval() ? A : K] == EntryError::NONE && (!interval() || _boundError[B] == EntryError::NONE);
}

void ProbabilityApp::openStore() {
    if (_typing && !stopTyping(true)) return;
    _storeWhich = 0;
    double v;
    if (!storable(v)) {   // two outer tails: perhaps only the upper one has a value
        _storeWhich = _view == View::INVERSE && twoValues();
        if (!storable(v)) return;
    }
    _menuOpen = _storing = true;
    _menuRow = 0;
    sui::setHidden(_overlay, false);
    sui::setHidden(_ask.obj(), true);
    refresh();
}

void ProbabilityApp::store(int place) {
    double v;
    if (!storable(v)) return;
    // A double, not a fraction: the exact form keeps ten decimals only. The
    // fraction beside it is what the variable file can hold after a restart.
    ExactVal value;
    if (v == std::floor(v) && std::fabs(v) < 1e15) value = ExactVal::fromInt(static_cast<int64_t>(v));
    else {
        double den = 1;
        while (den < 1e18 && std::fabs(v) * den < 1e14) den *= 10;
        if (std::fabs(v) * den < 9e18) { value.num = std::llround(v * den); value.den = static_cast<int64_t>(den); }
        value.approximate = true;
        value.approxVal = v;
    }
    auto& variables = VariableManager::instance();
    auto& engine = numos::CalculationEngine::instance();
    if (place == 0) {
        variables.updateAns(value);
        engine.noteAnsRotated("");
    } else {
        const char name = static_cast<char>('A' + place - 1);
        variables.setVariable(name, value);
        engine.noteVariableStored(name);
    }
    variables.saveToFlash();
    char text[96];
    std::snprintf(text, sizeof(text), tr(S_STORED), plain(v, digits()).c_str(), place ? std::string(1, static_cast<char>('A' + place - 1)).c_str() : "Ans");
    _menuOpen = _storing = false;
    sui::setHidden(_overlay, true);
    _notice = text;
    show(_view);
}

void ProbabilityApp::keyStore(const KeyEvent& ev) {
    constexpr int PLACES = 7;
    const int letter = static_cast<int>(ev.semanticId) - static_cast<int>(SemanticId::alpha_A);
    if (pressed(ev) && letter >= 0 && letter < PLACES - 1) { store(letter + 1); return; }   // ALPHA + the letter
    switch (ev.code) {
        case KeyCode::UP: if (_menuRow > 0) --_menuRow; break;
        case KeyCode::DOWN: if (_menuRow < PLACES - 1) ++_menuRow; break;
        case KeyCode::LEFT: case KeyCode::RIGHT: {
            if (_view != View::INVERSE || !twoValues()) return;
            _storeWhich = !_storeWhich;
            double v;
            if (!storable(v)) _storeWhich = !_storeWhich;
            break;
        }
        case KeyCode::ANS: if (pressed(ev)) store(0); return;
        case KeyCode::ENTER: case KeyCode::EXE: if (pressed(ev)) store(_menuRow); return;
        default: return;
    }
    lv_obj_invalidate(_overlay);
}
