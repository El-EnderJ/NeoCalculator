// SPDX-License-Identifier: GPL-3.0-or-later
// SequencesEditor.cpp — writing a sequence: type, cases, formulas, conditions,
// first index and initial terms. See SequencesApp.h.
//
// Every key goes straight to the engine, so leaving the editor never loses
// anything and the line at the bottom shows the first terms, or what is wrong.

#include "SequencesApp.h"
#include "SequencesUi.h"
#include "../input/generated/ProductionKeypadMap.generated.h"
#include "../math/MathInputCalls.h"
#include "../math/ToolboxCatalog.h"
#include "../math/VariableManager.h"
#include "../ui/Toolbox.h"

#include <algorithm>

using namespace vpam;
using namespace numos::seqapp;
namespace sq = numos::seq;
using numos::input::SemanticId;

namespace {

constexpr int FORMULA_Y = 45, FORMULA_H = 100, BOTTOM_Y = 150;

NodeRow* rowOf(const NodePtr& n) { return static_cast<NodeRow*>(n.get()); }

template <class... Nodes>
NodePtr rowWith(Nodes... nodes) {
    auto r = makeRow();
    (rowOf(r)->appendChild(std::move(nodes)), ...);
    return r;
}

bool isTerm(const MathNode* n) { return n && n->type() == NodeType::Subscript; }

// How many nodes before the caret are one term: uₙ, S_u(…) or u(…).
int termLength(const Cursor& c) {
    if (c.digit || !c.row || c.index < 1) return 0;
    const MathNode* left = c.row->child(c.index - 1);
    if (isTerm(left)) return 1;
    if (left->type() != NodeType::Paren || c.index < 2) return 0;
    const MathNode* name = c.row->child(c.index - 2);
    if (isTerm(name)) return 2;
    return name->type() == NodeType::Variable && sq::sequenceOf(static_cast<const NodeVariable*>(name)->name()) >= 0 ? 2 : 0;
}

bool insideTerm(const Cursor& c) { return c.row && isTerm(c.row->parent()); }

}  // namespace

// ── Fields ──────────────────────────────────────────────────────────────────

std::vector<SequencesApp::Field> SequencesApp::fields() const {
    const Written& w = _w[_seq];
    std::vector<Field> out{{FieldKind::TYPE, 0}, {FieldKind::CASES, 0}};
    for (uint8_t b = 0; b < w.branches; ++b) {
        out.push_back({FieldKind::RULE, b});
        if (w.branches > 1) out.push_back({FieldKind::CONDITION, b});
    }
    out.push_back({FieldKind::FIRST, 0});
    for (uint8_t k = 0; k < sq::order(w.type); ++k) out.push_back({FieldKind::INITIAL, k});
    return out;
}

int SequencesApp::labelRight() const { return 6 + richWidth(named(_seq, sq::order(_w[_seq].type)) + " =", 14) + 2; }

SequencesApp::Box SequencesApp::box(const Field& f) const {
    const Written& w = _w[_seq];
    const int left = labelRight() + 2, pitch = FORMULA_H / w.branches, y = FORMULA_Y + f.index * pitch;
    switch (f.kind) {
        case FieldKind::TYPE: return {28, 0, 316, 21};
        case FieldKind::CASES: return {54, 23, 174, 42};
        case FieldKind::RULE: return w.branches == 1 ? Box{left, y, 316, y + pitch - 1} : Box{left + 7, y, 195, y + pitch - 2};
        case FieldKind::CONDITION: return {212, y, 316, y + pitch - 2};
        case FieldKind::FIRST: return {64, BOTTOM_Y, 112, BOTTOM_Y + 22};
        case FieldKind::INITIAL: {
            const int from = 116, width = (316 - from) / sq::order(w.type), x = from + f.index * width;
            return {x + 6 + richWidth(at(_seq, w.first + f.index) + " =", 14), BOTTOM_Y, x + width - 2, BOTTOM_Y + 22};
        }
    }
    return {0, 0, 0, 0};
}

