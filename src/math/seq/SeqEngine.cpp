// SPDX-License-Identifier: GPL-3.0-or-later
#include "SeqEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace numos::seq {
namespace {

constexpr size_t MAX_TASKS = 48;
constexpr uint32_t ENGINE_COST = 4000;             // one Calculation call ends the slice
constexpr int32_t SCAN_MAX = 5000;

// meta: kind + 1 in the low 3 bits, why in the next 5, offset in the rest.
uint32_t metaOf(const Value& v, uint32_t offset) {
    return static_cast<uint32_t>(v.kind) + 1 + (static_cast<uint32_t>(v.why) << 3) + (offset << 8);
}
constexpr uint32_t IN_DOUBLE = 0xFFFFFF;           // an integer the double holds exactly

int32_t floorTo(int32_t n, int32_t step) { return n - (n % step + step) % step; }

}  // namespace

Engine::Engine(Backend& backend) : _backend(backend) {}
Engine::~Engine() = default;

// ── Storage ─────────────────────────────────────────────────────────────────

Engine::Chunk* Engine::find(const Sequence& s, int32_t n) const {
    const int32_t base = floorTo(n, CHUNK);
    auto it = std::lower_bound(s.chunks.begin(), s.chunks.end(), base, [](const std::unique_ptr<Chunk>& c, int32_t b) { return c->base < b; });
    return it != s.chunks.end() && (*it)->base == base ? it->get() : nullptr;
}

bool Engine::load(int seq, int32_t n, Value& out) {
    const Sequence& s = _s[seq];
    auto says = [&](Why why) { out = Value::undefined(why); out.seq = static_cast<int8_t>(seq); out.index = n; return true; };
    if (!usable(seq)) return says(Why::Depends);
    if (n < s.d.first) return says(Why::BeforeFirst);
    if (s.d.type == Type::Explicit ? n > INDEX_MAX : n - s.d.first > s.limit) return says(Why::TooFar);
    Chunk* c = find(s, n);
    if (!c) return false;
    const uint32_t meta = c->meta[n - c->base];
    if (!meta) return false;
    c->used = ++_clock;
    const double number = c->number[n - c->base];
    out = Value();
    out.kind = static_cast<Kind>((meta & 7) - 1);
    out.why = static_cast<Why>((meta >> 3) & 31);
    const uint32_t offset = meta >> 8;
    if (out.kind == Kind::Exact) out.r = offset == IN_DOUBLE ? Rational(static_cast<int64_t>(number)) : Rational::unpack(&c->exact[offset]);
    else if (out.kind == Kind::Approx) out.d = number;
    else {
        int32_t where[2];
        std::memcpy(where, &number, sizeof(where));
        out.seq = static_cast<int8_t>(where[0]);
        out.index = where[1];
    }
    return true;
}

bool Engine::save(int seq, int32_t n, Value v) {
    Sequence& s = _s[seq];
    v.settle();
    int64_t whole;
    const bool plain = v.isExact() && v.r.fits(whole) && std::llabs(whole) <= (int64_t(1) << 53);
    size_t size = v.isExact() && !plain ? v.r.packedSize() : 0;
    if (size > 17 && _exactBytes + size > EXACT_MAX) {
        if (s.d.type == Type::Explicit) evict(_bytes - std::min(_bytes, EXACT_MAX / 4));
        if (_exactBytes + size > EXACT_MAX) { v = Value::approx(v.number(), Why::SizeLimit); size = 0; }
    }
    if (v.kind == Kind::Approx && v.why == Why::SizeLimit && (!s.approxSeen || n < s.approxAt)) {
        s.approxAt = n;
        s.approxSeen = true;
        if (s.d.type != Type::Explicit) s.approxDone = true;
    }
    Chunk* c = find(s, n);
    if (!c) {
        const size_t need = CHUNK * 12 + sizeof(Chunk);
        const size_t cap = s.d.type == Type::Explicit ? MEMORY_MAX : MEMORY_MAX - EXPLICIT_MIN;
        if (_bytes + need > cap) evict(cap - need);
        if (_bytes + need > cap) return false;
        std::unique_ptr<Chunk> fresh(new Chunk());
        fresh->base = floorTo(n, CHUNK);
        fresh->number.resize(CHUNK);
        fresh->meta.resize(CHUNK);
        c = fresh.get();
        auto it = std::lower_bound(s.chunks.begin(), s.chunks.end(), c->base, [](const std::unique_ptr<Chunk>& x, int32_t b) { return x->base < b; });
        s.chunks.insert(it, std::move(fresh));
        _bytes += c->bytes();
    }
    c->used = ++_clock;
    const size_t before = c->bytes();
    uint32_t offset = IN_DOUBLE;
    double number = v.isExact() ? v.number() : v.d;
    if (size) {
        offset = static_cast<uint32_t>(c->exact.size());
        if (c->exact.capacity() < offset + size) c->exact.reserve(offset + std::max<size_t>(size, std::max<size_t>(256, offset / 2)));
        c->exact.resize(offset + size);
        v.r.pack(&c->exact[offset]);
    } else if (v.kind == Kind::Undefined) {
        const int32_t where[2] = {v.seq, v.index};
        std::memcpy(&number, where, sizeof(where));
    }
    c->number[n - c->base] = number;
    c->meta[n - c->base] = metaOf(v, offset);
    _bytes += c->bytes() - before;
    _exactBytes += size;
    return true;
}

