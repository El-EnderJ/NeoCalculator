// SPDX-License-Identifier: GPL-3.0-or-later
// How the Sequences engine behaves: slices, cancelling, memory, live changes.
// The backend here has no Calculation at all: Define, Table and Graph must
// work without it. The values are checked by scripts/validate-sequences.py.
#include <chrono>
#include <cmath>
#include <cstdio>
#include "seq_text.h"
#include "math/seq/SeqEngine.h"
using namespace numos::seq;

static int failed = 0, passed = 0;
static void check(bool ok, const char* what) { if (ok) ++passed; else { ++failed; std::printf("FAIL %s\n", what); } }

struct NoCalculation : Backend {
    int calls = 0;
    bool variable(char, Value&) override { return false; }
    bool evaluate(const vpam::MathNode*, Value& out) override { ++calls; out = Value::undefined(Why::Engine); return false; }
    bool inDegrees() override { return false; }
    bool complexOn() override { return false; }
};
struct Trees {
    std::vector<vpam::NodePtr> kept;
    const vpam::MathNode* operator()(const char* t) { kept.push_back(seqtext::read(t)); return kept.back().get(); }
};
static Value term(Engine& e, int s, int n) { Value v; while (!e.term(s, n, v)) e.run(1000); return v; }
static Value sum(Engine& e, int s, int n) { Value v; while (!e.sum(s, n, v)) e.run(1000); return v; }

