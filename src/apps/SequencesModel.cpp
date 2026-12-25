// SPDX-License-Identifier: GPL-3.0-or-later
#include "SequencesModel.h"

#include <algorithm>
#include <cstring>

#include "../math/InputSymbols.h"
#include "../math/MathInputCalls.h"

namespace numos::seqapp {

using namespace vpam;

namespace {

NodeRow* rowOf(const NodePtr& n) { return static_cast<NodeRow*>(n.get()); }

template <class... Nodes>
NodePtr rowWith(Nodes... nodes) {
    auto r = makeRow();
    (rowOf(r)->appendChild(std::move(nodes)), ...);
    return r;
}

NodePtr op(OpKind k) { return isRelation(k) ? makeRelation(k) : makeOperator(k); }

}  // namespace

NodePtr emptyRow() { return rowWith(makeEmpty()); }

bool blank(const MathNode* n) {
    if (!n || n->type() == NodeType::Empty) return true;
    if (n->type() != NodeType::Row) return false;
    for (int i = 0; i < n->childCount(); ++i) if (!blank(n->child(i))) return false;
    return true;
}

NodePtr term(char letter, int shift) {
    auto index = rowWith(makeVariable('n'));
    if (shift) {
        rowOf(index)->appendChild(makeOperator(shift < 0 ? OpKind::Sub : OpKind::Add));
        rowOf(index)->appendChild(makeNumber(std::to_string(std::abs(shift))));
    }
    return makeSubscript(rowWith(makeVariable(letter)), std::move(index));
}

NodePtr numberRow(const std::string& text) {
    auto r = makeRow();
    const bool negative = !text.empty() && text[0] == '-';
    if (negative) rowOf(r)->appendChild(makeOperator(OpKind::Sub));
    rowOf(r)->appendChild(makeNumber(text.substr(negative)));
    return r;
}

void Written::reset() {
    *this = Written();
    for (auto& r : rule) r = emptyRow();
    for (auto& c : condition) c = emptyRow();
    for (auto& i : initial) i = emptyRow();
    test[1] = sq::Test::Otherwise;             // a formula and "otherwise": the usual two cases
}

bool Written::empty() const {
    for (int b = 0; b < branches; ++b) if (!blank(rule[b].get())) return false;
    return true;
}

sq::Definition Written::definition() const {
    sq::Definition d;
    d.type = type;
    d.first = first;
    d.branches = branches;
    for (int b = 0; b < sq::BRANCHES; ++b) { d.rule[b] = rule[b].get(); d.condition[b] = condition[b].get(); d.test[b] = test[b]; }
    for (int i = 0; i < 2; ++i) d.initial[i] = initial[i].get();
    return d;
}

NodePtr display(const Written& w, int seq, int most, const char* even, const char* odd) {
    auto out = rowWith(term(static_cast<char>('u' + seq), sq::order(w.type)), makeRelation(OpKind::Eq));
    if (w.branches == 1) {
        for (int i = 0; i < w.rule[0]->childCount(); ++i) rowOf(out)->appendChild(cloneNode(w.rule[0]->child(i)));
        return out;
    }
    auto cases = makePiecewise();
    for (int b = 0; b < w.branches && b < most; ++b) {
        const bool otherwise = w.test[b] == sq::Test::Otherwise;
        NodePtr condition = otherwise ? nullptr : cloneNode(w.condition[b].get());
        if (w.test[b] == sq::Test::Even || w.test[b] == sq::Test::Odd) rowOf(condition)->appendChild(std::make_unique<NodeSymbol>(w.test[b] == sq::Test::Even ? even : odd, true));
        static_cast<NodePiecewise*>(cases.get())->appendBranch(cloneNode(w.rule[b].get()), std::move(condition), otherwise);
    }
    rowOf(out)->appendChild(std::move(cases));
    return out;
}

void fill(Written& w, Start kind, int seq) {
    const char me = static_cast<char>('u' + seq);
    const bool visible = w.visible;
    w.reset();
    w.visible = visible;
    auto number = [](const char* t) { return makeNumber(t); };
    switch (kind) {
        case Start::Arithmetic:                // uₙ₊₁ = uₙ + 3
            w.type = sq::Type::First;
            w.rule[0] = rowWith(term(me, 0), op(OpKind::Add), number("3"));
            w.initial[0] = numberRow("2");
            break;
        case Start::Geometric:                 // uₙ₊₁ = 2 uₙ
            w.type = sq::Type::First;
            w.rule[0] = rowWith(number("2"), term(me, 0));
            w.initial[0] = numberRow("3");
            break;
        case Start::Affine:                    // uₙ₊₁ = 1.5 uₙ − 2
            w.type = sq::Type::First;
            w.rule[0] = rowWith(number("1.5"), term(me, 0), op(OpKind::Sub), number("2"));
            w.initial[0] = numberRow("1");
            break;
        case Start::Fibonacci:                 // uₙ₊₂ = uₙ₊₁ + uₙ
            w.type = sq::Type::Second;
            w.rule[0] = rowWith(term(me, 1), op(OpKind::Add), term(me, 0));
            w.initial[0] = numberRow("0");
            w.initial[1] = numberRow("1");
            break;
        case Start::Cases:                     // half of an even term, 3u + 1 of an odd one
            w.type = sq::Type::First;
            w.branches = 2;
            w.rule[0] = rowWith(makeFraction(rowWith(term(me, 0)), rowWith(number("2"))));
            w.condition[0] = rowWith(term(me, 0));
            w.test[0] = sq::Test::Even;
            w.rule[1] = rowWith(number("3"), term(me, 0), op(OpKind::Add), number("1"));
            w.condition[1] = rowWith(term(me, 0));
            w.test[1] = sq::Test::Odd;
            w.initial[0] = numberRow("6");
            break;
        default: break;
    }
}

// ── File ────────────────────────────────────────────────────────────────────
// One byte for the type of the node, then its own data, then its slots. The
// numbers of the types are fixed here: NodeType may be reordered.

namespace {

enum Tag : uint8_t { T_ROW = 1, T_NUMBER, T_OPERATOR, T_EMPTY, T_FRACTION, T_POWER, T_ROOT, T_NTH_ROOT, T_PAREN, T_FUNCTION, T_LOG, T_CONSTANT, T_VARIABLE,
                     T_CALL, T_SUM, T_INTEGRAL, T_SUBSCRIPT, T_SYMBOL, T_SPECIAL };
constexpr int MAX_DEPTH = 40;
constexpr size_t MAX_TREE = 8192;

void text(const std::string& s, Bytes& out) {
    out.push_back(static_cast<uint8_t>(std::min<size_t>(s.size(), 255)));
    out.insert(out.end(), s.begin(), s.begin() + static_cast<long>(std::min<size_t>(s.size(), 255)));
}

struct Reader {
    const uint8_t*& at;
    const uint8_t* const end;
    int depth = 0;
    bool byte(uint8_t& b) { if (at >= end) return false; b = *at++; return true; }
    bool text(std::string& s) {
        uint8_t n;
        if (!byte(n) || end - at < n) return false;
        s.assign(reinterpret_cast<const char*>(at), n);
        at += n;
        return true;
    }
    // A slot is always a row.
    NodePtr slot() {
        auto n = node();
        return n && n->type() == NodeType::Row ? std::move(n) : nullptr;
    }
    NodePtr node() {
        struct Nest { int& d; explicit Nest(int& x) : d(x) { ++d; } ~Nest() { --d; } } nest(depth);
        uint8_t tag, a;
        if (depth > MAX_DEPTH || !byte(tag)) return nullptr;
        std::string s;
        switch (tag) {
            case T_ROW: {
                uint8_t count;
                if (!byte(count)) return nullptr;
                auto r = makeRow();
                for (int i = 0; i < count; ++i) { auto n = node(); if (!n) return nullptr; rowOf(r)->appendChild(std::move(n)); }
                return r;
            }
            case T_NUMBER: return text(s) && s.find_first_not_of("0123456789.") == std::string::npos ? makeNumber(s) : nullptr;
            case T_OPERATOR: return byte(a) && a <= static_cast<uint8_t>(OpKind::Ne) ? op(static_cast<OpKind>(a)) : nullptr;
            case T_EMPTY: return makeEmpty();
            case T_FRACTION: { auto x = slot(), y = x ? slot() : nullptr; return y ? makeFraction(std::move(x), std::move(y)) : nullptr; }
            case T_POWER: { auto x = slot(), y = x ? slot() : nullptr; return y ? makePower(std::move(x), std::move(y)) : nullptr; }
            case T_ROOT: { auto x = slot(); return x ? makeRoot(std::move(x)) : nullptr; }
            case T_NTH_ROOT: { auto x = slot(), y = x ? slot() : nullptr; return y ? makeRoot(std::move(x), std::move(y)) : nullptr; }
            case T_PAREN: { if (!byte(a) || a > static_cast<uint8_t>(DelimKind::Bar)) return nullptr; auto x = slot(); return x ? makeParen(std::move(x), static_cast<DelimKind>(a)) : nullptr; }
            case T_FUNCTION: { if (!byte(a) || a > static_cast<uint8_t>(FuncKind::Factorial)) return nullptr; auto x = slot(); return x ? makeFunction(static_cast<FuncKind>(a), std::move(x)) : nullptr; }
            case T_LOG: { auto x = slot(), y = x ? slot() : nullptr; return y ? makeLogBase(std::move(x), std::move(y)) : nullptr; }
            case T_CONSTANT: return byte(a) && a <= static_cast<uint8_t>(ConstKind::Imag) ? makeConstant(static_cast<ConstKind>(a)) : nullptr;
            case T_VARIABLE: return byte(a) && a > 32 && a < 127 ? makeVariable(static_cast<char>(a)) : nullptr;
            case T_CALL: {
                if (!text(s) || !byte(a) || !inputCall(s.c_str(), a)) return nullptr;
                auto c = makeCall(s);
                for (int i = 0; i < a; ++i) { auto x = slot(); if (!x) return nullptr; static_cast<NodeCall*>(c.get())->appendArgument(std::move(x)); }
                return c;
            }
            case T_SUM: { auto x = slot(), y = x ? slot() : nullptr, z = y ? slot() : nullptr; return z ? makeSummation(std::move(x), std::move(y), std::move(z)) : nullptr; }
            case T_INTEGRAL: {
                auto x = slot(), y = x ? slot() : nullptr, z = y ? slot() : nullptr, v = z ? slot() : nullptr;
                return v ? makeDefIntegral(std::move(x), std::move(y), std::move(z), std::move(v)) : nullptr;
            }
            case T_SUBSCRIPT: { auto x = slot(), y = x ? slot() : nullptr; return y ? makeSubscript(std::move(x), std::move(y)) : nullptr; }
            case T_SYMBOL: return text(s) && inputsymbol::greek(s) ? makeSymbol(s) : nullptr;
            case T_SPECIAL: return byte(a) && a <= static_cast<uint8_t>(SpecialValueKind::NegativeInfinity) ? makeSpecialValue(static_cast<SpecialValueKind>(a)) : nullptr;
            default: return nullptr;
        }
    }
};

}  // namespace

void encode(const MathNode* n, Bytes& out) {
    auto slots = [&](int from, int count) { for (int i = from; i < from + count; ++i) encode(n->child(i), out); };
    if (!n) { out.push_back(T_ROW); out.push_back(0); return; }
    switch (n->type()) {
        case NodeType::Row: {
            const int count = std::min(n->childCount(), 255);
            out.push_back(T_ROW);
            out.push_back(static_cast<uint8_t>(count));
            slots(0, count);
            return;
        }
        case NodeType::Number: out.push_back(T_NUMBER); text(static_cast<const NodeNumber*>(n)->value(), out); return;
        case NodeType::Operator: {
            const OpKind k = static_cast<const NodeOperator*>(n)->op();
            if (k > OpKind::Ne) break;
            out.push_back(T_OPERATOR);
            out.push_back(static_cast<uint8_t>(k));
            return;
        }
        case NodeType::Fraction: out.push_back(T_FRACTION); slots(0, 2); return;
        case NodeType::Power: out.push_back(T_POWER); slots(0, 2); return;
        case NodeType::Root: {
            const bool nth = static_cast<const NodeRoot*>(n)->hasDegree();
            out.push_back(nth ? T_NTH_ROOT : T_ROOT);
            encode(static_cast<const NodeRoot*>(n)->radicand(), out);
            if (nth) encode(static_cast<const NodeRoot*>(n)->degree(), out);
            return;
        }
        case NodeType::Paren: out.push_back(T_PAREN); out.push_back(static_cast<uint8_t>(static_cast<const NodeParen*>(n)->delimKind())); slots(0, 1); return;
        case NodeType::Function: out.push_back(T_FUNCTION); out.push_back(static_cast<uint8_t>(static_cast<const NodeFunction*>(n)->funcKind())); encode(static_cast<const NodeFunction*>(n)->argument(), out); return;
        case NodeType::LogBase: out.push_back(T_LOG); encode(static_cast<const NodeLogBase*>(n)->base(), out); encode(static_cast<const NodeLogBase*>(n)->argument(), out); return;
        case NodeType::Constant: out.push_back(T_CONSTANT); out.push_back(static_cast<uint8_t>(static_cast<const NodeConstant*>(n)->constKind())); return;
        case NodeType::Variable: out.push_back(T_VARIABLE); out.push_back(static_cast<uint8_t>(static_cast<const NodeVariable*>(n)->name())); return;
        case NodeType::Call:
            if (!inputCall(static_cast<const NodeCall*>(n)->name().c_str(), static_cast<unsigned>(n->childCount()))) break;
            out.push_back(T_CALL);
            text(static_cast<const NodeCall*>(n)->name(), out);
            out.push_back(static_cast<uint8_t>(n->childCount()));
            slots(0, n->childCount());
            return;
        case NodeType::Summation: out.push_back(T_SUM); slots(0, 3); return;
        case NodeType::DefIntegral: {
            const auto* d = static_cast<const NodeDefIntegral*>(n);
            out.push_back(T_INTEGRAL);
            for (const MathNode* x : {d->lower(), d->upper(), d->body(), d->variable()}) encode(x, out);
            return;
        }
        case NodeType::Subscript: out.push_back(T_SUBSCRIPT); encode(static_cast<const NodeSubscript*>(n)->base(), out); encode(static_cast<const NodeSubscript*>(n)->subscript(), out); return;
        case NodeType::Symbol: out.push_back(T_SYMBOL); text(static_cast<const NodeSymbol*>(n)->name(), out); return;
        case NodeType::SpecialValue: {
            const auto k = static_cast<const NodeSpecialValue*>(n)->specialKind();
            if (k > SpecialValueKind::NegativeInfinity) break;
            out.push_back(T_SPECIAL);
            out.push_back(static_cast<uint8_t>(k));
            return;
        }
        default: break;
    }
    out.push_back(T_EMPTY);                    // an element no term can use: an empty box
}

NodePtr decode(const uint8_t*& at, const uint8_t* end) { return Reader{at, end}.slot(); }

void encode(const Written& w, Bytes& out) {
    out.push_back(w.visible);
    out.push_back(static_cast<uint8_t>(w.type));
    out.push_back(w.branches);
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(w.first >> (8 * i)));
    auto tree = [&](const NodePtr& n) {
        const size_t from = out.size();
        encode(n.get(), out);
        if (out.size() - from > MAX_TREE) { out.resize(from); encode(emptyRow().get(), out); }
    };
    for (int b = 0; b < sq::BRANCHES; ++b) { out.push_back(static_cast<uint8_t>(w.test[b])); tree(w.rule[b]); tree(w.condition[b]); }
    for (const auto& i : w.initial) tree(i);
}

bool decode(Written& w, const uint8_t*& at, const uint8_t* end) {
    w.reset();
    if (end - at < 7) return false;
    w.visible = at[0] != 0;
    const uint8_t type = at[1], branches = at[2];
    w.first = static_cast<int32_t>(at[3] | at[4] << 8 | at[5] << 16 | static_cast<uint32_t>(at[6]) << 24);
    at += 7;
    if (type > static_cast<uint8_t>(sq::Type::Second) || branches < 1 || branches > sq::BRANCHES || w.first < 0 || w.first > sq::FIRST_MAX) return false;
    w.type = static_cast<sq::Type>(type);
    w.branches = branches;
    for (int b = 0; b < sq::BRANCHES; ++b) {
        if (at >= end || *at > static_cast<uint8_t>(sq::Test::Otherwise)) return false;
        w.test[b] = static_cast<sq::Test>(*at++);
        if (!(w.rule[b] = decode(at, end)) || !(w.condition[b] = decode(at, end))) return false;
    }
    for (auto& i : w.initial) if (!(i = decode(at, end))) return false;
    return true;
}

}  // namespace numos::seqapp