// Drops explicit terms, the least used first: they can be computed again alone.
void Engine::evict(size_t target) {
    while (_bytes > target) {
        Sequence* owner = nullptr;
        size_t at = 0;
        for (Sequence& s : _s)
            if (s.d.type == Type::Explicit)
                for (size_t i = 0; i < s.chunks.size(); ++i)
                    if (s.chunks[i]->used + 4 < _clock && (!owner || s.chunks[i]->used < owner->chunks[at]->used)) { owner = &s; at = i; }
        if (!owner) return;
        _bytes -= owner->chunks[at]->bytes();
        _exactBytes -= std::min(_exactBytes, owner->chunks[at]->exact.size());
        owner->chunks.erase(owner->chunks.begin() + static_cast<long>(at));
    }
}

void Engine::forget(int seq) {
    for (int i = 0; i < SEQUENCES; ++i) {
        Sequence& s = _s[i];
        if (i != seq && !(s.needs >> seq & 1)) continue;
        for (auto& c : s.chunks) { _bytes -= c->bytes(); _exactBytes -= std::min(_exactBytes, c->exact.size()); }
        s.chunks.clear();
        s.sums.clear();
        s.sums.shrink_to_fit();
        s.lastSumAt = -1;
        s.filled = s.d.first;
        s.limit = STEPS_MAX;
        s.approxSeen = s.approxDone = false;
        s.approxScan = s.d.first;
        if (_range.seq == i) _range.seq = -1;
    }
    cancel();
}

void Engine::cancel() { _tasks.clear(); _queue.clear(); }

// ── Definitions ─────────────────────────────────────────────────────────────

void Engine::define(int seq, const Definition& d) {
    Sequence& s = _s[seq];
    cancel();
    s.present = true;
    s.viaEngine = false;
    s.d = d;
    s.liveInitial[0] = s.liveInitial[1] = false;
    compile(seq);
    link();
    forget(seq);
}

void Engine::remove(int seq) {
    cancel();
    forget(seq);
    _s[seq].present = false;
    _s[seq].rules.clear();
    _s[seq].own = _s[seq].diagnosis = Diagnosis();
    link();
}

void Engine::refresh() {
    cancel();
    for (int i = 0; i < SEQUENCES; ++i) if (_s[i].present) compile(i);
    link();
    for (int i = 0; i < SEQUENCES; ++i) forget(i);
}

void Engine::setInitial(int seq, int which, const Value& v) {
    _s[seq].live[which] = v;
    _s[seq].liveInitial[which] = true;
    forget(seq);
}

void Engine::preferCalculation(int seq) { _s[seq].viaEngine = true; forget(seq); }

