// SPDX-License-Identifier: GPL-3.0-or-later
#include "SeqProgram.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../InputRowSyntax.h"
#include "../MathInputCalls.h"

namespace numos::seq {

using vpam::MathNode;
using vpam::NodeType;
using vpam::OpKind;

int sequenceOf(char c) {
    if (c >= 'U' && c <= 'W') return c - 'U';
    return c >= 'u' && c <= 'w' ? c - 'u' : -1;
}
bool isIndexLetter(char c) { return c == 'n' || c == 'N'; }

namespace {

constexpr size_t MAX_CODE = 400;
constexpr int MAX_NESTING = 40;

char variableName(const MathNode* n) { return n && n->type() == NodeType::Variable ? static_cast<const vpam::NodeVariable*>(n)->name() : 0; }

// The single node of a row, ignoring nothing: "u" but not "2u".
const MathNode* only(const MathNode* n) {
    if (!n || n->type() != NodeType::Row) return n;
    return n->childCount() == 1 ? n->child(0) : nullptr;
}

bool blank(const MathNode* n) {
    if (!n) return true;
    if (n->type() == NodeType::Empty) return true;
    if (n->type() != NodeType::Row) return false;
    for (int i = 0; i < n->childCount(); ++i) if (!blank(n->child(i))) return false;
    return true;
}

const vpam::NodeParen* argumentAfter(const vpam::NodeRow* row, int i) {
    const MathNode* next = i + 1 < row->childCount() ? row->child(i + 1) : nullptr;
    if (!next || next->type() != NodeType::Paren) return nullptr;
    const auto* p = static_cast<const vpam::NodeParen*>(next);
    return p->delimKind() == vpam::DelimKind::Paren ? p : nullptr;
}

struct Compiler {
    Backend& backend;
    Program& out;
    const bool engine;                  // collect the references, leave the rest
    Problem problem{};
    int depth = 0;
    std::vector<char> loops{};          // Σ letters in scope, innermost last

    bool fail(Error e, char letter = 0) { if (!problem) problem = {e, letter}; return false; }
    bool emit(Op op, int a = 0, int32_t k = 0) {
        if (out.code.size() >= MAX_CODE) return fail(Error::TooLong);
        out.code.push_back({op, static_cast<uint8_t>(a), k});
        return true;
    }
    bool constant(Value v) {
        out.constants.push_back(std::move(v));
        return emit(Op::Const, 0, static_cast<int32_t>(out.constants.size()) - 1);
    }

    struct Nest { int& d; explicit Nest(int& x) : d(x) { ++d; } ~Nest() { --d; } };

    bool slot(const MathNode* n) {
        if (blank(n)) return fail(Error::Incomplete);
        return n->type() == NodeType::Row ? row(static_cast<const vpam::NodeRow*>(n)) : node(n);
    }

    // Operators wait here until one of lower or equal precedence arrives.
    struct Sink {
        Compiler& c;
        const vpam::NodeRow* parent;
        std::vector<OpKind> waiting{};
        bool negative = false, skip = false;
        int at = -1;
        bool fail(const char*) { return c.fail(Error::Incomplete); }
        bool unary(OpKind op) { if (op == OpKind::Sub) negative = !negative; return true; }
        bool flush(unsigned level) {
            while (!waiting.empty() && inputrow::precedence(waiting.back()) >= level) {
                const OpKind op = waiting.back();
                waiting.pop_back();
                if (!c.emit(op == OpKind::Add ? Op::Add : op == OpKind::Sub ? Op::Sub : op == OpKind::Mul ? Op::Mul : Op::Div)) return false;
            }
            return true;
        }
        bool binary(OpKind op) {
            if (skip) return true;                       // u(…): the ( ) is not a factor
            if (!flush(inputrow::precedence(op))) return false;
            waiting.push_back(op);
            return true;
        }
        bool operand(const MathNode* n) {
            while (++at < parent->childCount() && parent->child(at) != n) {}
            if (skip) { skip = false; return true; }
            const vpam::NodeParen* argument = argumentAfter(parent, at);
            if (!c.operand(n, argument, skip)) return false;
            if (negative) { negative = false; return c.emit(Op::Neg); }
            return true;
        }
    };

    bool row(const vpam::NodeRow* r) {
        Nest nest(depth);
        if (depth > MAX_NESTING) return fail(Error::TooLong);
        Sink sink{*this, r};
        return inputrow::visit(*r, sink) && sink.flush(0);
    }

