// SPDX-License-Identifier: GPL-3.0-or-later
// Every engine call is stopped at many of its allocations: nothing is lost,
// and what is computed afterwards is what it would have been without it.
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <string>

#include "math/AngleModeRuntime.h"
#include "math/LongTask.h"
#include "math/giac/GiacEngine.h"

// All the memory of the program, C and C++ (the linker sends them here).
extern "C" {
void* __real_malloc(size_t);
void* __real_calloc(size_t, size_t);
void* __real_realloc(void*, size_t);
void __real_free(void*);
static long long g_blocks = 0;
void* __wrap_malloc(size_t n) { void* p = __real_malloc(n); if (p) ++g_blocks; return p; }
void* __wrap_calloc(size_t n, size_t s) { void* p = __real_calloc(n, s); if (p) ++g_blocks; return p; }
void* __wrap_realloc(void* q, size_t n) { void* p = __real_realloc(q, n); if (p && !q) ++g_blocks; return p; }
void __wrap_free(void* p) { if (p) --g_blocks; __real_free(p); }
}
void* operator new(std::size_t n) {
    numos::LongTask::check();
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

using namespace numos;
static int failed = 0, passed = 0;
static void check(bool ok, const std::string& what) { if (ok) ++passed; else { ++failed; std::printf("FAIL %s\n", what.c_str()); } }

static GiacEngine& giacEngine() { return GiacEngine::instance(); }
static std::string solve(const std::vector<SolveEquation>& e, bool steps, SolveDomainPolicy policy = SolveDomainPolicy::RealOnly) {
    std::vector<std::string> v;
    for (size_t i = 0; i < e.size(); ++i) v.push_back(std::string(1, "xyz"[i]));
    const auto r = e.size() == 1 ? giacEngine().solveStructured(e[0], "x", policy) : giacEngine().solveSystemStructured(e, v, policy);
    std::string out = std::to_string(static_cast<int>(r.status)) + "/" + std::to_string(static_cast<int>(r.setKind));
    for (const auto& g : r.groups) for (const auto& s : g.values) out += " " + s.variable + "=" + s.exactText + "~" + s.approximateText;
    for (const auto& f : r.families) out += " " + f.offset + "+n*" + f.period;
    if (!steps) return out;
    tutor::Snapshot s;
    s.engineGeneration = giacEngine().generation();
    s.degrees = angleModeIsDeg();
    s.complex = policy != SolveDomainPolicy::RealOnly;
    for (const auto& q : e) s.authored.push_back({q.lhs, q.rhs});
    s.variables.assign(v.begin(), v.end());
    const auto d = giacEngine().explainEquations(s, r);
    out += " steps " + std::to_string(d.steps.size()) + "/" + std::to_string(static_cast<int>(d.status));
    return out;
}
static std::string calculus(CalculusOperation op, const char* f) {
    CalculusRequest q;
    q.operation = op;
    q.expression = f;
    const auto r = giacEngine().evaluateCalculusStructured(q);
    return std::to_string(static_cast<int>(r.status)) + " " + r.exactText;
}
static std::string value(const char* f, bool policy = true) {
    const auto r = giacEngine().evaluateStructured(f, policy);
    return std::to_string(static_cast<int>(r.base.status)) + " " + r.base.exactText + " ~ " + r.base.approximateText;
}
static std::string plot() {
    double a = 0, b = 0;
    auto f = giacEngine().compileNumeric("sin(x)/x+sqrt(x)", "x", true);
    auto g = giacEngine().compileNumeric2D("x^2+y^2-exp(x*y)", "x", "y");
    const bool ok = giacEngine().evaluateNumeric(f, 1.5, a) && giacEngine().evaluateNumeric2D(g, 1.5, .5, b);
    return std::to_string(ok) + " " + std::to_string(a) + " " + std::to_string(b);
}

struct Case { const char* name; std::function<std::string()> work; };
static const std::vector<Case> CASES = {
    {"value sqrt", [] { return value("sqrt(5+2*sqrt(6))*binomial(30,7)"); }},
    {"value integral", [] { return value("integrate(x^3*sin(x)*exp(x),x,0,9)"); }},
    {"value sum", [] { return value("sum(1/k^2,k,1,40)"); }},
    {"value limit", [] { return value("limit((sin(x)-x)/x^3,x,0)"); }},
    {"value matrix", [] { return value("inv([[1,2,3],[4,5,6],[7,8,10]])", false); }},
    {"quadratic", [] { return solve({{"x^2-5*x+6", "0"}}, true); }},
    {"quartic", [] { return solve({{"x^4-x-1", "0"}}, false, SolveDomainPolicy::RealAndComplex); }},
    {"rational", [] { return solve({{"1/(x-1)+1/(x+2)", "1"}}, true); }},
    {"trigonometric", [] { return solve({{"sin(2*x)", "1/2"}}, true); }},
    {"exponential", [] { return solve({{"exp(2*x)-3*exp(x)+2", "0"}}, true); }},
    {"system 2", [] { return solve({{"2*x+3*y", "7"}, {"x-y", "1"}}, true); }},
    {"system 3", [] { return solve({{"x+y+z", "6"}, {"2*x-y+z", "3"}, {"x+2*y-z", "2"}}, true); }},
    {"nonlinear system", [] { return solve({{"x^2+y^2", "5"}, {"x*y", "2"}}, true); }},
    {"derivative", [] { return calculus(CalculusOperation::Differentiate, "x^2*sin(x)/(1+exp(x))"); }},
    {"antiderivative", [] { return calculus(CalculusOperation::IntegrateIndefinite, "x^2*exp(x)*cos(x)"); }},
    {"antiderivative 2", [] { return calculus(CalculusOperation::IntegrateIndefinite, "1/(x^4+1)"); }},
    {"factor", [] { return giacEngine().transformStructured(AlgebraTransform::Factor, "x^6-1").base.exactText; }},
    {"taylor", [] { TaylorRequest q; q.expression = "exp(sin(x))"; q.order = 6; return giacEngine().taylorStructured(q).base.exactText; }},
    {"plot", [] { return plot(); }},
};

static std::string everything() {
    std::string all;
    for (const Case& c : CASES) all += std::string(c.name) + ": " + c.work() + "\n";
    return all;
}

int main(int argc, char** argv) {
    // One program per case can run at the same time: long_task_checks N
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;
    const int points = argc > 2 ? std::atoi(argv[2]) : 160;
    if (only >= static_cast<int>(CASES.size())) return 99;       // past the last one
    everything();                                    // what Giac keeps for ever is allocated the first time
    giacEngine().reset();
    const std::string before = everything();
    int stopped = 0;
    long long leaked = 0;
    for (size_t i = 0; i < CASES.size(); ++i) {
        if (only >= 0 && static_cast<int>(i) != only) continue;
        const Case& c = CASES[i];
        uint32_t total = 0;
        { LongTask task(LongTask::Kind::Asked); task.run([&] { c.work(); }); total = LongTask::allocations(); }
        if (only >= 0) std::printf("%s: %u allocations, %s\n", c.name, total, c.work().c_str());
        giacEngine().reset();
        const long long base = g_blocks;
        const uint32_t dense = points / 2, step = std::max(1u, (total - std::min(total, dense)) / static_cast<uint32_t>(points - dense));
        int runs = 0;
        for (uint32_t n = 1; n <= total; n += n < dense ? 1 : step) {
            LongTask::stopAfterAllocations(n);
            LongTask task(LongTask::Kind::Asked);
            const bool ended = task.run([&] { c.work(); });
            check(!ended && !task.cancelled(), std::string(c.name) + " not stopped at " + std::to_string(n) + " of " + std::to_string(total));
            ++stopped;
            const long long lost = g_blocks - base;
            if (lost != leaked) { if (lost > leaked) std::printf("%s: %lld blocks lost at allocation %u\n", c.name, lost - leaked, n); leaked = lost; }
            if (++runs % 40 == 0) {
                const std::string after = everything();
                check(after == before, std::string(c.name) + " stopped at " + std::to_string(n) + " changes\n" + after);
                giacEngine().reset();
                leaked = g_blocks - base;
            }
        }
        check(everything() == before, std::string(c.name) + " changes what follows");
        giacEngine().reset();
        std::printf("%s: %lld blocks more than before\n", c.name, g_blocks - base);
        leaked = 0;
    }
    std::printf("%d calls stopped, %d checks passed, %d failed\n", stopped, passed, failed);
    return failed ? 1 : 0;
}
