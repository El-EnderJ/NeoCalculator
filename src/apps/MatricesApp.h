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
 * MatricesApp.h — Linear algebra matrix application for NumOS.
 *
 * MATRICES-APP-REBUILD-01. Four views, one screen:
 *   Home   — matrices A, B, C (name, size, typeset preview) + six operations
 *   Pick   — guided operand choice: "First matrix?" then "Second matrix?"
 *   Editor — typeset grid with a highlighted cell; type, EXE moves on;
 *            TOOLS opens the rows/columns picker (1..5)
 *   Result — typeset title ("A × B =") and result; STO stores it in A/B/C
 *
 * Prose uses the shared Montserrat UI fonts; every mathematical object goes
 * through MathCanvas (STIX). Matrix values are static (MatrixEngine::Matrix,
 * 5×5 doubles each); LVGL objects are created per view, never per key.
 * BACK always goes exactly one step back (navigateBack()).
 */

#pragma once

#include <lvgl.h>
#include <string>
#include "../ui/StatusBar.h"
#include "../ui/MathRenderer.h"
#include "../input/KeyCodes.h"
#include "../math/MathAST.h"
#include "MatrixEngine.h"

class MatricesApp {
public:
    MatricesApp();
    ~MatricesApp();

    void begin();
    void end();
    void load();
    void update();
    void handleKey(const KeyEvent& ev);
    /** One step back. False only at Home, where the caller leaves the app. */
    bool navigateBack();

    bool isActive() const { return _screen != nullptr; }

    /** Read-only emulator assertions, e.g. "view editor", "cell A 0 1 2.5",
     *  "dims A 3 3", "result 0 0 0.6", "scalar 5", "error singular". */
    bool debugCheck(const std::string& query, std::string& detail) const;

private:
    static constexpr int NUM_MATS = 3;
    static constexpr int MAX_DIM  = MatrixEngine::MAX_DIM;
    static constexpr int NUM_OPS  = 6;
    static constexpr int BUF_LEN  = 13;   // typed text, fits std::string SSO

    enum class View : uint8_t { Home, Pick, Editor, Result };
    enum class Op : uint8_t { Add, Sub, Mul, Det, Inv, Trn };
    enum class ResultKind : uint8_t { None, Matrix, Scalar, Error };
    enum class Problem : uint8_t {
        None, Empty, SizeMismatch, InnerMismatch, NotSquare, Singular, NotFinite
    };

    // ── LVGL objects (owned by _screen) ──────────────────────────────────
    lv_obj_t*     _screen = nullptr;
    ui::StatusBar _statusBar;
    lv_obj_t*     _title  = nullptr;   // prose title or prompt
    lv_obj_t*     _body   = nullptr;   // per-view content, rebuilt per view
    lv_obj_t*     _footer = nullptr;   // one line of key hints
    lv_obj_t*     _panel  = nullptr;   // size picker / store chooser
    lv_obj_t*     _cards[NUM_MATS] = {};
    lv_obj_t*     _ops[NUM_OPS] = {};
    lv_obj_t*     _panelItems[NUM_MATS] = {};
    lv_obj_t*     _panelValues[2] = {};

    vpam::MathCanvas _preview[NUM_MATS];   // Home/Pick card previews
    vpam::MathCanvas _formula;             // Pick formula / Result title
    vpam::MathCanvas _grid;                // Editor grid / Result value
    vpam::NodePtr    _previewNode[NUM_MATS];
    vpam::NodePtr    _formulaNode;
    vpam::NodePtr    _gridNode;
    vpam::NodeMatrix* _gridMatrix = nullptr;   // borrowed from _gridNode
    vpam::NodeNumber* _typingNumber = nullptr; // borrowed from the active cell

    // ── Data (persists across app sessions) ──────────────────────────────
    MatrixEngine::Matrix _m[NUM_MATS];
    bool _set[NUM_MATS] = {};

    // ── Navigation state ─────────────────────────────────────────────────
    View _view = View::Home;
    int  _homeFocus = 0;              // 0..2 cards, 3..8 operations
    Op   _op = Op::Add;
    int  _step = 0;                   // Pick: 0 = first, 1 = second operand
    int  _operand[2] = {0, 1};
    int  _pickFocus = 0;

    // Editor
    int  _edit = 0, _row = 0, _col = 0;
    bool _typing = false, _negative = false;
    char _buf[BUF_LEN + 1] = {};
    int  _len = 0;
    bool _sizeOpen = false;
    int  _sizeField = 0, _sizeRows = 2, _sizeCols = 2, _sizeOrigRows = 2, _sizeOrigCols = 2;

    // Result
    ResultKind _kind = ResultKind::None;
    Problem _problem = Problem::None;
    MatrixEngine::Result _result;
    char _message[160] = {};
    bool _storeOpen = false;
    int  _storeFocus = 2;
    char _notice[48] = {};
    char _titleText[48] = {};

    // ── Views ────────────────────────────────────────────────────────────
    void clearView();
    void showHome();
    void showPick();
    void showEditor(int index);
    void showResult();
    void buildCards(int focus);
    void styleCards(int focus);
    void styleOps();
    void setFooter(const char* text);

    // ── Editor ───────────────────────────────────────────────────────────
    void rebuildGrid();
    void focusCell();
    void startTyping(bool keepValue);
    void refreshTypingCell();
    void commitTyping();
    void cancelTyping();
    void moveCell(int dr, int dc);
    void advanceCell();
    void openSize();
    void closeSize(bool apply);
    void refreshSize();
    void refreshEditorTitle();

    // ── Operations / result ──────────────────────────────────────────────
    bool binary(Op op) const { return op == Op::Add || op == Op::Sub || op == Op::Mul; }
    void runOperation();
    void buildFormula(bool result);
    void openStore();
    void closeStore();
    void store();
    void refreshResultFooter();

    // ── Keys per view ────────────────────────────────────────────────────
    void keyHome(const KeyEvent& ev);
    void keyPick(const KeyEvent& ev);
    void keyEditor(const KeyEvent& ev);
    void keyResult(const KeyEvent& ev);
};
