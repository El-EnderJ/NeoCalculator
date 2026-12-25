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

// SequencesApp.h — sequences u, v and w (SEQUENCES-REVAMP-01,
// docs/SEQUENCES_REVAMP_01.md).
//
//   Define → editor (type, cases, formula, first index, initial terms)
//   Table  → full value | sum from a to b | send to a list | store
//   Graph  → terms | cobweb | phase plot
//
// The numbers come from numos::seq::Engine. A key press only asks for what the
// screen needs; a timer computes it in slices and the screen fills in, so any
// key works at any moment. BACK goes one step back and keeps what was typed.

#pragma once

#include <lvgl.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "SequencesModel.h"
#include "../input/KeyCodes.h"
#include "../math/CursorController.h"
#include "../math/seq/SeqBackend.h"
#include "../math/seq/SeqEngine.h"
#include "../ui/MathRenderer.h"
#include "../ui/StatusBar.h"

class SequencesApp {
public:
    SequencesApp();
    ~SequencesApp();

    void begin();
    void end();
    void load();
    void handleKey(const KeyEvent& ev);
    /// One step back; false when the app should close.
    bool navigateBack();
    bool isActive() const { return _screen != nullptr; }

    /// Emulator assert hook (assert_sequences <query>); read-only.
    bool debugCheck(const std::string& query, std::string& detail);

    // Draw callbacks (public for the LVGL trampolines).
    void drawPanel(lv_event_t* e);
    void drawFooter(lv_event_t* e);

private:
    using Value = numos::seq::Value;
    static constexpr int SEQS = numos::seq::SEQUENCES;
    static constexpr int ROWS = 7, COLUMNS = 3;            // of values on screen
    static constexpr int CANVASES = 10;
    static constexpr int POINTS = 300;

    enum class View : uint8_t { DEFINE, TABLE, GRAPH, EDIT, FULL, SUM, SEND };
    enum class Panel : uint8_t { NONE, MENU, START, INSERT, STORE };           // over the view
    enum class Item : uint8_t { EDIT, START, SHOW, CLEAR, PARTIAL, DIFF, DIFF2, RATIO, STEP, SUM, SEND, STORE,
                                TERMS, COBWEB, PHASE, JOIN, OVERLAY, VARY0, VARY1, FIT };
    enum class Quantity : uint8_t { N, TERM, SUM, DIFF, DIFF2, RATIO };
    enum class FieldKind : uint8_t { TYPE, CASES, RULE, CONDITION, FIRST, INITIAL };
    enum class Plot : uint8_t { TERMS, COBWEB, PHASE };
    struct Field { FieldKind kind; uint8_t index; };
    struct Column { int8_t seq; Quantity what; };
    struct Cell { std::string text; uint32_t color; bool small; };
    struct Box { int x1, y1, x2, y2; };
    struct Settings {                                      // kept in the file
        uint8_t columns = 0;                               // bits: S, Δ, Δ², ratio
        uint8_t exact = 1, join = 0, overlay = 0;
        uint8_t plot = 0, selected = 0, phase = 0, spare = 0;
        int32_t start = 0, step = 1;
    };
    struct Series { std::vector<int16_t, cas::PSRAMAllocator<int16_t>> x, y; bool sum = false; int8_t seq = 0; };

    // ── Document ────────────────────────────────────────────────────────────
    numos::seqapp::Written& now() { return _w[_seq]; }
    void loadState();
    void saveState();
    void markChanged();
    void define(int seq);                                  // text → engine, with everything that uses it
    void defineAll();
    bool shown(int seq) const;                             // defined, correct and visible
    int shownCount() const;

