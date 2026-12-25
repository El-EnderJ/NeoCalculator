// SPDX-License-Identifier: GPL-3.0-or-later
// What the Sequences app keeps: the file format, damaged files, and the
// ready-made sequences.
#include <cstdio>
#include <random>
#include "seq_text.h"
#include "apps/SequencesModel.h"
using namespace numos::seqapp;

static int failed = 0, passed = 0;
static void check(bool ok, const char* what) { if (ok) ++passed; else { ++failed; std::printf("FAIL %s\n", what); } }

static Bytes bytes(const Written& w) { Bytes b; encode(w, b); return b; }
static bool read(const Bytes& b, Written& w) { const uint8_t* at = b.data(); return decode(w, at, at + b.size()) && at == b.data() + b.size(); }

struct NoCalculation : sq::Backend {
    bool variable(char, sq::Value&) override { return false; }
    bool evaluate(const vpam::MathNode*, sq::Value& out) override { out = sq::Value::undefined(sq::Why::Engine); return false; }
    bool inDegrees() override { return false; }
    bool complexOn() override { return false; }
};
static std::string term(sq::Engine& e, int s, int n) { sq::Value v; while (!e.term(s, n, v)) e.run(1000); return v.defined() && v.isExact() ? v.r.text() : "?"; }

int main() {
    // Every kind of node the editor can write comes back the same.
    for (const char* text : {"2^n", "3n-2", "1.5u[n]-2", "u[n+1]+u[n]", "S_u(n)+v(2n)", "(n+1)/(n-1)", "sqrt(n)", "root(3,n)", "logb(2,n+1)", "ln(n)+sin(n)*acos(0.5)", "|n-3|", "n!",
                             "sum(k,1,n,k^2)", "int(x,0,n,x^2)", "binomial(n,2)", "n:2", "u[n]<=5", "1<n<9", "n=0", ""}) {
        Written w, back;
        w.reset();
        if (*text) w.rule[0] = seqtext::read(text);
        w.rule[3] = seqtext::read("7");                      // a case not in use is kept as well
        w.condition[1] = seqtext::read("n>2");
        w.initial[1] = seqtext::read("1/3");
        w.first = 12;
        w.branches = 2;
        w.visible = false;
        w.type = sq::Type::Second;
        w.test[0] = sq::Test::Odd;
        const Bytes b = bytes(w);
        back.reset();
        check(read(b, back), text);
        check(bytes(back) == b, text);
        check(back.first == 12 && back.branches == 2 && !back.visible && back.type == sq::Type::Second && back.test[0] == sq::Test::Odd, text);
        // A file cut anywhere is refused, and never read past its end.
        for (size_t n = 0; n < b.size(); ++n) { Written cut; cut.reset(); const Bytes part(b.begin(), b.begin() + static_cast<long>(n)); check(!read(part, cut), "cut file"); }
    }
    // Damaged bytes: refused or read, but always a tree that can be used.
    std::mt19937 random(7);
    Written w;
    w.reset();
    w.rule[0] = seqtext::read("sum(k,1,n,k^2)+(u[n]+1)/sqrt(2)");
    const Bytes good = bytes(w);
    int accepted = 0;
    for (int i = 0; i < 20000; ++i) {
        Bytes b = good;
        for (int k = 1 + static_cast<int>(random() % 3); k--;) b[random() % b.size()] = static_cast<uint8_t>(random());
        Written back;
        back.reset();
        if (!read(b, back)) continue;
        ++accepted;
        NoCalculation none;
        sq::Engine e(none);
        e.define(0, back.definition());
        e.run(1000);
    }
    check(true, "damaged files");
    std::printf("damaged files read without harm: %d of 20000\n", accepted);
    // The ready-made ones, for each letter
    const struct { Start kind; const char* terms[4]; } READY[] = {{Start::Arithmetic, {"2", "5", "8", "11"}}, {Start::Geometric, {"3", "6", "12", "24"}},
        {Start::Affine, {"1", "-1/2", "-11/4", "-49/8"}}, {Start::Fibonacci, {"0", "1", "1", "2"}}, {Start::Cases, {"6", "3", "10", "5"}}};
    for (int seq = 0; seq < 3; ++seq)
        for (const auto& r : READY) {
            Written s;
            s.reset();
            s.first = 4;                                    // what was there does not matter
            fill(s, r.kind, seq);
            NoCalculation none;
            sq::Engine e(none);
            e.define(seq, s.definition());
            check(e.usable(seq), "ready-made");
            for (int n = 0; n < 4; ++n) check(term(e, seq, e.first(seq) + n) == r.terms[n], r.terms[n]);
            check(display(s, seq, 2, " is even", " is odd") != nullptr, "card");
            Written back;
            back.reset();
            check(read(bytes(s), back) && bytes(back) == bytes(s), "ready-made file");
        }
    Written blankOne;
    blankOne.reset();
    check(blankOne.empty(), "nothing written");
    std::printf("%d passed, %d failed\n", passed, failed);
    return failed != 0;
}