void Engine::compile(int seq) {
    Sequence& s = _s[seq];
    s.rules.clear();
    s.late = 0;
    s.own = Diagnosis();
    auto report = [&](const Problem& p, Part part, int index) {
        if (!p || !s.own.ok()) return;
        s.own.problem = p;
        s.own.part = part;
        s.own.index = static_cast<int8_t>(index);
    };
    s.rules.resize(static_cast<size_t>(s.d.branches));
    for (int b = 0; b < s.d.branches; ++b) {
        Rule& r = s.rules[static_cast<size_t>(b)];
        report(numos::seq::compile(s.d.rule[b], _backend, r.program), Part::Rule, b);
        if (s.d.branches == 1) break;
        r.test = s.d.test[b];
        if (r.test == Test::Relation) report(compileCondition(s.d.condition[b], _backend, r.condition), Part::Condition, b);
        else if (r.test != Test::Otherwise) {
            const Problem p = numos::seq::compile(s.d.condition[b], _backend, r.parity);
            report(p ? p : r.parity.engineOnly ? Problem{Error::Unsupported, 0} : Problem{}, Part::Condition, b);
        }
    }
    const int terms = order(s.d.type);
    for (int i = 0; i < terms; ++i) {
        const Problem p = numos::seq::compile(s.d.initial[i], _backend, s.initial[i]);
        report(p ? p : s.initial[i].usesIndex || !s.initial[i].refs.empty() ? Problem{Error::InitialUses, 0} : Problem{}, Part::Initial, i);
    }
}

namespace {
template <class Rules, class Fn>
void eachRef(const Rules& rules, Fn fn) {
    for (const auto& r : rules) {
        for (const Ref& x : r.program.refs) fn(x);
        for (const Ref& x : r.parity.refs) fn(x);
        for (const Program& p : r.condition.sides) for (const Ref& x : p.refs) fn(x);
    }
}
}  // namespace

// Relations between the sequences: missing ones and circular definitions.
// Node s = the terms of sequence s, node s + 3 = its partial sums. An edge
// carries how far the index moves; a circle that never goes back, or that has
// no recursive sequence to start from, has no value.
void Engine::link() {
    constexpr int NODES = 2 * SEQUENCES;
    constexpr int32_t NO = INT32_MIN;
    int32_t edge[NODES][NODES];
    for (auto& row : edge) std::fill(std::begin(row), std::end(row), NO);
    for (int i = 0; i < SEQUENCES; ++i) {
        Sequence& s = _s[i];
        s.diagnosis = s.own;
        s.needs = 0;
        if (!s.present) continue;
        edge[i + SEQUENCES][i] = 0;
        eachRef(s.rules, [&](const Ref& r) {
            s.needs |= static_cast<uint8_t>(1u << r.seq);
            if (!r.fixed) return;                    // looked at while computing
            int32_t& e = edge[i][r.seq + (r.sum ? SEQUENCES : 0)];
            e = std::max(e, r.shift - order(s.d.type));
        });
        if (s.own.ok() && edge[i][i] != NO) {
            if (s.d.type == Type::Explicit) s.diagnosis.problem = {Error::SelfExplicit, static_cast<char>('u' + i)};
            else if (edge[i][i] >= 0) s.diagnosis.problem = {Error::SelfAhead, static_cast<char>('u' + i)};
            if (!s.diagnosis.ok()) s.diagnosis.part = Part::Rule;
        }
    }
    for (int k = 0; k < SEQUENCES; ++k)
        for (int i = 0; i < SEQUENCES; ++i)
            for (int j = 0; j < SEQUENCES; ++j)
                if ((_s[i].needs >> k & 1) && (_s[k].needs >> j & 1)) _s[i].needs |= static_cast<uint8_t>(1u << j);

    struct Search {
        const int32_t (&edge)[NODES][NODES];
        Sequence* s;
        int path[NODES] = {}, length = 0;
        void from(int start, int node, int64_t weight) {
            path[length++] = node;
            for (int next = start; next < NODES; ++next) {
                if (edge[node][next] == NO) continue;
                const int64_t w = weight + edge[node][next];
                if (next == start) { circle(w); continue; }
                if (std::find(path, path + length, next) == path + length) from(start, next, w);
            }
            --length;
        }
        void circle(int64_t w) {
            bool starts = false;
            for (int i = 0; i < length; ++i) starts |= path[i] < SEQUENCES && s[path[i]].d.type != Type::Explicit;
            if (w < 0 && starts) return;
            for (int i = 0; i < length; ++i) {
                if (path[i] >= SEQUENCES) continue;
                Diagnosis& d = s[path[i]].diagnosis;
                if (!d.ok()) continue;
                d.problem = {Error::Circular, static_cast<char>('u' + path[i])};
                d.part = Part::Rule;
                d.cycleLength = static_cast<int8_t>(length);
                for (int k = 0; k <= length; ++k) d.cycle[k] = static_cast<int8_t>(path[(i + k) % length]);
            }
        }
    } search{edge, _s};
    for (int i = 0; i < NODES; ++i) search.from(i, i, 0);

    for (int round = 0; round < SEQUENCES; ++round)
        for (Sequence& s : _s) {
            if (!s.present || !s.diagnosis.ok()) continue;
            eachRef(s.rules, [&](const Ref& r) {
                if (s.diagnosis.ok() && &_s[r.seq] != &s && !usable(r.seq)) {
                    s.diagnosis.problem = {Error::NeedsOther, static_cast<char>('u' + r.seq)};
                    s.diagnosis.part = Part::Rule;
                }
            });
        }
}