NodePtr* SequencesApp::activeTree() {
    Written& w = now();
    const Field f = field();
    switch (f.kind) {
        case FieldKind::RULE: return &w.rule[f.index];
        case FieldKind::CONDITION: return w.test[f.index] == sq::Test::Otherwise ? nullptr : &w.condition[f.index];
        case FieldKind::INITIAL: return &w.initial[f.index];
        default: return nullptr;
    }
}

void SequencesApp::openEditor(int seq) {
    _seq = seq;
    _tabs = false;
    _view = View::EDIT;
    _typing = _typingStep = false;
    hideCanvases();
    setField(_w[seq].empty() ? 0 : 2);
}

void SequencesApp::setField(int index, bool atStart) {
    _typing = false;
    _field = std::max(0, std::min(index, static_cast<int>(fields().size()) - 1));
    if (NodePtr* tree = activeTree()) {
        _cursor.init(rowOf(*tree));
        // A lone empty box is typed into from its left side.
        const bool empty = blank(tree->get());
        if (!atStart && !empty) {
            _cursor.moveLeft();                            // wraps to the end of the row
            while (insideTerm(_cursor.cursor())) _cursor.moveRight();
            for (int i = 0; i < 64 && !(_cursor.cursor().row == rowOf(*tree) && _cursor.cursor().atEnd()); ++i) _cursor.moveRight();
        }
    }
    refresh();
}

// The field with the problem of this sequence, from the engine's diagnosis.
int SequencesApp::firstProblem(std::string& text) const {
    const sq::Diagnosis& d = _engine->diagnosis(_seq);
    if (d.ok()) return -1;
    text = problemText(_seq);
    const FieldKind kind = d.part == sq::Part::Condition ? FieldKind::CONDITION : d.part == sq::Part::Initial ? FieldKind::INITIAL : FieldKind::RULE;
    const std::vector<Field> all = fields();
    for (size_t i = 0; i < all.size(); ++i) if (all[i].kind == kind && all[i].index == d.index) return static_cast<int>(i);
    return 2;
}

std::string SequencesApp::problemText(int seq) const {
    const sq::Diagnosis& d = _engine->diagnosis(seq);
    using E = sq::Error;
    const int other = sq::sequenceOf(d.problem.letter);
    const std::string name = other >= 0 ? letter(other) : std::string(1, d.problem.letter ? d.problem.letter : '?');
    const std::string own = other >= 0 ? named(other, 0) : name;
    auto one = [&](Str s, const std::string& a) { return format(tr(s), a.c_str()); };
    switch (d.problem.error) {
        case E::None: case E::COUNT: return "";
        case E::Empty: return d.part == sq::Part::Initial ? tr(S_F_VALUE_MISSING) : tr(S_E_EMPTY);
        case E::Incomplete: return tr(S_E_INCOMPLETE);
        case E::Unsupported: return tr(S_E_UNSUPPORTED);
        case E::UnknownLetter: return one(S_E_LETTER, name);
        case E::NeedsIndex: return format(tr(S_E_INDEX), name.c_str());
        case E::SumNeedsIndex: return tr(S_E_SUM_INDEX);
        case E::BadSum: return tr(S_E_SIGMA);
        case E::IndexInside: return tr(S_E_INSIDE);
        case E::TooLong: return tr(S_E_LONG);
        case E::NeedsRelation: return tr(S_E_RELATION);
        case E::NeedsOther: return one(S_E_OTHER, name);
        case E::SelfExplicit: return tr(S_E_SELF);
        case E::SelfAhead: return format(tr(S_E_AHEAD), named(seq, sq::order(_w[seq].type)).c_str(), (sq::order(_w[seq].type) == 2 ? named(seq, 1) + ", " : "") .append(named(seq, 0)).c_str());
        case E::InitialUses: return tr(S_E_INITIAL);
        case E::Circular: {
            // The names on the way round, sums as S_u.
            std::vector<std::string> who;
            for (int i = 0; i < d.cycleLength; ++i) {
                const int c = d.cycle[i];
                const std::string s = c < SEQS ? letter(c) : sumName(c - SEQS);
                if (who.empty() || who.back() != s) who.push_back(s);
            }
            if (who.size() == 1) return one(S_E_CIRCULAR1, who[0]);
            if (who.size() == 2) return format(tr(S_E_CIRCULAR2), who[0].c_str(), who[1].c_str(), who[1].c_str(), who[0].c_str());
            return format(tr(S_E_CIRCULAR3), who[0].c_str(), who[1].c_str(), who[2].c_str());
        }
    }
    return "";
}

