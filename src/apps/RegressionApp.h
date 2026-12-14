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
 * REGRESSION-APP-REVAMP-01. Three tabs on one screen:
 *   Data     — x/y table with a visible focus cell. Type a value, EXE moves
 *              on (x → y → next point); a new row always waits at the end.
 *   Equation — model chips (Linear / Quadratic), the fitted equation typeset
 *              by MathCanvas with no "1x", "x^1", "+ −" or zero terms, and
 *              the coefficients with r / r².
 *   Graph    — scatter + fitted curve on a nice-step grid with tick labels;
 *              LEFT/RIGHT trace the data points.
 *
 * UP from the top of a tab focuses the tab strip; LEFT/RIGHT there switch
 * tabs (SHIFT+1 / SHIFT+2 still work). EXE switches the model on Equation and
 * Graph. BACK goes exactly one step back (navigateBack()).
 *
 * Data lives in the app object and persists across app sessions. The table
 * rows are created once per session and the Equation/Graph content once per
 * tab change or model change, never per key.
 */

#pragma once

#include <lvgl.h>
#include <string>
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
    /** Current fit model (read-only; emulator assertions). */
    RegressionEngine::Model model() const { return _model; }

    /** Read-only emulator assertions, e.g. "tab equation", "points 4",
     *  "equation y=5x-5", "cell 0 1 4", "focus 1 0", "typing -2.5",
     *  "status few-points", "tabs-focused 1", "trace 2", "rows 5". */
    bool debugCheck(const std::string& query, std::string& detail) const;

    // Draw callbacks (LV_EVENT_DRAW_MAIN_END). WHY: the tab strip, the table
    // and the model chips are painted from member state into one object each,
    // instead of ~50 labels/boxes with local styles that would not fit the
    // 64 KB LVGL pool next to the launcher.
    void drawPlot(lv_event_t* e);
    void drawTabs(lv_event_t* e);
    void drawTable(lv_event_t* e);
    void drawChips(lv_event_t* e);

private:
    enum class Tab : uint8_t { DATA = 0, EQUATION = 1, GRAPH = 2 };
    static constexpr int NUM_TABS = 3;
    static constexpr int MAX_ROWS = 20;
    static constexpr int VISIBLE_ROWS = 7;
    static constexpr int BUF_LEN = 12;

    /** Why there is no equation (OK when there is one). */
    enum class Status : uint8_t { OK, FewPoints, SameX, Failed };

    // ── LVGL objects (owned by _screen) ──────────────────────────────────
    lv_obj_t*     _screen = nullptr;
    ui::StatusBar _statusBar;
    lv_obj_t*     _tabStrip = nullptr;     // drawn: three tabs + underline + rule
    lv_obj_t*     _footer   = nullptr;
    lv_obj_t*     _dataPanel = nullptr;    // drawn: the whole table

    // Equation / Graph tabs (content rebuilt when shown or when the model changes)
    lv_obj_t*     _body = nullptr;
    lv_obj_t*     _chips = nullptr;        // drawn: Linear / Quadratic
    lv_obj_t*     _plot = nullptr;
    lv_obj_t*     _info = nullptr;
    static constexpr int NUM_CANVASES = 5;  // equation + up to 4 statistics
    vpam::MathCanvas _canvas[NUM_CANVASES];
    vpam::NodePtr    _node[NUM_CANVASES];

    // ── Data (persists across app sessions) ──────────────────────────────
    double _x[MAX_ROWS] = {};
    double _y[MAX_ROWS] = {};
    bool   _hasX[MAX_ROWS] = {};
    bool   _hasY[MAX_ROWS] = {};
    int    _rows = 0;                       // rows holding at least one value

    // ── Navigation / editing state ───────────────────────────────────────
    Tab  _tab = Tab::DATA;
    bool _tabsFocused = false;
    int  _row = 0, _col = 0, _top = 0;
    bool _typing = false;
    char _buf[BUF_LEN + 1] = {};
    int  _len = 0;
    bool _confirmClear = false;             // TOOLS on Data: "Clear all data?"
    int  _trace = -1;                       // Graph: traced point (sorted order)

    // ── Fit ──────────────────────────────────────────────────────────────
    RegressionEngine::Model  _model = RegressionEngine::Model::LINEAR;
    RegressionEngine::Result _result{};
    Status _status = Status::FewPoints;
    int    _points = 0;                     // complete points used by the fit
    int    _incomplete = 0;                 // rows with only x or only y
    double _coef[3] = {};                   // snapped a, b, c shown to the user
    double _r = 0.0;                        // linear correlation coefficient

    // Graph viewport (data units) and the points sorted by x for tracing
    double _vx0 = 0, _vx1 = 1, _vy0 = 0, _vy1 = 1;
    int    _order[MAX_ROWS] = {};

    // ── Views ────────────────────────────────────────────────────────────
    void showTab(Tab t);
    void styleTabs();
    void clearBody();
    void refreshFooter();

    // ── Data tab ─────────────────────────────────────────────────────────
    void refreshTable();
    void startTyping(const char* initial);
    void refreshTypingCell();
    void commitTyping();
    void cancelTyping();
    void moveFocus(int dr, int dc);
    void advance();
    void deleteRow(int row);
    void compact();
    void openClear();
    void closeClear(bool apply);
    bool rowComplete(int i) const { return _hasX[i] && _hasY[i]; }

    // ── Fit / Equation tab ───────────────────────────────────────────────
    void recompute();
    void buildEquationTab();
    vpam::NodePtr equationNode() const;
    std::string equationText() const;
    void toggleModel();

    // ── Graph tab ────────────────────────────────────────────────────────
    void buildGraphTab();
    void computeViewport();
    void refreshGraphInfo();

    // ── Keys ─────────────────────────────────────────────────────────────
    void keyTabs(const KeyEvent& ev);
    void keyData(const KeyEvent& ev);
    void keyEquation(const KeyEvent& ev);
    void keyGraph(const KeyEvent& ev);
};
