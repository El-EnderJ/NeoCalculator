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

// SequencesApp.cpp — life of the app, storage, tabs, menus and the background
// work. See SequencesApp.h.

#include "SequencesApp.h"
#include "SequencesUi.h"
#include "../Config.h"
#include "../fonts/StixMathFont.h"
#include "../math/VariableManager.h"
#include "../ui/Toolbox.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

#if NUMOS_BOARD_PROD_WROOM1U_N16R8
#if NUMOS_PRODUCTION_DEMO_PROFILE
#include "../demo/DemoBootHealth.h"
#endif
#include <FS.h>
#include <LittleFS.h>
#define SEQUENCES_HAS_FS 1
#elif defined(NATIVE_SIM) || defined(__EMSCRIPTEN__)
#include "../hal/FileSystem.h"
#define SEQUENCES_HAS_FS 1
#else
#define SEQUENCES_HAS_FS 0
#endif

using namespace vpam;
using namespace numos::seqapp;
namespace sq = numos::seq;
namespace probui = numos::probui;

namespace {

constexpr uint32_t SAVE_IDLE_MS = 2000, WORK_MS = 5, SLICE_MS = 12, SLOW_MS = 60, REDRAW_MS = 120;
constexpr uint32_t SLICE_UNITS = 400;
constexpr int INSERTS = 15;

bool pressed(const KeyEvent& ev) { return ev.action == KeyAction::PRESS; }

// WHY: a canvas holds a borrowed pointer to its tree; detach it first.
void detach(MathCanvas& c) {
    c.stopCursorBlink();
    c.clearHighlightNode();
    c.setExpression(nullptr, nullptr);
}

void panelCb(lv_event_t* e) { if (auto* a = static_cast<SequencesApp*>(lv_event_get_user_data(e))) a->drawPanel(e); }
void footerCb(lv_event_t* e) { if (auto* a = static_cast<SequencesApp*>(lv_event_get_user_data(e))) a->drawFooter(e); }

}  // namespace

SequencesApp::SequencesApp() = default;
SequencesApp::~SequencesApp() { end(); }