bool Engine::usesOthers(int seq) const { return _s[seq].needs & ~(1u << seq); }
bool Engine::usesIndex(int seq) const {
    for (const Rule& r : _s[seq].rules) {
        if (r.program.usesIndex || r.parity.usesIndex) return true;
        for (const Program& p : r.condition.sides) if (p.usesIndex) return true;
    }
    return false;
}
bool Engine::testsParity(int seq) const {
    for (const Rule& r : _s[seq].rules) if (r.test == Test::Even || r.test == Test::Odd) return true;
    return false;
}
bool Engine::autonomous(int seq) const {
    const Sequence& s = _s[seq];
    if (!usable(seq) || s.d.type != Type::First || usesIndex(seq)) return false;
    bool only = true;
    eachRef(s.rules, [&](const Ref& r) { only &= r.seq == seq && !r.sum && r.fixed && r.shift == 0; });
    return only;
}

// ── Requests ────────────────────────────────────────────────────────────────

bool Engine::term(int seq, int32_t n, Value& out) {
    if (load(seq, n, out)) return true;
    _queue.push_back({Job::Term, static_cast<int8_t>(seq), 0, n});
    return false;
}

bool Engine::sum(int seq, int32_t n, Value& out) {
    Request need{};
    if (loadSum(seq, n, out, need)) return true;
    _queue.push_back({Job::Sum, static_cast<int8_t>(seq), 0, n});
    return false;
}

bool Engine::sum(int seq, int32_t a, int32_t b, Value& out) {
    const Request r{Job::Range, static_cast<int8_t>(seq), a, b};
    auto says = [&](Why why) { out = Value::undefined(why); out.seq = static_cast<int8_t>(seq); out.index = b; return true; };
    if (!usable(seq)) return says(Why::Depends);
    if (a < first(seq)) { says(Why::BeforeFirst); out.index = a; return true; }
    if (b < a) { out = Value::exact(0); return true; }
    if (static_cast<int64_t>(b) - a > STEPS_MAX) return says(Why::TooFar);
    if (_range.seq == r.seq && _range.a == a && _range.b == b) { out = _rangeValue; return true; }
    _queue.push_back(r);
    return false;
}

void Engine::accumulate(Partial& p, const Value& v, int seq, int32_t n) {
    if (!p.value.defined()) return;
    if (!v.defined()) {
        p.value = v.why == Why::Depends ? v : Value::depends(seq, n);
        return;
    }
    if (p.value.isExact() && v.isExact()) { p.value = add(p.value, v); return; }
    // Neumaier: the sum of 100 000 decimals keeps its digits.
    const bool limited = p.value.why == Why::SizeLimit || v.why == Why::SizeLimit;
    const double a = p.value.number(), b = v.number(), s = a + b;
    p.low += std::fabs(a) >= std::fabs(b) ? (a - s) + b : (b - s) + a;
    p.value = Value::approx(s, limited ? Why::SizeLimit : Why::Irrational);
}

Value Engine::total(const Partial& p) {
    return p.value.kind == Kind::Approx && p.low != 0 ? Value::approx(p.value.d + p.low, p.value.why) : p.value;
}