    // ── Screen ──────────────────────────────────────────────────────────────
    void show(View v);
    void refresh(bool computing = true);                   // rebuild what is on screen from the known terms
    void work();                                           // one slice
    bool waiting() const { return _slow && !_halted && _engine && _engine->busy(); }   // each term takes a while
    bool haltIfStopped();                                  // AC or BACK during a term: nothing more is computed until another key
    bool _halted = false;
    bool compute();                                        // the slice itself; true while there is more
    static void workCb(lv_timer_t* t);
    static void saveCb(lv_timer_t* t);
    void verify();                                         // a few terms again through Calculation
    std::string hint() const;
    void hideCanvases();
    void place(int canvas, vpam::NodeRow* row, int x1, int y, int x2, int h, bool cursor);
    void openPanel(Panel p);
    void closePanel();
    void drawOverlay(lv_layer_t* layer, int top);
    std::string firstTerms(int seq, int px, int width);    // "1, −0.5, −2.75, …"
    void prepare();                                        // the part of refresh() that asks for values

    // ── Define and editor (SequencesApp.cpp, SequencesEditor.cpp) ───────────
    void keyDefine(const KeyEvent& ev);
    std::string cardNote(int seq) const;
    int cardRight(int seq) const;
    void refreshDefine();
    void drawDefine(lv_layer_t* layer, int top);
    void openEditor(int seq);
    void refreshEditor();
    void drawEditor(lv_layer_t* layer, int top);
    void keyEditor(const KeyEvent& ev);
    bool editKey(const KeyEvent& ev);                      // a key inside a formula
    void setBranches(int count);
    void textChanged();
    std::vector<Field> fields() const;
    Field field() const { return fields()[static_cast<size_t>(_field)]; }
    Box box(const Field& f) const;                         // where it is, for its frame and its canvas
    int labelRight() const;                                // the end of "uₙ₊₁ ="
    vpam::NodePtr* activeTree();                           // null for the type, the cases and the first index
    void setField(int index, bool atStart = false);
    int firstProblem(std::string& text) const;             // the field to fix, −1 when there is none
    void insertTerm(char letter, int shift);
    void insertSum(char letter);
    void insertAny(char letter);                           // u( )
    bool wrapTerm(KeyCode code);                           // uₙ, u(…) and S(…) under a power, a bar or !
    char indexLetter() const;                              // what the X key means at the cursor
    struct Insert { char letter; int8_t shift; uint8_t kind; };                // kind 0 term, 1 partial sum, 2 any index
    int quickInserts(Insert out[4]) const;                 // SHIFT + 1…4
    void insert(const Insert& i);
    static std::string insertName(const Insert& i);
    std::string problemText(int seq) const;

    // ── Table (SequencesTable.cpp) ──────────────────────────────────────────
    void keyTable(const KeyEvent& ev);
    void refreshTable();
    void drawTable(lv_layer_t* layer, int top);
    std::vector<Column> columns() const;
    Column column() const;
    bool quantity(const Column& c, int32_t n, Value& out); // false: not known yet
    static std::string quantityName(const Column& c, int32_t n);
    static std::string columnTitle(const Column& c);
    std::string reasonText(const Value& v) const;
    Cell cell(const Column& c, int32_t n, int px, int width);
    int32_t rowIndex(int row) const;
    int indexWidth() const;                                // of the n column
    int valueWidth() const { return (312 - indexWidth()) / COLUMNS; }
    void refreshFull();
    void moveRow(int by);
    void goTo(int32_t n);
    int32_t lowest() const;                                // the smallest first index shown
    void drawFull(lv_layer_t* layer, int top);
    void keySum(const KeyEvent& ev);
    void refreshSum();
    void drawSum(lv_layer_t* layer, int top);
    void keySend(const KeyEvent& ev);
    void drawSend(lv_layer_t* layer, int top);
    void send();
    bool storable(Value& v, std::string& name);            // what STO keeps now
    void store(int place);
    bool typeNumber(const KeyEvent& ev, int32_t& target, int32_t lo, int32_t hi);   // whole numbers

