// SPDX-License-Identifier: GPL-3.0-or-later
#include "ListFormula.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace numos::stats {
namespace {

constexpr size_t kMaxTokens = 96;
constexpr int kMaxStack = 48;
constexpr double kPi = 3.14159265358979323846;

bool isValue(FormulaKind k) { return k == FormulaKind::Number || k == FormulaKind::List; }

bool isBinary(FormulaKind k) {
    return k == FormulaKind::Add || k == FormulaKind::Sub || k == FormulaKind::Mul || k == FormulaKind::Div ||
           k == FormulaKind::Pow;
}

// Precedence: + − < × ÷ < unary minus < ^ ; ^ and unary minus are right-associative,
// so −L1^2 = −(L1²) and 2^−1 works.
int precedence(FormulaKind k) {
    switch (k) {
        case FormulaKind::Add: case FormulaKind::Sub: return 1;
        case FormulaKind::Mul: case FormulaKind::Div: return 2;
        case FormulaKind::Neg: return 3;
        case FormulaKind::Pow: return 4;
        default: return 0;
    }
}

bool rightAssoc(FormulaKind k) { return k == FormulaKind::Pow || k == FormulaKind::Neg; }

}  // namespace

FormulaError compileFormula(const FormulaToken* tokens, size_t count, std::vector<FormulaToken>& rpn) {
    rpn.clear();
    if (count == 0) return FormulaError::Empty;
    if (count > kMaxTokens) return FormulaError::TooLong;

    // 1. Normalise: Sub in a unary position is Neg; insert implicit ×.
    std::vector<FormulaToken> in;
    in.reserve(count * 2);
    bool operandBefore = false;   // the previous token ends an operand
    for (size_t i = 0; i < count; ++i) {
        FormulaToken t = tokens[i];
        const bool startsOperand = isValue(t.kind) || t.kind == FormulaKind::LParen || t.kind == FormulaKind::Func;
        if (operandBefore && startsOperand) {
            FormulaToken mul;
            mul.kind = FormulaKind::Mul;
            in.push_back(mul);
        }
        if (t.kind == FormulaKind::Sub && !operandBefore) t.kind = FormulaKind::Neg;
        if (t.kind == FormulaKind::Neg && operandBefore) t.kind = FormulaKind::Sub;   // a−(−) typed as (−)
        in.push_back(t);
        operandBefore = isValue(t.kind) || t.kind == FormulaKind::RParen;
    }

    // 2. Shunting-yard. A function waits on the operator stack like unary
    //    minus: f(…) pops it at its ")" (so ln(L1+1)² squares the logarithm);
    //    without parentheses it takes the next factor, powers included
    //    (√L1^2 = √(L1²), ln L1 + 1 = ln(L1) + 1).
    std::vector<FormulaToken> ops;
    bool expectOperand = true;
    int depth = 0;
    for (const FormulaToken& t : in) {
        switch (t.kind) {
            case FormulaKind::Number: case FormulaKind::List:
                if (!expectOperand) return FormulaError::Syntax;
                rpn.push_back(t);
                expectOperand = false;   // pending functions pop by precedence later
                break;
            case FormulaKind::Func: case FormulaKind::Neg:
                if (!expectOperand) return FormulaError::Syntax;
                ops.push_back(t);
                break;
            case FormulaKind::LParen:
                if (!expectOperand) return FormulaError::Syntax;
                ops.push_back(t);
                ++depth;
                break;
            case FormulaKind::RParen: {
                if (expectOperand || depth == 0) return depth == 0 ? FormulaError::Parentheses : FormulaError::Syntax;
                while (!ops.empty() && ops.back().kind != FormulaKind::LParen) {
                    rpn.push_back(ops.back());
                    ops.pop_back();
                }
                ops.pop_back();   // "("
                --depth;
                // A function written f( … ) takes the whole group.
                if (!ops.empty() && ops.back().kind == FormulaKind::Func) {
                    rpn.push_back(ops.back());
                    ops.pop_back();
                }
                break;
            }
            default: {   // binary operator
                if (expectOperand) return FormulaError::Syntax;
                const int p = precedence(t.kind);
                while (!ops.empty()) {
                    const FormulaToken& top = ops.back();
                    if (top.kind == FormulaKind::LParen) break;
                    // A function without parentheses applies to one factor:
                    // it binds tighter than every binary operator except ^.
                    const int q = top.kind == FormulaKind::Func ? 3 : precedence(top.kind);
                    if (q > p || (q == p && !rightAssoc(t.kind))) {
                        rpn.push_back(top);
                        ops.pop_back();
                    } else {
                        break;
                    }
                }
                ops.push_back(t);
                expectOperand = true;
                break;
            }
        }
    }
    if (expectOperand) return FormulaError::Syntax;
    if (depth != 0) return FormulaError::Parentheses;
    while (!ops.empty()) {
        rpn.push_back(ops.back());
        ops.pop_back();
    }

    // 3. Check the stack depth and that a list is used.
    int stack = 0, deepest = 0;
    bool usesList = false;
    for (const FormulaToken& t : rpn) {
        if (isValue(t.kind)) {
            ++stack;
            usesList = usesList || t.kind == FormulaKind::List;
        } else if (isBinary(t.kind)) {
            if (stack < 2) return FormulaError::Syntax;
            --stack;
        } else if (stack < 1) {
            return FormulaError::Syntax;
        }
        deepest = std::max(deepest, stack);
    }
    if (stack != 1) return FormulaError::Syntax;
    if (deepest > kMaxStack) return FormulaError::TooLong;
    if (!usesList) return FormulaError::NoList;
    return FormulaError::None;
}

