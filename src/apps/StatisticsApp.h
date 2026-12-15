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
 * StatisticsApp.h — Statistics (STATISTICS-REVAMP-01, phase 1A-1).
 *
 * The data lives in the shared ListStore (L1…L20), so Regression and the other
 * data apps see the same lists. Tabs:
 *   Data  — a spreadsheet of the lists: 4 lists and 7 rows on screen, the
 *           header and row numbers frozen, whole-column horizontal scroll.
 *           Type a number, EXE stores it and moves down; AC blanks a cell;
 *           FORMAT excludes / includes a value without deleting it. A detail
 *           line shows the focused value in full.
 *   Stats — every one-variable summary of the chosen list (and optional
 *           frequency list), with how many blank or excluded rows were skipped.
 *
 * TOOLS opens the menu (rows, clearing, dataset). UP from the first row
 * focuses the tab strip; SHIFT+1 / SHIFT+2 open the tabs directly. BACK goes
 * exactly one step back. Text follows the system language (English, Spanish).
 */

#pragma once

#include <lvgl.h>
#include <string>
#include "../ui/StatusBar.h"
#include "../input/KeyCodes.h"
#include "../math/stats/StatsDescriptive.h"

class StatisticsApp {
public:
    StatisticsApp();
    ~StatisticsApp();

    void begin();
    void end();
    void load();
    void handleKey(const KeyEvent& ev);
    /** One step back. False only on the Data table, where the caller leaves the app. */
    bool navigateBack();
    bool isActive() const { return _screen != nullptr; }

    /** Read-only emulator assertions, e.g. "cell 1 3 2.5", "stat mean 4", "focus 2 1". */
    bool debugCheck(const std::string& query, std::string& detail);

    // Draw callbacks (LV_EVENT_DRAW_MAIN_END): each panel is one object painted
    // from member state, so a 1000-row list costs no LVGL objects at all.
    void drawTabs(lv_event_t* e);
    void drawTable(lv_event_t* e);
    void drawStats(lv_event_t* e);
    void drawOverlay(lv_event_t* e);

private:
    enum class Tab : uint8_t { DATA = 0, STATS = 1 };
    static constexpr int NUM_TABS = 2;
    enum class Overlay : uint8_t { NONE, MENU, CONFIRM_CLEAR_ALL, DATASET };

    static constexpr int VISIBLE_COLS = 4;
    static constexpr int VISIBLE_ROWS = 7;
    static constexpr int BUF_LEN = 16;

    // ── LVGL objects (owned by _screen) ──────────────────────────────────
    lv_obj_t*     _screen = nullptr;
    ui::StatusBar _statusBar;
    lv_obj_t*     _tabStrip = nullptr;
    lv_obj_t*     _table = nullptr;     // Data tab
    lv_obj_t*     _stats = nullptr;     // Stats tab
    lv_obj_t*     _overlay = nullptr;
    lv_obj_t*     _footer = nullptr;
    lv_timer_t*   _saveTimer = nullptr;

    // ── Navigation / editing ─────────────────────────────────────────────
    Tab  _tab = Tab::DATA;
    bool _tabsFocused = false;
    int  _list = 0, _row = 0;           // focused cell (0-based)
    int  _left = 0, _top = 0;           // first visible list / row
    bool _typing = false;
    char _buf[BUF_LEN + 1] = {};
    int  _len = 0;
    Overlay _overlayKind = Overlay::NONE;
    int  _menuFocus = 0;
    int  _statsTop = 0;

    // ── Dataset analysed by the Stats tab ────────────────────────────────
    int _valuesList = 0;                // L1
    int _freqList = -1;                 // none
    int _datasetFocus = 0;              // overlay row

    // ── Summary cache (keyed by the store revision and the dataset) ──────
    enum class SumStatus : uint8_t { OK, EMPTY, BAD_FREQUENCY };
    numos::stats::Summary _sum;
    SumStatus _sumStatus = SumStatus::EMPTY;
    int  _skipped = 0, _excluded = 0, _badRow = -1;
    uint32_t _sumRevision = 0;
    int  _sumValues = -2, _sumFreq = -2;

    // ── Views ────────────────────────────────────────────────────────────
    void showTab(Tab t);
    void refreshFooter();
    void invalidateAll();
    void scrollIntoView();
    int  shownRows() const;

    // ── Data tab ─────────────────────────────────────────────────────────
    void startTyping(const char* initial);
    bool editBuffer(const KeyEvent& ev);
    void commitTyping();
    void cancelTyping();
    void moveFocus(int dRow, int dList);
    void dataChanged();
    static void saveTimerCb(lv_timer_t* t);

    // ── Stats ────────────────────────────────────────────────────────────
    void ensureSummary();
    struct Line;
    int  buildLines(Line* out, int max);

    // ── Overlays ─────────────────────────────────────────────────────────
    void openOverlay(Overlay kind);
    void closeOverlay();
    int  menuCount() const;
    void menuActivate();
    void keyOverlay(const KeyEvent& ev);

    // ── Keys ─────────────────────────────────────────────────────────────
    void keyTabs(const KeyEvent& ev);
    void keyData(const KeyEvent& ev);
    void keyStats(const KeyEvent& ev);
};