bool Engine::loadSum(int seq, int32_t n, Value& out, Request& need) {
    Sequence& s = _s[seq];
    auto says = [&](Why why) { out = Value::undefined(why); out.seq = static_cast<int8_t>(seq); out.index = n; return true; };
    if (!usable(seq)) return says(Why::Depends);
    if (n < s.d.first) return says(Why::BeforeFirst);
    if (n - s.d.first > s.limit) return says(Why::TooFar);
    if (s.lastSumAt >= 0 && n == s.lastSumAt) { out = total(s.lastSum); return true; }
    Value v;
    if (s.lastSumAt >= 0 && n == s.lastSumAt + 1) {
        if (!load(seq, n, v)) { need = {Job::Term, static_cast<int8_t>(seq), 0, n}; return false; }
        accumulate(s.lastSum, v, seq, n);
    } else {
        const int32_t blocks = (n - s.d.first + 1) / SUM_STEP;
        if (static_cast<int32_t>(s.sums.size()) < blocks) { need = {Job::Sum, static_cast<int8_t>(seq), 0, n}; return false; }
        const int32_t from = s.d.first + blocks * SUM_STEP;
        for (int32_t k = from; k <= n; ++k)
            if (!load(seq, k, v)) { need = {Job::Term, static_cast<int8_t>(seq), 0, k}; return false; }
        Partial p;
        if (blocks) p = s.sums[static_cast<size_t>(blocks) - 1];
        for (int32_t k = from; k <= n; ++k) { load(seq, k, v); accumulate(p, v, seq, k); }
        s.lastSum = p;
    }
    s.lastSumAt = n;
    out = total(s.lastSum);
    return true;
}

bool Engine::ask(const Request& r, Value& out) {
    const Sequence& s = _s[r.seq];
    const Job job = r.job == Job::Term && s.d.type != Type::Explicit ? Job::Fill : r.job;
    auto cannot = [&](Why why) { out = Value::undefined(why); out.seq = r.seq; out.index = r.b; return false; };
    if (_tasks.size() >= MAX_TASKS) return cannot(Why::TooMuchWork);
    for (const auto& t : _tasks) {
        if (t->seq != r.seq || t->job != job || t->own) continue;
        if (job == Job::Term ? t->n == r.b : t->now <= r.b) return cannot(Why::Circular);
    }
    std::unique_ptr<Task> t(new Task());
    t->job = job;
    t->seq = r.seq;
    t->n = r.b;
    t->now = t->from = job == Job::Fill ? s.filled : r.a;
    if (job == Job::Sum) {
        t->now = s.d.first + static_cast<int32_t>(s.sums.size()) * SUM_STEP;
        if (!s.sums.empty()) t->total = s.sums.back();
    }
    if (job == Job::Scan) t->now = s.approxScan;
    _tasks.push_back(std::move(t));
    return true;
}

bool Engine::approximateFrom(int seq, int32_t& n) {
    const Sequence& s = _s[seq];
    if (!s.approxSeen) return false;
    if (!s.approxDone) { _queue.push_back({Job::Scan, static_cast<int8_t>(seq), 0, s.approxAt}); return false; }
    n = s.approxAt;
    return true;
}

// ── Work ────────────────────────────────────────────────────────────────────

bool Engine::run(uint32_t units) {
    _budget = units;
    while (_budget > 0) {
        try {
            if (_tasks.empty()) {
                if (_queue.empty()) return false;
                const Request r = _queue.front();
                _queue.pop_front();
                Value v;
                Request need = r;
                if (r.job == Job::Term && load(r.seq, r.b, v)) continue;
                if (r.job == Job::Sum && loadSum(r.seq, r.b, v, need)) continue;
                --_budget;
                ask(need, v);
                // A sum may need a term first; it is asked for again after it.
                if (need.job != r.job) _queue.push_front(r);
                continue;
            }
            const size_t at = _tasks.size() - 1;
            if (step(*_tasks[at]) == Step::Done) _tasks.erase(_tasks.begin() + static_cast<long>(at));
        } catch (const std::bad_alloc&) { outOfMemory(); }
        catch (const Backend::Cancelled&) { userStopped(); }
    }
    return busy();
}

void Engine::userStopped() { cancel(); _userStopped = true; }

void Engine::outOfMemory() {
    if (_tasks.empty()) return;
    const Task& t = *_tasks.back();
    Sequence& s = _s[t.seq];
    evict(_bytes / 2);
    // No later request may ask for the same work again.
    if (s.d.type != Type::Explicit || t.job != Job::Term) s.limit = std::max<int32_t>(0, std::min(s.limit, t.now - s.d.first - 1));
    else { try { save(t.seq, t.n, Value::undefined(Why::TooMuchWork)); } catch (const std::bad_alloc&) {} }
    cancel();
}

void Engine::charge(Task& t, const Value& v) {
    const uint32_t cost = 1 + 4 * bigOperations + (v.r.small() ? 0 : static_cast<uint32_t>(v.r.bits()) / 64);
    bigOperations = 0;
    t.work += cost;
    _budget -= cost;
    _spent += cost;
}