    // ── Graph (SequencesGraph.cpp) ──────────────────────────────────────────
    void keyGraph(const KeyEvent& ev);
    void refreshGraph();
    void refreshTerms();
    void refreshCobweb();
    void refreshPhase();
    void drawGraph(lv_layer_t* layer, int top);
    bool cobwebAllowed(std::string& why) const;
    void phasePair(int& a, int& b) const;
    void startVary(int which);
    void stopVary(bool keep);
    void nudge(int direction);
    void zoom(double factor);
    void reveal(double x, double y);                       // moves the window until the point is inside
    void setWindow(double x0, double x1, double y0, double y1);
    int px(double x) const;
    int py(double y) const;

    // ── Overlays ────────────────────────────────────────────────────────────
    std::vector<Item> items() const;
    std::string itemText(Item i) const;
    void keyMenu(const KeyEvent& ev);
    void choose(Item i);
    void keyStart(const KeyEvent& ev);
    void keyInsert(const KeyEvent& ev);
    void keyStore(const KeyEvent& ev);
    void keyTabs(const KeyEvent& ev);

    // ── State ───────────────────────────────────────────────────────────────
    numos::seqapp::Written _w[SEQS];
    Settings _set;
    numos::seq::CalculationBackend _backend;
    std::unique_ptr<numos::seq::Engine> _engine;
    bool _loaded = false, _changed = false;
    View _view = View::DEFINE, _from = View::TABLE;
    Panel _over = Panel::NONE;
    bool _tabs = false;                                    // the focus is on the tab row
    int _seq = 0;                                          // the card, and the sequence of the graph
    int _row = 0;                                          // of an overlay
    bool _confirm = false;                                 // the next EXE replaces data
    std::string _notice;
    uint8_t _toVerify = 0, _verifyStep = 0;                // bit per sequence
    bool _slow = false;                                    // the last call to Calculation was long, or nobody knows yet
    bool _drawn = false;                                   // the footer, since the last refresh

    int _field = 0;
    vpam::CursorController _cursor;
    std::string _message;                                  // under the formula: the problem or the first terms
    bool _problem = false;

    int32_t _n = 0;                                        // the index shared by the table and the graph
    int _top = 0;                                          // row of the cursor, 0…ROWS−1
    int _col = 1, _firstCol = 1;
    std::vector<Cell> _cells;                              // ROWS × (1 + COLUMNS)
    std::string _detail[2];
    bool _detailMuted = false;
    std::string _typed;                                    // a number being written
    bool _typing = false, _typingStep = false;
    std::vector<std::string> _full;
    std::string _fullTitle;
    int _fullPx = 12;

    int32_t _sumA = 0, _sumB = 10;
    int _line = 0;                                         // of a form
    vpam::NodePtr _sumNode, _cardNode[SEQS];
    Column _sendColumn{0, Quantity::TERM};
    int32_t _sendFrom = 0, _sendRows = 20;
    int _sendList = 0;
    bool _sending = false;                                 // waiting for the terms

    double _x0 = 0, _x1 = 20, _y0 = 0, _y1 = 1;            // the window
    bool _windowReady = false, _fitOne = false, _frozen = false;
    bool _autoY = true, _fitY = false;                     // the window follows the values; it has to
    int32_t _g0 = 0, _g1 = 20;                             // indices on screen
    std::vector<Series> _series;
    std::vector<int16_t, cas::PSRAMAllocator<int16_t>> _curve;                 // f(x), one y per pixel
    int _curveDone = 0;
    std::string _info, _graphNote;
    int _markX = -1, _markY = -1;
    int8_t _vary = -1;                                     // which initial term moves with the arrows
    double _varyValue = 0, _varyStep = 1;

    // ── LVGL ────────────────────────────────────────────────────────────────
    lv_obj_t *_screen = nullptr, *_panel = nullptr, *_footer = nullptr;
    lv_timer_t *_workTimer = nullptr, *_saveTimer = nullptr;
    uint32_t _lastDraw = 0;
    ui::StatusBar _statusBar;
    vpam::MathCanvas _canvas[CANVASES];
};