std::vector<int> formulaLists(const std::vector<FormulaToken>& rpn) {
    std::vector<int> lists;
    for (const FormulaToken& t : rpn)
        if (t.kind == FormulaKind::List) lists.push_back(t.list);
    std::sort(lists.begin(), lists.end());
    lists.erase(std::unique(lists.begin(), lists.end()), lists.end());
    return lists;
}

double evaluateFormula(const std::vector<FormulaToken>& rpn, int row, FormulaLookup lookup, void* ctx, bool degrees) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    double st[kMaxStack];
    int n = 0;
    const double toRad = degrees ? kPi / 180.0 : 1.0;
    for (const FormulaToken& t : rpn) {
        switch (t.kind) {
            case FormulaKind::Number: st[n++] = t.value; break;
            case FormulaKind::List: st[n++] = lookup ? lookup(ctx, t.list, row) : nan; break;
            case FormulaKind::Neg: st[n - 1] = -st[n - 1]; break;
            case FormulaKind::Func: {
                const double x = st[n - 1];
                double y = nan;
                switch (t.func) {
                    case FormulaFunc::Sqrt: y = x >= 0 ? std::sqrt(x) : nan; break;
                    case FormulaFunc::Ln: y = x > 0 ? std::log(x) : nan; break;
                    case FormulaFunc::Log: y = x > 0 ? std::log10(x) : nan; break;
                    case FormulaFunc::Exp: y = std::exp(x); break;
                    case FormulaFunc::Abs: y = std::fabs(x); break;
                    case FormulaFunc::Sin: y = std::sin(x * toRad); break;
                    case FormulaFunc::Cos: y = std::cos(x * toRad); break;
                    case FormulaFunc::Tan: y = std::tan(x * toRad); break;
                }
                st[n - 1] = y;
                break;
            }
            default: {
                const double b = st[--n], a = st[n - 1];
                double y = nan;
                switch (t.kind) {
                    case FormulaKind::Add: y = a + b; break;
                    case FormulaKind::Sub: y = a - b; break;
                    case FormulaKind::Mul: y = a * b; break;
                    case FormulaKind::Div: y = b != 0 ? a / b : nan; break;
                    case FormulaKind::Pow: y = std::pow(a, b); break;
                    default: break;
                }
                st[n - 1] = y;
                break;
            }
        }
    }
    const double r = n == 1 ? st[0] : nan;
    if (!std::isfinite(r)) return nan;
    return r == 0.0 ? 0.0 : r;   // never −0
}

}  // namespace numos::stats
