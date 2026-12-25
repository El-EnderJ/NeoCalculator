// SPDX-License-Identifier: GPL-3.0-or-later
// GiacTimeLimit.h — stops the Giac calls of a scope after some time.
#pragma once
#include <cstdint>

namespace numos {

// While a limit is alive, operator new looks at the clock and, past the time,
// throws Expired in the task that owns the limit.
//
// WHY not giac::ctrl_c: part of Giac answers it with an error value instead of
// an exception, and its matrix code then reads that value as a number (it
// crashed in mrref). An exception from an allocation unwinds as bad_alloc does.
//
// What does not allocate through C++ (one product of very large numbers) still
// runs to its end. One limit at a time.
class GiacTimeLimit {
public:
    struct Expired {};                               // not a std::exception: Giac must not catch it

    explicit GiacTimeLimit(uint32_t milliseconds);
    static GiacTimeLimit afterAllocations(uint32_t n) { return GiacTimeLimit(0, n); }   // tests
    ~GiacTimeLimit();
    GiacTimeLimit(const GiacTimeLimit&) = delete;
    GiacTimeLimit& operator=(const GiacTimeLimit&) = delete;
    bool expired() const;

    // Called every few milliseconds inside a limited call, by the task that owns
    // it: the calculator reads its keys there. Must not allocate or throw.
    static void (*whileRunning)();

    static void check() { if (_armed) look(); }      // from operator new

private:
    GiacTimeLimit(uint32_t milliseconds, uint32_t allocations);
    static void look();
    static volatile bool _armed;
};

}  // namespace numos
