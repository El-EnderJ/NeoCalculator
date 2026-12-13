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
 * MatricesApp.cpp — Linear algebra matrix application (MATRICES-APP-REBUILD-01).
 *
 * Pixel budget (inclusive): shared header y=0..24, title y=29..45,
 * content x=6..313 y=54..219, footer y=224..236. Panels (size picker,
 * store chooser) take y=170..219 and the content shrinks above them, so no
 * object ever covers another text object.
 */

#include "MatricesApp.h"
#include "../ui/TutorFonts.h"
#include "../fonts/StixMathFont.h"
#include "../math/CalculationFormat.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

using namespace vpam;

namespace {
constexpr uint32_t ACCENT      = 0x7B1FA2;   // MainMenu Matrices purple
constexpr uint32_t ACCENT_DARK = 0x4A148C;
constexpr uint32_t FOCUS_FILL  = 0xF3E5F5;
constexpr uint32_t CELL_FILL   = 0xE1BEE7;
constexpr uint32_t SURFACE     = 0xF5F5F5;
constexpr uint32_t RULE        = 0xE0E0E0;
constexpr uint32_t TEXT        = 0x333333;
constexpr uint32_t MUTED       = 0x757575;
constexpr uint32_t ERROR_TEXT  = 0xB71C1C;
constexpr uint32_t ERROR_FILL  = 0xFFEBEE;

constexpr int CONTENT_X = 6, CONTENT_Y = 54, CONTENT_W = 308, CONTENT_H = 166;
constexpr int PANEL_Y = 170, PANEL_H = 50;
constexpr int CARD_W = 100, CARD_H = 90, CARD_GAP = 4;
constexpr int OP_H = 31, OP_Y = 96, OP_STEP = 35;
constexpr int RESULT_Y = CONTENT_Y + 2, RESULT_H = CONTENT_H - 2;

const char NAMES[] = {'A', 'B', 'C'};
const char* const OP_LABELS[] = {"Add", "Subtract", "Multiply", "Determinant", "Inverse", "Transpose"};
#define TIMES "\xC3\x97"   // U+00D7, drawn from the STIX fallback below

// WHY: Montserrat has no "×". The shared UI fonts keep their accepted ASCII
// and Spanish glyphs; only codepoints that both lack fall back to STIX Two
// Math 12, which the math renderer already links. Struct copies only.
const lv_font_t* prose(int px) {
    static lv_font_t es12, es14, ui12, ui14;
    static bool ready = false;
    if (!ready) {
        es12 = montserrat_es_12; es12.fallback = &stix_math_12;
        es14 = montserrat_es_14; es14.fallback = &stix_math_12;
        ui12 = lv_font_montserrat_12; ui12.fallback = &es12;
        ui14 = lv_font_montserrat_14; ui14.fallback = &es14;
        ready = true;
    }
    return px >= 14 ? &ui14 : &ui12;
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t fill = SURFACE) {
    auto* obj = lv_obj_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 6, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

lv_obj_t* text(lv_obj_t* parent, const char* value, const lv_font_t* font, uint32_t color) {
    auto* label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, value);
    return label;
}

void focusStyle(lv_obj_t* obj, bool focused) {
    if (!obj) return;
    lv_obj_set_style_bg_color(obj, lv_color_hex(focused ? FOCUS_FILL : SURFACE), 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(focused ? ACCENT : RULE), 0);
    lv_obj_set_style_border_width(obj, focused ? 2 : 1, 0);
}

NodeRow* asRow(const NodePtr& node) { return static_cast<NodeRow*>(node.get()); }

// Display rule (documented in docs/MATRICES_APP_REBUILD_01.md): integers
// below 10^10 in full; results to 6 significant digits, editor entries to 10
// (everything a 13-character entry can hold, so typed values read back
// exactly); exponents are
// typeset as ×10ⁿ with the Calculation app's powerOfTenFormat. Never "-0".
// snap > 0 (results only) zeroes rounding noise below 1e-12 of the largest
// entry, so an inverse never shows 1.4×10⁻¹⁷ for an exact 0.
constexpr int RESULT_DIGITS = 6, ENTRY_DIGITS = 10;

NodePtr valueNode(double v, double snap, int digits = RESULT_DIGITS) {
    if (!std::isfinite(v)) v = 0.0;                     // engine refuses these
    if (v == 0.0 || (snap > 0.0 && std::fabs(v) <= 1e-12 * snap)) v = 0.0;
    char buf[32];
    if (std::fabs(v) < 1e10 && v == std::floor(v)) std::snprintf(buf, sizeof(buf), "%.0f", v);
    else std::snprintf(buf, sizeof(buf), "%.*g", digits, v);
    if (std::strchr(buf, 'e')) {
        if (auto scientific = numos::powerOfTenFormat(buf, false)) return scientific;
    }
    auto row = makeRow();
    const bool negative = buf[0] == '-';
    if (negative) asRow(row)->appendChild(makeOperator(OpKind::Sub));
    asRow(row)->appendChild(makeNumber(negative ? buf + 1 : buf));
    return row;
}

double largest(const MatrixEngine::Matrix& m) {
    double scale = 0.0;
    for (int r = 0; r < m.rows; ++r)
        for (int c = 0; c < m.cols; ++c) scale = std::max(scale, std::fabs(m.data[r][c]));
    return scale;
}

// Cell spacing in math units: wide enough that "1 2 3" never reads as "123"
// and the editor's focus box never touches the neighbouring cell.
constexpr uint8_t GRID_GAP_H = 9, GRID_GAP_V = 6, PREVIEW_GAP_H = 6, PREVIEW_GAP_V = 3;

NodePtr matrixNode(const MatrixEngine::Matrix& m, double snap, NodeMatrix** out = nullptr,
                   bool preview = false, int digits = RESULT_DIGITS) {
    auto root = makeRow();
    auto matrix = makeMatrix(static_cast<uint8_t>(m.rows), static_cast<uint8_t>(m.cols));
    auto* grid = static_cast<NodeMatrix*>(matrix.get());
    grid->setCellSpacingMu(preview ? PREVIEW_GAP_H : GRID_GAP_H, preview ? PREVIEW_GAP_V : GRID_GAP_V);
    for (int r = 0; r < m.rows; ++r)
        for (int c = 0; c < m.cols; ++c)
            grid->setCell(static_cast<uint8_t>(r), static_cast<uint8_t>(c), valueNode(m.data[r][c], snap, digits));
    if (out) *out = grid;
    asRow(root)->appendChild(std::move(matrix));
    return root;
}

void detach(MathCanvas& canvas) {
    lv_obj_t* obj = canvas.obj();
    canvas.setExpression(nullptr, nullptr);
    canvas.clearHighlightNode();
    canvas.setHighlightBox({});
    canvas.destroy();
    if (obj) lv_obj_delete(obj);
}

void createCanvas(MathCanvas& canvas, lv_obj_t* parent, int x, int y, int w, int h, bool transparent) {
    canvas.create(parent);
    lv_obj_set_pos(canvas.obj(), x, y);
    lv_obj_set_size(canvas.obj(), w, h);
    canvas.setAutoHeightEnabled(false);
    canvas.setMathStyle(MathStyle::TEXT);
    if (transparent) lv_obj_set_style_bg_opa(canvas.obj(), LV_OPA_TRANSP, 0);
}

// MathCanvas draws from its left padding; centring = narrowing the canvas to
// the expression and placing it in the middle. A wider expression keeps the
// full width and scrolls (bounded) instead.
void centerCanvas(MathCanvas& canvas, MathNode* root, int x, int width) {
    if (!canvas.obj() || !root) return;
    root->calculateLayout(canvas.normalMetrics());   // the canvas repeats it at draw
    const int needed = std::min(width, static_cast<int>(root->layout().width) + 2 * 8 + 4);
    const int left = x + (width - needed) / 2;
    if (lv_obj_get_width(canvas.obj()) != needed) lv_obj_set_width(canvas.obj(), needed);
    if (lv_obj_get_x(canvas.obj()) != left) lv_obj_set_x(canvas.obj(), left);
}

const char* dims(const MatrixEngine::Matrix& m, char* out, size_t size) {
    std::snprintf(out, size, "%d" TIMES "%d", m.rows, m.cols);
    return out;
}
}  // namespace