void SequencesApp::textChanged() {
    define(_seq);
    markChanged();
    refresh();
}

void SequencesApp::refreshEditor() {
    const std::vector<Field> all = fields();
    _field = std::min(_field, static_cast<int>(all.size()) - 1);
    Written& w = now();
    bool used[CANVASES] = {};
    for (size_t i = 0; i < all.size(); ++i) {
        const Field f = all[i];
        if (f.kind != FieldKind::RULE && f.kind != FieldKind::CONDITION && f.kind != FieldKind::INITIAL) continue;
        const bool condition = f.kind == FieldKind::CONDITION;
        if (condition && w.test[f.index] == sq::Test::Otherwise) continue;
        const int canvas = f.kind == FieldKind::RULE ? f.index : condition ? sq::BRANCHES + f.index : 2 * sq::BRANCHES + f.index;
        Box b = box(f);
        if (condition && w.test[f.index] != sq::Test::Relation) b.x2 -= 46;      // room for "is even"
        NodeRow* row = rowOf(f.kind == FieldKind::RULE ? w.rule[f.index] : condition ? w.condition[f.index] : w.initial[f.index]);
        used[canvas] = true;
        place(canvas, row, b.x1 + 1, b.y1 + 1, b.x2 - 1, b.y2 - b.y1 - 1, static_cast<int>(i) == _field);
    }
    for (int c = 0; c < CANVASES; ++c)
        if (!used[c]) { _canvas[c].stopCursorBlink(); _canvas[c].setExpression(nullptr, nullptr); sui::setHidden(_canvas[c].obj(), true); }
    _message.clear();
    _problem = firstProblem(_message) >= 0;
    if (_problem) return;
    const std::string start = at(_seq, _engine->first(_seq)) + ", …  =  ";
    _message = start + firstTerms(_seq, 12, 306 - richWidth(start, 12));
}

// "otherwise" stays the last case: the one that comes in goes before it, and
// leaves the same way. Nothing typed is lost.
void SequencesApp::setBranches(int count) {
    Written& w = now();
    auto swapWithNext = [&](int b) {
        std::swap(w.rule[b], w.rule[b + 1]);
        std::swap(w.condition[b], w.condition[b + 1]);
        std::swap(w.test[b], w.test[b + 1]);
    };
    while (w.branches < count) { if (w.branches > 1 && w.test[w.branches - 1] == sq::Test::Otherwise) swapWithNext(w.branches - 1); ++w.branches; }
    while (w.branches > count) { if (w.branches > 2 && w.test[w.branches - 1] == sq::Test::Otherwise) swapWithNext(w.branches - 2); --w.branches; }
    textChanged();
}

// ── Keys of the editor ──────────────────────────────────────────────────────

