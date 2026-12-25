// SPDX-License-Identifier: GPL-3.0-or-later
// SeqBackend.h — Sequences on top of Calculation: variables, angle unit and
// the expressions the native arithmetic does not cover.
#pragma once

#include "SeqProgram.h"

namespace numos::seq {

class CalculationBackend : public Backend {
public:
    bool variable(char name, Value& out) override;
    bool evaluate(const vpam::MathNode* root, Value& out) override;
    bool inDegrees() override;
    bool complexOn() override;
    uint32_t calls = 0;
    uint32_t limit = 2000;       // milliseconds for one call; past it, Why::TooMuchWork
};

}  // namespace numos::seq
