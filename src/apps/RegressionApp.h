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

/**
 * RegressionApp.h — Regression analysis application for NumOS.
 *
 * Four tabs on one screen:
 *   Data   — table of x (or x₁, x₂, x₃) and y with a visible focus cell. Type
 *            a value, EXE moves on; a new row always waits at the end. Rows
 *            with a missing value are skipped by the fit and marked; points
 *            the fit flags (outlier, high leverage, influential) are marked.
 *            Each column is a shared list (ListStore: L1 x, L2 y by default),
 *            the same lists Statistics edits; UP from row 1 reaches the column
 *            heads, where EXE picks the list. FORMAT excludes a point.
 *   Model  — model selector (Auto + 11 models), the fitted equation typeset
 *            by MathCanvas (no "1x", "x^1", "+ −" or zero terms), the
 *            coefficients and R². EXE opens a list ranking every model.
 *   Graph  — scatter + fitted curve with optional 95 % bands; FORMAT puts a
 *            residual plot underneath; LEFT/RIGHT trace the points; typing a
 *            number predicts y at that x with its 95 % intervals.
 *   Stats  — fit scores (R², adjusted R², s, AIC, AICc, BIC), a coefficient
 *            table (estimate, SE, t, p) and the flagged points.
 *
 * TOOLS opens the Regression menu: data columns, sorting, clearing, and the
 * settings (Auto on/off, bands, residual plot), stored in /regression.dat.
 * Auto is experimental: the first time it is chosen a short warning explains
 * what it does and that the user decides.
 *
 * UP from the top of a tab focuses the tab strip; LEFT/RIGHT there switch
 * tabs (SHIFT+1 / SHIFT+2 too). BACK goes exactly one step back.
 *
 * Fits are computed lazily (when a result tab is shown), never per key.
 */

#pragma once

#include <lvgl.h>
#include <string>
#include <initializer_list>
#include <vector>
#include "../ui/StatusBar.h"
#include "../ui/MathRenderer.h"
#include "../input/KeyCodes.h"
#include "../math/MathAST.h"
#include "RegressionEngine.h"

class RegressionApp {
public:
    RegressionApp();
    ~RegressionApp();

    void begin();
    void end();
    void load();
    void handleKey(const KeyEvent& ev);
    /** One step back. False only on the Data table, where the caller leaves the app. */
    bool navigateBack();

    bool isActive() const { return _screen != nullptr; }
    /** Model in use (Auto resolves to its pick; read-only, emulator assertions). */
    RegressionEngine::Model model() const;

    /** Read-only emulator assertions, e.g. "tab model", "model exp",
     *  "equation y=5x-5", "cell 0 1 4", "overlay models", "flagged 8". */
    bool debugCheck(const std::string& query, std::string& detail);

    // Draw callbacks (LV_EVENT_DRAW_MAIN_END). WHY: tables, lists and plots
    // are painted from member state into one object each instead of dozens
    // of labels with local styles, which would not fit the 64 KB LVGL pool.
    void drawPlot(lv_event_t* e);
    void drawTabs(lv_event_t* e);
    void drawTable(lv_event_t* e);
    void drawSelector(lv_event_t* e);
    void drawOverlay(lv_event_t* e);
    void drawStats(lv_event_t* e);

    static constexpr int MAX_ROWS = 50;
    static constexpr uint32_t FIT_IDLE_MS = 400;

private:
    using Model = RegressionEngine::Model;
    using Result = RegressionEngine::Result;

    enum class Tab : uint8_t { DATA = 0, MODEL = 1, GRAPH = 2, STATS = 3 };
    static constexpr int NUM_TABS = 4;
    static constexpr int VISIBLE_ROWS = 7;
    static constexpr int BUF_LEN = 14;
    static constexpr int NUM_CHOICES = 1 + RegressionEngine::NUM_MODELS;   // Auto + models
    static constexpr int AUTO = 0;

    enum class Overlay : uint8_t { NONE, MENU, CONFIRM_CLEAR, MODELS, AUTO_WARNING, LISTS };

