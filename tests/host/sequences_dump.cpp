// SPDX-License-Identifier: GPL-3.0-or-later
// Computes the cases of scripts/validate-sequences.py. One case per block:
//   case NAME | deg 0|1 | complex 0|1 | var A text
//   seq u explicit|first|second FIRST
//   rule TEXT | when TEST TEXT          (rel, even, odd, otherwise)
//   init TEXT
//   ask term u N | sum u N | range u A B | diag u | from u | calc u N
//   end
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include "seq_text.h"
#include "math/AngleModeRuntime.h"
#include "math/VariableManager.h"
#include "math/seq/SeqBackend.h"
#include "math/seq/SeqEngine.h"
using namespace numos::seq;
extern bool setting_complex_enabled;

static std::string show(const Value& v) {
    char t[80];
    switch (v.kind) {
        case Kind::Exact: return "exact " + v.r.text();
        case Kind::Approx: std::snprintf(t, sizeof(t), "approx %.17g %s", v.d, v.why == Why::SizeLimit ? "limit" : "irrational"); return t;
        default: std::snprintf(t, sizeof(t), "undefined %d %d %d", int(v.why), int(v.seq), int(v.index)); return t;
    }
}
int main(int argc, char** argv) {
    std::ifstream in(argc > 1 ? argv[1] : "");
    CalculationBackend backend;
    std::unique_ptr<Engine> e;
    std::vector<vpam::NodePtr> trees;
    Definition d; int seq = -1;
    std::string line, name;
    auto keep = [&](const std::string& t) { trees.push_back(seqtext::read(t)); return trees.back().get(); };
    auto flush = [&] { if (seq >= 0) e->define(seq, d); seq = -1; };
    while (std::getline(in, line)) {
        std::istringstream w(line); std::string k; w >> k;
        auto rest = [&] { std::string t; std::getline(w, t); const size_t a = t.find_first_not_of(' '); return a == std::string::npos ? std::string() : t.substr(a); };
        if (k == "case") { name = rest(); e.reset(new Engine(backend)); trees.clear(); numos::setAngleMode(vpam::AngleMode::RAD); setting_complex_enabled = false; std::cout << "case " << name << "\n"; }
        else if (k == "deg") numos::setAngleMode(vpam::AngleMode::DEG);
        else if (k == "complex") setting_complex_enabled = true;
        else if (k == "var") { char v; long long n, m; w >> v >> n >> m; vpam::VariableManager::instance().setVariable(v, vpam::ExactVal::fromFrac(n, m)); }
        else if (k == "seq") { flush(); std::string s, t; w >> s >> t; d = Definition(); d.branches = 0; seq = s[0] - 'u'; d.type = t == "explicit" ? Type::Explicit : t == "first" ? Type::First : Type::Second; w >> d.first; }
        else if (k == "rule") { d.rule[d.branches++] = keep(rest()); }
        else if (k == "when") { std::string t; w >> t; const int b = d.branches - 1; d.test[b] = t == "rel" ? Test::Relation : t == "even" ? Test::Even : t == "odd" ? Test::Odd : Test::Otherwise; if (t != "otherwise") d.condition[b] = keep(rest()); }
        else if (k == "init") { d.initial[d.initial[0] ? 1 : 0] = keep(rest()); }
        else if (k == "ask") {
            flush();
            std::string what, s; w >> what >> s; const int q = s[0] - 'u'; int a = 0, b = 0; w >> a >> b;
            Value v; long guard = 0; std::string text;
            auto until = [&](auto f) { while (!f()) { e->run(500); if (++guard > 4000000) { text = "STUCK"; return false; } } return true; };
            if (what == "term") { if (until([&] { return e->term(q, a, v); })) text = show(v); }
            else if (what == "sum") { if (until([&] { return e->sum(q, a, v); })) text = show(v); }
            else if (what == "range") { if (until([&] { return e->sum(q, a, b, v); })) text = show(v); }
            else if (what == "from") { int32_t n = -1; bool ok = false; for (int i = 0; i < 100000 && !(ok = e->approximateFrom(q, n)); ++i) if (!e->run(500) && i > 50) break; text = ok ? std::to_string(n) : "none"; }
            else if (what == "calc") { Value c; until([&] { return e->term(q, a, v); }); const bool ok = e->throughCalculation(q, a, c); text = ok ? show(c) : "not possible"; }
            else if (what == "diag") { const Diagnosis& g = e->diagnosis(q); text = "problem " + std::to_string(int(g.problem.error)) + " " + (g.problem.letter ? std::string(1, g.problem.letter) : "-") + " part " + std::to_string(int(g.part)) + " " + std::to_string(int(g.index)) + " cycle"; for (int i = 0; i <= g.cycleLength && g.cycleLength; ++i) text += " " + std::to_string(int(g.cycle[i])); }
            else if (what == "auto") text = e->autonomous(q) ? "yes" : "no";
            else if (what == "memory") text = std::to_string(e->memory()) + " " + std::to_string(e->spent());
            std::cout << text << std::endl;
        }
    }
    std::cout << "calls " << backend.calls << "\n";
}
