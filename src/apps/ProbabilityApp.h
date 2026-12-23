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

// ProbabilityApp.h — probability distributions (PROBABILITY-REVAMP-01,
// docs/PROBABILITY_REVAMP_01.md).
//
//   Distributions → Parameters → Calculate | Inverse | Table | Details
//
// The numbers come from numos::stats (StatsProbability.h). A key press computes
// the answer first; the graph follows from a one-shot timer, and only the rows
// or the formula on screen are ever computed. BACK goes one step back.

#pragma once

#include <lvgl.h>
#include <cstdint>
#include <string>
#include <vector>
#include "ProbabilityEntry.h"
#include "../ui/StatusBar.h"
#include "../ui/MathRenderer.h"
#include "../input/KeyCodes.h"
#include "../math/cas/PSRAMAllocator.h"
#include "../math/stats/StatsProbability.h"

class ProbabilityApp {
public:
    ProbabilityApp();
    ~ProbabilityApp();

    void begin();
    void end();
    void load();
    void handleKey(const KeyEvent& ev);
    /// One step back; false when the app should close.
    bool navigateBack();

    bool isActive() const { return _screen != nullptr; }

    /// Emulator assert hook (assert_probability <query>); read-only.
    bool debugCheck(const std::string& query, std::string& detail);

    // Draw callbacks (public for the LVGL trampolines).
    void drawPanel(lv_event_t* e);
    void drawOverlay(lv_event_t* e);

private:
    using Entry = numos::prob::Entry;
    using EntryError = numos::prob::EntryError;
    using Kind = numos::stats::ProbKind;
    using Question = numos::stats::ProbQuestion;

    static constexpr int KINDS = numos::stats::PROB_KINDS;
    static constexpr int GRAPH_W = 300;       // px; one height per px or per bar
    static constexpr int TABLE_ROWS = 8;

    enum class View : uint8_t { LIST, PARAMS, CALC, INVERSE, TABLE, DETAILS };
    enum class Tail : uint8_t { LEFT, RIGHT, CENTRAL };
    enum class MenuItem : uint8_t { PARAMS, CALC, INVERSE, TABLE, DETAILS, LIST };
    static constexpr int MAX_MENU = 10;
    enum Bound : int { K, A, B };             // the bound of one-sided questions; the ends of an interval

    // Everything remembered about one distribution (kept in /probability.dat).
    struct Law {
        Entry par[3];
        Entry bound[3];
        Entry p;
        uint8_t question = 0;                 // index into the questions of its type
        uint8_t tail = 0;
        uint8_t ownBounds = 0;                // the user chose them: a new parameter keeps them
        uint8_t reserved = 0;
    };
    struct Saved;

    // ── State ───────────────────────────────────────────────────────────────
    std::vector<Law, cas::PSRAMAllocator<Law>> _laws;   // one per distribution, allocated once
    int _kind = static_cast<int>(Kind::NORMAL);
    View _view = View::LIST;
    int _row = 0;                             // Parameters: the field
    int _end = 0;                             // Calculate: which end of an interval
    bool _typing = false;
    Entry _backup;                            // what the field held before typing
    Entry _goto;                              // Table: the value to go to
    bool _menuOpen = false;
    int _menuRow = 0;
    bool _changed = false;                    // not saved yet
    bool _loaded = false;

    // Derived from the current law.
    numos::stats::ProbModel _model;
    EntryError _parError[3] = {};
    numos::stats::ProbCheck _check;
    bool _modelOk = false;
    double _bound[3] = {0, 0, 0};
    double _boundStep = 1;
    EntryError _boundError[3] = {};
    double _p = 0;
    EntryError _pError = EntryError::NONE;
    numos::stats::ProbAnswer _answer;
    numos::stats::ProbInverse _inverse = {0, 0, 0};

    // Graph: the visible range and the heights, recomputed only when they change.
    double _baseLo = 0, _baseHi = 1, _centre = 0;
    double _lo = 0, _hi = 1;
    bool _baseReady = false, _curveReady = false;
    int _samples = 0;                         // bars (one per value) or px columns
    bool _bars = false;
    uint8_t _height[GRAPH_W] = {};

