// SPDX-License-Identifier: GPL-3.0-or-later
// A call to Calculation that takes too long is stopped, and what is computed
// afterwards is what it would have been without it.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "seq_text.h"
#include "math/AngleModeRuntime.h"
#include "math/CalculationEngine.h"
#include "math/LongTask.h"
#include "math/seq/SeqBackend.h"
#include "math/seq/SeqEngine.h"
using namespace numos::seq;

static int failed = 0, passed = 0;
static void check(bool ok, const std::string& what) { if (ok) ++passed; else { ++failed; std::printf("FAIL %s\n", what.c_str()); } }
static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static std::string everything() {
    std::string all;
    for (const char* t : {"int(x,0,1,x^2)", "int(x,0,30,sin(x^2))", "sqrt(-4)", "(-8)^(1/3)", "sin(30)", "arctan(1)", "ln(e^3)", "abs(-3)*sqrt(12)", "sum(k,1,20,1/k)", "int(x,0,2,sqrt(4-x^2))", "1/3+1/6", "0.1+0.2"}) {
        const auto tree = seqtext::read(t);
        const auto r = numos::CalculationEngine::instance().evaluate(tree.get());
        all += std::string(t) + " = " + std::to_string(static_cast<int>(r.status)) + " " + r.exactText + " ~ " + r.approximateText + "\n";
    }
    return all;
}

int main(int argc, char** argv) {
    CalculationBackend backend;
    const std::string before = everything();
    int stopped = 0, runs = 0;
    // At any allocation: all the first ones, then further and further apart.
    const uint32_t step = argc > 1 ? static_cast<uint32_t>(std::atoi(argv[1])) : 40;
    auto& engine = numos::CalculationEngine::instance();
    for (const char* t : {"int(x,0,100,sin(x^4))", "sum(k,1,9,int(x,0,1,x^k*e^x))", "int(x,0,30,sin(x^2))", "int(x,0,9,x^3*sin(x)*e^x)", "int(x,1,3,1/(x^3+x+1))", "sqrt(5+2*sqrt(6))*binomial(30,7)"}) {
        const auto tree = seqtext::read(t);
        bool expired = true;
        for (uint32_t n = 1 + static_cast<uint32_t>(runs) % step; expired; n += 1 + n / step) {
            numos::LongTask::stopAfterAllocations(n);
            numos::LongTask task(numos::LongTask::Kind::Asked);
            expired = !task.run([&] { engine.evaluate(tree.get()); });
            if (!expired) break;
            ++stopped;
            if (++runs % 25) continue;
            const std::string after = everything();
            check(after == before, std::string(t) + " stopped at allocation " + std::to_string(n) + " changes\n" + after);
        }
        check(everything() == before, std::string(t) + " changes what follows");
    }
    check(stopped >= 500, "only " + std::to_string(stopped) + " calls stopped");
    backend.limit = 5;
    Value w;
    const auto endless = seqtext::read("int(x,0,100,sin(x^4))");
    check(!backend.evaluate(endless.get(), w) && w.why == Why::TooMuchWork, "stopped by the clock");
    check(everything() == before, "the clock changes what follows");

    // A key stops it too, and that is not a term without a value.
    static bool pressed;
    pressed = false;
    numos::LongTask::whileRunning = [] { if (!pressed) { pressed = true; numos::LongTask::press(KeyCode::AC, false); } };
    backend.limit = 0;
    {
        Engine stoppable(backend);
        Definition endlessRule;
        endlessRule.rule[0] = endless.get();
        stoppable.define(0, endlessRule);
        Value v;
        check(!stoppable.term(0, 0, v) && !stoppable.run(1000), "a key stops the term");
        check(stoppable.takeStopped() && !stoppable.takeStopped() && !stoppable.busy(), "and the engine says it once");
        check(!stoppable.term(0, 0, v) && stoppable.busy(), "the term is still to be computed");
    }
    numos::LongTask::whileRunning = nullptr;
    check(everything() == before, "the key changes what follows");

    // Three calls are stopped at most; a new definition starts again.
    Engine e(backend);
    const auto slow = seqtext::read("int(x,0,100+n,sin(x^4))"), fast = seqtext::read("int(x,0,n,x^2)");
    backend.limit = 20;
    backend.calls = 0;
    Definition d;
    d.rule[0] = slow.get();
    e.define(0, d);
    Value v;
    const double from = now();
    for (int n = 0; n < 40; ++n) {
        while (!e.term(0, n, v)) e.run(1000);
        check(!v.defined() && v.why == Why::TooMuchWork, "slow term " + std::to_string(n));
    }
    check(backend.calls == static_cast<uint32_t>(LATE_MAX), std::to_string(backend.calls) + " calls");
    check(now() - from < 1000, "the slow sequence took " + std::to_string(now() - from) + " ms");
    backend.limit = 2000;
    d.rule[0] = fast.get();
    e.define(0, d);
    while (!e.term(0, 3, v)) e.run(1000);
    check(v.defined() && v.number() == 9, "a new definition");
    std::printf("%d calls stopped, %d checks passed, %d failed\n", stopped, passed, failed);
    return failed ? 1 : 0;
}