    // `used` tells the row that the parenthesis after `n` was its argument.
    bool operand(const MathNode* n, const vpam::NodeParen* argument, bool& used) {
        if (n->type() == NodeType::Variable) {
            const int s = sequenceOf(variableName(n));
            if (s >= 0 && !bound(variableName(n))) {
                if (!argument) return fail(Error::NeedsIndex, static_cast<char>('u' + s));
                used = true;
                return reference(s, false, argument->content(), n);
            }
        }
        if (n->type() == NodeType::Subscript) {
            const auto* sub = static_cast<const vpam::NodeSubscript*>(n);
            const char base = variableName(only(sub->base()));
            const int s = sequenceOf(base);
            if (s >= 0) return reference(s, false, sub->subscript(), n);
            if (base == 'S' || base == 's') {
                const int of = sequenceOf(variableName(only(sub->subscript())));
                if (of >= 0) {
                    if (!argument) return fail(Error::SumNeedsIndex, static_cast<char>('u' + of));
                    used = true;
                    return reference(of, true, argument->content(), n);
                }
            }
            return fail(Error::Unsupported);
        }
        return node(n);
    }

    bool bound(char letter) const { return std::find(loops.begin(), loops.end(), letter) != loops.end(); }

    // n, n + 2, n − 1
    static bool linear(const MathNode* index, int32_t& shift) {
        const MathNode* one = only(index);
        shift = 0;
        if (one) return isIndexLetter(variableName(one));
        if (!index || index->type() != NodeType::Row || index->childCount() != 3 || !isIndexLetter(variableName(index->child(0)))) return false;
        const MathNode* op = index->child(1);
        const MathNode* k = index->child(2);
        if (op->type() != NodeType::Operator || k->type() != NodeType::Number) return false;
        const OpKind kind = static_cast<const vpam::NodeOperator*>(op)->op();
        const std::string& digits = static_cast<const vpam::NodeNumber*>(k)->value();
        if ((kind != OpKind::Add && kind != OpKind::Sub) || digits.empty() || digits.size() > 6 || digits.find('.') != std::string::npos) return false;
        shift = std::atoi(digits.c_str());
        if (kind == OpKind::Sub) shift = -shift;
        return true;
    }

    bool reference(int s, bool sum, const MathNode* index, const MathNode* place) {
        if (blank(index)) return fail(Error::Incomplete);
        if (engine && !loops.empty() && mentions(index, loops)) return fail(Error::IndexInside);
        int32_t shift;
        const bool fixed = linear(index, shift) && !bound('n') && !bound('N');
        out.refs.push_back({static_cast<int8_t>(s), sum, fixed, fixed ? shift : 0});
        if (engine) out.places.push_back(place);
        if (fixed) return emit(sum ? Op::Sum : Op::Term, s, shift);
        if (engine) {                                    // the index itself is ordinary arithmetic
            Program inner;
            Compiler c{backend, inner, false};
            if (!c.slot(index)) return fail(c.problem.error, c.problem.letter);
            if (inner.engineOnly) return fail(Error::Unsupported);
            const int32_t base = static_cast<int32_t>(out.constants.size()), start = static_cast<int32_t>(out.code.size());
            for (Value& v : inner.constants) out.constants.push_back(std::move(v));
            for (Instr i : inner.code) {
                if (i.op == Op::Const) i.k += base;
                if (i.op == Op::LoopStart || i.op == Op::LoopEnd) i.k += start;
                if (!emit(i.op, i.a, i.k)) return false;
            }
            out.refs.insert(out.refs.end(), inner.refs.begin(), inner.refs.end());
            out.usesIndex |= inner.usesIndex;
        } else if (!slot(index)) return false;
        return emit(sum ? Op::SumAt : Op::TermAt, s);
    }

    static bool mentions(const MathNode* n, const std::vector<char>& letters) {
        if (!n) return false;
        const char v = variableName(n);
        if (v && std::find(letters.begin(), letters.end(), v) != letters.end()) return true;
        for (int i = 0; i < n->childCount(); ++i) if (mentions(n->child(i), letters)) return true;
        return false;
    }

    bool leave() { out.engineOnly = true; return false; }     // no native operation

