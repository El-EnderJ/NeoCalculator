// SPDX-License-Identifier: GPL-3.0-or-later
// SequencesModel.h — what the user wrote for u, v and w, and how it is kept.
//
// The rule, the cases and the initial terms live side by side: changing the
// type only changes which of them are used, so nothing typed is ever lost.
// No LVGL.
#pragma once

#include <cstdint>
#include <vector>

#include "../math/MathAST.h"
#include "../math/cas/PSRAMAllocator.h"
#include "../math/seq/SeqEngine.h"

namespace numos::seqapp {

namespace sq = numos::seq;

struct Written {
    bool visible = true;                       // in the table and in the graph
    sq::Type type = sq::Type::Explicit;
    int32_t first = 0;
    uint8_t branches = 1;                      // 1: a single formula
    vpam::NodePtr rule[sq::BRANCHES];          // rows, never null after reset()
    vpam::NodePtr condition[sq::BRANCHES];
    sq::Test test[sq::BRANCHES] = {};
    vpam::NodePtr initial[2];

    void reset();
    bool empty() const;                        // no rule written
    sq::Definition definition() const;         // borrows the trees
};

vpam::NodePtr emptyRow();
bool blank(const vpam::MathNode* row);
vpam::NodePtr term(char letter, int shift);    // uₙ₊₁
vpam::NodePtr numberRow(const std::string& decimal);   // "−2.5"

// "uₙ₊₁ = …" for the card, with at most `most` cases; `even` is " is even" in
// the language of the screen.
vpam::NodePtr display(const Written& w, int seq, int most, const char* even, const char* odd);

enum class Start : uint8_t { Arithmetic, Geometric, Affine, Fibonacci, Cases, COUNT };
void fill(Written& w, Start kind, int seq);

using Bytes = std::vector<uint8_t, cas::PSRAMAllocator<uint8_t>>;
void encode(const vpam::MathNode* node, Bytes& out);
vpam::NodePtr decode(const uint8_t*& at, const uint8_t* end);      // null on a bad file
void encode(const Written& w, Bytes& out);
bool decode(Written& w, const uint8_t*& at, const uint8_t* end);

}  // namespace numos::seqapp
