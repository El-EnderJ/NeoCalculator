// SPDX-License-Identifier: GPL-3.0-or-later
// SeqEngine.h — the three sequences u, v, w and everything computed from them.
//
// Nothing here blocks. A caller asks for a term or a sum; when it is not known
// yet the request is queued and run() advances the work in small slices, so
// the app can cancel at any key. Terms are kept: moving through a table never
// starts again from the first index.
//
//   explicit      u(n)   = f(n)
//   first order   u(n+1) = f(u(n), n)
//   second order  u(n+2) = f(u(n+1), u(n), n)
//
// A recursion always reads the values of index n of the other sequences: a
// coupled system uses the old values by construction.
#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

#include "SeqProgram.h"
#include "../cas/PSRAMAllocator.h"

namespace numos::seq {

enum class Type : uint8_t { Explicit, First, Second };
constexpr int order(Type t) { return static_cast<int>(t); }

enum class Test : uint8_t { Relation, Even, Odd, Otherwise };

constexpr int BRANCHES = 4;
constexpr int32_t FIRST_MAX = 1000000;             // the first index
constexpr int32_t INDEX_MAX = 1000000000;          // an explicit term
constexpr int32_t STEPS_MAX = 100000;              // recursions and sums, counted from the first index
constexpr uint32_t WORK_PER_TERM = 400000;
constexpr int LATE_MAX = 3;                        // calls to Calculation stopped for their time, per definition
constexpr size_t MEMORY_MAX = 3u << 20;             // all the terms
constexpr size_t EXACT_MAX = 384u << 10;            // of them, long fractions
constexpr size_t EXPLICIT_MIN = 320u << 10;         // kept free of recursions

struct Definition {              // the trees are borrowed: they outlive define()
    Type type = Type::Explicit;
    int32_t first = 0;
    int branches = 1;            // 1: no cases
    const vpam::MathNode* rule[BRANCHES] = {};
    Test test[BRANCHES] = {};
    const vpam::MathNode* condition[BRANCHES] = {};
    const vpam::MathNode* initial[2] = {};
};

// Where a problem is, so that the app can put the cursor there.
enum class Part : uint8_t { None, Rule, Condition, Initial };
struct Diagnosis {
    Problem problem;
    Part part = Part::None;
    int8_t index = 0;            // branch or initial term
    int8_t cycle[2 * SEQUENCES + 1] = {};      // Error::Circular: seq, +3 for its sum
    int8_t cycleLength = 0;
    bool ok() const { return !problem; }
};

class Engine {
public:
    explicit Engine(Backend& backend);
    ~Engine();

    void define(int seq, const Definition& d);       // forgets the terms that depend on it
    void remove(int seq);
    void refresh();                                  // A–F, Ans or the angle unit changed
    void setInitial(int seq, int which, const Value& v);   // live change; keeps the rule
    bool defined(int seq) const { return _s[seq].present; }
    const Diagnosis& diagnosis(int seq) const { return _s[seq].diagnosis; }
    bool usable(int seq) const { return _s[seq].present && _s[seq].diagnosis.ok(); }
    int32_t first(int seq) const { return _s[seq].d.first; }
    Type type(int seq) const { return _s[seq].d.type; }
    // First order, one rule or cases on u(n) only: u(n+1) = f(u(n)).
    bool autonomous(int seq) const;
    bool usesOthers(int seq) const;
    bool usesIndex(int seq) const;
    bool testsParity(int seq) const;                 // even or odd: a rule for whole numbers

    // True with the value; false when it is queued. An undefined term is a value.
    bool term(int seq, int32_t n, Value& out);
    bool sum(int seq, int32_t n, Value& out);
    bool sum(int seq, int32_t a, int32_t b, Value& out);     // one at a time

    // Work until `units` are spent. True while there is something left.
    bool run(uint32_t units);
    bool busy() const { return !_tasks.empty() || !_queue.empty(); }
    void dropRequests() { _queue.clear(); }          // before asking for another screen
    void cancel();
    // True once after the user stopped a call to Calculation: the requests are
    // gone, no term was marked, and asking for it again starts it again.
    bool takeStopped() { const bool was = _userStopped; _userStopped = false; return was; }

    // The smallest n whose term is a decimal only because the exact fraction
    // got too long. False while unknown or when none has been seen.
    bool approximateFrom(int seq, int32_t& n);

    // f(x) of a first-order rule at any x (the cobweb); no other sequences.
    Value at(int seq, const Value& x, int32_t n);