    bool node(const MathNode* n) {
        Nest nest(depth);
        if (depth > MAX_NESTING) return fail(Error::TooLong);
        switch (n->type()) {
            case NodeType::Row: return slot(n);
            case NodeType::Number: {
                Rational r;
                const std::string& text = static_cast<const vpam::NodeNumber*>(n)->value();
                if (Rational::parse(text, r)) return constant(Value::exact(r));
                const bool digits = !text.empty() && text.find_first_not_of("0123456789.") == std::string::npos && text.find_first_of("0123456789") != std::string::npos;
                if (!digits || std::count(text.begin(), text.end(), '.') > 1) return fail(Error::Incomplete);
                return constant(Value::approx(std::strtod(text.c_str(), nullptr), Why::SizeLimit));
            }
            case NodeType::Fraction: {
                const auto* f = static_cast<const vpam::NodeFraction*>(n);
                return slot(f->numerator()) && slot(f->denominator()) && emit(Op::Div);
            }
            case NodeType::Power: {
                const auto* p = static_cast<const vpam::NodePower*>(n);
                const MathNode* base = only(p->base());
                if (base && base->type() == NodeType::Constant && static_cast<const vpam::NodeConstant*>(base)->constKind() == vpam::ConstKind::E)
                    return slot(p->exponent()) && emit(Op::Call1, static_cast<int>(Fn::Exp));
                return slot(p->base()) && slot(p->exponent()) && emit(Op::Pow);
            }
            case NodeType::Root: {
                const auto* r = static_cast<const vpam::NodeRoot*>(n);
                if (!r->hasDegree()) return slot(r->radicand()) && emit(Op::Call1, static_cast<int>(Fn::Sqrt));
                return slot(r->radicand()) && slot(r->degree()) && emit(Op::Call2, static_cast<int>(Fn::Root));
            }
            case NodeType::Paren: {
                const auto* p = static_cast<const vpam::NodeParen*>(n);
                if (!slot(p->content())) return false;
                return p->delimKind() != vpam::DelimKind::Bar || emit(Op::Call1, static_cast<int>(Fn::Abs));
            }
            case NodeType::Function: {
                const auto* f = static_cast<const vpam::NodeFunction*>(n);
                Fn fn = Fn::Sin;
                switch (f->funcKind()) {
                    case vpam::FuncKind::Factorial: fn = Fn::Factorial; break;
                    case vpam::FuncKind::Sin: fn = Fn::Sin; break;
                    case vpam::FuncKind::Cos: fn = Fn::Cos; break;
                    case vpam::FuncKind::Tan: fn = Fn::Tan; break;
                    case vpam::FuncKind::ArcSin: fn = Fn::Asin; break;
                    case vpam::FuncKind::ArcCos: fn = Fn::Acos; break;
                    case vpam::FuncKind::ArcTan: fn = Fn::Atan; break;
                    case vpam::FuncKind::Ln: fn = Fn::Ln; break;
                    case vpam::FuncKind::Log: fn = Fn::Log10; break;
                }
                return slot(f->argument()) && emit(Op::Call1, static_cast<int>(fn));
            }
            case NodeType::LogBase: {
                const auto* l = static_cast<const vpam::NodeLogBase*>(n);
                return slot(l->argument()) && slot(l->base()) && emit(Op::Call2, static_cast<int>(Fn::LogBase));
            }
            case NodeType::Constant:
                switch (static_cast<const vpam::NodeConstant*>(n)->constKind()) {
                    case vpam::ConstKind::Pi: return constant(Value::piTimes(1));
                    case vpam::ConstKind::E: return constant(Value::approx(2.71828182845904523536));
                    default: return leave();
                }
            case NodeType::Variable: return letter(variableName(n));
            case NodeType::Call: return named(static_cast<const vpam::NodeCall*>(n));
            case NodeType::Summation: return summation(static_cast<const vpam::NodeSummation*>(n));
            case NodeType::DefIntegral: case NodeType::SpecialValue: case NodeType::Symbol: return leave();
            case NodeType::Empty: return fail(Error::Incomplete);
            default: return fail(Error::Unsupported);
        }
    }

    bool letter(char name) {
        for (size_t i = loops.size(); i-- > 0;)
            if (loops[i] == name) return emit(Op::LoopIndex, static_cast<int>(i));
        if (isIndexLetter(name)) { out.usesIndex = true; return emit(Op::Index); }
        Value v;
        if (!backend.variable(name, v)) return fail(Error::UnknownLetter, name);
        return constant(v);
    }