// ════════════════════════════════════════════════════════════════════════════
// Life
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::begin() {
    if (_screen) return;
    loadState();
    _engine.reset(new sq::Engine(_backend));
    defineAll();
    _screen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(_screen, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(_screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(_screen, LV_OBJ_FLAG_SCROLLABLE);
    _statusBar.create(_screen);
    _statusBar.setBatteryLevel(100);
    _panel = sui::drawnObject(_screen, 0, PANEL_Y, sui::SCREEN_W, PANEL_H, panelCb, this);
    _footer = sui::drawnObject(_screen, 6, sui::FOOTER_Y - 1, 312, 16, footerCb, this);
    for (MathCanvas& c : _canvas) {
        c.create(_screen);
        c.setAutoHeightEnabled(false);
        c.setMathStyle(MathStyle::TEXT);
        lv_obj_set_style_bg_opa(c.obj(), LV_OPA_TRANSP, 0);
        sui::setHidden(c.obj(), true);
    }
    _workTimer = lv_timer_create(workCb, WORK_MS, this);
    lv_timer_pause(_workTimer);
    _saveTimer = lv_timer_create(saveCb, SAVE_IDLE_MS, this);
    lv_timer_pause(_saveTimer);
}

void SequencesApp::end() {
    if (!_screen) return;
    if (_vary >= 0) stopVary(false);
    if (_changed) saveState();
    ui::toolbox::closeOwner(this);
    for (lv_timer_t** t : {&_workTimer, &_saveTimer}) if (*t) { lv_timer_delete(*t); *t = nullptr; }
    for (MathCanvas& c : _canvas) { detach(c); c.destroy(); }
    _cursor = CursorController();
    _sumNode.reset();
    for (auto& n : _cardNode) n.reset();
    _engine.reset();                                       // it borrows the trees of _w, which stay
    _cells = {};
    _series = {};
    _curve = {};
    _full = {};
    _statusBar.destroy();
    lv_obj_delete(_screen);
    _screen = _panel = _footer = nullptr;
    _notice.clear();
    _over = Panel::NONE;
    _typing = _confirm = _tabs = _sending = false;
    _view = View::DEFINE;
    g_caseWords = CaseWords();
}

void SequencesApp::load() {
    if (!_screen) begin();
    if (sui::spanish()) g_caseWords = {"si ", "si no"};
    else g_caseWords = CaseWords();
    _statusBar.setTitle(tr(S_TITLE));
    _over = Panel::NONE;
    _tabs = false;
    show(View::DEFINE);
    _statusBar.update();
    lv_screen_load_anim(_screen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, false);
}

// ════════════════════════════════════════════════════════════════════════════
// Storage: what was written, and the options of the table and the graph
// ════════════════════════════════════════════════════════════════════════════

namespace {
constexpr const char *STATE_PATH = "/sequences.dat", *STATE_TEMP = "/sequences.tmp";
struct Head {
    char magic[4];
    uint8_t version, sequences, settings, spare;
    uint32_t size, sum;
};
constexpr char STATE_MAGIC[4] = {'S', 'E', 'Q', '1'};
constexpr uint8_t STATE_VERSION = 1;
constexpr uint32_t STATE_MAX = 200000;

uint32_t checksum(const void* data, size_t size) {   // FNV-1a
    uint32_t h = 2166136261u;
    for (const auto* p = static_cast<const uint8_t*>(data); size--; ++p) h = (h ^ *p) * 16777619u;
    return h;
}
}  // namespace

void SequencesApp::loadState() {
    if (_loaded) return;
    _loaded = true;
    for (Written& w : _w) w.reset();
#if SEQUENCES_HAS_FS
    if (!LittleFS.exists(STATE_PATH)) return;   // exists() first: opening a missing file logs an [E] line
    auto file = LittleFS.open(STATE_PATH, "r");
    if (!file) return;
    Head head{};
    bool good = file.read(reinterpret_cast<uint8_t*>(&head), sizeof(head)) == sizeof(head) &&
                std::memcmp(head.magic, STATE_MAGIC, 4) == 0 && head.version == STATE_VERSION && head.sequences == SEQS &&
                head.settings == sizeof(Settings) && head.size > sizeof(Settings) && head.size < STATE_MAX && file.size() == sizeof(head) + head.size;
    Bytes raw(good ? head.size : 0);
    good = good && file.read(raw.data(), head.size) == head.size && checksum(raw.data(), head.size) == head.sum;
    file.close();
    if (!good) return;
    std::memcpy(&_set, raw.data(), sizeof(Settings));
    const uint8_t *at = raw.data() + sizeof(Settings), *end = raw.data() + head.size;
    for (Written& w : _w) good = good && decode(w, at, end);
    good = good && _set.start >= 0 && _set.start <= sq::INDEX_MAX && _set.step >= 1 && _set.step <= sq::FIRST_MAX && _set.plot < 3 && _set.selected < SEQS && _set.phase < 6;
    if (!good) { for (Written& w : _w) w.reset(); _set = Settings(); return; }
    _seq = _set.selected;
    _n = _set.start;
#endif
}

void SequencesApp::saveState() {
    _changed = false;
#if SEQUENCES_HAS_FS
#if NUMOS_BOARD_PROD_WROOM1U_N16R8 && NUMOS_PRODUCTION_DEMO_PROFILE
    if (numos::demo::safeModeActive()) return;
#endif
    _set.selected = static_cast<uint8_t>(_seq);
    _set.start = rowIndex(0);
    Bytes raw(sizeof(Settings));
    std::memcpy(raw.data(), &_set, sizeof(Settings));
    for (const Written& w : _w) encode(w, raw);
    Head head{};
    std::memcpy(head.magic, STATE_MAGIC, 4);
    head.version = STATE_VERSION;
    head.sequences = SEQS;
    head.settings = sizeof(Settings);
    head.size = static_cast<uint32_t>(raw.size());
    head.sum = checksum(raw.data(), raw.size());
    if (LittleFS.exists(STATE_TEMP)) LittleFS.remove(STATE_TEMP);
    auto file = LittleFS.open(STATE_TEMP, "w");
    if (!file) return;
    const bool complete = file.write(reinterpret_cast<const uint8_t*>(&head), sizeof(head)) == sizeof(head) && file.write(raw.data(), raw.size()) == raw.size();
    file.close();
    if (!complete) { LittleFS.remove(STATE_TEMP); return; }
    if (LittleFS.exists(STATE_PATH)) LittleFS.remove(STATE_PATH);
    LittleFS.rename(STATE_TEMP, STATE_PATH);
#endif
}

void SequencesApp::saveCb(lv_timer_t* t) {
    lv_timer_pause(t);
    auto* self = static_cast<SequencesApp*>(lv_timer_get_user_data(t));
    if (self->_changed) self->saveState();
}

void SequencesApp::markChanged() {
    _changed = true;
    if (!_saveTimer) return;
    lv_timer_reset(_saveTimer);
    lv_timer_resume(_saveTimer);
}

// ════════════════════════════════════════════════════════════════════════════
// Engine
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::define(int seq) {
    _engine->define(seq, _w[seq].definition());
    // The first drawing does not wait for a call whose length is not known.
    if (_engine->callsCalculation(seq)) _slow = true;
    else if (_slow && !_engine->callsCalculation(0) && !_engine->callsCalculation(1) && !_engine->callsCalculation(2)) _slow = false;
    _windowReady = false;
    // Its own terms, and those of every sequence that uses it.
    for (int i = 0; i < SEQS; ++i) if (i == seq || _engine->usesOthers(i)) _toVerify |= static_cast<uint8_t>(1u << i);
    _verifyStep = 0;
}

void SequencesApp::defineAll() { for (int i = 0; i < SEQS; ++i) define(i); }

bool SequencesApp::shown(int seq) const { return _w[seq].visible && _engine->usable(seq); }
int SequencesApp::shownCount() const { return shown(0) + shown(1) + shown(2); }

void SequencesApp::workCb(lv_timer_t* t) { static_cast<SequencesApp*>(lv_timer_get_user_data(t))->work(); }

bool SequencesApp::compute() {
    const uint32_t start = lv_tick_get();
    const uint32_t calls = _backend.calls;
    bool more = _engine->busy();
    for (int i = 0; i < 40 && more && lv_tick_elaps(start) < SLICE_MS; ++i) more = _engine->run(SLICE_UNITS);
    if (haltIfStopped()) return false;
    if (lv_tick_elaps(start) > SLOW_MS) _slow = true;
    else if (_backend.calls != calls) _slow = false;
    return more;
}

bool SequencesApp::haltIfStopped() {
    if (!_engine->takeStopped()) return false;
    _halted = true;
    _notice = tr(S_STOPPED);
    return true;
}

void SequencesApp::work() {
    if (!_screen || !_engine) return;
    if (_engine->busy()) {
        // The screen says that it is computing before a long call begins.
        if (_slow && !_drawn && lv_tick_elaps(_lastDraw) < REDRAW_MS) return;
        if (compute() && !_slow && lv_tick_elaps(_lastDraw) < REDRAW_MS) return;
        refresh(!_slow);
        return;
    }
    if (_view == View::GRAPH && _set.plot == 1 && _curveDone < static_cast<int>(_curve.size())) { refresh(); return; }
    if (_toVerify) { verify(); if (haltIfStopped()) refresh(false); return; }
    lv_timer_pause(_workTimer);
}

// The native arithmetic against Calculation, on a few terms after each edit. If
// they ever disagree, Calculation has the last word and computes them all.
void SequencesApp::verify() {
    constexpr int CHECKS[3] = {0, 1, 4};
    int seq = 0;
    while (!(_toVerify >> seq & 1)) ++seq;
    auto next = [&] { _toVerify &= static_cast<uint8_t>(~(1u << seq)); _verifyStep = 0; };
    if (!_engine->usable(seq)) { next(); return; }
    const int32_t n = _engine->first(seq) + sq::order(_engine->type(seq)) + CHECKS[_verifyStep];
    Value own, other;
    if (!_engine->term(seq, n, own)) return;               // computed by the next slices
    if (_engine->quick(seq, n) && _engine->throughCalculation(seq, n, other)) {
        other.settle();
        const double a = own.number(), b = other.number();
        const bool same = own.defined() == other.defined() && (!own.defined() || std::fabs(a - b) <= 1e-9 * std::max(1.0, std::max(std::fabs(a), std::fabs(b))));
        if (!same) {
            std::printf("[SEQUENCES] %c(%ld): %.15g, Calculation %.15g\n", 'u' + seq, static_cast<long>(n), a, b);
            if (other.defined()) { _engine->preferCalculation(seq); _curveDone = 0; next(); refresh(); return; }
        }
    }
    if (++_verifyStep == 3) next();
}

// ════════════════════════════════════════════════════════════════════════════
// Screen
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::hideCanvases() {
    for (MathCanvas& c : _canvas) if (c.obj()) { detach(c); sui::setHidden(c.obj(), true); }
}

// The largest faces that fit in the box; the canvas scrolls after the caret
// when not even the smallest do.
void SequencesApp::place(int canvas, NodeRow* row, int x1, int y, int x2, int h, bool cursor) {
    static const lv_font_t* const FACES[3][2] = {{&stix_math_18, &stix_math_12}, {probui::formulaFace14(), &stix_math_12}, {&stix_math_12, &stix_math_8}};
    MathCanvas& c = _canvas[canvas];
    lv_obj_set_pos(c.obj(), x1, PANEL_Y + y);
    lv_obj_set_size(c.obj(), x2 - x1 + 1, h);
    c.setExpression(nullptr, nullptr);                     // changing the faces measures the old tree, which may be gone
    for (const auto& f : FACES) {
        c.setFontFaces(f[0], f[1], &stix_math_8);
        row->calculateLayout(c.normalMetrics());
        if (row->layout().width + 20 <= x2 - x1 + 1 && row->layout().height() <= h - 2) break;
    }
    if (!cursor) c.resetScroll();
    c.setExpression(row, cursor ? &_cursor : nullptr);
    if (cursor) c.resetCursorBlink();
    else c.stopCursorBlink();
    sui::setHidden(c.obj(), false);
    c.invalidate();
}

void SequencesApp::show(View v) {
    _view = v;
    _typing = _typingStep = _confirm = false;
    hideCanvases();
    refresh();
}

void SequencesApp::prepare() {
    _engine->dropRequests();
    if (_over != Panel::NONE) return;
    switch (_view) {
        case View::DEFINE: refreshDefine(); break;
        case View::EDIT: refreshEditor(); break;
        case View::TABLE: refreshTable(); break;
        case View::FULL: refreshFull(); break;
        case View::SUM: refreshSum(); break;
        case View::SEND: if (_sending) send(); break;
        case View::GRAPH: refreshGraph(); break;
    }
}

// What takes only a few milliseconds is there in the first drawing; the timer
// goes on with the rest. With slow calls to Calculation only the timer computes:
// one call between two keys, not two.
void SequencesApp::refresh(bool computing) {
    if (!_screen) return;
    prepare();
    haltIfStopped();
    if (computing && !_slow && !_halted && _engine->busy()) {
        compute();
        prepare();
    }
    _lastDraw = lv_tick_get();
    _drawn = false;
    if (_halted) lv_timer_pause(_workTimer);
    else if (_engine->busy() || _toVerify || (_view == View::GRAPH && _set.plot == 1 && _curveDone < static_cast<int>(_curve.size()))) lv_timer_resume(_workTimer);
    lv_obj_invalidate(_panel);
    lv_obj_invalidate(_footer);
}

std::string SequencesApp::hint() const {
    if (_confirm) return tr(S_F_REPLACE);
    switch (_over) {
        case Panel::MENU: return tr(S_F_MENU);
        case Panel::START: return format(tr(S_F_START), letter(_seq).c_str());
        case Panel::INSERT: return tr(S_F_INSERT);
        case Panel::STORE: return tr(S_F_STORE);
        default: break;
    }
    if (waiting()) return tr(S_F_WAITING);
    if (_tabs) return tr(S_F_TABS);
    switch (_view) {
        case View::DEFINE: return tr(_w[_seq].empty() ? S_F_DEFINE_EMPTY : S_F_DEFINE);
        case View::EDIT: {
            const Field f = field();
            Insert q[4];
            std::string names;
            const int count = quickInserts(q);
            for (int i = 0; i < count; ++i) names += (i ? "  " : "") + std::to_string(i + 1) + " " + insertName(q[i]);
            const std::string three = letter(0) + " " + letter(1) + " " + letter(2);
            switch (f.kind) {
                case FieldKind::TYPE: return tr(S_F_TYPE);
                case FieldKind::CASES: return tr(S_F_CASES);
                case FieldKind::FIRST: return tr(S_F_NUMBER);
                case FieldKind::INITIAL: return tr(S_F_VALUE);
                case FieldKind::RULE: return format(tr(S_F_FORMULA), names.c_str(), std::string(1, indexLetter()).c_str());
                case FieldKind::CONDITION: {
                    const sq::Test t = _w[_seq].test[f.index];
                    const char* next = tr(t == sq::Test::Relation ? S_EVEN : t == sq::Test::Even ? S_ODD : t == sq::Test::Odd ? S_OTHERWISE : S_CASE_WORD);
                    return format(tr(t == sq::Test::Otherwise ? S_F_OTHERWISE : S_F_CONDITION), next, three.c_str());
                }
            }
            return "";
        }
        case View::TABLE:
            if (!shownCount()) return tr(S_F_TABLE_EMPTY);
            return _typing ? std::string(tr(_typingStep ? S_F_STEP : S_F_GOTO)) : format(tr(S_F_TABLE), _set.exact ? "1.5" : "3/2");
        case View::FULL: return tr(S_F_FULL);
        case View::SUM: return tr(S_F_SUM);
        case View::SEND: return tr(S_F_SEND);
        case View::GRAPH:
            if (_typing) return tr(S_F_GOTO);
            if (_vary >= 0) return tr(S_F_VARY);
            if (!shownCount() || !_series.size()) return tr(_set.plot == 1 && shownCount() > 1 ? S_F_NOPLOT_MORE : S_F_NOPLOT);
            return tr(_set.plot == 0 ? S_F_TERMS : _set.plot == 1 ? S_F_COBWEB : S_F_PHASE);
    }
    return "";
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::handleKey(const KeyEvent& ev) {
    if (!_screen || (ev.action != KeyAction::PRESS && ev.action != KeyAction::REPEAT)) return;
    if (ui::toolbox::handle(ev)) return;
    // The AC that stopped the work also arrives here: it does not start it again.
    if (_halted && ev.code == KeyCode::AC && _view != View::EDIT && !_typing) return;
    const bool resumed = _halted;
    _halted = false;
    if (!_notice.empty()) { _notice.clear(); lv_obj_invalidate(_footer); }
    if (resumed) refresh(false);
    if (ev.action == KeyAction::REPEAT) {
        switch (ev.code) {
            case KeyCode::UP: case KeyCode::DOWN: case KeyCode::LEFT: case KeyCode::RIGHT: case KeyCode::DEL: break;
            default: return;
        }
    }
    switch (_over) {
        case Panel::MENU: keyMenu(ev); return;
        case Panel::START: keyStart(ev); return;
        case Panel::INSERT: keyInsert(ev); return;
        case Panel::STORE: keyStore(ev); return;
        default: break;
    }
    if (_view != View::EDIT && _vary < 0) {
        const int tab = ev.code == KeyCode::F1 ? 0 : ev.code == KeyCode::F2 || ev.code == KeyCode::TABLE ? 1 : ev.code == KeyCode::F3 || ev.code == KeyCode::GRAPH ? 2 : -1;
        if (tab >= 0) { _tabs = false; show(tab == 0 ? View::DEFINE : tab == 1 ? View::TABLE : View::GRAPH); return; }
        const bool list = _view == View::DEFINE || ((_view == View::TABLE || _view == View::GRAPH) && shownCount());
        if (ev.code == KeyCode::TOOLBOX && list) { openPanel(Panel::MENU); return; }
        if (ev.code == KeyCode::STO) {
            Value v;
            std::string name;
            if (storable(v, name) && v.defined()) openPanel(Panel::STORE);
            else if (_view != View::DEFINE && shownCount()) { _notice = tr(S_NOT_A_NUMBER); lv_obj_invalidate(_footer); }
            return;
        }
    }
    if (_tabs) { keyTabs(ev); return; }
    switch (_view) {
        case View::DEFINE: keyDefine(ev); break;
        case View::EDIT: keyEditor(ev); break;
        case View::TABLE: case View::FULL: keyTable(ev); break;
        case View::SUM: keySum(ev); break;
        case View::SEND: keySend(ev); break;
        case View::GRAPH: keyGraph(ev); break;
    }
}

bool SequencesApp::navigateBack() {
    if (!_screen) return false;
    if (ui::toolbox::back()) return true;
    _notice.clear();
    _halted = false;
    if (_confirm) { _confirm = false; refresh(); return true; }
    if (_over != Panel::NONE) { closePanel(); return true; }
    if (_typing && _view != View::EDIT) { _typing = _typingStep = false; refresh(); return true; }
    if (_sending) { _sending = false; _engine->dropRequests(); refresh(); return true; }
    if (_vary >= 0) { stopVary(false); return true; }
    _tabs = false;
    switch (_view) {
        case View::DEFINE: return false;
        case View::EDIT: case View::TABLE: case View::GRAPH: show(View::DEFINE); return true;
        default: show(View::TABLE); return true;
    }
}

void SequencesApp::keyTabs(const KeyEvent& ev) {
    const int tab = _view == View::DEFINE ? 0 : _view == View::TABLE ? 1 : 2;
    constexpr View VIEWS[3] = {View::DEFINE, View::TABLE, View::GRAPH};
    if (ev.code == KeyCode::LEFT && tab > 0) show(VIEWS[tab - 1]);
    else if (ev.code == KeyCode::RIGHT && tab < 2) show(VIEWS[tab + 1]);
    else if (ev.code == KeyCode::DOWN || (pressed(ev) && sui::isExe(ev))) { _tabs = false; refresh(); }
}

// ── Define ──────────────────────────────────────────────────────────────────

std::string SequencesApp::firstTerms(int seq, int px, int width) {
    std::string out;
    for (int k = 0; k < 12; ++k) {
        Value v;
        if (!_engine->term(seq, _engine->first(seq) + k, v)) break;
        const std::string next = (k ? ",  " : "") + (v.defined() ? numberText(v, px, 90, _set.exact) : std::string("—"));
        if (richWidth(out + next + ",  …", px) > width) break;
        out += next;
    }
    return out.empty() ? "…" : out + ",  …";
}

// At the bottom left of a card.
std::string SequencesApp::cardNote(int seq) const {
    const Written& w = _w[seq];
    std::string s = w.visible ? "" : tr(S_HIDDEN);
    const int more = w.branches - 2;
    if (more > 0 && _engine->usable(seq)) s += (s.empty() ? "" : "   ") + (more == 1 ? std::string(tr(S_ONE_MORE_CASE)) : format(tr(S_MORE_CASES), more));
    return s;
}

// Two initial terms reach the last line of the card.
int SequencesApp::cardRight(int seq) const { return _engine->usable(seq) && sq::order(_w[seq].type) == 2 ? 208 : 310; }

void SequencesApp::refreshDefine() {
    _cells.assign(static_cast<size_t>(3 * SEQS), Cell{});
    for (int i = 0; i < SEQS; ++i) {
        const Written& w = _w[i];
        detach(_canvas[i]);
        if (w.empty()) { sui::setHidden(_canvas[i].obj(), true); continue; }
        const bool good = _engine->usable(i);
        const std::string left = cardNote(i);
        const int from = left.empty() ? 10 : 22 + richWidth(left, 10);
        _cells[static_cast<size_t>(i)].text = good ? firstTerms(i, 10, cardRight(i) - from) : problemText(i);
        for (int k = 0; good && k < sq::order(w.type); ++k) {
            Value v;
            if (!_engine->term(i, w.first + k, v)) continue;
            const std::string name = at(i, w.first + k) + " = ";
            _cells[static_cast<size_t>(SEQS + 2 * i + k)].text = name + (v.defined() ? numberText(v, 12, 98 - richWidth(name, 12), _set.exact) : std::string(tr(S_UNDEFINED)));
        }
        const std::string even = std::string(" ") + tr(S_EVEN), odd = std::string(" ") + tr(S_ODD);
        _cardNode[i] = display(w, i, 2, even.c_str(), odd.c_str());
        place(i, static_cast<NodeRow*>(_cardNode[i].get()), 30, BODY + i * 57 + 2, 214, 38, false);
    }
}

void SequencesApp::keyDefine(const KeyEvent& ev) {
    Written& w = _w[_seq];
    switch (ev.code) {
        case KeyCode::UP: if (_seq > 0) --_seq; else if (pressed(ev)) _tabs = true; break;
        case KeyCode::DOWN: if (_seq < SEQS - 1) ++_seq; break;
        case KeyCode::ENTER: case KeyCode::EXE: openEditor(_seq); return;
        case KeyCode::FORMAT: case KeyCode::FREE_EQ:
            if (w.empty()) return;
            w.visible = !w.visible;
            _windowReady = false;
            markChanged();
            break;
        default: return;
    }
    refresh();
}

// ════════════════════════════════════════════════════════════════════════════
// Menus
// ════════════════════════════════════════════════════════════════════════════

void SequencesApp::openPanel(Panel p) {
    _over = p;
    _row = p == Panel::INSERT ? _seq * 5 + 1 : 0;
    _confirm = _typing = _typingStep = _tabs = false;
    hideCanvases();
    refresh();
}

void SequencesApp::closePanel() {
    _over = Panel::NONE;
    _confirm = false;
    refresh();
}

std::vector<SequencesApp::Item> SequencesApp::items() const {
    if (_view == View::DEFINE) return _w[_seq].empty() ? std::vector<Item>{Item::EDIT, Item::START} : std::vector<Item>{Item::EDIT, Item::START, Item::SHOW, Item::CLEAR};
    if (_view == View::TABLE) return {Item::PARTIAL, Item::DIFF, Item::DIFF2, Item::RATIO, Item::STEP, Item::SUM, Item::SEND, Item::STORE};
    std::vector<Item> out{Item::TERMS, Item::COBWEB, Item::PHASE, Item::JOIN};
    if (_set.plot == 0) out.push_back(Item::OVERLAY);
    if (_set.plot != 2)
        for (int k = 0; k < sq::order(_engine->type(_seq)); ++k) out.push_back(k ? Item::VARY1 : Item::VARY0);
    out.push_back(Item::FIT);
    return out;
}

std::string SequencesApp::itemText(Item i) const {
    const std::string name = letter(_seq);
    auto with = [&](Str s, const std::string& what) { return format(tr(s), what.c_str()); };
    switch (i) {
        case Item::EDIT: return with(S_M_EDIT, name);
        case Item::START: return with(S_M_START, name);
        case Item::SHOW: return with(_w[_seq].visible ? S_M_HIDE : S_M_SHOW, name);
        case Item::CLEAR: return with(S_M_CLEAR, name);
        case Item::PARTIAL: return tr(S_M_SUMS);
        case Item::DIFF: return tr(S_M_DIFF);
        case Item::DIFF2: return tr(S_M_DIFF2);
        case Item::RATIO: return tr(S_M_RATIO);
        case Item::STEP: return format(tr(S_M_STEP), static_cast<int>(_set.step));
        case Item::SUM: return tr(S_M_SUM);
        case Item::SEND: return tr(S_M_SEND);
        case Item::STORE: return tr(S_M_STORE);
        case Item::TERMS: return tr(S_M_TERMS);
        case Item::COBWEB: return with(S_M_COBWEB, name);
        case Item::PHASE: return tr(S_M_PHASE);
        case Item::JOIN: return tr(S_M_JOIN);
        case Item::OVERLAY: return with(S_M_OVERLAY, name);
        case Item::VARY0: return with(S_M_VARY, at(_seq, _engine->first(_seq)));
        case Item::VARY1: return with(S_M_VARY, at(_seq, _engine->first(_seq) + 1));
        case Item::FIT: return tr(S_M_FIT);
    }
    return "";
}

void SequencesApp::keyMenu(const KeyEvent& ev) {
    const std::vector<Item> all = items();
    const int count = static_cast<int>(all.size());
    if (_confirm && !sui::isExe(ev)) { _confirm = false; if (ev.code != KeyCode::UP && ev.code != KeyCode::DOWN) { refresh(); return; } }
    switch (ev.code) {
        case KeyCode::UP: _row = (_row + count - 1) % count; break;
        case KeyCode::DOWN: _row = (_row + 1) % count; break;
        case KeyCode::ENTER: case KeyCode::EXE: choose(all[static_cast<size_t>(std::min(_row, count - 1))]); return;
        case KeyCode::TOOLBOX: closePanel(); return;
        default: return;
    }
    refresh();
}

void SequencesApp::choose(Item i) {
    auto plot = [&](Plot p) { _set.plot = static_cast<uint8_t>(p); _windowReady = _fitOne = false; closePanel(); };
    auto toggle = [&](int bit) { _set.columns ^= static_cast<uint8_t>(1u << bit); _col = std::min<int>(_col, static_cast<int>(columns().size()) - 1); refresh(); };
    markChanged();
    switch (i) {
        case Item::EDIT: _over = Panel::NONE; openEditor(_seq); return;
        case Item::START: openPanel(Panel::START); return;
        case Item::SHOW: _w[_seq].visible = !_w[_seq].visible; _windowReady = false; closePanel(); return;
        case Item::CLEAR:
            if (!_confirm) { _confirm = true; refresh(); return; }
            hideCanvases();
            _w[_seq].reset();
            define(_seq);
            closePanel();
            return;
        case Item::PARTIAL: toggle(0); return;                // the menu stays: several can be chosen
        case Item::DIFF: toggle(1); return;
        case Item::DIFF2: toggle(2); return;
        case Item::RATIO: toggle(3); return;
        case Item::STEP: closePanel(); _typing = _typingStep = true; _typed.clear(); refresh(); return;
        case Item::SUM:
            _over = Panel::NONE;
            _line = 0;
            if (column().seq >= 0) _seq = column().seq;
            _sumA = _engine->first(_seq);
            _sumB = std::max(_n, _sumA);
            show(View::SUM);
            return;
        case Item::SEND:
            _over = Panel::NONE;
            _line = 0;
            _sendColumn = column();
            _sendFrom = std::max(rowIndex(0), lowest());
            show(View::SEND);
            return;
        case Item::STORE: {
            Value v;
            std::string name;
            _over = Panel::NONE;
            if (storable(v, name) && v.defined()) openPanel(Panel::STORE);
            else { _notice = tr(S_NOT_A_NUMBER); closePanel(); }
            return;
        }
        case Item::TERMS: plot(Plot::TERMS); return;
        case Item::COBWEB: plot(Plot::COBWEB); return;
        case Item::PHASE: plot(Plot::PHASE); return;
        case Item::JOIN: _set.join = !_set.join; refresh(); return;
        case Item::OVERLAY: _set.overlay = !_set.overlay; _windowReady = false; refresh(); return;
        case Item::VARY0: closePanel(); startVary(0); return;
        case Item::VARY1: closePanel(); startVary(1); return;
        case Item::FIT: _windowReady = _fitOne = false; closePanel(); return;
    }
}

void SequencesApp::keyStart(const KeyEvent& ev) {
    constexpr int COUNT = static_cast<int>(Start::COUNT);
    if (sui::isExe(ev)) {
        if (!_w[_seq].empty() && !_confirm) { _confirm = true; refresh(); return; }
        hideCanvases();
        fill(_w[_seq], static_cast<Start>(_row), _seq);
        define(_seq);
        markChanged();
        closePanel();
        return;
    }
    _confirm = false;
    if (ev.code == KeyCode::UP) _row = (_row + COUNT - 1) % COUNT;
    else if (ev.code == KeyCode::DOWN) _row = (_row + 1) % COUNT;
    refresh();
}

void SequencesApp::keyInsert(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::LEFT: if (_row % 5) --_row; break;
        case KeyCode::RIGHT: if (_row % 5 < 4) ++_row; break;
        case KeyCode::UP: if (_row >= 5) _row -= 5; break;
        case KeyCode::DOWN: if (_row + 5 < INSERTS) _row += 5; break;
        case KeyCode::ENTER: case KeyCode::EXE: {
            const int k = _row % 5;
            const Insert i{static_cast<char>('u' + _row / 5), static_cast<int8_t>(k < 3 ? k - 1 : 0), static_cast<uint8_t>(k < 3 ? 0 : k - 2)};
            _over = Panel::NONE;
            insert(i);
            return;
        }
        case KeyCode::VAR: closePanel(); return;
        default: return;
    }
    refresh();
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator checks
// ════════════════════════════════════════════════════════════════════════════

// assert_sequences <what> [arguments] <expected>; '_' stands for a space.
bool SequencesApp::debugCheck(const std::string& query, std::string& detail) {
    if (!_engine) { detail = "not open"; return false; }
    std::istringstream in(query);
    std::string what, want;
    in >> what;
    auto expect = [&](std::string actual) {
        in >> want;
        std::replace(want.begin(), want.end(), '_', ' ');
        detail = actual;
        return want == actual;
    };
    auto value = [&](const Value& v) {
        static const char* const WHY[] = {"none", "irrational", "size", "zero", "real", "domain", "integer", "index", "before", "depends", "nocase", "circular", "far", "work", "large", "parity", "engine", "ask"};
        if (!v.defined()) return expect(std::string("undefined:") + WHY[static_cast<int>(v.why)]);
        if (v.isExact()) return expect(v.r.text());
        in >> want;
        char buf[40];
        std::snprintf(buf, sizeof(buf), "~%.15g", v.number());
        detail = buf;
        if (want.empty() || want[0] != '~') return false;
        const double w = std::strtod(want.c_str() + 1, nullptr);
        return std::fabs(v.number() - w) <= 1e-9 * std::max(1.0, std::fabs(w));
    };
    auto settle = [&](auto ask) { Value v; for (int i = 0; i < 200000 && !ask(v); ++i) _engine->run(2000); return v; };
    static const char* const VIEWS[] = {"define", "table", "graph", "edit", "full", "sum", "send"};
    static const char* const PANELS[] = {"none", "menu", "start", "insert", "store"};
    static const char* const FIELDS[] = {"type", "cases", "rule", "condition", "first", "initial"};
    static const char* const TESTS[] = {"relation", "even", "odd", "otherwise"};
    if (what == "view") return expect(_tabs ? "tabs" : _over != Panel::NONE ? PANELS[static_cast<int>(_over)] : VIEWS[static_cast<int>(_view)]);
    if (what == "confirm") return expect(_confirm ? "yes" : "no");
    if (what == "notice") return expect(_notice);
    if (what == "footer") return expect(_notice.empty() ? hint() : _notice);
    if (what == "message") return expect(_message);
    if (what == "field") return expect(_view == View::EDIT ? std::string(FIELDS[static_cast<int>(field().kind)]) + std::to_string(field().index) : "none");
    if (what == "test") { int b = 0; in >> b; return expect(TESTS[static_cast<int>(_w[_seq].test[b & 3])]); }
    if (what == "type") return expect(std::to_string(sq::order(_w[_seq].type)));
    if (what == "branches") return expect(std::to_string(_w[_seq].branches));
    if (what == "selected") return expect(std::string(1, static_cast<char>('u' + _seq)));
    if (what == "n") return expect(std::to_string(_n));
    if (what == "step") return expect(std::to_string(_set.step));
    if (what == "mode") return expect(_set.exact ? "exact" : "decimal");
    if (what == "columns") return expect(std::to_string(columns().size()));
    if (what == "column") return expect(columnTitle(column()));
    if (what == "cell") {                                   // row column
        size_t r = 0, c = 0;
        in >> r >> c;
        const size_t k = r * (COLUMNS + 1) + c;
        return expect(k < _cells.size() ? _cells[k].text : "?");
    }
    if (what == "detail") { int i = 0; in >> i; return expect(_detail[i & 1]); }
    if (what == "info") return expect(_info);
    if (what == "note") return expect(_graphNote);
    if (what == "curve") {      // how many pixels of y = f(x) have a value
        int known = 0;
        for (int16_t y : _curve) if (y > INT16_MIN + 1) ++known;
        return expect(std::to_string(known));
    }
    if (what == "curveat") {    // its height at one pixel
        size_t i = 0; in >> i;
        return expect(i < _curve.size() ? std::to_string(_curve[i]) : "?");
    }
    if (what == "plot") return expect(_set.plot == 0 ? "terms" : _set.plot == 1 ? "cobweb" : "phase");
    if (what == "points") return expect(std::to_string(_series.empty() ? 0 : _series[0].x.size()));
    if (what == "mark") return expect(_markX < 0 ? "none" : "shown");
    if (what == "vary") return expect(_vary < 0 ? "none" : decimal(_varyValue, 12));
    if (what == "term" || what == "sum" || what == "problem" || what == "usable" || what == "first" || what == "visible") {
        std::string s;
        in >> s;
        const int seq = s.empty() ? 0 : s[0] - 'u';
        if (seq < 0 || seq >= SEQS) return false;
        if (what == "usable") return expect(_engine->usable(seq) ? "yes" : "no");
        if (what == "visible") return expect(_w[seq].visible ? "yes" : "no");
        if (what == "problem") return expect(std::to_string(static_cast<int>(_engine->diagnosis(seq).problem.error)));
        if (what == "first") return expect(std::to_string(_engine->first(seq)));
        int32_t n = 0;
        in >> n;
        const bool sum = what == "sum";
        return value(settle([&](Value& v) { return sum ? _engine->sum(seq, n, v) : _engine->term(seq, n, v); }));
    }
    if (what == "busy") { detail = _engine->busy() ? "busy" : "idle"; return _engine->busy(); }
    if (what == "idle") { detail = _engine->busy() ? "busy" : "idle"; return !_engine->busy(); }
    if (what == "memory") { size_t most = 0; in >> most; detail = std::to_string(_engine->memory()); return _engine->memory() <= most; }
#ifdef NATIVE_SIM
    if (what == "layout") {
        lv_area_t a;
        lv_obj_get_coords(_panel, &a);
        probui::auditReset(a.y1);
        lv_obj_invalidate(_screen);
        lv_refr_now(nullptr);
        const std::string footer = _notice.empty() ? hint() : _notice;
        if (richWidth(footer, 10) > 308) probui::auditBox(("footer too wide by " + std::to_string(richWidth(footer, 10) - 308) + ": " + footer).c_str(), -1, 0, 0, 0);
        if (missing(footer, 10)) probui::auditBox(("footer glyph: " + footer).c_str(), -1, 0, 0, 0);
        return probui::auditProblems(detail) == 0;
    }
#endif
    detail = "unknown query " + what;
    return false;
}
