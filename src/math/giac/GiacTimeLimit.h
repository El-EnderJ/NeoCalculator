// SPDX-License-Identifier: GPL-3.0-or-later
// GiacTimeLimit.h — stops the Giac calls of a scope after some time.
#pragma once
#include <cstdint>

namespace numos {

// Giac asks `giac::ctrl_c` while it evaluates and leaves with an error when it
// is set. A timer sets it here. What does not ask (a long product, printing a
// huge number) still runs to its end. One at a time, on the thread of Giac.
class GiacTimeLimit {
public:
    explicit GiacTimeLimit(uint32_t milliseconds);
    ~GiacTimeLimit();
    GiacTimeLimit(const GiacTimeLimit&) = delete;
    GiacTimeLimit& operator=(const GiacTimeLimit&) = delete;
    bool expired() const;
};

}  // namespace numos