    bool named(const vpam::NodeCall* c) {
        if (!inputCall(c->name().c_str(), static_cast<unsigned>(c->childCount()))) return fail(Error::Unsupported);
        static constexpr struct { const char* name; Fn fn; } NATIVE[] = {
            {"sinh", Fn::Sinh}, {"cosh", Fn::Cosh}, {"tanh", Fn::Tanh}, {"asinh", Fn::Asinh}, {"acosh", Fn::Acosh}, {"atanh", Fn::Atanh},
            {"floor", Fn::Floor}, {"ceil", Fn::Ceil}, {"round", Fn::Round}, {"gcd", Fn::Gcd}, {"lcm", Fn::Lcm}, {"irem", Fn::Remainder},
            {"binomial", Fn::Binomial}, {"perm", Fn::Perm}};
        for (const auto& k : NATIVE) {
            if (c->name() != k.name) continue;
            for (int i = 0; i < c->childCount(); ++i) if (!slot(c->child(i))) return false;
            return emit(twoArguments(k.fn) ? Op::Call2 : Op::Call1, static_cast<int>(k.fn));
        }
        return leave();
    }

    // "k = 1" below the sum.
    static bool sumStart(const vpam::NodeSummation* s, char& letter, const vpam::NodeRow*& lower) {
        if (!s->lower() || s->lower()->type() != NodeType::Row) return false;
        lower = static_cast<const vpam::NodeRow*>(s->lower());
        if (lower->childCount() < 3 || !(letter = variableName(lower->child(0)))) return false;
        const MathNode* eq = lower->child(1);
        return eq->type() == NodeType::Operator && static_cast<const vpam::NodeOperator*>(eq)->op() == OpKind::Eq;
    }

    bool summation(const vpam::NodeSummation* s) {
        char k = 0;
        const vpam::NodeRow* lower = nullptr;
        if (blank(s->upper()) || blank(s->body())) return fail(Error::Incomplete);
        if (!sumStart(s, k, lower)) return fail(Error::BadSum);
        const vpam::NodePtr from = tail(lower, 2);
        if (loops.size() >= 3) return fail(Error::TooLong);
        if (!slot(from.get()) || !slot(s->upper())) return false;
        const int level = static_cast<int>(loops.size());
        const size_t start = out.code.size();
        if (!emit(Op::LoopStart, level)) return false;
        loops.push_back(k);
        const bool body = slot(s->body());
        loops.pop_back();
        if (!body || !emit(Op::LoopEnd, level, static_cast<int32_t>(start) + 1)) return false;
        out.code[start].k = static_cast<int32_t>(out.code.size());
        out.loops = true;
        return true;
    }

    static vpam::NodePtr tail(const vpam::NodeRow* row, int from, int to = -1) {
        auto r = vpam::makeRow();
        for (int i = from; i < (to < 0 ? row->childCount() : to); ++i) static_cast<vpam::NodeRow*>(r.get())->appendChild(vpam::cloneNode(row->child(i)));
        return r;
    }

