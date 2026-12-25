// SPDX-License-Identifier: GPL-3.0-or-later
// SeqProgram.h — an authored expression turned into a small resumable program.
//
// The rows are read through inputrow::visit, the contract Calculation uses for
// precedence, signs and implicit products: this is not a second parser. What
// has no native operation (an integral, a derivative, a Greek letter…) marks
// the program as `engineOnly` and the engine sends the term to Calculation.
//
// How references are written
//   u with a subscript     uₙ, uₙ₊₁, u₀          (NodeSubscript)
//   u(…)                   any index: u(2n)
//   S with subscript u, and (…)   the partial sum S_u(n)
//   n or N                 the index
#pragma once

#include <cstdint>
#include <vector>

#include "../MathAST.h"
#include "SeqNumber.h"

namespace numos::seq {

constexpr int SEQUENCES = 3;                       // u, v, w

enum class Error : uint8_t {
    None,
    Empty,             // nothing typed yet
    Incomplete,        // an empty box, a missing operand
    Unsupported,       // an element Calculation does not take either
    UnknownLetter,     // `letter` has no value
    NeedsIndex,        // u without index
    SumNeedsIndex,     // S_u without (n)
    BadSum,            // Σ without "k = start"
    IndexInside,       // a term whose index changes inside ∫ or a derivative
    TooLong,
    NeedsRelation,     // a condition without <, =, …
    NeedsOther,        // uses the sequence `letter`, which is not ready
    Circular,
    SelfExplicit,      // u(n) = u(n−1) + 1 written as an explicit rule
    SelfAhead,         // u(n+1) uses u(n+1)
    InitialUses,       // an initial term cannot use n or a sequence
    COUNT
};

struct Problem {
    Error error = Error::None;
    char letter = 0;
    explicit operator bool() const { return error != Error::None; }
};

// What the program needs from outside the sequences.
class Backend {
public:
    virtual ~Backend() = default;
    virtual bool variable(char name, Value& out) = 0;             // A–F, x, y, z, Ans, PreAns
    struct Cancelled {};                                          // thrown by evaluate(): the user stopped it
    virtual bool evaluate(const vpam::MathNode* root, Value& out) = 0;   // Calculation
    virtual bool inDegrees() = 0;
    virtual bool complexOn() = 0;
};

enum class Op : uint8_t {
    Const, Index, LoopIndex,
    Term, TermAt,        // seq in `a`; Term adds `k` to the index, TermAt pops it
    Sum, SumAt,
    Neg, Add, Sub, Mul, Div, Pow, Call1, Call2,
    LoopStart,           // pops upper, lower; `k` = the instruction after LoopEnd
    LoopEnd,             // pops the body; `k` = the first instruction of the body
    Engine               // pops `a` references and evaluates the authored tree
};

struct Instr { Op op; uint8_t a = 0; int32_t k = 0; };

struct Ref {             // a use of another term, for the dependency check
    int8_t seq;
    bool sum;            // S_u instead of u
    bool fixed;          // the index is n + shift
    int32_t shift;
};

struct Program {
    std::vector<Instr> code;
    std::vector<Value> constants;
    std::vector<Ref> refs;
    bool engineOnly = false;
    bool usesIndex = false;                           // n itself, not the n of uₙ
    bool loops = false;
    const vpam::MathNode* source = nullptr;           // borrowed
    std::vector<const vpam::MathNode*> places;        // engine form: the nodes the values replace
    bool empty() const { return code.empty(); }
};

// Native form when possible, otherwise the engine form (engineOnly).
Problem compile(const vpam::MathNode* root, Backend& backend, Program& out);
// The form that leaves the arithmetic to Calculation.
Problem compileForEngine(const vpam::MathNode* root, Backend& backend, Program& out);

enum class Relation : uint8_t { Lt, Le, Gt, Ge, Eq, Ne };
struct Condition {       // sides[0] rel[0] sides[1] rel[1] sides[2] …
    std::vector<Program> sides;
    std::vector<Relation> relations;
};
Problem compileCondition(const vpam::MathNode* root, Backend& backend, Condition& out);

// The authored tree with n and the references replaced by numbers.
vpam::NodePtr substitute(const Program& program, const Value* values, int32_t n);
vpam::NodePtr valueNode(const Value& v);

int sequenceOf(char letter);           // u, U → 0 …; −1 otherwise
bool isIndexLetter(char letter);       // n, N

}  // namespace numos::seq