int main() {
    NoCalculation none;
    Trees t;
    Definition first; first.type = Type::First; first.rule[0] = t("1.5u[n]-2"); first.initial[0] = t("1");
    Definition square; square.rule[0] = t("n^2");
    Definition usesU; usesU.rule[0] = t("u[n]+1");

    {   // Nothing is computed twice
        Engine e(none);
        e.define(0, first);
        term(e, 0, 5000);
        const uint64_t once = e.spent();
        Value v;
        for (int n = 0; n <= 5000; ++n) if (!e.term(0, n, v)) check(false, "a known term is available at once");
        check(e.spent() == once && !e.busy(), "moving over known terms costs no work");
        check(term(e, 0, 10).r.text() == "-173051/1024", "u(10)");
        const uint64_t before = e.spent();
        sum(e, 0, 400); const uint64_t s1 = e.spent(); sum(e, 0, 399); sum(e, 0, 17);
        check(s1 > before && e.spent() - s1 < 40, "a sum nearby starts from a checkpoint");
    }
    {   // Slices and cancelling
        Engine e(none);
        Definition d; d.rule[0] = t("sum(k,1,n,1/k)");
        e.define(0, d);
        Value v;
        check(!e.term(0, 3000, v) && e.busy(), "a long term is queued");
        const uint64_t a = e.spent();
        check(e.run(500), "it is not finished after a slice");
        check(e.spent() - a < 800, "a slice stops at its budget");
        e.cancel();
        check(!e.busy() && !e.run(500), "cancelled: nothing left");
        check(term(e, 0, 3).r.text() == "11/6", "usable after cancelling");
        Definition f; f.type = Type::First; f.rule[0] = t("u[n]+n"); f.initial[0] = t("0");
        e.define(1, f);
        // u[n] here is sequence u; v is the one defined
        Definition g; g.type = Type::First; g.rule[0] = t("v[n]+1"); g.initial[0] = t("0");
        e.define(1, g);
        check(!e.term(1, 90000, v), "a far term is queued");
        e.run(20000);
        const int32_t reached = e.computed(1);
        check(reached > 1000, "partial progress");
        e.cancel();
        check(e.computed(1) == reached, "cancelling keeps the terms already known");
        check(term(e, 1, 90000).r.text() == "90000", "and it goes on from there");
    }
    {   // The longest slice, in time
        Engine e(none);
        Definition d; d.rule[0] = t("sum(k,1,n,1/(k^3+n))");
        e.define(0, d);
        Value v;
        double worst = 0;
        int slices = 0;
        for (int n : {200, 400, 600}) while (!e.term(0, n, v)) {
            const auto a = std::chrono::steady_clock::now();
            e.run(500);
            worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
            ++slices;
        }
        std::printf("longest slice of 500 units: %.3f ms (%d slices)\n", worst, slices);
        check(worst < 50, "a slice stays short");
    }
    {   // Memory
        Engine e(none);
        e.define(0, square);
        size_t most = 0;
        for (int n = 0; n < 1000000; n += 100) { term(e, 0, n); most = std::max(most, e.memory()); }
        check(most <= MEMORY_MAX, "explicit terms stay inside the memory limit");
        Definition a; a.type = Type::Second; a.rule[0] = t("u[n+1]+u[n]"); a.initial[0] = t("0"); a.initial[1] = t("1");
        Definition b; b.type = Type::First; b.rule[0] = t("v[n]*3/7+1"); b.initial[0] = t("1");
        Definition c; c.type = Type::First; c.rule[0] = t("w[n]+sqrt(n)"); c.initial[0] = t("1");
        e.define(0, a); e.define(1, b); e.define(2, c);
        term(e, 0, 1300); term(e, 1, 100000); term(e, 2, 100000);
        sum(e, 1, 100000); sum(e, 2, 100000);
        std::printf("three recursions: %u KB\n", static_cast<unsigned>(e.memory() / 1024));
        check(e.memory() <= MEMORY_MAX, "three long recursions stay inside it");
        check(term(e, 0, 1300).isExact() || term(e, 0, 1300).why == Why::SizeLimit, "long fractions give way to decimals");
        e.remove(0); e.remove(1); e.remove(2);
        check(e.memory() == 0, "removing the sequences gives all of it back");
    }
    {   // Live change of the initial term
        Engine e(none);
        e.define(0, first);
        e.define(1, usesU);
        const double v5 = term(e, 1, 5).number();
        Value v;
        e.setInitial(0, 0, Value::exact(Rational(5)));
        check(!e.term(1, 5, v), "a dependent sequence is forgotten too");
        check(term(e, 0, 1).r.text() == "11/2", "u(1) from the new start");
        check(term(e, 1, 5).number() != v5, "v follows");
        e.define(0, first);
        check(term(e, 0, 1).r.text() == "-1/2", "defining again restores what was typed");
        check(e.usesOthers(1) && !e.usesOthers(0) && !e.usesIndex(0), "what each one uses");
    }
    {   // f(x) for the cobweb
        Engine e(none);
        Definition d; d.type = Type::First; d.rule[0] = t("3.2u[n](1-u[n])"); d.initial[0] = t("0.2");
        e.define(0, d);
        check(e.autonomous(0), "f(u) only");
        check(std::fabs(e.at(0, Value::approx(0.5), 0).number() - 0.8) < 1e-15, "f(0.5)");
        Definition n; n.type = Type::First; n.rule[0] = t("u[n]+n"); n.initial[0] = t("0");
        e.define(0, n);
        check(!e.autonomous(0), "it uses n");
        Definition o; o.type = Type::First; o.rule[0] = t("u[n]+v[n]"); o.initial[0] = t("0");
        e.define(1, square); e.define(0, o);
        check(!e.autonomous(0), "it uses another sequence");
        Definition cs; cs.type = Type::First; cs.branches = 2; cs.rule[0] = t("u[n]/2"); cs.test[0] = Test::Even; cs.condition[0] = t("u[n]"); cs.rule[1] = t("3u[n]+1"); cs.test[1] = Test::Otherwise; cs.initial[0] = t("6");
        e.define(0, cs);
        check(e.autonomous(0) && e.at(0, Value::exact(7), 0).r.text() == "22", "by cases on u only");
        cs.condition[0] = t("n");
        e.define(0, cs);
        check(!e.autonomous(0), "by cases on n");
    }
    {   // No input may block or exhaust
        const char* hostile[] = {"9^(9^n)", "(n!)!", "sum(k,1,10^n,k!)", "sum(k,1,10^9,1)", "2^(-10^n)", "n^n^n", "binomial(10^n,5000)", "sum(p,1,999,sum(q,1,999,sum(k,1,999,p*q*k)))", "root(99999,n)", "1/(10^(-n))"};
        for (const char* h : hostile) {
            Engine e(none);
            Definition d; d.rule[0] = t(h);
            e.define(0, d);
            double worst = 0;
            const auto start = std::chrono::steady_clock::now();
            for (int n = 0; n <= 12; ++n) {
                Value v;
                int guard = 0;
                while (!e.term(0, n, v) && ++guard < 200000) {
                    const auto a = std::chrono::steady_clock::now();
                    e.run(500);
                    worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
                }
                check(guard < 200000, h);
            }
            std::printf("%-46s worst slice %.2f ms, total %.0f ms\n", h, worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
            check(worst < 60, h);
        }
        Engine e(none);
        Definition d; d.type = Type::First; d.rule[0] = t("u(u[n])+1"); d.initial[0] = t("0");
        e.define(0, d);
        for (int n = 0; n < 20; ++n) term(e, 0, n);
        check(true, "a term whose index is itself");
        Definition deep; deep.branches = 2; deep.rule[0] = t("0"); deep.test[0] = Test::Relation; deep.condition[0] = t("n=0"); deep.rule[1] = t("u(|n-1|)+1"); deep.test[1] = Test::Otherwise;
        e.define(0, deep);
        check(!term(e, 0, 5000).defined(), "a chain that is too deep ends");
    }
    {   // What is compared with Calculation: a call to it cannot be interrupted
        struct { const char* rule; int first; bool quick; } const cases[] = {{"2^n", 3, true}, {"n^2/3", 5, true}, {"sin(n)", 2, true}, {"n!", 6, true}, {"binomial(n,3)", 9, true}, {"sum(k,1,n,1/k)", 4, true},
            {"binomial(n-1,n-1)", 0, false}, {"perm(n-1,n-1)", 0, false}, {"binomial(n,n-1)", 1000000, false}, {"2^n", 1000000, false}, {"9^(9^n)", 4, false}, {"n!", 100000, false}, {"sum(k,1,n,1/k)", 5000, false}, {"int(x,0,1,x^n)", 1, false}};
        for (const auto& c : cases) {
            Engine e(none);
            const auto rule = t(c.rule);
            Definition d; d.rule[0] = rule; d.first = c.first;
            e.define(0, d);
            check(e.quick(0, c.first) == c.quick, c.rule);
            check(e.callsCalculation(0) == (std::string(c.rule).find("int(") == 0), c.rule);
        }
        Engine e(none);
        const auto rule = t("binomial(n-1,n-1)");
        Definition d; d.rule[0] = rule;
        e.define(0, d);
        check(term(e, 0, 0).why == Why::Domain && term(e, 0, 1).isExact(), "a negative total has no value");
    }
    check(none.calls == 0, "Calculation was never needed");
    std::printf("%d passed, %d failed\n", passed, failed);
    return failed != 0;
}