    // Engine form: every reference and letter, wherever it is.
    bool collect(const MathNode* n) {
        Nest nest(depth);
        if (depth > MAX_NESTING) return fail(Error::TooLong);
        if (!n) return fail(Error::Incomplete);
        if (n->type() == NodeType::Row) {
            const auto* r = static_cast<const vpam::NodeRow*>(n);
            if (r->isEmpty()) return fail(Error::Incomplete);
            for (int i = 0; i < r->childCount(); ++i) {
                const MathNode* c = r->child(i);
                const bool refers = c->type() == NodeType::Subscript || (sequenceOf(variableName(c)) >= 0 && !bound(variableName(c)));
                if (!refers) { if (!collect(c)) return false; continue; }
                bool used = false;
                if (!operand(c, argumentAfter(r, i), used)) return false;
                if (used) ++i;
            }
            return true;
        }
        switch (n->type()) {
            case NodeType::Empty: return fail(Error::Incomplete);
            case NodeType::Variable: {
                const char c = variableName(n);
                if (bound(c)) return true;
                if (isIndexLetter(c)) { out.usesIndex = true; return true; }
                Value v;
                return backend.variable(c, v) || fail(Error::UnknownLetter, c);
            }
            case NodeType::DefIntegral: {
                const auto* d = static_cast<const vpam::NodeDefIntegral*>(n);
                const char x = variableName(only(d->variable()));
                if (!x) return fail(Error::Incomplete);
                if (!collect(d->lower()) || !collect(d->upper())) return false;
                return scoped(x, d->body());
            }
            case NodeType::Summation: {
                const auto* s = static_cast<const vpam::NodeSummation*>(n);
                char k = 0;
                const vpam::NodeRow* lower = nullptr;
                if (!sumStart(s, k, lower)) return fail(Error::BadSum);
                for (int i = 2; i < lower->childCount(); ++i) if (!collect(lower->child(i))) return false;
                return collect(s->upper()) && scoped(k, s->body());
            }
            case NodeType::Call: {
                const auto* c = static_cast<const vpam::NodeCall*>(n);
                if (!inputCall(c->name().c_str(), static_cast<unsigned>(c->childCount()))) return fail(Error::Unsupported);
                // WHY: this Giac divides by zero, and stops the processor, in irem(a, 0).
                if (c->name() == "irem") return fail(Error::Unsupported);
                if (c->name() == "diff") {
                    const char x = variableName(only(c->child(1)));
                    return x ? scoped(x, c->child(0)) : fail(Error::Incomplete);
                }
                break;
            }
            case NodeType::Subscript: case NodeType::Piecewise: case NodeType::PeriodicDecimal: case NodeType::BigOp:
            case NodeType::Unit: case NodeType::QuantityReference: case NodeType::Measurement: case NodeType::Matrix:
                return fail(Error::Unsupported);
            default: break;
        }
        for (int i = 0; i < n->childCount(); ++i) if (!collect(n->child(i))) return false;
        return true;
    }
    bool scoped(char letter, const MathNode* body) {
        loops.push_back(letter);
        const bool ok = collect(body);
        loops.pop_back();
        return ok;
    }
};

}  // namespace

Problem compileForEngine(const MathNode* root, Backend& backend, Program& out) {
    out = Program();
    out.source = root;
    if (blank(root)) return {Error::Empty, 0};
    Compiler c{backend, out, true};
    if (!c.collect(root)) return c.problem ? c.problem : Problem{Error::Unsupported, 0};
    out.engineOnly = true;
    c.emit(Op::Engine, static_cast<int>(out.places.size()));
    return c.problem;
}

Problem compile(const MathNode* root, Backend& backend, Program& out) {
    out = Program();
    out.source = root;
    if (blank(root)) return {Error::Empty, 0};
    Compiler c{backend, out, false};
    if (c.slot(root)) return {};
    if (out.engineOnly && !c.problem) return compileForEngine(root, backend, out);
    return c.problem ? c.problem : Problem{Error::Unsupported, 0};
}

Problem compileCondition(const MathNode* root, Backend& backend, Condition& out) {
    out = Condition();
    if (blank(root)) return {Error::Empty, 0};
    if (root->type() != NodeType::Row) return {Error::NeedsRelation, 0};
    const auto* row = static_cast<const vpam::NodeRow*>(root);
    int from = 0;
    for (int i = 0; i <= row->childCount(); ++i) {
        const MathNode* c = i < row->childCount() ? row->child(i) : nullptr;
        const OpKind op = c && c->type() == NodeType::Operator ? static_cast<const vpam::NodeOperator*>(c)->op() : OpKind::Add;
        if (c && !vpam::isRelation(op)) continue;
        const vpam::NodePtr part = Compiler::tail(row, from, i);
        Program p;
        const Problem problem = compile(part.get(), backend, p);
        if (problem) return problem.error == Error::Empty ? Problem{Error::Incomplete, 0} : problem;
        // The part is a temporary: a side cannot keep a tree for Calculation.
        if (p.engineOnly) return {Error::Unsupported, 0};
        p.source = nullptr;
        out.sides.push_back(std::move(p));
        from = i + 1;
        if (!c) break;
        out.relations.push_back(op == OpKind::Lt ? Relation::Lt : op == OpKind::Le ? Relation::Le : op == OpKind::Gt ? Relation::Gt : op == OpKind::Ge ? Relation::Ge : op == OpKind::Eq ? Relation::Eq : Relation::Ne);
    }
    return out.relations.empty() ? Problem{Error::NeedsRelation, 0} : Problem{};
}

vpam::NodePtr valueNode(const Value& v) {
    auto inner = vpam::makeRow();
    auto* row = static_cast<vpam::NodeRow*>(inner.get());
    if (v.isExact()) {
        Rational r(v.r);
        if (r.sign() < 0) { row->appendChild(vpam::makeOperator(OpKind::Sub)); r.negate(); }
        if (r.isInteger()) row->appendChild(vpam::makeNumber(r.numText()));
        else {
            auto a = vpam::makeRow(), b = vpam::makeRow();
            static_cast<vpam::NodeRow*>(a.get())->appendChild(vpam::makeNumber(r.numText()));
            static_cast<vpam::NodeRow*>(b.get())->appendChild(vpam::makeNumber(r.denText()));
            row->appendChild(vpam::makeFraction(std::move(a), std::move(b)));
        }
    } else {
        // Seventeen digits and a power of ten: the double, digit by digit.
        const double x = v.number();
        char text[40];
        std::snprintf(text, sizeof(text), "%.16e", std::fabs(x));
        char* e = std::strchr(text, 'e');
        const int exponent = e ? std::atoi(e + 1) : 0;
        if (e) *e = 0;
        if (x < 0) row->appendChild(vpam::makeOperator(OpKind::Sub));
        row->appendChild(vpam::makeNumber(text));
        if (exponent) {
            row->appendChild(vpam::makeOperator(OpKind::Mul));
            auto base = vpam::makeRow(), power = vpam::makeRow();
            static_cast<vpam::NodeRow*>(base.get())->appendChild(vpam::makeNumber("10"));
            if (exponent < 0) static_cast<vpam::NodeRow*>(power.get())->appendChild(vpam::makeOperator(OpKind::Sub));
            static_cast<vpam::NodeRow*>(power.get())->appendChild(vpam::makeNumber(std::to_string(std::abs(exponent))));
            row->appendChild(vpam::makePower(std::move(base), std::move(power)));
        }
    }
    return vpam::makeParen(std::move(inner));
}

namespace {

// Walks the authored tree and its clone together, replacing in the clone.
struct Replacer {
    const Program& program;
    const Value* values;
    const int32_t n;
    std::vector<char> bound{};