void SequencesApp::keyEditor(const KeyEvent& ev) {
    Written& w = now();
    const Field f = field();
    const int count = static_cast<int>(fields().size());
    const auto id = static_cast<SemanticId>(ev.semanticId);
    if (ev.code == KeyCode::FORMAT || ev.code == KeyCode::FREE_EQ) {
        if (f.kind != FieldKind::CONDITION) return;
        w.test[f.index] = static_cast<sq::Test>((static_cast<int>(w.test[f.index]) + 1) % 4);
        // An untouched condition starts with the term before, the usual case.
        const bool parity = w.test[f.index] == sq::Test::Even || w.test[f.index] == sq::Test::Odd;
        if (parity && blank(w.condition[f.index].get())) w.condition[f.index] = rowWith(w.type == sq::Type::Explicit ? makeVariable('n') : term(static_cast<char>('u' + _seq), sq::order(w.type) - 1));
        define(_seq);
        markChanged();
        setField(_field);
        return;
    }
    if (sui::isExe(ev)) {
        std::string text;
        const int problem = firstProblem(text);
        const sq::Error e = _engine->diagnosis(_seq).problem.error;
        // What another sequence lacks is written there, not here.
        if (problem < 0 || e == sq::Error::NeedsOther || e == sq::Error::Circular) { show(View::DEFINE); return; }
        if (problem != _field) setField(problem);
        return;
    }
    switch (f.kind) {
        case FieldKind::TYPE: {
            const int now = sq::order(w.type), to = now + (ev.code == KeyCode::RIGHT) - (ev.code == KeyCode::LEFT);
            if (to != now && to >= 0 && to <= 2) { w.type = static_cast<sq::Type>(to); textChanged(); return; }
            break;
        }
        case FieldKind::CASES: {
            int digit = -1;
            int to = w.branches + (ev.code == KeyCode::RIGHT) - (ev.code == KeyCode::LEFT);
            if (digitKey(ev, digit)) to = digit;
            if (to != w.branches && to >= 1 && to <= sq::BRANCHES) { setBranches(to); return; }
            break;
        }
        case FieldKind::FIRST:
            if (typeNumber(ev, w.first, 0, sq::FIRST_MAX)) { textChanged(); return; }
            if (ev.code == KeyCode::RIGHT) { setField(_field + 1); return; }
            break;
        default:
            if (editKey(ev)) return;
            break;
    }
    if (ev.code == KeyCode::DOWN && _field + 1 < count) setField(_field + 1);
    else if (ev.code == KeyCode::UP && _field > 0) setField(_field - 1);
    else if (f.kind == FieldKind::CONDITION && !activeTree()) {
        // Typing over "otherwise" makes a condition of it.
        int digit;
        if (ev.code == KeyCode::LEFT) setField(_field - 1);
        else if (digitKey(ev, digit) || ev.code == KeyCode::VAR_X || (id >= SemanticId::alpha_A && id <= SemanticId::alpha_Z)) {
            w.test[f.index] = sq::Test::Relation;
            setField(_field);
            editKey(ev);
        }
    }
}

// The letter a new variable gets where the caret is: the k of the Σ around it,
// the x of an integral, otherwise n.
char SequencesApp::indexLetter() const {
    const Cursor& c = _cursor.cursor();
    const MathNode* below = c.row;
    for (const MathNode* node = c.row ? c.row->parent() : nullptr; node; below = node, node = node->parent()) {
        const MathNode* name = nullptr;
        if (node->type() == NodeType::Summation && (below == node->child(2) || below == node->child(0))) name = node->child(0);
        else if (const auto* area = node->type() == NodeType::DefIntegral ? static_cast<const NodeDefIntegral*>(node) : nullptr; area && (below == area->body() || below == area->variable())) name = area->variable();
        if (!name) continue;
        for (int i = 0; i < name->childCount(); ++i)
            if (name->child(i)->type() == NodeType::Variable) return static_cast<const NodeVariable*>(name->child(i))->name();
        return node->type() == NodeType::Summation ? 'k' : 'x';
    }
    return 'n';
}

int SequencesApp::quickInserts(Insert out[4]) const {
    const char me = static_cast<char>('u' + _seq), a = static_cast<char>('u' + (_seq == 0)), b = static_cast<char>('u' + (_seq == 2 ? 1 : 2));
    int n = 0;
    auto add = [&](char l, int shift, int kind) { out[n++] = {l, static_cast<int8_t>(shift), static_cast<uint8_t>(kind)}; };
    switch (_w[_seq].type) {
        case sq::Type::Explicit: add(a, 0, 0); add(a, 1, 0); add(a, 0, 1); add(b, 0, 0); break;
        case sq::Type::First: add(me, 0, 0); add(a, 0, 0); add(b, 0, 0); add(a, 0, 1); break;
        case sq::Type::Second: add(me, 1, 0); add(me, 0, 0); add(a, 0, 0); add(b, 0, 0); break;
    }
    return n;
}

