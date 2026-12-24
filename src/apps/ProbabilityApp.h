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
//                   TOOLS: a missing parameter, approximations, aX + bY, store,
//                   data and random samples (ProbabilitySample.cpp)
//   Multinomial: several outcomes at once (ProbabilityMultinomial.cpp)
//   Events → two events | tree | Bayes | counting (ProbabilityEvents.cpp)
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
#include "../math/stats/StatsCounting.h"
#include "../math/stats/StatsEvents.h"
#include "../math/stats/StatsPlots.h"
#include "../math/stats/StatsProbability.h"
#include <iosfwd>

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
    static constexpr int TABLE_ROWS = 7;

    enum class View : uint8_t { LIST, PARAMS, CALC, INVERSE, TABLE, DETAILS, FIND, APPROX, SUM, DATA, SAMPLE, MULTI, EVENTS, TREE, BAYES, COUNT, ALL };
    enum class Tail : uint8_t { LEFT, RIGHT, CENTRAL, OUTER };
    static constexpr int TAILS = 4;
    enum class Focus : uint8_t { TABS, ASK, BOUND };   // from top to bottom; LEFT and RIGHT act on it. TABS is the method in APPROX
    enum class MenuItem : uint8_t { PARAMS, LIST, CALC, FIND, APPROX, SUM, STORE, USE, ALL, BRANCHES, MORE, FEWER, DATA, SAMPLE };
    static constexpr int MAX_MENU = 7;
    enum FindField : int { F_FIRST, F_SECOND, F_X, F_P };      // the parameters, the bound and its probability
    struct FindShape {                        // what one mode of a missing parameter asks for
        int param;                            // the unknown one: 0 or 1
        bool right;                           // from P(X ≥ x), else P(X ≤ x)
        bool trials;                          // the fewest trials that reach the probability
        int fields[3], count;                 // on screen, from top to bottom
    };
    enum Bound : int { K, A, B };             // the bound of one-sided questions; the ends of an interval

    // Everything remembered about one distribution (kept in /probability.dat).
    struct Law {
        Entry par[3];
        Entry bound[3];
        Entry p;
        uint8_t question = 0;                 // index into the questions of its type
        uint8_t tail = 0;
        uint8_t ownBounds = 0;                // the user chose them: a new parameter keeps them
        uint8_t method = 0;                   // the approximation, an index into its methods
        // Added in version 3 of the file: only at the end, older files are read as a prefix.
        Entry alpha;                          // the probability of the two outer tails
    };
    struct Saved;
    // Everything remembered about events, saved after the distributions.
    struct Events {
        Entry p[2];                           // P(A), P(B)
        Entry known[4];                       // the third fact, one entry per kind of number
        Entry prior[2];                       // the tree: P(A₁), P(A₂)
        Entry given[3];                       // P(B | Aᵢ)
        uint8_t fact = 0;                     // EventFact
        uint8_t source = 0;                   // the number that was typed: the others follow from it
        uint8_t question = 0;                 // EventQuestion
        uint8_t branches = 3;
        uint8_t branch = 0;                   // Bayes: P(Aᵢ | B), then P(Aᵢ | not B)
        uint8_t selected = 0;                 // the last choice in the list: 1 Events, 2 Multinomial, 0 a distribution
        uint8_t reserved[2] = {};
        // Added in version 4 of the file: only at the end.
        Entry n, k;                           // counting
        uint8_t counted = 0;                  // CountKind: the chosen line
        uint8_t spare[3] = {};
        // Added in version 5 of the file: the multinomial.
        Entry p_[numos::stats::MAX_CATEGORIES - 1];   // the last one is what these leave
        Entry x_[numos::stats::MAX_CATEGORIES];
        uint8_t outcomes = 3;
        uint8_t spare2[3] = {};
        // Added in version 6 of the file: a random sample.
        Entry size, seed;
        uint8_t spare3[2] = {};
    };

    // ── State ───────────────────────────────────────────────────────────────
    std::vector<Law, cas::PSRAMAllocator<Law>> _laws;   // one per distribution, allocated once
    std::vector<Events, cas::PSRAMAllocator<Events>> _events;   // one
    int _kind = static_cast<int>(Kind::NORMAL);
    View _view = View::LIST;
    Focus _focus = Focus::ASK;
    int _row = 0;                             // Parameters: the field
    int _end = 0;                             // Calculate: which end of an interval
    bool _typing = false;
    Entry _backup;                            // what the field held before typing
    Entry _goto;                              // Table: the value to go to
    bool _menuOpen = false;
    int _menuRow = 0;
    bool _storing = false;                    // the menu lists the places to store in
    int _storeWhich = 0;                      // a or b of a central interval
    std::string _notice;                      // "0.128 → A" in the footer until the next key
    View _from = View::CALC;                  // where BACK goes from a detour()
    // A missing parameter: not saved, it starts from the current distribution.
    Entry _find[4];                           // [FindField]
    int _findKind = -1;                       // the distribution they belong to
    EntryError _findError[4] = {};
    double _findValue[4] = {};
    uint8_t _findMode = 0;
    int _findRow = 0;
    numos::stats::SolveResult1 _solved;
    numos::stats::SolveTrials _trials;
    numos::stats::Approximation _approx;
    // aX + bY: X is the current distribution, Y another of its family. Not saved.
    Entry _sum[4];                            // a, b and the parameters of Y
    int _sumKind = -1;                        // the distribution they belong to
    EntryError _sumError[4] = {};
    numos::stats::ProbCheck _sumCheck;        // of Y
    double _sumValue[2] = {};                 // a, b
    int _sumRow = 0;
    bool _sumOk = false;
    numos::stats::SumOfTwo _sumLaw;
    int _countRow = 0;                        // n, k, the list
    EntryError _countError[2] = {};
    double _countValue[2] = {};
    numos::stats::Count _counts[numos::stats::COUNT_KINDS];
    bool _countOk = false;
    int _eventRow = 0, _treeRow = 0;          // the field: P(A), P(B), fact; P(A₁), P(A₂), P(B | Aᵢ)
    EntryError _eventError[3] = {}, _treeError[5] = {};
    numos::stats::TwoEvents _two;
    numos::stats::EventTree _tree;
    bool _twoOk = false, _treeOk = false;
    int _cell = 0;                            // multinomial: 2i for pᵢ, 2i + 1 for xᵢ
    EntryError _cellError[2 * numos::stats::MAX_CATEGORIES] = {};
    numos::stats::Multinomial _multi;
    numos::stats::Count _orders;
    bool _multiOk = false;
    // A list of Statistics beside the distribution, and random samples for one.
    int _list = -1;                           // the one shown; -1: none has numbers
    double _dataN = 0, _dataMean = 0, _dataSd = 0;
    int _outside = 0;                         // values beyond the graph
    numos::stats::Histogram _histogram;
    bool _dataReady = false;                  // the heights of the graph: bars in _height, the distribution in _second
    int _levels = 0;                          // one per bin of a discrete distribution; 0: a curve
    int _sampleRow = 0;                       // how many, the list, the seed, the action
    int _target = -1;                         // the list to fill
    EntryError _sampleError[2] = {};          // how many, the seed
    double _sampleValue[2] = {};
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
    uint8_t _second[GRAPH_W / 2] = {};        // the approximation over the bars or the curve
    int _curveMethod = -1;                    // whose heights those are; -1: none

    // Table: a grid x = origin + i·step and the rows on screen.
    struct TableRow { double x, mass, lower; bool valid; };
    TableRow _rows[TABLE_ROWS] = {};
    double _origin = 0, _step = 1;
    int32_t _top = 0, _sel = 0, _first = 0, _last = 0;
    bool _tableReady = false;

    int _page = 0;                            // Details: numbers, formula
    bool _tight = false;                      // a long question: only the letter of the distribution beside it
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
    bool asking() const { return _view == View::CALC || _view == View::APPROX; }
    bool normalLaw() const { return _kind == static_cast<int>(Kind::NORMAL); }
    bool binomialLaw() const { return _kind == static_cast<int>(Kind::BINOMIAL); }
    // Missing parameter: which, from what, and the answer.
    static int findModes(int kind);           // 0: nothing to find
    static FindShape findShape(int kind, int mode);
    FindShape finding() const { return findShape(_kind, _findMode); }
    void openFind();
    void solveMissing();
    std::string findProblem() const;          // empty when there is an answer
    double findAnswer() const { return finding().trials ? _trials.n : _solved.value; }
    void useFound();
    // aX + bY
    static bool canSum(int kind) { return kind == static_cast<int>(Kind::NORMAL) || kind == static_cast<int>(Kind::BINOMIAL) || kind == static_cast<int>(Kind::POISSON); }
    int sumFields() const { return 2 + numos::stats::probParams(static_cast<Kind>(_kind)); }
    void openSum();
    void recomputeSum();
    void useSum();
    std::string sumName() const;              // 3X − 2Y
    std::string sumTitle(int digits) const;   // N(170, 25)
    std::string sumError() const;
    // The number that STO sends to another app.
    bool storable(double& v) const;
    void openStore();
    void store(int place);                    // 0 = Ans, 1…6 = A…F
    void setDefaults();
    void readModel();
    void autoBounds();
    bool skewed() const { return _model.kind >= Kind::GAMMA; }   // placed by their quantiles, not mean and deviation
    double middle(double p) const { return p <= 0.5 ? numos::stats::probInverseLeft(_model, p).hi : numos::stats::probInverseRight(_model, 1 - p).lo; }
    void recompute();
    // Inverse: the probability in use, and what the two outer tails look like.
    Tail tail() const { return static_cast<Tail>(law().tail); }
    const Entry& inverseEntry() const { return tail() == Tail::OUTER ? law().alpha : law().p; }
    bool symmetric() const;                   // about 0: P(|X| ≥ x) has one answer
    bool twoValues() const { return tail() == Tail::CENTRAL || (tail() == Tail::OUTER && !symmetric()); }
    // Approximations of this distribution.
    static int approxMethods(int kind);
    numos::stats::ApproxMethod approxMethod() const;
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
    // Events
    bool eventsView() const { return _view >= View::EVENTS; }
    bool onEvents() const { return !_events.empty() && _events[0].selected == 1; }
    bool onMulti() const { return !_events.empty() && _events[0].selected == 2; }
    bool onLaw() const { return !onEvents() && !onMulti(); }
    bool onSecondPage() const { return onMulti() || (onLaw() && _kind >= static_cast<int>(Kind::GAMMA)); }
    // Views where a wrong value stays in its field with the error beside it.
    bool formView() const { return _view == View::PARAMS || _view == View::FIND || _view == View::SUM || _view == View::SAMPLE || _view == View::MULTI || _view == View::EVENTS || _view == View::TREE || _view == View::COUNT; }
    // Reached from TOOLS, over the tab it was opened from.
    static bool detour(View v) { return v == View::FIND || v == View::APPROX || v == View::SUM || v == View::DATA || v == View::SAMPLE; }
    void openEvents(View v, Focus focus = Focus::ASK);
    void recomputeEvents();
    Entry* eventEntry();                      // null when nothing can be typed
    void eventEntryChanged();
    void changeFact(int direction);
    void toggleBranches();
    bool eventResult(double& v) const;
    std::string eventError() const;           // of the first wrong field; empty when all is fine
    std::string treeError() const;
    std::string countError() const;
    // Data and random samples
    void openData();
    void prepareData();                       // the numbers and the bins; the heights follow from the timer
    void computeHeights();
    void changeList(int direction);
    bool dataFit(numos::stats::ProbModel& fit) const;   // this distribution with the parameters of the list
    void useData();
    void openSample();
    Entry* sampleEntry();                     // null: the list and the action
    void recomputeSample();
    std::string sampleError(int* row = nullptr) const;
    void fillList();
    void keyData(const KeyEvent& ev);
    void keySample(const KeyEvent& ev);
    void drawData(lv_layer_t* layer, int X, int Y);
    void drawSample(lv_layer_t* layer, int X, int Y);
    bool debugData(std::istream& in, std::string& detail);
    // Multinomial
    Entry* multiEntry();                      // null: the last probability is computed
    void recomputeMulti();
    void changeOutcomes(int by);
    std::string multiError(int& cell) const;  // the first problem and its cell
    void keyMulti(const KeyEvent& ev);
    void drawMulti(lv_layer_t* layer, int X, int Y);
    bool debugMulti(std::istream& in, std::string& detail);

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
    bool openTab(View v, Focus focus = Focus::ASK);
    void setFocus(Focus f, int end = 0);
    View tab() const;                         // the tab a view belongs to
    void startTyping(bool keep);
    bool stopTyping(bool accept);
    bool typeKey(const KeyEvent& ev);
    void entryChanged();
    void keyTabs(const KeyEvent& ev);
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
    void keyFind(const KeyEvent& ev);
    void keyStore(const KeyEvent& ev);
    void keyEvents(const KeyEvent& ev);
    void keyTree(const KeyEvent& ev);
    void keyBayes(const KeyEvent& ev);
    void keyCount(const KeyEvent& ev);
    void keySum(const KeyEvent& ev);
    const char* eventsHint() const;

    // ── Drawing (panel coordinates) ─────────────────────────────────────────
    void drawTabs(lv_layer_t* layer, int X, int Y);
    std::string pillText() const;
    int pillWidth() const;
    int askLeft() const;                      // where the question may start, after the pill
    void drawHead(lv_layer_t* layer, int X, int Y, const std::string& right);
    void drawField(lv_layer_t* layer, int X, int y, const std::string& symbol, const char* meaning, const Entry& e,
                   bool focus, bool wrong);
    void drawList(lv_layer_t* layer, int X, int Y);
    void drawParams(lv_layer_t* layer, int X, int Y);
    void drawGraph(lv_layer_t* layer, int X, int Y);
    void drawAxis(lv_layer_t* layer, int X, int Y, int x0, double scale);   // labels: v is at x0 + (v − _lo)·scale
    void drawAnswer(lv_layer_t* layer, int X, int Y);
    void drawInverse(lv_layer_t* layer, int X, int Y);
    void drawTable(lv_layer_t* layer, int X, int Y);
    void drawDetails(lv_layer_t* layer, int X, int Y);
    void drawFind(lv_layer_t* layer, int X, int Y);
    void drawApprox(lv_layer_t* layer, int X, int Y);
    void drawSteps(lv_layer_t* layer, int X, int Y);
    void drawSum(lv_layer_t* layer, int X, int Y);
    void drawEvents(lv_layer_t* layer, int X, int Y);
    void drawTwoEvents(lv_layer_t* layer, int X, int Y);
    void drawVenn(lv_layer_t* layer, int X, int Y);
    void drawTree(lv_layer_t* layer, int X, int Y);
    void drawBayes(lv_layer_t* layer, int X, int Y);
    void drawCount(lv_layer_t* layer, int X, int Y);
    void drawAll(lv_layer_t* layer, int X, int Y);
    void drawEventAsk(lv_layer_t* layer, int X, int Y, const std::string& name, bool typeset);
    void drawEventAnswer(lv_layer_t* layer, int X, int Y, double v);
    bool debugEvents(std::istream& in, std::string& detail);
    std::string fieldError(int index) const;
    static std::string checkText(const numos::stats::ProbCheck& c);
    std::string modelTitle() const;

    // ── Storage ─────────────────────────────────────────────────────────────
    void loadState();
    void saveState();
    void markChanged();
    static void curveTimerCb(lv_timer_t* t);
    static void saveTimerCb(lv_timer_t* t);
};