    // Whether Calculation can compute this term at once: a call to it cannot be
    // interrupted, so only short terms with small numbers are worth a comparison.
    bool quick(int seq, int32_t n);
    // Whether its terms need Calculation: each call holds the processor until it ends.
    bool callsCalculation(int seq);
    // Evaluates one term again through Calculation; the caller compares.
    bool throughCalculation(int seq, int32_t n, Value& out);
    void preferCalculation(int seq);                 // from now on

    size_t memory() const { return _bytes; }
    int32_t computed(int seq) const { return _s[seq].filled; }
    uint64_t spent() const { return _spent; }

private:
    template <class T> using Big = std::vector<T, cas::PSRAMAllocator<T>>;
    static constexpr int CHUNK = 128, SUM_STEP = 16;
    struct Chunk {
        int32_t base = 0;
        uint32_t used = 0;                           // clock, for eviction
        Big<double> number;
        Big<uint32_t> meta;                          // kind+1 (0 = not computed), why, offset in `exact`
        Big<uint8_t> exact;
        size_t bytes() const { return sizeof(Chunk) + number.capacity() * 8 + meta.capacity() * 4 + exact.capacity(); }
    };
    struct Rule {
        Program program, engine;
        Test test = Test::Relation;
        Condition condition;
        Program parity;
    };
    struct Partial { Value value; double low = 0; };  // low: what the decimal sum lost
    struct Sequence {
        bool present = false, viaEngine = false;
        int late = 0;                                // of LATE_MAX
        Definition d;
        Diagnosis own, diagnosis;                    // of the text, and with the links
        uint8_t needs = 0;                           // sequences reached, directly or not
        int32_t limit = STEPS_MAX;
        std::vector<Rule> rules;
        Program initial[2];
        bool liveInitial[2] = {};
        Value live[2];
        int32_t filled = 0;                          // recursion: next index to compute
        std::vector<std::unique_ptr<Chunk>> chunks;  // sorted by base
        std::vector<Partial, cas::PSRAMAllocator<Partial>> sums;     // S(first + 16k − 1), k ≥ 1
        int32_t lastSumAt = -1;
        Partial lastSum;
        bool approxSeen = false, approxDone = false;
        int32_t approxAt = 0, approxScan = 0;
    };
    enum class Job : uint8_t { Term, Fill, Sum, Range, Scan };
    struct Request { Job job; int8_t seq; int32_t a, b; };   // up to b; Range from a
    struct Frame { Value sum; int64_t at = 0, last = 0; };
    struct Task {
        Job job = Job::Term;
        int8_t seq = 0;
        int32_t n = 0, from = 0;                     // Range: from … n
        int32_t now = 0;
        Partial total;
        // The running program
        int8_t branch = 0;
        int8_t stage = 0;                            // 0: choose the branch, 1: the rule, 2: initial term
        int8_t side = 0;
        bool viaEngine = false;
        const Value* own = nullptr;                  // at(): the x of f(x)
        uint32_t pc = 0, work = 0;
        std::vector<Value> stack, sides;
        std::vector<Frame> loops;
    };
    enum class Step : uint8_t { Again, Wait, Done };

    Chunk* find(const Sequence& s, int32_t n) const;
    bool load(int seq, int32_t n, Value& out);               // known without computing
    bool save(int seq, int32_t n, Value v);
    bool loadSum(int seq, int32_t n, Value& out, Request& need);
    static void accumulate(Partial& p, const Value& v, int seq, int32_t n);
    static Value total(const Partial& p);
    // Puts the request on top of the work. Otherwise the value it has: undefined.
    bool ask(const Request& r, Value& out);
    Step step(Task& t);
    Step evaluate(Task& t, int32_t n, Value& out);           // the rule, n of the rule
    Step execute(Task& t, const Program& p, int32_t n, Value& out);
    static void rewind(Task& t);
    static void restart(Task& t);
    Value runEngine(Sequence& s, const Program& p, const Value* values, int32_t n);
    void forget(int seq);                                    // and what depends on it
    void compile(int seq);
    void link();
    void evict(size_t target);
    void outOfMemory();
    void userStopped();
    void charge(Task& t, const Value& v);

    Backend& _backend;
    Sequence _s[SEQUENCES];
    std::vector<std::unique_ptr<Task>> _tasks;
    std::deque<Request> _queue;
    size_t _bytes = 0;
    size_t _exactBytes = 0;
    uint32_t _clock = 0;
    uint64_t _spent = 0;
    int64_t _budget = 0;
    bool _userStopped = false;
    bool _quick = false;                             // inside quick(): Calculation is not called
    bool _light = false, _asked = false;             // and there: nothing large so far; it had to be called
    Value _rangeValue;
    Request _range{Job::Range, -1, 0, 0};
};

}  // namespace numos::seq