std::string SequencesApp::insertName(const Insert& i) {
    const int seq = i.letter - 'u';
    return i.kind == 0 ? named(seq, i.shift) : i.kind == 1 ? sumName(seq) + "(n)" : letter(seq) + "(…)";
}

void SequencesApp::insertTerm(char name, int shift) {
    _cursor.insertVariable(name);
    const Cursor& c = _cursor.cursor();
    c.row->replaceChild(c.index - 1, term(name, shift));
}

void SequencesApp::insertSum(char name) {
    _cursor.insertVariable(name);
    _cursor.insertVariable('n');
    const Cursor& c = _cursor.cursor();
    c.row->replaceChild(c.index - 2, makeSubscript(rowWith(makeVariable('S')), rowWith(makeVariable(name))));
    c.row->replaceChild(c.index - 1, makeParen(rowWith(makeVariable('n'))));
}

void SequencesApp::insertAny(char name) {
    _cursor.insertVariable(name);
    _cursor.insertParen();
}

void SequencesApp::insert(const Insert& i) {
    if (_view != View::EDIT || !activeTree()) { refresh(); return; }
    if (i.kind == 0) insertTerm(i.letter, i.shift);
    else if (i.kind == 1) insertSum(i.letter);
    else insertAny(i.letter);
    textChanged();
}

// A power, a fraction or ! takes the whole term before the caret, not only its
// last node.
bool SequencesApp::wrapTerm(KeyCode code) {
    const Cursor c = _cursor.cursor();
    const int length = termLength(c);
    if (!length) return false;
    NodeRow* row = c.row;
    const int from = c.index - length;
    _cursor.focusSlot(row);                                // the caret must not point past the end meanwhile
    auto base = makeRow();
    for (int i = 0; i < length; ++i) rowOf(base)->appendChild(row->removeChild(from));
    auto slot = rowWith(makeEmpty());
    NodeRow* inside = rowOf(slot);
    if (code == KeyCode::FACT) {
        row->insertChild(from, makeFunction(FuncKind::Factorial, std::move(base)));
        for (int i = 0; i < 64 && !(_cursor.cursor().row == row && _cursor.cursor().index == from + 1 && !_cursor.cursor().digit); ++i) _cursor.moveRight();
        return true;
    }
    row->insertChild(from, code == KeyCode::FRAC ? makeFraction(std::move(base), std::move(slot)) : makePower(std::move(base), std::move(slot)));
    _cursor.focusSlot(inside);
    if (code == KeyCode::SQUARE) _cursor.insertDigit('2');
    return true;
}