// ════════════════════════════════════════════════════════════════════════════
// Lifecycle
// ════════════════════════════════════════════════════════════════════════════

MatricesApp::MatricesApp() {
    for (auto& m : _m) m = MatrixEngine::Matrix(2, 2);
}

MatricesApp::~MatricesApp() { end(); }

void MatricesApp::begin() {
    if (_screen) return;
    _screen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(_screen, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(_screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(_screen, LV_OBJ_FLAG_SCROLLABLE);
    _statusBar.create(_screen);
    _statusBar.setTitle("Matrices");
    _statusBar.setBatteryLevel(100);

    _title = text(_screen, "", prose(14), TEXT);
    lv_obj_set_pos(_title, 8, 29);
    _body = box(_screen, CONTENT_X, CONTENT_Y, CONTENT_W, CONTENT_H, 0xFFFFFF);
    lv_obj_set_style_radius(_body, 0, 0);
    _footer = text(_screen, "", ui::tutorFont10(), MUTED);
    lv_obj_set_pos(_footer, 6, 224);
    showHome();
}

void MatricesApp::end() {
    if (!_screen) return;
    clearView();
    _statusBar.destroy();
    lv_obj_delete(_screen);
    _screen = _title = _body = _footer = nullptr;
    _view = View::Home;
    _typing = _sizeOpen = _storeOpen = false;
    _kind = ResultKind::None;
}

void MatricesApp::load() {
    if (!_screen) begin();
    else showHome();
    _statusBar.update();
    lv_screen_load_anim(_screen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, false);
}

void MatricesApp::update() {
    if (_screen) _statusBar.update();
}

void MatricesApp::clearView() {
    // WHY: canvases hold borrowed AST pointers; detach them before any tree dies.
    for (auto& canvas : _preview) detach(canvas);
    detach(_formula);
    detach(_grid);
    for (auto& node : _previewNode) node.reset();
    _formulaNode.reset();
    _gridNode.reset();
    _gridMatrix = nullptr;
    _typingNumber = nullptr;
    if (_panel) lv_obj_delete(_panel);
    _panel = nullptr;
    std::fill(std::begin(_panelItems), std::end(_panelItems), nullptr);
    std::fill(std::begin(_panelValues), std::end(_panelValues), nullptr);
    std::fill(std::begin(_cards), std::end(_cards), nullptr);
    std::fill(std::begin(_ops), std::end(_ops), nullptr);
    if (_body) {
        lv_obj_clean(_body);
        lv_obj_set_pos(_body, CONTENT_X, CONTENT_Y);
        lv_obj_set_size(_body, CONTENT_W, CONTENT_H);
    }
    if (_title) lv_obj_remove_flag(_title, LV_OBJ_FLAG_HIDDEN);
    _storeOpen = _sizeOpen = false;
    _notice[0] = '\0';
}

void MatricesApp::setFooter(const char* value) {
    if (_footer) lv_label_set_text(_footer, value);
}

// ════════════════════════════════════════════════════════════════════════════
// Cards (Home and Pick)
// ════════════════════════════════════════════════════════════════════════════

void MatricesApp::buildCards(int focus) {
    for (int i = 0; i < NUM_MATS; ++i) {
        auto* card = box(_body, i * (CARD_W + CARD_GAP), 0, CARD_W, CARD_H);
        _cards[i] = card;
        char name[2] = {NAMES[i], 0}, size[16];
        auto* label = text(card, name, prose(14), TEXT);
        lv_obj_set_pos(label, 9, 5);
        auto* dimLabel = text(card, dims(_m[i], size, sizeof(size)), prose(12), MUTED);
        lv_obj_align(dimLabel, LV_ALIGN_TOP_RIGHT, -9, 7);
        if (!_set[i]) {
            auto* empty = text(card, "not set", prose(12), MUTED);
            lv_obj_align(empty, LV_ALIGN_CENTER, 0, 10);
            continue;
        }
        // Small typeset preview: script size, or scriptscript when that
        // does not fit; a still larger matrix is clipped by its own canvas.
        createCanvas(_preview[i], card, 4, 26, CARD_W - 8, CARD_H - 30, true);
        _previewNode[i] = matrixNode(_m[i], 0.0, nullptr, true);
        _preview[i].setMathStyle(MathStyle::SCRIPT);
        _preview[i].setExpression(asRow(_previewNode[i]), nullptr);
        lv_obj_update_layout(_preview[i].obj());
        if (_preview[i].hasHorizontalOverflow() || _preview[i].hasVerticalOverflow())
            _preview[i].setMathStyle(MathStyle::SCRIPTSCRIPT);
    }
    styleCards(focus);
}

void MatricesApp::styleCards(int focus) {
    for (int i = 0; i < NUM_MATS; ++i) {
        focusStyle(_cards[i], i == focus);
        if (_cards[i]) lv_obj_set_style_text_color(lv_obj_get_child(_cards[i], 0),
                                                    lv_color_hex(i == focus ? ACCENT : TEXT), 0);
    }
}

void MatricesApp::styleOps() {
    for (int i = 0; i < NUM_OPS; ++i) {
        const bool focused = _homeFocus == NUM_MATS + i;
        focusStyle(_ops[i], focused);
        if (_ops[i]) lv_obj_set_style_text_color(lv_obj_get_child(_ops[i], 0),
                                                  lv_color_hex(focused ? ACCENT : TEXT), 0);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Home
// ════════════════════════════════════════════════════════════════════════════

void MatricesApp::showHome() {
    clearView();
    _view = View::Home;
    _typing = false;
    lv_label_set_text(_title, "Edit a matrix or choose an operation");
    buildCards(_homeFocus < NUM_MATS ? _homeFocus : -1);
    for (int i = 0; i < NUM_OPS; ++i) {
        _ops[i] = box(_body, (i % 3) * (CARD_W + CARD_GAP), OP_Y + (i / 3) * OP_STEP, CARD_W, OP_H);
        auto* label = text(_ops[i], OP_LABELS[i], prose(14), TEXT);
        lv_obj_center(label);
    }
    styleOps();
    setFooter("Arrows Move   EXE Open   HOME Exit");
}

void MatricesApp::keyHome(const KeyEvent& ev) {
    int row = _homeFocus / 3, col = _homeFocus % 3;
    switch (ev.code) {
        case KeyCode::LEFT:  if (col > 0) --col; break;
        case KeyCode::RIGHT: if (col < 2) ++col; break;
        case KeyCode::UP:    if (row > 0) --row; break;
        case KeyCode::DOWN:  if (row < 2) ++row; break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS) return;
            if (_homeFocus < NUM_MATS) { showEditor(_homeFocus); return; }
            _op = static_cast<Op>(_homeFocus - NUM_MATS);
            _step = 0;
            _pickFocus = _operand[0];
            showPick();
            return;
        default: return;
    }
    _homeFocus = row * 3 + col;
    styleCards(_homeFocus < NUM_MATS ? _homeFocus : -1);
    styleOps();
}

// ════════════════════════════════════════════════════════════════════════════
// Pick — guided operand choice
// ════════════════════════════════════════════════════════════════════════════

void MatricesApp::buildFormula(bool result) {
    // Operands chosen so far; the pending one is an empty placeholder box.
    auto operand = [&](int step) -> NodePtr {
        if (result || step < _step) return makeVariable(NAMES[_operand[step]]);
        return makeEmpty();
    };
    _formulaNode = makeRow();
    NodeRow* row = asRow(_formulaNode);
    switch (_op) {
        case Op::Add: case Op::Sub: case Op::Mul:
            row->appendChild(operand(0));
            row->appendChild(makeOperator(_op == Op::Add ? OpKind::Add : _op == Op::Sub ? OpKind::Sub : OpKind::Mul));
            row->appendChild(operand(1));
            break;
        case Op::Det: {
            auto call = makeCall("det");
            auto arg = makeRow();
            asRow(arg)->appendChild(operand(0));
            static_cast<NodeCall*>(call.get())->appendArgument(std::move(arg));
            row->appendChild(std::move(call));
            break;
        }
        case Op::Inv: case Op::Trn: {
            auto exponent = makeRow();
            if (_op == Op::Inv) {
                asRow(exponent)->appendChild(makeOperator(OpKind::Sub));
                asRow(exponent)->appendChild(makeNumber("1"));
            } else {
                asRow(exponent)->appendChild(makeVariable('T'));
            }
            row->appendChild(makePower(operand(0), std::move(exponent)));
            break;
        }
    }
    if (result && _kind != ResultKind::Error) row->appendChild(makeRelation(OpKind::Eq));
}

void MatricesApp::showPick() {
    clearView();
    _view = View::Pick;
    std::snprintf(_titleText, sizeof(_titleText), "%s: %s", OP_LABELS[static_cast<int>(_op)],
                  !binary(_op) ? "which matrix?" : _step == 0 ? "first matrix?" : "second matrix?");
    lv_label_set_text(_title, _titleText);
    buildCards(_pickFocus);
    buildFormula(false);
    createCanvas(_formula, _body, 0, 100, CONTENT_W, 60, false);
    _formula.setExpression(asRow(_formulaNode), nullptr);
    centerCanvas(_formula, _formulaNode.get(), 0, CONTENT_W);
    setFooter("LEFT/RIGHT Choose   EXE Select   BACK Back");
}

void MatricesApp::keyPick(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::LEFT:  if (_pickFocus > 0) --_pickFocus; break;
        case KeyCode::RIGHT: if (_pickFocus < NUM_MATS - 1) ++_pickFocus; break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS) return;
            _operand[_step] = _pickFocus;
            if (binary(_op) && _step == 0) {
                _step = 1;
                _pickFocus = _operand[1];
                showPick();
            } else {
                runOperation();
                showResult();
            }
            return;
        default: return;
    }
    styleCards(_pickFocus);
}

// ════════════════════════════════════════════════════════════════════════════
// Operation and result
// ════════════════════════════════════════════════════════════════════════════

void MatricesApp::runOperation() {
    using Status = MatrixEngine::Status;
    const int a = _operand[0], b = _operand[1];
    const char na = NAMES[a], nb = NAMES[b];
    char da[16], db[16];
    dims(_m[a], da, sizeof(da));
    dims(_m[b], db, sizeof(db));
    _kind = ResultKind::Error;
    _message[0] = '\0';
    const int needed = binary(_op) ? 2 : 1;
    for (int i = 0; i < needed; ++i) {
        if (!_set[_operand[i]]) {
            _problem = Problem::Empty;
            std::snprintf(_message, sizeof(_message), "%c is empty. Open %c and enter its values first.",
                          NAMES[_operand[i]], NAMES[_operand[i]]);
            return;
        }
    }
    switch (_op) {
        case Op::Add: _result = MatrixEngine::add(_m[a], _m[b]); break;
        case Op::Sub: _result = MatrixEngine::subtract(_m[a], _m[b]); break;
        case Op::Mul: _result = MatrixEngine::multiply(_m[a], _m[b]); break;
        case Op::Det: _result = MatrixEngine::determinant(_m[a]); break;
        case Op::Inv: _result = MatrixEngine::inverse(_m[a]); break;
        case Op::Trn: _result = MatrixEngine::transpose(_m[a]); break;
    }
    if (_result.ok) {
        _problem = Problem::None;
        _kind = _op == Op::Det ? ResultKind::Scalar : ResultKind::Matrix;
        return;
    }
    switch (_result.status) {
        case Status::SizeMismatch:
            _problem = Problem::SizeMismatch;
            std::snprintf(_message, sizeof(_message), "%c is %s, %c is %s. Both must be the same size to %s.",
                          na, da, nb, db, _op == Op::Sub ? "subtract" : "add");
            break;
        case Status::InnerMismatch:
            _problem = Problem::InnerMismatch;
            std::snprintf(_message, sizeof(_message), "%c is %s, %c is %s. Columns of %c must equal rows of %c.",
                          na, da, nb, db, na, nb);
            break;
        case Status::NotSquare:
            _problem = Problem::NotSquare;
            std::snprintf(_message, sizeof(_message), _op == Op::Det
                ? "%c is %s. Only a square matrix has a determinant."
                : "%c is %s. Only a square matrix can have an inverse.", na, da);
            break;
        case Status::Singular:
            _problem = Problem::Singular;
            std::snprintf(_message, sizeof(_message), "%c is singular (det = 0). No inverse.", na);
            break;
        default:
            _problem = Problem::NotFinite;
            std::snprintf(_message, sizeof(_message), "The result is too large to show.");
            break;
    }
}

void MatricesApp::showResult() {
    clearView();
    _view = View::Result;
    lv_obj_add_flag(_title, LV_OBJ_FLAG_HIDDEN);
    buildFormula(true);
    // Typeset title in the title band (y=26..53), outside the scrolling value.
    createCanvas(_formula, _screen, CONTENT_X, 26, CONTENT_W, 28, true);
    _formula.setExpression(asRow(_formulaNode), nullptr);
    lv_obj_set_pos(_body, CONTENT_X, RESULT_Y);
    lv_obj_set_height(_body, RESULT_H);
    if (_kind == ResultKind::Error) {
        auto* panel = box(_body, 0, 6, CONTENT_W, 10, ERROR_FILL);
        lv_obj_set_height(panel, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_all(panel, 10, 0);
        auto* label = text(panel, _message, prose(14), ERROR_TEXT);
        lv_obj_set_width(label, CONTENT_W - 20);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        setFooter("BACK Change matrices   EXE Done");
        return;
    }
    createCanvas(_grid, _body, 0, 0, CONTENT_W, RESULT_H, false);
    if (_kind == ResultKind::Matrix) {
        _gridNode = matrixNode(_result.mat, largest(_result.mat));
    } else {
        _gridNode = makeRow();
        asRow(_gridNode)->appendChild(valueNode(_result.scalar, 0.0));
    }
    _grid.setExpression(asRow(_gridNode), nullptr);
    centerCanvas(_grid, _gridNode.get(), 0, CONTENT_W);
    lv_obj_update_layout(_grid.obj());
    refreshResultFooter();
}

void MatricesApp::refreshResultFooter() {
    static char footer[96];
    if (_storeOpen) { setFooter("LEFT/RIGHT Choose   EXE Store   BACK Cancel"); return; }
    if (_kind == ResultKind::Scalar) { setFooter("EXE Done   BACK Back"); return; }
    const bool scroll = _grid.obj() && (_grid.hasHorizontalOverflow() || _grid.hasVerticalOverflow());
    std::snprintf(footer, sizeof(footer), "%s%s   EXE Done   BACK Back",
                  _notice[0] ? _notice : "STO Store", scroll ? "   Arrows Scroll" : "");
    setFooter(footer);
}

void MatricesApp::openStore() {
    if (_kind != ResultKind::Matrix || _storeOpen) return;
    _storeOpen = true;
    _notice[0] = '\0';
    const int height = PANEL_Y - 4 - RESULT_Y;
    lv_obj_set_height(_body, height);
    lv_obj_set_height(_grid.obj(), height);
    _panel = box(_screen, CONTENT_X, PANEL_Y, CONTENT_W, PANEL_H);
    auto* label = text(_panel, "Store in", prose(14), TEXT);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 10, 0);
    for (int i = 0; i < NUM_MATS; ++i) {
        _panelItems[i] = box(_panel, 86 + i * 74, 7, 68, 36, 0xFFFFFF);
        char value[24], size[16];
        std::snprintf(value, sizeof(value), "%c  %s", NAMES[i], _set[i] ? dims(_m[i], size, sizeof(size)) : "empty");
        auto* item = text(_panelItems[i], value, prose(12), TEXT);
        lv_obj_center(item);
        focusStyle(_panelItems[i], i == _storeFocus);
    }
    refreshResultFooter();
}

void MatricesApp::closeStore() {
    _storeOpen = false;
    if (_panel) lv_obj_delete(_panel);
    _panel = nullptr;
    std::fill(std::begin(_panelItems), std::end(_panelItems), nullptr);
    lv_obj_set_height(_body, RESULT_H);
    if (_grid.obj()) lv_obj_set_height(_grid.obj(), RESULT_H);
    refreshResultFooter();
}

void MatricesApp::store() {
    const int target = _storeFocus;
    _m[target] = _result.mat;
    _set[target] = true;
    closeStore();
    std::snprintf(_notice, sizeof(_notice), "Stored in %c.", NAMES[target]);
    refreshResultFooter();
}

void MatricesApp::keyResult(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    if (_storeOpen) {
        if (ev.code == KeyCode::LEFT && _storeFocus > 0) --_storeFocus;
        else if (ev.code == KeyCode::RIGHT && _storeFocus < NUM_MATS - 1) ++_storeFocus;
        else if ((ev.code == KeyCode::ENTER || ev.code == KeyCode::EXE) && press) { store(); return; }
        for (int i = 0; i < NUM_MATS; ++i) focusStyle(_panelItems[i], i == _storeFocus);
        return;
    }
    switch (ev.code) {
        case KeyCode::LEFT:  if (_grid.obj()) _grid.scrollBounded(24); break;
        case KeyCode::RIGHT: if (_grid.obj()) _grid.scrollBounded(-24); break;
        case KeyCode::UP:    if (_grid.obj()) _grid.scrollVerticalBounded(24); break;
        case KeyCode::DOWN:  if (_grid.obj()) _grid.scrollVerticalBounded(-24); break;
        case KeyCode::STO:   if (press) openStore(); break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (press) showHome();
            break;
        default: break;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Editor
// ════════════════════════════════════════════════════════════════════════════

void MatricesApp::refreshEditorTitle() {
    char size[16];
    std::snprintf(_titleText, sizeof(_titleText), "Matrix %c     %s", NAMES[_edit], dims(_m[_edit], size, sizeof(size)));
    lv_label_set_text(_title, _titleText);
}

void MatricesApp::showEditor(int index) {
    clearView();
    _view = View::Editor;
    _edit = index;
    _row = _col = 0;
    _typing = false;
    refreshEditorTitle();
    createCanvas(_grid, _body, 0, 0, CONTENT_W, CONTENT_H, false);
    rebuildGrid();
}

void MatricesApp::rebuildGrid() {
    auto& m = _m[_edit];
    _row = std::min(_row, m.rows - 1);
    _col = std::min(_col, m.cols - 1);
    _grid.setExpression(nullptr, nullptr);
    _grid.clearHighlightNode();
    _typingNumber = nullptr;
    _gridNode = matrixNode(m, 0.0, &_gridMatrix, false, ENTRY_DIGITS);
    _grid.setExpression(asRow(_gridNode), nullptr);
    focusCell();
}

void MatricesApp::focusCell() {
    if (!_gridMatrix) return;
    _grid.setHighlightNode(_gridMatrix->cell(static_cast<uint8_t>(_row), static_cast<uint8_t>(_col)),
                           lv_color_hex(_typing ? 0x000000 : ACCENT_DARK));
    MathCanvas::HighlightBox highlight;
    highlight.enabled = true;
    highlight.fill = lv_color_hex(_typing ? 0xFFFFFF : CELL_FILL);
    highlight.border = lv_color_hex(ACCENT);
    highlight.borderWidth = _typing ? 2 : 0;
    highlight.minWidth = 16;
    highlight.caret = _typing;
    _grid.setHighlightBox(highlight);
    centerCanvas(_grid, _gridNode.get(), 0, CONTENT_W);
    if (_sizeOpen) setFooter("UP/DOWN Size   LEFT/RIGHT Field   EXE Done   BACK Cancel");
    else if (_typing) setFooter("EXE Confirm   DEL Erase   (-) Sign   BACK Cancel");
    else setFooter("EXE Next   AC Clear   TOOLS Size   BACK Done");
}

void MatricesApp::startTyping(bool keepValue) {
    _typing = true;
    _negative = false;
    _len = 0;
    _buf[0] = '\0';
    if (keepValue) {
        const double v = _m[_edit].data[_row][_col];
        char value[32];
        std::snprintf(value, sizeof(value), "%.10g", std::fabs(v));
        if (!std::strchr(value, 'e') && std::strlen(value) <= static_cast<size_t>(BUF_LEN)) {
            std::strcpy(_buf, value);
            _len = static_cast<int>(std::strlen(_buf));
            _negative = v < 0;
        }
    }
    _typingNumber = nullptr;   // force the typing structure on first refresh
}

// WHY: digits only change the text of the typed number, in place (the text
// stays within std::string's small buffer), so a keystroke allocates nothing.
// Only a change of structure (sign, empty <-> number) rebuilds this one cell.
void MatricesApp::refreshTypingCell() {
    if (!_gridMatrix) return;
    auto* cell = static_cast<NodeRow*>(_gridMatrix->cell(static_cast<uint8_t>(_row), static_cast<uint8_t>(_col)));
    const bool hasMinus = cell && cell->childCount() > 0 && cell->child(0)->type() == NodeType::Operator;
    if (_typingNumber && _len > 0 && hasMinus == _negative) {
        _typingNumber->setValue(_buf);
        centerCanvas(_grid, _gridNode.get(), 0, CONTENT_W);
        _grid.invalidate();
        return;
    }
    auto row = makeRow();
    if (_negative) asRow(row)->appendChild(makeOperator(OpKind::Sub));
    if (_len > 0) {
        auto number = makeNumber(_buf);
        _typingNumber = static_cast<NodeNumber*>(number.get());
        asRow(row)->appendChild(std::move(number));
    } else {
        _typingNumber = nullptr;
        asRow(row)->appendChild(makeEmpty());
    }
    _gridMatrix->setCell(static_cast<uint8_t>(_row), static_cast<uint8_t>(_col), std::move(row));
    focusCell();
}

void MatricesApp::commitTyping() {
    if (!_typing) return;
    double v = _len ? std::strtod(_buf, nullptr) : 0.0;
    if (_negative) v = -v;
    if (v == 0.0 || !std::isfinite(v)) v = 0.0;
    _m[_edit].data[_row][_col] = v;
    _set[_edit] = true;
    _typing = false;
    _typingNumber = nullptr;
    _gridMatrix->setCell(static_cast<uint8_t>(_row), static_cast<uint8_t>(_col), valueNode(v, 0.0, ENTRY_DIGITS));
    focusCell();
}

void MatricesApp::cancelTyping() {
    if (!_typing) return;
    _typing = false;
    _typingNumber = nullptr;
    _gridMatrix->setCell(static_cast<uint8_t>(_row), static_cast<uint8_t>(_col),
                         valueNode(_m[_edit].data[_row][_col], 0.0, ENTRY_DIGITS));
    focusCell();
}

void MatricesApp::moveCell(int dr, int dc) {
    const auto& m = _m[_edit];
    _row = std::max(0, std::min(m.rows - 1, _row + dr));
    _col = std::max(0, std::min(m.cols - 1, _col + dc));
    focusCell();
}

void MatricesApp::advanceCell() {
    const auto& m = _m[_edit];
    if (_col + 1 < m.cols) ++_col;
    else if (_row + 1 < m.rows) { ++_row; _col = 0; }
    focusCell();
}

void MatricesApp::openSize() {
    _sizeOpen = true;
    _sizeField = 0;
    _sizeOrigRows = _sizeRows = _m[_edit].rows;
    _sizeOrigCols = _sizeCols = _m[_edit].cols;
    lv_obj_set_height(_body, PANEL_Y - 4 - CONTENT_Y);
    lv_obj_set_height(_grid.obj(), PANEL_Y - 4 - CONTENT_Y);
    _panel = box(_screen, CONTENT_X, PANEL_Y, CONTENT_W, PANEL_H);
    const char* names[] = {"Rows", "Columns"};
    for (int i = 0; i < 2; ++i) {
        _panelItems[i] = box(_panel, 5 + i * 151, 5, 146, 40, 0xFFFFFF);
        auto* label = text(_panelItems[i], names[i], prose(14), TEXT);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 10, 0);
        _panelValues[i] = text(_panelItems[i], "", prose(14), ACCENT);
        lv_obj_align(_panelValues[i], LV_ALIGN_RIGHT_MID, -14, 0);
    }
    refreshSize();
}

void MatricesApp::refreshSize() {
    static char values[2][4];
    std::snprintf(values[0], sizeof(values[0]), "%d", _sizeRows);
    std::snprintf(values[1], sizeof(values[1]), "%d", _sizeCols);
    for (int i = 0; i < 2; ++i) {
        focusStyle(_panelItems[i], i == _sizeField);
        if (_panelValues[i]) lv_label_set_text_static(_panelValues[i], values[i]);
    }
    auto& m = _m[_edit];
    if (m.rows != _sizeRows || m.cols != _sizeCols) {
        // Values outside the new size stay in storage: shrinking and growing
        // again within the session shows them unchanged.
        m.rows = _sizeRows;
        m.cols = _sizeCols;
        rebuildGrid();
        refreshEditorTitle();
    } else {
        focusCell();
    }
}

void MatricesApp::closeSize(bool apply) {
    if (!_sizeOpen) return;
    if (!apply) { _sizeRows = _sizeOrigRows; _sizeCols = _sizeOrigCols; refreshSize(); }
    _sizeOpen = false;
    if (_panel) lv_obj_delete(_panel);
    _panel = nullptr;
    std::fill(std::begin(_panelItems), std::end(_panelItems), nullptr);
    std::fill(std::begin(_panelValues), std::end(_panelValues), nullptr);
    lv_obj_set_height(_body, CONTENT_H);
    lv_obj_set_height(_grid.obj(), CONTENT_H);
    focusCell();
}

void MatricesApp::keyEditor(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    const KeyCode code = ev.code;
    if (_sizeOpen) {
        const int digit = keyCodeDigitValue(code);
        int& value = _sizeField == 0 ? _sizeRows : _sizeCols;
        if (code == KeyCode::LEFT) _sizeField = 0;
        else if (code == KeyCode::RIGHT) _sizeField = 1;
        else if (code == KeyCode::UP) value = std::min(MAX_DIM, value + 1);
        else if (code == KeyCode::DOWN) value = std::max(1, value - 1);
        else if (digit >= 1 && digit <= MAX_DIM && press) value = digit;
        else if ((code == KeyCode::ENTER || code == KeyCode::EXE) && press) { closeSize(true); return; }
        else return;
        refreshSize();
        return;
    }
    const int digit = keyCodeDigitValue(code);
    if (digit >= 0 || code == KeyCode::DOT) {
        if (!press) return;
        if (!_typing) startTyping(false);
        if (code == KeyCode::DOT) {
            if (std::strchr(_buf, '.') || _len + 2 > BUF_LEN) return;
            if (_len == 0) _buf[_len++] = '0';
            _buf[_len++] = '.';
        } else {
            if (_len >= BUF_LEN) return;
            if (_len == 1 && _buf[0] == '0') _len = 0;   // no leading zeros
            _buf[_len++] = static_cast<char>('0' + digit);
        }
        _buf[_len] = '\0';
        refreshTypingCell();
        return;
    }
    switch (code) {
        case KeyCode::SUB: case KeyCode::NEGATE: case KeyCode::NEG:
            if (!press) return;
            if (!_typing) { startTyping(false); _negative = true; }
            else _negative = !_negative;
            refreshTypingCell();
            return;
        case KeyCode::DEL:
            if (!_typing) startTyping(true);
            if (_len > 0) _buf[--_len] = '\0';
            else _negative = false;
            refreshTypingCell();
            return;
        case KeyCode::AC:
            if (!press) return;
            if (_typing) { _len = 0; _buf[0] = '\0'; _negative = false; refreshTypingCell(); return; }
            _m[_edit].data[_row][_col] = 0.0;
            _set[_edit] = true;
            _gridMatrix->setCell(static_cast<uint8_t>(_row), static_cast<uint8_t>(_col), valueNode(0.0, 0.0, ENTRY_DIGITS));
            focusCell();
            return;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (!press) return;
            commitTyping();
            advanceCell();
            return;
        case KeyCode::LEFT:  commitTyping(); moveCell(0, -1); return;
        case KeyCode::RIGHT: commitTyping(); moveCell(0, 1); return;
        case KeyCode::UP:    commitTyping(); moveCell(-1, 0); return;
        case KeyCode::DOWN:  commitTyping(); moveCell(1, 0); return;
        case KeyCode::TOOLBOX:
            if (!press) return;
            commitTyping();
            openSize();
            return;
        default: return;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Dispatch
// ════════════════════════════════════════════════════════════════════════════

bool MatricesApp::navigateBack() {
    if (!_screen) return false;
    switch (_view) {
        case View::Home:
            return false;
        case View::Pick:
            if (_step == 1) { _step = 0; _pickFocus = _operand[0]; showPick(); }
            else { _homeFocus = NUM_MATS + static_cast<int>(_op); showHome(); }
            return true;
        case View::Editor:
            if (_sizeOpen) closeSize(false);
            else if (_typing) cancelTyping();
            else { _homeFocus = _edit; showHome(); }
            return true;
        case View::Result:
            if (_storeOpen) { closeStore(); return true; }
            // One step back: the last operand choice, with its selection kept.
            _step = binary(_op) ? 1 : 0;
            _pickFocus = _operand[_step];
            showPick();
            return true;
    }
    return false;
}

void MatricesApp::handleKey(const KeyEvent& ev) {
    if (!_screen) return;
    if (ev.action != KeyAction::PRESS && ev.action != KeyAction::REPEAT) return;
    const bool navigation = ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT ||
                            ev.code == KeyCode::UP || ev.code == KeyCode::DOWN;
    // Held keys repeat navigation and erasing only, never a confirmation.
    if (ev.action == KeyAction::REPEAT && !navigation && ev.code != KeyCode::DEL) return;
    if (ev.code == KeyCode::BACK) { if (ev.action == KeyAction::PRESS) navigateBack(); return; }
    switch (_view) {
        case View::Home:   keyHome(ev); break;
        case View::Pick:   keyPick(ev); break;
        case View::Editor: keyEditor(ev); break;
        case View::Result: keyResult(ev); break;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator assertions (read-only)
// ════════════════════════════════════════════════════════════════════════════

bool MatricesApp::debugCheck(const std::string& query, std::string& detail) const {
    std::istringstream in(query);
    std::string what;
    in >> what;
    auto index = [](const std::string& name) { return name.empty() ? std::string::npos : std::string("ABC").find(name[0]); };
    auto close = [](double a, double b) { return std::fabs(a - b) <= 1e-9 * (1.0 + std::fabs(b)); };
    const char* views[] = {"home", "pick", "editor", "result"};
    const char* problems[] = {"none", "empty", "size", "inner", "square", "singular", "finite"};
    char buf[96];
    if (what == "view") {
        std::string v; in >> v;
        detail = views[static_cast<int>(_view)];
        return v == detail;
    }
    if (what == "cell" || what == "dims" || what == "set") {
        std::string name; in >> name;
        const size_t i = index(name);
        if (i >= static_cast<size_t>(NUM_MATS)) { detail = "bad matrix"; return false; }
        const auto& m = _m[i];
        if (what == "dims") {
            int r = 0, c = 0; in >> r >> c;
            std::snprintf(buf, sizeof(buf), "%dx%d", m.rows, m.cols); detail = buf;
            return m.rows == r && m.cols == c;
        }
        if (what == "set") { int s = 0; in >> s; detail = _set[i] ? "1" : "0"; return _set[i] == (s != 0); }
        int r = -1, c = -1; double v = 0; in >> r >> c >> v;
        if (r < 0 || c < 0 || r >= MAX_DIM || c >= MAX_DIM) { detail = "bad cell"; return false; }
        std::snprintf(buf, sizeof(buf), "%.17g", m.data[r][c]); detail = buf;
        return close(m.data[r][c], v);
    }
    if (what == "kind") {
        const char* kinds[] = {"none", "matrix", "scalar", "error"};
        std::string k; in >> k; detail = kinds[static_cast<int>(_kind)];
        return k == detail;
    }
    if (what == "error") {
        std::string p; in >> p; detail = problems[static_cast<int>(_problem)];
        return p == detail && _kind == ResultKind::Error;
    }
    if (what == "message") {
        std::string rest; std::getline(in >> std::ws, rest); detail = _message;
        return !rest.empty() && detail.find(rest) != std::string::npos;
    }
    if (what == "scalar") {
        double v = 0; in >> v;
        std::snprintf(buf, sizeof(buf), "%.17g", _result.scalar); detail = buf;
        return _kind == ResultKind::Scalar && close(_result.scalar, v);
    }
    if (what == "result") {
        int r = 0, c = 0; double v = 0; in >> r >> c >> v;
        if (_kind != ResultKind::Matrix || r < 0 || c < 0 || r >= _result.mat.rows || c >= _result.mat.cols) {
            detail = "no such result cell"; return false;
        }
        std::snprintf(buf, sizeof(buf), "%.17g", _result.mat.data[r][c]); detail = buf;
        return close(_result.mat.data[r][c], v);
    }
    if (what == "resultdims") {
        int r = 0, c = 0; in >> r >> c;
        std::snprintf(buf, sizeof(buf), "%dx%d", _result.mat.rows, _result.mat.cols); detail = buf;
        return _kind == ResultKind::Matrix && _result.mat.rows == r && _result.mat.cols == c;
    }
    if (what == "focus" || what == "pickfocus") {
        int f = -1; in >> f;
        const int actual = what == "focus" ? _homeFocus : _pickFocus;
        detail = std::to_string(actual);
        return f == actual;
    }
    if (what == "editcell") {
        int r = -1, c = -1; in >> r >> c;
        std::snprintf(buf, sizeof(buf), "%d %d", _row, _col); detail = buf;
        return _view == View::Editor && r == _row && c == _col;
    }
    if (what == "typing" || what == "size_open" || what == "store_open") {
        int s = 0; in >> s;
        const bool actual = what == "typing" ? _typing : what == "size_open" ? _sizeOpen : _storeOpen;
        detail = actual ? "1" : "0";
        return actual == (s != 0);
    }
    if (what == "step") { int s = -1; in >> s; detail = std::to_string(_step); return s == _step; }
    detail = "unknown query";
    return false;
}
