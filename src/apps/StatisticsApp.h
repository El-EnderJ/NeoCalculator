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
 * StatisticsApp.h — Statistics (STATISTICS-REVAMP-01, phase 1A).
 *
 * The data lives in the shared ListStore (L1…L20), so Regression and the other
 * data apps see the same lists. Tabs:
 *   Data  — a spreadsheet of the lists: 4 lists and 7 rows on screen, the
 *           header and row numbers frozen, whole-column horizontal scroll.
 *           Type a number, EXE stores it and moves down; AC blanks a cell;
 *           FORMAT excludes / includes a value without deleting it. A detail
 *           line shows the focused value in full. A list holds numbers or
 *           text labels (typing a letter into an empty list makes it a text
 *           list). UP from the first row focuses the list's name: EXE there
 *           opens the list menu (rename, fill with a formula, sort, kind,
 *           clear).
 *   Stats — every one-variable summary of the chosen list (and optional
 *           frequency list), with how many blank or excluded rows were
 *           skipped; for a text list, the count and share of each label.
 *   Graph — the same dataset drawn: histogram (bins, start, count or %,
 *           frequency polygon), box plot (1.5 × IQR outliers or min-max
 *           whiskers; one box per group, up to 4), dot plot, and a bar chart
 *           for a text list. ←→ trace the bins, box parts, dots or bars; EXE
 *           picks the graph, TOOLS its options.
 *   Tests — confidence intervals and hypothesis tests (StatisticsTestsTab.cpp):
 *           EXE picks the test, TOOLS its inputs (lists or typed numbers),
 *           ←→ the alternative; the result shows the sampling distribution
 *           with the p-value shaded and the critical values dashed.
 *
 * TOOLS opens the cell menu (Data) or the dataset (Stats). UP from a list
 * name focuses the tab strip; SHIFT+1 / SHIFT+2 open the tabs directly. BACK
 * goes exactly one step back. Text follows the system language.
 */

#pragma once

#include <lvgl.h>
#include <cmath>
#include <string>
#include <vector>
#include "../ui/StatusBar.h"
#include "../input/KeyCodes.h"
#include "../math/stats/StatsDescriptive.h"
#include "../math/stats/ListFormula.h"
#include "../math/stats/StatsPlots.h"
#include "../math/stats/StatsTests.h"
#include "../math/stats/StatsInference.h"
#include "../math/stats/StatsAnova.h"
#include "../math/stats/StatsNonParam.h"
#include "../math/stats/StatsPower.h"
#include "../math/stats/StatsRandom.h"
#include "../math/cas/PSRAMAllocator.h"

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
    void drawGraph(lv_event_t* e);
    void drawTests(lv_event_t* e);

    // One line of the Stats and Tests tabs.
    struct Line {
        // CELLS_HEAD / CELLS: a label and `cols` (3 to 5) right-aligned
        // columns, `value` holding the column texts separated by tabs (count
        // tables, ANOVA tables, group means, comparisons); a blank column is
        // left empty. Bit c of `emph` draws column c in the accent colour.
        enum Kind : uint8_t { VALUE, HEADING, NOTE, WARNING, CELLS_HEAD, CELLS };
        Kind kind = VALUE;
        std::string label;
        std::string symbol;    // drawn after the label, muted
        bool bar = false;      // symbol gets an overline (x̄)
        std::string value;     // text instead of `number` (modes)
        std::string key;       // emulator assertion name
        double number = NAN;
        uint8_t cols = 3;
        uint8_t emph = 0;
    };