bool SequencesApp::editKey(const KeyEvent& ev) {
    if (!activeTree()) return false;
    const Cursor before = _cursor.cursor();
    const auto id = static_cast<SemanticId>(ev.semanticId);
    const bool condition = field().kind == FieldKind::CONDITION;
    auto relation = [&](OpKind k) {
        if (condition) now().test[field().index] = sq::Test::Relation;
        _cursor.insertOperator(k);
    };
    auto slotted = [&](NodePtr node, int child, int index = 0) {
        auto* slot = static_cast<NodeRow*>(node->child(child));
        _cursor.insertPrepared(std::move(node), slot, index);
    };
    auto call = [&](const char* name) {
        auto c = makeCall(name);
        for (int i = 0; i < 2; ++i) static_cast<NodeCall*>(c.get())->appendArgument(emptyRow());
        slotted(std::move(c), 0);
    };
    // Same keys and templates as Calculation.
    switch (id) {
        case SemanticId::left_bracket: _cursor.insertParen(DelimKind::Bracket); textChanged(); return true;
        case SemanticId::right_bracket: _cursor.closeBracket(); textChanged(); return true;
        case SemanticId::nth_root_template: { auto degree = emptyRow(); auto* slot = rowOf(degree); _cursor.insertPrepared(makeRoot(nullptr, std::move(degree)), slot); textChanged(); return true; }
        case SemanticId::absolute_value: slotted(makeParen(nullptr, DelimKind::Bar), 0); textChanged(); return true;
        case SemanticId::definite_integral: slotted(makeDefIntegral(), 0); textChanged(); return true;
        case SemanticId::summation: slotted(makeSummation(rowWith(makeVariable('k'), makeRelation(OpKind::Eq), makeEmpty()), nullptr, nullptr), 0, 2); textChanged(); return true;
        case SemanticId::combination: call("binomial"); textChanged(); return true;
        case SemanticId::permutation: call("perm"); textChanged(); return true;
        case SemanticId::pow10: _cursor.insertPowerOfTen(); textChanged(); return true;
        case SemanticId::asin: _cursor.insertFunction(FuncKind::ArcSin); textChanged(); return true;
        case SemanticId::acos: _cursor.insertFunction(FuncKind::ArcCos); textChanged(); return true;
        case SemanticId::atan: _cursor.insertFunction(FuncKind::ArcTan); textChanged(); return true;
        case SemanticId::pow_e: slotted(makePower(rowWith(makeConstant(ConstKind::E)), emptyRow()), 1); textChanged(); return true;
        case SemanticId::reciprocal:
            if (!wrapTerm(KeyCode::POW)) _cursor.insertPower();
            _cursor.insertOperator(OpKind::Sub);
            _cursor.insertDigit('1');
            textChanged();
            return true;
        case SemanticId::less_equal: relation(OpKind::Le); textChanged(); return true;
        case SemanticId::greater_equal: relation(OpKind::Ge); textChanged(); return true;
        case SemanticId::not_equal: relation(OpKind::Ne); textChanged(); return true;
        default: break;
    }
    if (id >= SemanticId::alpha_A && id <= SemanticId::alpha_Z) {
        const char name = static_cast<char>('A' + static_cast<int>(id) - static_cast<int>(SemanticId::alpha_A));
        if (sq::sequenceOf(name) >= 0) insertTerm(static_cast<char>(name + 32), 0);
        else _cursor.insertVariable(sq::isIndexLetter(name) ? 'n' : name);
        textChanged();
        return true;
    }
    int digit;
    if (digitKey(ev, digit)) { _cursor.insertDigit(static_cast<char>('0' + digit)); textChanged(); return true; }
    switch (ev.code) {
        case KeyCode::F1: case KeyCode::F2: case KeyCode::F3: case KeyCode::F4: {
            Insert q[4];
            const int i = static_cast<int>(ev.code) - static_cast<int>(KeyCode::F1);
            if (field().kind != FieldKind::INITIAL && i < quickInserts(q)) insert(q[i]);
            return true;
        }
        case KeyCode::VAR: if (field().kind != FieldKind::INITIAL) openPanel(Panel::INSERT); return true;
        case KeyCode::TOOLBOX:
            ui::toolbox::open(_screen, {this, &_cursor, numos::toolbox::Calculation, [](void* owner) { static_cast<SequencesApp*>(owner)->textChanged(); }, MathStyle::TEXT});
            return true;
        case KeyCode::DOT: _cursor.insertDigit('.'); break;
        case KeyCode::ADD: _cursor.insertOperator(OpKind::Add); break;
        case KeyCode::SUB: case KeyCode::NEG: case KeyCode::NEGATE: _cursor.insertOperator(OpKind::Sub); break;
        case KeyCode::MUL: _cursor.insertOperator(OpKind::Mul); break;
        case KeyCode::DIVIDE: _cursor.insertOperator(OpKind::Div); break;
        case KeyCode::DIV: case KeyCode::FRAC: if (!wrapTerm(KeyCode::FRAC)) _cursor.insertFraction(); break;
        case KeyCode::POW: if (!wrapTerm(KeyCode::POW)) _cursor.insertPower(); break;
        case KeyCode::SQUARE: if (!wrapTerm(KeyCode::SQUARE)) { _cursor.insertPower(); _cursor.insertDigit('2'); } break;
        case KeyCode::SQRT: _cursor.insertRoot(); break;
        case KeyCode::LPAREN: _cursor.insertParen(); break;
        case KeyCode::LBRACKET: _cursor.insertParen(DelimKind::Bracket); break;
        case KeyCode::RBRACKET: _cursor.closeBracket(); break;
        case KeyCode::RPAREN: _cursor.closeParen(); break;
        case KeyCode::COMMA: _cursor.insertVariable(','); break;
        case KeyCode::EXP: _cursor.insertPowerOfTen(); break;
        case KeyCode::EQUAL: relation(OpKind::Eq); break;
        case KeyCode::LESS: relation(OpKind::Lt); break;
        case KeyCode::GREATER: relation(OpKind::Gt); break;
        case KeyCode::SIN: _cursor.insertFunction(FuncKind::Sin); break;
        case KeyCode::COS: _cursor.insertFunction(FuncKind::Cos); break;
        case KeyCode::TAN: _cursor.insertFunction(FuncKind::Tan); break;
        case KeyCode::LN: _cursor.insertFunction(FuncKind::Ln); break;
        case KeyCode::LOG: _cursor.insertFunction(FuncKind::Log); break;
        case KeyCode::LOG_BASE: _cursor.insertLogBase(); break;
        case KeyCode::CONST_PI: _cursor.insertConstant(ConstKind::Pi); break;
        case KeyCode::CONST_E: _cursor.insertConstant(ConstKind::E); break;
        case KeyCode::VAR_X: _cursor.insertVariable(indexLetter()); break;
        case KeyCode::ANS: _cursor.insertVariable(VAR_ANS); break;
        case KeyCode::PREANS: _cursor.insertVariable(VAR_PREANS); break;
        case KeyCode::ALPHA_A: case KeyCode::ALPHA_B: case KeyCode::ALPHA_C: case KeyCode::ALPHA_D: case KeyCode::ALPHA_E: case KeyCode::ALPHA_F:
            _cursor.insertVariable(static_cast<char>('A' + static_cast<int>(ev.code) - static_cast<int>(KeyCode::ALPHA_A)));
            break;
        case KeyCode::FACT: if (!wrapTerm(KeyCode::FACT)) _cursor.insertFactorial(); break;
        case KeyCode::AC: {
            NodePtr* tree = activeTree();
            if (blank(tree->get())) return true;
            _canvas[0].stopCursorBlink();
            hideCanvases();
            _cursor = CursorController();
            *tree = emptyRow();
            define(_seq);
            markChanged();
            setField(_field);
            return true;
        }
        case KeyCode::DEL: {
            // A term goes as a whole; u(…) opens like any other parenthesis.
            const int length = termLength(before);
            const bool whole = length && isTerm(before.row->child(before.index - length));
            for (int i = 0; whole && i < length; ++i) before.row->replaceChild(before.index - 1 - i, makeVariable('n'));
            for (int i = 0; i < (whole ? length : 1); ++i) _cursor.backspace();
            break;
        }
        // Moving: a term is crossed in one press; at the end of a formula the
        // next key goes to the box beside it.
        case KeyCode::LEFT: case KeyCode::RIGHT: {
            const bool left = ev.code == KeyCode::LEFT;
            const FieldKind kind = field().kind;
            if (before.row == _cursor.rootRow() && !before.digit && (left ? before.atStart() : before.atEnd())) {
                if (left ? kind == FieldKind::CONDITION || kind == FieldKind::INITIAL : kind == FieldKind::RULE && now().branches > 1) setField(_field + (left ? -1 : 1), !left);
                else if (!left && kind == FieldKind::INITIAL && _field + 1 < static_cast<int>(fields().size())) setField(_field + 1, true);
                return true;
            }
            do { if (left) _cursor.moveLeft(); else _cursor.moveRight(); } while (insideTerm(_cursor.cursor()));
            refresh();
            return true;
        }
        case KeyCode::UP: case KeyCode::DOWN: {
            if (ev.code == KeyCode::UP) _cursor.moveUp(); else _cursor.moveDown();
            const Cursor& after = _cursor.cursor();
            if (after.row == before.row && after.index == before.index && after.digit == before.digit) return false;   // to the next field
            refresh();
            return true;
        }
        default: return false;
    }
    textChanged();
    return true;
}