void Engine::rewind(Task& t) { t.pc = 0; t.stack.clear(); t.loops.clear(); }
void Engine::restart(Task& t) { rewind(t); t.branch = 0; t.stage = 0; t.side = 0; t.viaEngine = false; t.work = 0; t.sides.clear(); }

Engine::Step Engine::step(Task& t) {
    Sequence& s = _s[t.seq];
    Value v;
    switch (t.job) {
        case Job::Term: {
            const Step r = evaluate(t, t.n, v);
            if (r == Step::Done && !save(t.seq, t.n, std::move(v))) throw std::bad_alloc();
            return r;
        }
        case Job::Fill: {
            if (t.now > t.n) return Step::Done;
            const int32_t rule = t.now - order(s.d.type);
            const int which = t.now - s.d.first;
            Step r = Step::Done;
            if (which < order(s.d.type)) {
                if (s.liveInitial[which]) v = s.live[which];
                else {
                    if (t.stage != 2) { t.stage = 2; rewind(t); }
                    r = execute(t, s.initial[which], 0, v);
                }
            } else r = evaluate(t, rule, v);
            if (r != Step::Done) return r;
            if (!save(t.seq, t.now, std::move(v))) throw std::bad_alloc();
            restart(t);
            s.filled = ++t.now;
            --_budget;
            return t.now > t.n ? Step::Done : Step::Again;
        }
        case Job::Sum: case Job::Range: case Job::Scan: {
            const int32_t last = t.job == Job::Sum ? s.d.first + (t.n - s.d.first + 1) / SUM_STEP * SUM_STEP - 1 : t.n;
            if (t.now > last) {
                if (t.job == Job::Range) { _range = {Job::Range, t.seq, t.from, t.n}; _rangeValue = total(t.total); _rangeValue.settle(); }
                if (t.job == Job::Scan) s.approxDone = true;
                return Step::Done;
            }
            if (!load(t.seq, t.now, v)) {
                if (ask({Job::Term, t.seq, 0, t.now}, v)) return Step::Wait;
            }
            --_budget;
            ++_spent;
            if (t.job == Job::Scan) {
                s.approxScan = ++t.now;
                if (s.approxDone || t.now - s.d.first > SCAN_MAX || (v.kind == Kind::Approx && v.why == Why::SizeLimit)) { s.approxDone = true; return Step::Done; }
                return Step::Again;
            }
            accumulate(t.total, v, t.seq, t.now);
            charge(t, t.total.value);
            ++t.now;
            if (t.job == Job::Sum && (t.now - s.d.first) % SUM_STEP == 0) s.sums.push_back(t.total);
            return Step::Again;
        }
    }
    return Step::Done;
}

// The rule at index n: first which case holds, then its formula.
Engine::Step Engine::evaluate(Task& t, int32_t n, Value& out) {
    Sequence& s = _s[t.seq];
    if (t.stage == 0 && s.d.branches == 1) t.stage = 1;
    while (t.stage == 0) {
        if (t.branch >= s.d.branches) { out = Value::undefined(Why::NoCase); return Step::Done; }
        const Rule& r = s.rules[static_cast<size_t>(t.branch)];
        if (r.test == Test::Otherwise) { t.stage = 1; break; }
        const bool relation = r.test == Test::Relation;
        const Step x = execute(t, relation ? r.condition.sides[static_cast<size_t>(t.side)] : r.parity, n, out);
        if (x != Step::Done) return x;
        rewind(t);
        if (!out.defined()) { if (out.why == Why::AskEngine) out.why = Why::Engine; return Step::Done; }
        int holds;
        if (!relation) holds = r.test == Test::Even ? isEven(out) : isOdd(out);
        else {
            t.sides.push_back(out);
            holds = 1;
            if (t.side > 0) {
                const int c = compare(t.sides[static_cast<size_t>(t.side) - 1], out);
                switch (r.condition.relations[static_cast<size_t>(t.side) - 1]) {
                    case Relation::Lt: holds = c < 0; break;
                    case Relation::Le: holds = c <= 0; break;
                    case Relation::Gt: holds = c > 0; break;
                    case Relation::Ge: holds = c >= 0; break;
                    case Relation::Eq: holds = c == 0; break;
                    case Relation::Ne: holds = c != 0; break;
                }
            }
            if (holds && t.side + 1 < static_cast<int>(r.condition.sides.size())) { ++t.side; continue; }
        }
        if (holds < 0) { out = Value::undefined(Why::Parity); return Step::Done; }
        t.side = 0;
        t.sides.clear();
        if (holds) t.stage = 1; else ++t.branch;
    }
    Rule& r = s.rules[static_cast<size_t>(t.branch)];
    if (s.viaEngine) t.viaEngine = true;
    while (true) {
        const bool native = !t.viaEngine && !r.program.engineOnly;
        if (!native && !r.program.engineOnly && r.engine.empty() && compileForEngine(s.d.rule[t.branch], _backend, r.engine)) {
            out = Value::undefined(Why::Engine);
            return Step::Done;
        }
        const Step x = execute(t, native || r.program.engineOnly ? r.program : r.engine, n, out);
        if (x != Step::Done) return x;
        rewind(t);
        const bool leave = !out.defined() && (out.why == Why::AskEngine || (out.why == Why::NotReal && _backend.complexOn()));
        if (!native || !leave) {
            if (out.why == Why::AskEngine) out.why = Why::Engine;
            return Step::Done;
        }
        t.viaEngine = true;
    }
}