private:
    enum class Tab : uint8_t { DATA = 0, STATS = 1, GRAPH = 2, TESTS = 3 };
    static constexpr int NUM_TABS = 4;
    enum class Overlay : uint8_t {
        NONE, MENU, LIST_MENU, CONFIRM_CLEAR_ALL, DATASET, RENAME, FORMULA, GRAPH_TYPES, GRAPH_OPTIONS,
        TEST_LIST, TEST_INPUTS, RANDOM
    };

    static constexpr int VISIBLE_COLS = 4;
    static constexpr int VISIBLE_ROWS = 7;
    static constexpr int BUF_LEN = 16;
    static constexpr int NAME_LEN = 8;     // ListStore::kNameLen
    static constexpr int MAX_LABELS = 15;  // ListStore::kMaxLabels

    // ── LVGL objects (owned by _screen) ──────────────────────────────────
    lv_obj_t*     _screen = nullptr;
    ui::StatusBar _statusBar;
    lv_obj_t*     _tabStrip = nullptr;
    lv_obj_t*     _table = nullptr;     // Data tab
    lv_obj_t*     _stats = nullptr;     // Stats tab
    lv_obj_t*     _graph = nullptr;     // Graph tab
    lv_obj_t*     _tests = nullptr;     // Tests tab
    lv_obj_t*     _overlay = nullptr;
    lv_obj_t*     _footer = nullptr;
    lv_timer_t*   _saveTimer = nullptr;

    // ── Navigation / editing ─────────────────────────────────────────────
    Tab  _tab = Tab::DATA;
    bool _tabsFocused = false;
    int  _list = 0, _row = 0;           // focused cell (0-based)
    int  _left = 0, _top = 0;           // first visible list / row
    bool _onHeader = false;             // the focused list's name, not a cell
    bool _typing = false;
    bool _typingText = false;           // a label for a text list
    char _buf[BUF_LEN + 1] = {};
    int  _len = 0;
    std::string _note;                  // one-key message on the detail line
    bool _noteWarn = false;
    Overlay _overlayKind = Overlay::NONE;
    int  _menuFocus = 0;
    int  _statsTop = 0;

    // ── Rename and formula editors (overlays) ────────────────────────────
    char _name[NAME_LEN + 1] = {};
    int  _nameLen = 0;
    int  _nameError = 0;                // 0 none, else a string id
    struct FormulaItem;
    std::vector<FormulaItem> _formula;
    int  _formulaError = 0;             // 0 none, else a string id
    std::string _formulaErrorArg;

    // ── Dataset analysed by the Stats tab ────────────────────────────────
    // Values: one value per row (+ frequencies, + a text list that splits
    // them into groups). Classes: [From, To) and a frequency per row.
    // Summary: only x̄, s and n, typed in the dataset panel. Random variable:
    // outcomes X and their probabilities P(X) (phase 6).
    enum class Mode : uint8_t { VALUES, CLASSES, SUMMARY, RANDVAR };
    Mode _mode = Mode::VALUES;
    int _valuesList = 0;                // L1
    int _freqList = -1;                 // none
    int _groupList = -1;                // none, else a text list
    int _pairList = -1;                 // none, else a numeric list paired with the values
    int _group = -1;                    // -1 every group, else a label of _groupList
    int _lowerList = 0, _upperList = 1, _classFreqList = 2;
    int _rvX = 0, _rvP = 1;             // random variable: outcomes, probabilities
    double _given[3] = {NAN, NAN, NAN}; // x̄, s, n
    int _datasetFocus = 0;              // overlay row
    bool _fieldTyping = false;          // typing x̄, s or n (uses _buf)

    // ── Summary cache (recomputed when the store or the dataset changes) ──
    enum class SumStatus : uint8_t { OK, EMPTY, BAD_FREQUENCY, BAD_CLASS, OVERLAP, NEED_LISTS, NEED_GIVEN, BAD_PROB };
    numos::stats::Summary _sum;
    numos::stats::GroupedSummary _grouped;
    numos::stats::Normality _normal;     // of the values shown (VALUES mode)
    numos::stats::Homogeneity _homog;    // across the groups, when all of them are shown
    numos::stats::Correlation _corr;     // values against the paired list
    numos::stats::DiscreteRV _rv;        // random variable mode
    SumStatus _sumStatus = SumStatus::EMPTY;
    int  _skipped = 0, _excluded = 0, _badRow = -1;
    uint32_t _sumRevision = 0;
    bool _sumDirty = true;
    bool _sumText = false;              // the values list holds labels
    double _catCount[MAX_LABELS] = {};
    double _catTotal = 0;
    uint32_t _sumGeneration = 0;        // bumped whenever the summary is recomputed
    // The values behind the summary, sorted (VALUES mode), and the classes
    // (CLASSES mode): the graphs draw these. PSRAM: up to 1000 rows.
    template <typename T> using PsVec = std::vector<T, cas::PSRAMAllocator<T>>;
    PsVec<numos::stats::Weighted> _data;
    PsVec<numos::stats::ClassData> _classes;
    PsVec<numos::stats::Pair> _pairs;    // (value, paired value, frequency), sorted by value

    // ── Graph tab ────────────────────────────────────────────────────────
    // In the order of the graph list; the first six need numbers, the last two a text list.
    enum class GraphType : uint8_t { HISTOGRAM, BOX, DOT, STEM, OGIVE, QQ, SCATTER, BAR, PIE };
    static constexpr int NUM_GRAPH_TYPES = 9;
    static constexpr int MAX_BOXES = 4;
    enum class GraphStatus : uint8_t { OK, NO_DATA, SUMMARY_ONLY, TOO_MANY_BINS, ALL_BELOW, TOO_MANY_LINES,
                                       TOO_MANY_VALUES, NO_PAIRS };
    GraphType _graphType = GraphType::HISTOGRAM;
    double _binWidth = NAN, _binStart = NAN;   // NaN: automatic
    bool   _percent = false;                   // histogram / bar heights in %
    bool   _polygon = false;                   // frequency polygon over the histogram
    bool   _modifiedBox = true;                // outliers by the 1.5 × IQR rule
    double _leafUnit = NAN;                    // stem-and-leaf leaf unit, NaN: automatic
    int    _cursor = -1;                       // traced item, -1 none
    int    _typeFocus = 0, _optionFocus = 0;
    // Graph cache: rebuilt when the summary or a graph option changes.
    bool   _graphDirty = true;
    uint32_t _graphGeneration = 0;
    GraphStatus _graphStatus = GraphStatus::NO_DATA;
    GraphType _shownType = GraphType::HISTOGRAM;   // what is drawn (the choice may not apply)
    numos::stats::Histogram _hist;
    double _autoStart = 0, _autoWidth = 1;
    bool   _unequalClasses = false;            // class histogram heights are densities
    PsVec<numos::stats::BoxPlot> _boxes;
    int    _boxLabel[MAX_BOXES] = {};          // label index per box, -1 for the whole dataset
    int    _groupsTotal = 0;                   // groups in the split (more than MAX_BOXES: first 4)
    struct GraphItem { int box; int kind; double x; double w; double x2; };
    PsVec<GraphItem> _items;                   // what ←→ walks, in order
    double _dotUnit = 1;                       // values per dot
    int    _bands = 1;                         // rows: one per group (box plot, histogram, dot plot)
    double _bandTotal[MAX_BOXES] = {};         // values in each row (histogram percentages)
    numos::stats::StemPlot _stem;
    numos::stats::QQPlot _qq;
    int    _listTop = 0;                       // first stem line / pie legend row on screen

    // ── Tests tab (StatisticsTestsTab.cpp) ───────────────────────────────
    // In the order of the test list.
    enum class TestKind : uint8_t {
        Z1, T1, Z2, T2, PAIRED, PROP1, PROP2, VAR1, VAR2, GOF, INDEP, HOMOG, FISHER, ANOVA1, ANOVA2,
        SIGN, WILCOXON, MWU, KRUSKAL, PW_T1, PW_T2, PW_PROP1, PW_PROP2, BOOT, PERM
    };
    static constexpr int NUM_TESTS = 25;
    // Input rows; which ones a test shows depends on the test and on _testSummary.
    enum TestField : uint8_t {
        TF_SOURCE, TF_LIST1, TF_FREQ1, TF_LIST2, TF_FREQ2, TF_MEAN1, TF_SD1, TF_N1, TF_MEAN2, TF_SD2, TF_N2,
        TF_SIGMA1, TF_SIGMA2, TF_X1, TF_TRIALS1, TF_X2, TF_TRIALS2, TF_MU0, TF_P0, TF_SIGMA0, TF_POOLED, TF_TAIL,
        TF_ALPHA,
        // Count tests (phase 4B).
        TF_OBS, TF_EXPECTED, TF_CATS, TF_TABLE, TF_ROWVAR, TF_COLVAR, TF_TFREQ, TF_FROM, TF_TO,
        TF_CA, TF_CB, TF_CC, TF_CD,
        // ANOVA (phase 4C).
        TF_ANOVA_SRC, TF_RESP, TF_FACTOR_A, TF_FACTOR_B, TF_POSTHOC,
        // Non-parametric (phase 5A): one list against a median, or paired lists.
        TF_NP_PAIRED,
        // Power and sample size (phase 5B).
        TF_PW_SOLVE, TF_PW_DELTA, TF_PW_SD, TF_PW_N, TF_PW_POWER, TF_PW_PA, TF_PW_PB,
        // Resampling (phase 6): the bootstrap statistic, resamples B and the seed.
        TF_RS_STAT, TF_RS_B, TF_RS_SEED, TF_COUNT
    };
    static constexpr int MAX_TEST_FIELDS = 12;
    struct TestSample {
        double n = 0, mean = NAN, s = NAN;
        int skipped = 0, excluded = 0;
    };
    TestKind _test = TestKind::T1;
    bool   _testsReady = false;                // lists chosen once, from the dataset
    bool   _testSummary = false;               // numbers typed instead of lists
    int    _testList[2] = {0, 1};              // the samples (paired: the two lists)
    int    _testFreq[2] = {-1, -1};
    double _testNum[TF_COUNT] = {};            // typed numbers, by field
    bool   _testPooled = false;
    numos::stats::Tail _testTail = numos::stats::Tail::TWO;
    int    _testFocus = 0, _testTop = 0;       // inputs overlay
    int    _testPick = 0, _testPickTop = 0;    // test list overlay
    int    _resultsTop = 0;                    // 0: the curve on top, k: from result line k − 1
    // Result cache, rebuilt when an input or the lists change.
    bool   _testDirty = true;
    uint32_t _testRevision = 0;
    numos::stats::Inference _inf;
    TestSample _sample[2];
    int    _testError = 0;                     // 0 none, else a reason (StatisticsTestsTab.cpp)
    int    _testErrorRow = -1;                 // a bad frequency's row
    int    _testErrorList = -1;                // the list an error is about
    int    _testErrorCols = 0;                 // a table's columns (not 2 × 2)
    // Count tests: goodness of fit (observed list, expected list or equal,
    // optional names) and two-way tables (from two text lists, from count
    // lists as columns, or a typed 2 × 2).
    int    _gofObs = 0, _gofExp = -1, _gofCats = -1;
    int    _rowVar = 0, _colVar = 1, _tableFreq = -1;
    int    _tableFrom = 0, _tableTo = 1;
    uint8_t _tableSource = 0;                  // 0 text lists, 1 count lists, 2 typed 2 × 2
    // The table behind the result, row-major: observed, expected and
    // (O − E)²/E; row and column ids (label indices, data rows or lists).
    PsVec<double> _cellObs, _cellExp, _cellContrib;
    PsVec<int16_t> _rowIds, _colIds;
    int    _tableRows = 0, _tableCols = 0;
    // ANOVA: values with a text list of groups (one-way, or two factors for
    // two-way), or one list per group (one-way, the lists From..To).
    uint8_t _anovaSource = 0;                  // 0 values + labels, 1 one list per group
    int    _anovaValues = 0, _factorA = 0, _factorB = 1;
    uint8_t _postHoc = 1;                      // numos::stats::PostHoc
    // The result: table lines (one-way: groups, error, total; two-way: A, B,
    // A × B, error, total; `_anovaLines` of them), the groups or cells
    // (ids: label or list per group; two-way: _rowIds/_colIds hold the
    // levels and cell g is (g / levels B, g % levels B)), the comparisons.
    numos::stats::AnovaRow _anovaRows[5];
    int    _anovaLines = 0;
    bool   _anovaInteraction = false;
    int    _anovaPerCell = 0;
    PsVec<numos::stats::GroupStat> _groupStats;
    PsVec<int16_t> _groupIds;
    PsVec<numos::stats::Comparison> _comparisons;
    // Non-parametric tests: sign and Wilcoxon on one list (against the H0
    // median, TF_MU0) or on paired lists (differences); Mann–Whitney on two
    // lists; Kruskal–Wallis on the one-way ANOVA groups (_groupStats and
    // _groupIds, with each group's median and mean rank).
    bool   _npPaired = false;
    numos::stats::RankResult _rank;
    double _npMedian[2] = {NAN, NAN};          // the samples' (paired: the differences') medians
    PsVec<double> _groupMedians, _meanRanks;
    // Power: solve for the power (0), n (1) or the effect (2); the result at
    // the solved values, and the power against n for the curve.
    uint8_t _pwSolve = 0;
    numos::stats::PowerResult _pw;
    double _pwN = NAN, _pwEffect = NAN;
    static constexpr int PW_SAMPLES = 64;
    PsVec<double> _pwCurve;                    // PW_SAMPLES values once computed
    double _pwCurveN0 = 0, _pwCurveN1 = 0;
    int    _pwCurveCount = 0;
    // Resampling: a bootstrap interval or a permutation test, and the B
    // resampled statistics (sorted) for the histogram.
    uint8_t _rsStat = 0;                       // numos::stats::BootStat
    numos::stats::BootResult _boot;
    numos::stats::PermResult _perm;
    numos::stats::PsDoubles _rsDist;
    double _rsMean[2] = {NAN, NAN};            // permutation: the two sample means

    // ── Random list (list menu → Random values) ──────────────────────────
    // Kinds 0–3: numos::stats::RandomKind; 4: a sample of another list.
    // Each kind remembers its two parameters; the seed goes up by one after
    // every fill, so filling again gives new values and typing a seed back
    // repeats a list.
    static constexpr int RANDOM_KINDS = 5;
    int    _rndKind = 0;
    double _rndA[4] = {1, 0, 0, 10}, _rndB[4] = {6, 1, 1, 0.5};
    int    _rndDecimals[2] = {2, 1};           // uniform, normal
    double _rndCount = 20, _rndSeed = 1;
    int    _rndSource = -1;                    // sample: the list drawn from (−1: not chosen yet)
    bool   _rndReplace = false;
    int    _rndFocus = 0;
    int    _rndError = 0;                      // 0 none, else a string id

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
    void setNote(const std::string& text, bool warn);
    void keyHeader(const KeyEvent& ev);
    void startTextTyping(char first);
    static void saveTimerCb(lv_timer_t* t);

    // ── Stats ────────────────────────────────────────────────────────────
    void ensureSummary();
    void summarizeValues();
    void summarizeClassRows();
    int  groupList() const;             // _groupList when it is usable, else -1
    int  pairList() const;              // _pairList when it is usable, else -1
    int  datasetRows() const { return _mode == Mode::VALUES ? 5 : _mode == Mode::RANDVAR ? 3 : 4; }
    void changeDatasetField(int dir);
    void commitField();
    int  buildLines(Line* out, int max);

    // ── Overlays ─────────────────────────────────────────────────────────
    void openOverlay(Overlay kind);
    void closeOverlay();
    void openListMenu();
    bool menuEnabled(Overlay menu, int item) const;
    void menuActivate();
    void listMenuActivate();
    void keyOverlay(const KeyEvent& ev);
    void drawEditor(lv_layer_t* layer, int X, int Y);
    void keyRename(const KeyEvent& ev);
    void applyRename();
    void keyFormula(const KeyEvent& ev);
    std::string formulaText() const;
    void applyFormula();

    // ── Graph ────────────────────────────────────────────────────────────
    void ensureGraph();
    bool graphApplies(GraphType t) const;
    void gatherGroup(int label, PsVec<numos::stats::Weighted>& out) const;
    std::string graphInfo() const;
    std::string itemText(int i) const;
    void keyGraph(const KeyEvent& ev);
    int  graphOptions(int* out) const;      // the option rows of the shown graph
    void changeGraphOption(int dir);
    void commitGraphField();
    void drawStemPlot(lv_layer_t* layer, int X, int Y);
    void drawPieChart(lv_layer_t* layer, int X, int Y);
    void summarizeRandomVariable();

    // ── Random list overlay (StatisticsSim.cpp) ─────────────────────────
    enum RandomField : uint8_t { RF_KIND, RF_A, RF_B, RF_DECIMALS, RF_SOURCE, RF_REPLACE, RF_COUNT, RF_SEED };
    int  randomFields(RandomField* out) const;
    void openRandom();
    void drawRandom(lv_layer_t* layer, int X, int Y);
    void keyRandom(const KeyEvent& ev);
    void commitRandomField();
    void applyRandom();
    const char* randomHint() const;
    bool randomDebugCheck(const std::string& query, std::string& detail, bool& result);

    // ── Tests (StatisticsTestsTab.cpp) ───────────────────────────────────
    void ensureTests();
    static bool testNumberField(TestField f);
    static double testDefault(TestField f);
    int  testFields(TestField* out) const;     // the input rows of the current test
    bool testTwoSamples() const;
    bool testUsesLists() const;
    bool sampleFromList(int list, int freq, TestSample& out);
    bool testCounts() const;                   // χ² goodness of fit / table, Fisher
    bool testCurve() const;                    // the result shows a distribution
    void ensureCountTest();
    std::string cellLabel(int i) const;
    int  buildCountLines(Line* out, int max);
    bool testAnova() const;
    bool testRightTailOnly() const;            // χ² count tests and ANOVA: no H₁ choice
    void ensureAnova();
    std::string groupLabel(int i) const;
    std::string anovaRowLabel(int i) const;
    int  buildAnovaLines(Line* out, int max);
    bool collectGroups(std::vector<PsVec<double>>& groups);   // one-way groups (ANOVA, Kruskal–Wallis)
    bool testNonParam() const;
    bool valuesFromList(int list, int freq, PsVec<double>& out, TestSample& info);
    void ensureNonParam();
    int  buildNonParamLines(Line* out, int max);
    bool testPower() const;
    numos::stats::PowerSpec powerSpec() const;   // the inputs as typed (n, effect not yet solved)
    void ensurePower();
    int  buildPowerLines(Line* out, int max);
    void drawPowerCurve(lv_layer_t* layer, int X, int Y, int W, int H);
    bool testResample() const;
    void ensureResample();
    int  buildResampleLines(Line* out, int max);
    void drawResampleCurve(lv_layer_t* layer, int X, int Y, int W, int H);
    int  buildTestLines(Line* out, int max);
    void drawTestCurve(lv_layer_t* layer, int X, int Y, int W, int H);
    void drawTestList(lv_layer_t* layer, int X, int Y);
    void drawTestInputs(lv_layer_t* layer, int X, int Y);
    void keyTests(const KeyEvent& ev);
    void keyTestList(const KeyEvent& ev);
    void keyTestInputs(const KeyEvent& ev);
    void openTestList();
    void openTestInputs();
    void changeTestField(TestField f, int dir);
    void commitTestField();
    const char* testsHint() const;
    std::string testName(TestKind k) const;
    bool testsDebugCheck(const std::string& query, std::string& detail, bool& result);
    void drawLineRow(lv_layer_t* layer, const Line& l, int X, int y);

    // ── Keys ─────────────────────────────────────────────────────────────
    void keyTabs(const KeyEvent& ev);
    void keyData(const KeyEvent& ev);
    void keyStats(const KeyEvent& ev);
};