    /** Why there is no equation (OK when there is one). */
    enum class Status : uint8_t {
        OK, FewPoints, SameX, DomainX, DomainY, DomainXY, NoConvergence, Collinear, Failed, NeedColumns,
        AutoNone
    };

    // ── LVGL objects (owned by _screen) ──────────────────────────────────
    lv_obj_t*     _screen = nullptr;
    ui::StatusBar _statusBar;
    lv_obj_t*     _tabStrip = nullptr;     // drawn: tabs + underline + rule
    lv_obj_t*     _footer   = nullptr;
    lv_obj_t*     _dataPanel = nullptr;    // drawn: the whole table
    lv_obj_t*     _overlay = nullptr;      // drawn: menu / model list / warnings

    // Model / Graph / Stats content (rebuilt when shown or when the model changes)
    lv_obj_t*     _body = nullptr;
    lv_obj_t*     _selector = nullptr;     // drawn: ◂ model ▸
    lv_obj_t*     _plot = nullptr;
    lv_obj_t*     _info = nullptr;
    lv_obj_t*     _note = nullptr;
    lv_obj_t*     _statsPanel = nullptr;   // drawn: Stats tab lines
    static constexpr int NUM_CANVASES = 8; // equation, general form, 6 statistics
    vpam::MathCanvas _canvas[NUM_CANVASES];
    vpam::NodePtr    _node[NUM_CANVASES];

    // ── Data: the shared lists (ListStore, /lists.dat) ───────────────────
    // Storage columns 0..2 are x₁..x₃ and column 3 is y; each one reads and
    // writes one shared list, so Statistics sees the same numbers. A row is
    // the same row of every shown list.
    static constexpr int YCOL = 3;
    int    _bind[4] = {0, 2, 3, 1};         // x₁ L1, x₂ L3, x₃ L4, y L2
    int    _rows = 0;                       // longest shown list, at most MAX_ROWS
    int    _listRows = 0;                   // longest shown list
    int    _nx = 1;                         // x columns shown and used (1..3)
    uint32_t _seenRevision = 0;             // ListStore revision the fit was made from
    lv_timer_t* _saveTimer = nullptr;       // writes /lists.dat once the keypad is idle

    // ── Settings (/regression.dat) ───────────────────────────────────────
    bool _autoEnabled = true;
    bool _autoWarned = false;
    bool _showBand = true;
    bool _showResid = false;
    bool _prefsLoaded = false;

    // ── Navigation / editing state ───────────────────────────────────────
    Tab  _tab = Tab::DATA;
    bool _tabsFocused = false;
    bool _onHeader = false;                 // focus on a column head: its list
    int  _row = 0, _col = 0, _top = 0;     // _col is a display column (0.._nx)
    int  _pickFocus = 0, _pickTop = 0;      // list picker (Overlay::LISTS)
    bool _typing = false;
    char _buf[BUF_LEN + 1] = {};
    int  _len = 0;
    Overlay _overlayKind = Overlay::NONE;
    int  _menuFocus = 0;
    int  _listFocus = 0, _listTop = 0;
    int  _listOrder[NUM_CHOICES] = {};
    int  _listCount = 0;
    int  _pendingChoice = -1;               // choice waiting behind the Auto warning
    int  _trace = -1;                       // Graph: traced point (sorted order)
    int  _statsTop = 0;
    // Graph prediction entry: x (or x₁..x₃) typed on the Graph tab
    bool   _predicting = false;             // typing an x
    int    _predictVar = 0;
    double _predictX[RegressionEngine::MAX_X] = {};
    bool   _hasPrediction = false;
    double _predFit = 0, _predConf = 0, _predPred = 0;
    bool   _predIntervals = false;

    // ── Fit ──────────────────────────────────────────────────────────────
    int    _choice = 1;                     // AUTO or 1 + Model
    bool   _fitsDirty = true;
    bool _eqWide = false;                     // Graph header equation took the whole row
    lv_timer_t* _fitTimer = nullptr;          // idle fit for the Data tab's flag badges
    Result _fits[RegressionEngine::NUM_MODELS];
    int    _autoPick = -1;
    RegressionEngine::Sample _samples[MAX_ROWS];
    int    _sampleRow[MAX_ROWS] = {};       // table row of each sample
    int    _points = 0;                     // complete points used by the fit
    int    _incomplete = 0;                 // rows with some but not all values
    int    _excluded = 0;                   // complete rows with an excluded value
    Status _status = Status::FewPoints;
    RegressionEngine::Diagnostics _diag;
    bool   _hasDiag = false;
    RegressionEngine::PointInfo _pinfo[MAX_ROWS];
    double _coef[RegressionEngine::MAX_PARAMS] = {};   // snapped values shown to the user