    bool isBound(char c) const { return std::find(bound.begin(), bound.end(), c) != bound.end(); }

    void row(const vpam::NodeRow* from, vpam::NodeRow* to) {
        for (int i = from->childCount() - 1; i >= 0; --i) {
            const MathNode* c = from->child(i);
            size_t place = 0;
            while (place < program.places.size() && program.places[place] != c) ++place;
            if (place < program.places.size()) {
                const bool call = c->type() == NodeType::Variable ||
                                  sequenceOf(variableName(only(static_cast<const vpam::NodeSubscript*>(c)->base()))) < 0;
                if (call) to->removeChild(i + 1);
                to->replaceChild(i, valueNode(values[place]));
            } else if (isIndexLetter(variableName(c)) && !isBound(variableName(c))) {
                to->replaceChild(i, valueNode(Value::exact(n)));
            } else walk(c, to->child(i));
        }
    }
    void walk(const MathNode* from, MathNode* to) {
        if (from->type() == NodeType::Row) { row(static_cast<const vpam::NodeRow*>(from), static_cast<vpam::NodeRow*>(to)); return; }
        const MathNode* body = nullptr;
        char letter = 0;
        if (from->type() == NodeType::DefIntegral) {
            body = static_cast<const vpam::NodeDefIntegral*>(from)->body();
            letter = variableName(only(static_cast<const vpam::NodeDefIntegral*>(from)->variable()));
        } else if (from->type() == NodeType::Summation) {
            const auto* s = static_cast<const vpam::NodeSummation*>(from);
            body = s->body();
            letter = variableName(s->lower()->child(0));
        } else if (from->type() == NodeType::Call && static_cast<const vpam::NodeCall*>(from)->name() == "diff") {
            body = from->child(0);
            letter = variableName(only(from->child(1)));
        }
        for (int i = 0; i < from->childCount(); ++i) {
            const MathNode* c = from->child(i);
            if (!c || (letter && variableName(only(c)) == letter && c != body)) continue;      // "dx", "k"
            const bool inside = letter && c == body;
            if (inside) bound.push_back(letter);
            if (letter && from->type() == NodeType::Summation && i == 0) {
                // The letter of "k = 1" stays; its start may use n.
                bound.push_back(letter);
                walk(c, to->child(i));
                bound.pop_back();
            } else walk(c, to->child(i));
            if (inside) bound.pop_back();
        }
    }
};

}  // namespace

vpam::NodePtr substitute(const Program& program, const Value* values, int32_t n) {
    vpam::NodePtr copy = vpam::cloneNode(program.source);
    Replacer{program, values, n}.walk(program.source, copy.get());
    return copy;
}

}  // namespace numos::seq
