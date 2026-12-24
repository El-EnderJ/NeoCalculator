// SPDX-License-Identifier: GPL-3.0-or-later
// StatsSample.h — random samples of the distributions of StatsProbability.h
// (docs/PROBABILITY_REVAMP_01.md).

#pragma once

#include "StatsProbability.h"
#include "StatsRandom.h"

namespace numos::stats {

/// `count` independent values of a valid model. The same seed gives the same
/// sample. Continuous values are rounded: to a thousandth of the spread, or to
/// five significant digits when X cannot be negative.
void drawSample(const ProbModel& m, int count, uint32_t seed, PsDoubles& out);

}  // namespace numos::stats
