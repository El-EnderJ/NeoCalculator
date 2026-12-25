// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only: builds the tree the editor would build from a line of text.
//   u[n+1]  a subscript      u(2n)  any index     S_u(n)  the partial sum
//   a/b     a stacked fraction over the whole factor before it, a:b a ÷ sign
//   sum(k,1,n,body)  int(x,0,n,body)  root(n,x)  logb(b,x)  |x|  x!
#pragma once
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include "math/MathAST.h"
#include "math/MathInputCalls.h"

namespace seqtext {
using namespace vpam;
struct Reader {
    const std::string& s; size_t i = 0; bool bar = false;
    [[noreturn]] void bad(const char* why) { std::cerr << "bad test text: " << s << " at " << i << ": " << why << "\n"; std::exit(3); }
    bool eat(const char* t) { while (i < s.size() && s[i] == ' ') ++i; const size_t n = std::strlen(t); if (s.compare(i, n, t) == 0) { i += n; return true; } return false; }
    static NodeRow* row(NodePtr& r) { return static_cast<NodeRow*>(r.get()); }
    static NodePtr wrap(NodePtr n) { auto r = makeRow(); row(r)->appendChild(std::move(n)); return r; }
    NodePtr group() { if (!eat("(")) bad("("); auto r = expr(); if (!eat(")")) bad(")"); return r; }
    NodePtr atom() {
        while (i < s.size() && s[i] == ' ') ++i;
        if (i >= s.size()) return nullptr;
        const char c = s[i];
        if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') { std::string n; while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '.')) n += s[i++]; return makeNumber(n); }
        if (c == '(') return makeParen(group());
        if (c == '|') { if (bar) return nullptr; bar = true; ++i; auto r = expr(); bar = false; if (!eat("|")) bad("|"); return makeBar(std::move(r)); }
        if (eat("sum(")) { auto lo = makeRow(); row(lo)->appendChild(makeVariable(s[i++])); if (!eat(",")) bad(","); row(lo)->appendChild(makeRelation(OpKind::Eq));
            auto from = expr(); while (row(from)->childCount()) row(lo)->appendChild(row(from)->removeChild(0));
            if (!eat(",")) bad(","); auto hi = expr(); if (!eat(",")) bad(","); auto body = expr(); if (!eat(")")) bad(")"); return makeSummation(std::move(lo), std::move(hi), std::move(body)); }
        if (eat("int(")) { auto x = wrap(makeVariable(s[i++])); if (!eat(",")) bad(","); auto lo = expr(); if (!eat(",")) bad(","); auto hi = expr(); if (!eat(",")) bad(","); auto body = expr(); if (!eat(")")) bad(")"); return makeDefIntegral(std::move(lo), std::move(hi), std::move(body), std::move(x)); }
        if (eat("sqrt")) return makeRoot(group());
        if (eat("root(")) { auto n = expr(); if (!eat(",")) bad(","); auto x = expr(); if (!eat(")")) bad(")"); return makeRoot(std::move(x), std::move(n)); }
        if (eat("logb(")) { auto n = expr(); if (!eat(",")) bad(","); auto x = expr(); if (!eat(")")) bad(")"); return makeLogBase(std::move(n), std::move(x)); }
        for (const auto& call : numos::kInputCalls) if (eat((std::string(call.name) + "(").c_str())) { auto n = makeCall(call.name); for (int k = 0; k < call.arity; ++k) { if (k && !eat(",")) bad(","); static_cast<NodeCall*>(n.get())->appendArgument(expr()); } if (!eat(")")) bad(")"); return n; }
        static const struct { const char* n; FuncKind k; } F[] = {{"asin", FuncKind::ArcSin}, {"acos", FuncKind::ArcCos}, {"atan", FuncKind::ArcTan}, {"sin", FuncKind::Sin}, {"cos", FuncKind::Cos}, {"tan", FuncKind::Tan}, {"ln", FuncKind::Ln}, {"log", FuncKind::Log}};
        for (const auto& f : F) if (eat(f.n)) return makeFunction(f.k, group());
        if (eat("pi")) return makeConstant(ConstKind::Pi);
        if (eat("Ans")) return makeVariable('#');
        if (eat("e")) return makeConstant(ConstKind::E);
        if (eat("i")) return makeConstant(ConstKind::Imag);
        if (eat("S_")) { auto sub = wrap(makeVariable(s[i++])); return makeSubscript(wrap(makeVariable('S')), std::move(sub)); }
        if (std::isalpha(static_cast<unsigned char>(c))) {
            ++i;
            if (i < s.size() && s[i] == '[') { ++i; auto idx = expr(); if (!eat("]")) bad("]"); return makeSubscript(wrap(makeVariable(c)), std::move(idx)); }
            return makeVariable(c);
        }
        return nullptr;
    }
    // The factor before the cursor: "(n)" goes with the u or S_u it belongs to.
    static NodePtr last(NodePtr& r) {
        const int n = row(r)->childCount();
        const MathNode* before = n > 1 ? row(r)->child(n - 2) : nullptr;
        const char name = before && before->type() == NodeType::Variable ? static_cast<const NodeVariable*>(before)->name() : 0;
        const bool call = before && row(r)->child(n - 1)->type() == NodeType::Paren && (before->type() == NodeType::Subscript || (name >= 'u' && name <= 'w'));
        auto out = makeRow();
        if (call) row(out)->appendChild(row(r)->removeChild(n - 2));
        row(out)->appendChild(row(r)->removeChild(row(r)->childCount() - 1));
        return out;
    }
    NodePtr expr() {
        auto r = makeRow();
        while (true) {
            if (eat("^")) { auto base = last(r); auto e = eat("(") ? expr() : makeRow(); if (row(e)->isEmpty()) { if (eat("-")) row(e)->appendChild(makeOperator(OpKind::Sub)); row(e)->appendChild(atom()); } else if (!eat(")")) bad(")"); row(r)->appendChild(makePower(std::move(base), std::move(e))); continue; }
            if (s.compare(i, 2, "!=") != 0 && eat("!")) { auto base = row(r)->removeChild(row(r)->childCount() - 1); row(r)->appendChild(makeFunction(FuncKind::Factorial, wrap(std::move(base)))); continue; }
            if (eat("/")) { auto num = last(r); auto den = atom(); if (!den) bad("denominator"); auto d = wrap(std::move(den));
                if (eat("^")) { auto b = row(d)->removeChild(0); row(d)->appendChild(makePower(wrap(std::move(b)), wrap(atom()))); }
                row(r)->appendChild(makeFraction(std::move(num), std::move(d))); continue; }
            static const struct { const char* t; OpKind k; } O[] = {{"<=", OpKind::Le}, {">=", OpKind::Ge}, {"!=", OpKind::Ne}, {"<", OpKind::Lt}, {">", OpKind::Gt}, {"=", OpKind::Eq}, {"+", OpKind::Add}, {"-", OpKind::Sub}, {"*", OpKind::Mul}, {":", OpKind::Div}};
            bool op = false;
            for (const auto& o : O) if (eat(o.t)) { row(r)->appendChild(isRelation(o.k) ? makeRelation(o.k) : makeOperator(o.k)); op = true; break; }
            if (op) continue;
            if (eat("_")) { row(r)->appendChild(makeEmpty()); continue; }
            auto a = atom();
            if (!a) return r;
            row(r)->appendChild(std::move(a));
        }
    }
};
inline NodePtr read(const std::string& text) { Reader r{text}; auto n = r.expr(); if (r.i != text.size()) r.bad("rest"); return n; }
}