// Numerator and denominator, or the decimal, up to a limit.
static bool within(const Value& v, double most) {
    return v.kind == Kind::Approx ? std::fabs(v.d) <= most : v.r.small() && std::fabs(static_cast<double>(v.r.num64())) <= most && static_cast<double>(v.r.den64()) <= most;
}

Engine::Step Engine::execute(Task& t, const Program& p, int32_t n, Value& out) {
    std::vector<Value>& st = t.stack;
    auto stop = [&](Value v) { out = std::move(v); return Step::Done; };
    while (t.pc < p.code.size()) {
        if (t.work > WORK_PER_TERM) return stop(Value::undefined(Why::TooMuchWork));
        if (_budget <= 0) return Step::Again;
        const Instr& i = p.code[t.pc];
        switch (i.op) {
            case Op::Const: st.push_back(p.constants[static_cast<size_t>(i.k)]); break;
            case Op::Index: st.push_back(Value::exact(n)); break;
            case Op::LoopIndex: st.push_back(Value::exact(t.loops[i.a].at)); break;
            case Op::Term: case Op::TermAt: case Op::Sum: case Op::SumAt: {
                const bool popped = i.op == Op::TermAt || i.op == Op::SumAt, sum = i.op == Op::Sum || i.op == Op::SumAt;
                int64_t at = static_cast<int64_t>(n) + i.k;
                if (popped) {
                    const double x = st.back().number();
                    if (x != std::floor(x) || std::fabs(x) > 2e9) return stop(Value::undefined(std::fabs(x) > 2e9 ? Why::TooFar : Why::IndexNotInteger));
                    at = static_cast<int64_t>(x);
                }
                const int32_t where = static_cast<int32_t>(std::max<int64_t>(-1, std::min<int64_t>(at, INT32_MAX)));
                Value v;
                Request need{Job::Term, static_cast<int8_t>(i.a), 0, where};
                if (t.own && !sum && i.a == t.seq) v = *t.own;
                else if (!(sum ? loadSum(i.a, where, v, need) : load(i.a, where, v)) && ask(need, v)) return Step::Wait;
                if (!v.defined()) {
                    v.index = v.why == Why::BeforeFirst ? static_cast<int32_t>(at) : v.index;
                    if (v.why != Why::Depends && v.why != Why::BeforeFirst && v.why != Why::TooFar && v.why != Why::Circular) v = Value::depends(i.a, where);
                    return stop(std::move(v));
                }
                if (popped) st.back() = std::move(v); else st.push_back(std::move(v));
                break;
            }
            case Op::Neg: st.back() = neg(std::move(st.back())); break;
            case Op::Add: case Op::Sub: case Op::Mul: case Op::Div: case Op::Pow: case Op::Call2: {
                const Value b = std::move(st.back());
                st.pop_back();
                Value& a = st.back();
                if (i.op == Op::Pow || i.op == Op::Call2) _light = _light && within(b, 1000) && (i.op == Op::Pow || within(a, 1000));
                a = i.op == Op::Add ? add(a, b) : i.op == Op::Sub ? sub(a, b) : i.op == Op::Mul ? mul(a, b) : i.op == Op::Div ? div(a, b) :
                    i.op == Op::Pow ? power(a, b) : call(static_cast<Fn>(i.a), a, b);
                break;
            }
            case Op::Call1: st.back() = call(static_cast<Fn>(i.a), st.back(), _backend.inDegrees()); break;
            case Op::LoopStart: {
                int64_t lo, hi;
                if (!st.back().isExact() || !st.back().r.fits(hi) || !st[st.size() - 2].isExact() || !st[st.size() - 2].r.fits(lo) || hi < lo - 1)
                    return stop(Value::undefined(Why::AskEngine));
                st.pop_back();
                st.pop_back();
                if (hi < lo) { st.push_back(Value::exact(0)); t.pc = static_cast<uint32_t>(i.k) - 1; break; }
                Frame f;
                f.sum = Value::exact(0);
                f.at = lo;
                f.last = hi;
                t.loops.push_back(std::move(f));
                charge(t, t.loops.back().sum);
                ++t.pc;
                continue;
            }
            case Op::LoopEnd: {
                Frame& f = t.loops.back();
                f.sum = add(f.sum, st.back());
                st.pop_back();
                charge(t, f.sum);
                if (!f.sum.defined()) return stop(f.sum);
                if (++f.at <= f.last) { t.pc = static_cast<uint32_t>(i.k); continue; }
                st.push_back(std::move(f.sum));
                t.loops.pop_back();
                break;
            }
            case Op::Engine: {
                if (_quick) { _asked = true; return stop(Value::undefined(Why::Engine)); }
                Value v = runEngine(_s[t.seq], p, st.data() + (st.size() - i.a), n);
                st.resize(st.size() - i.a);
                st.push_back(std::move(v));
                _budget -= ENGINE_COST;
                _spent += ENGINE_COST;
                break;
            }
        }
        charge(t, st.back());
        if (!st.back().defined()) return stop(st.back());
        _light = _light && within(st.back(), 1e6);
        ++t.pc;
    }
    out = st.empty() ? Value::undefined(Why::Engine) : std::move(st.back());
    out.settle();
    return Step::Done;
}