    // Graph viewport (data units) and the samples sorted by x for tracing
    double _vx0 = 0, _vx1 = 1, _vy0 = 0, _vy1 = 1;
    double _ry = 1;                         // residual plot half-range
    int    _order[MAX_ROWS] = {};
    static constexpr int BAND_N = 48;
    double _band[4][BAND_N + 1] = {};       // conf lo/hi, pred lo/hi along x
    bool   _hasBand = false;

    // ── Views ────────────────────────────────────────────────────────────
    void showTab(Tab t);
    void rebuild();
    void clearBody();
    void refreshFooter();
    void invalidateAll();

    // ── Data tab ─────────────────────────────────────────────────────────
    int  storageCol(int displayCol) const { return displayCol < _nx ? displayCol : YCOL; }
    bool rowComplete(int r) const;
    bool rowEmpty(int r) const;
    bool rowFlagged(int r) const;
    void refreshTable();
    void startTyping(const char* initial);
    bool editBuffer(const KeyEvent& ev);
    void commitTyping();
    void cancelTyping();
    void moveFocus(int dr, int dc);
    void advance();
    void deleteRow(int row);
    void compactRow(int row);
    void sortRows();
    void clearData();
    void setColumns(int nx);
    void dataChanged();
    bool cellHas(int sc, int r) const;      // a number in that cell
    double cellValue(int sc, int r) const;
    bool rowMuted(int r) const;             // a shown value of the row is excluded
    int  shownLists(int out[4]) const;      // distinct lists of the shown columns
    int  textColumn() const;                // first shown column on a text list, or -1
    std::string shownListNames() const;     // "L1 and L2", "L1, L3 and L2"
    void syncFromStore();
    void toggleRowMute();
    void keyHeader(const KeyEvent& ev);
    void openListPicker();
    static void saveTimerCb(lv_timer_t* t);

    // ── Fit ──────────────────────────────────────────────────────────────
    void ensureFits();
    Model effectiveModel() const;
    const Result& current() const;
    void computeCurrent();
    vpam::NodePtr equationNode(bool general, int digits = 6, bool inlineFraction = false) const;
    int showEquation(int slot, int x, int y, int h, std::initializer_list<int> widths);
    void showGeneralForm(int x, int y, int w, int h);
    std::string selectorName() const;
    void scheduleFits();
    static void fitTimerCb(lv_timer_t* t);
    std::string equationText() const;
    void setChoice(int choice);
    void cycleChoice(int dir);
    std::string statusMessage() const;

    // ── Model tab ────────────────────────────────────────────────────────
    void buildModelTab();

    // ── Graph tab ────────────────────────────────────────────────────────
    void buildGraphTab();
    void computeViewport();
    void computeBand();
    void refreshGraphInfo();
    void commitPrediction();

    // ── Stats tab ────────────────────────────────────────────────────────
    struct StatLine;
    void buildStatsTab();
    int  statsLineCount() const;
    void buildStatsLines(std::vector<StatLine>& out) const;

    // ── Overlays ─────────────────────────────────────────────────────────
    void openOverlay(Overlay kind);
    void closeOverlay();
    void openModelList();
    void keyOverlay(const KeyEvent& ev);
    void menuActivate(int dir);

    // ── Settings ─────────────────────────────────────────────────────────
    void loadPrefs();
    void savePrefs() const;

    // ── Keys ─────────────────────────────────────────────────────────────
    void keyTabs(const KeyEvent& ev);
    void keyData(const KeyEvent& ev);
    void keyModel(const KeyEvent& ev);
    void keyGraph(const KeyEvent& ev);
    void keyStats(const KeyEvent& ev);
};