    // Table: a grid x = origin + i·step and the rows on screen.
    struct TableRow { double x, mass, lower; bool valid; };
    TableRow _rows[TABLE_ROWS] = {};
    double _origin = 0, _step = 1;
    int32_t _top = 0, _sel = 0, _first = 0, _last = 0;
    bool _tableReady = false;

    int _page = 0;                            // Details: numbers, formula
    int _shorter = 0;                         // 1: the question moved from the formula to its heading; 2: no result either

    // ── LVGL ────────────────────────────────────────────────────────────────
    lv_obj_t* _screen = nullptr;
    lv_obj_t* _panel = nullptr;
    lv_obj_t* _overlay = nullptr;
    lv_obj_t* _footer = nullptr;
    lv_timer_t* _curveTimer = nullptr;
    lv_timer_t* _saveTimer = nullptr;
    ui::StatusBar _statusBar;
    vpam::MathCanvas _ask;                    // the question, typeset
    vpam::NodePtr _askNode;
    vpam::NodeNumber* _askNumber[2] = {nullptr, nullptr};
    vpam::MathCanvas _formula[2];
    vpam::NodePtr _formulaNode[2];

    // ── Model ───────────────────────────────────────────────────────────────
    Law& law() { return _laws[_kind]; }
    const Law& law() const { return _laws[_kind]; }
    bool discrete() const { return numos::stats::probDiscrete(static_cast<Kind>(_kind)); }
    Question question() const;
    bool interval() const;
    int activeBound() const { return interval() ? (_end ? B : A) : K; }
    Entry& activeEntry();
    void setDefaults();
    void readModel();
    void autoBounds();
    void recompute();
    double boundStep() const;               // what one press of an arrow moves
    void moveBound(int direction);
    void moveProbability(int direction);
    void prepareRange();
    bool extendRange();
    void computeCurve();
    void scheduleCurve();
    void prepareTable();
    void fillRows();
    void moveTable(int32_t rows);

    // ── Views and keys ──────────────────────────────────────────────────────
    void show(View v);
    void refresh();                           // after any change: question, footer, drawing
    void buildQuestion();
    void refreshQuestion();
    void buildFormula();
    void composeFormula(int shorter);
    std::string askedText() const;
    const char* hint() const;
    void openLaw(int kind);
    bool openTab(View v);
    void startTyping(bool keep);
    bool stopTyping(bool accept);
    bool typeKey(const KeyEvent& ev);
    void entryChanged();
    void keyList(const KeyEvent& ev);
    void keyParams(const KeyEvent& ev);
    void keyCalc(const KeyEvent& ev);
    void keyInverse(const KeyEvent& ev);
    void keyTable(const KeyEvent& ev);
    void keyMenu(const KeyEvent& ev);
    int menuItems(MenuItem* out) const;
    void menuActivate(MenuItem item);
    std::string menuText(MenuItem item) const;
    const char* menuKey(MenuItem item) const;
    bool chooseQuestion(const KeyEvent& ev);

    // ── Drawing (panel coordinates) ─────────────────────────────────────────
    void drawTabs(lv_layer_t* layer, int X, int Y);
    void drawList(lv_layer_t* layer, int X, int Y);
    void drawParams(lv_layer_t* layer, int X, int Y);
    void drawGraph(lv_layer_t* layer, int X, int Y);
    void drawAnswer(lv_layer_t* layer, int X, int Y);
    void drawInverse(lv_layer_t* layer, int X, int Y);
    void drawTable(lv_layer_t* layer, int X, int Y);
    void drawDetails(lv_layer_t* layer, int X, int Y);
    std::string fieldError(int index) const;
    std::string modelTitle() const;

    // ── Storage ─────────────────────────────────────────────────────────────
    void loadState();
    void saveState();
    void markChanged();
    static void curveTimerCb(lv_timer_t* t);
    static void saveTimerCb(lv_timer_t* t);
};