Value Engine::runEngine(Sequence& s, const Program& p, const Value* values, int32_t n) {
    if (!p.source) return Value::undefined(Why::Engine);
    // Each of them held the keys: the rest of the terms does not try again.
    if (s.late >= LATE_MAX) return Value::undefined(Why::TooMuchWork);
    const vpam::NodePtr tree = substitute(p, values, n);
    Value v;
    if (_backend.evaluate(tree.get(), v)) return v;
    if (!v.defined() && v.why == Why::TooMuchWork) ++s.late;
    return Value::undefined(v.defined() ? Why::Engine : v.why);
}

Value Engine::at(int seq, const Value& x, int32_t n) {
    if (!usable(seq)) return Value::undefined(Why::Depends);
    Task t;
    t.seq = static_cast<int8_t>(seq);
    t.own = &x;
    Value v;
    const int64_t kept = _budget;
    _budget = 40000;
    Step r = Step::Wait;
    try { r = evaluate(t, n, v); } catch (const Backend::Cancelled&) { userStopped(); }
    _budget = kept;
    if (r == Step::Wait) cancel();
    v.settle();
    return r == Step::Done ? v : Value::undefined(Why::TooMuchWork);
}

bool Engine::quick(int seq, int32_t n) {
    if (!usable(seq) || n < first(seq) + order(type(seq))) return false;
    Task t;
    t.seq = static_cast<int8_t>(seq);
    Value v;
    const int64_t kept = _budget;
    _budget = 1000;
    _quick = _light = true;
    _asked = false;
    const Step r = evaluate(t, n - order(type(seq)), v);
    _budget = kept;
    if (r == Step::Wait) cancel();
    const bool light = _light;
    _quick = _light = false;
    return r == Step::Done && v.defined() && light;
}

bool Engine::callsCalculation(int seq) {
    if (!usable(seq)) return false;
    quick(seq, first(seq) + order(type(seq)));
    return _asked;
}

bool Engine::throughCalculation(int seq, int32_t n, Value& out) {
    if (!usable(seq) || n < first(seq) + order(type(seq))) return false;
    Task t;
    t.seq = static_cast<int8_t>(seq);
    t.viaEngine = true;
    const int64_t kept = _budget;
    _budget = 40000;
    Step r = Step::Wait;
    try { r = evaluate(t, n - order(type(seq)), out); } catch (const Backend::Cancelled&) { userStopped(); }
    _budget = kept;
    if (r == Step::Wait) cancel();
    return r == Step::Done;
}

}  // namespace numos::seq
