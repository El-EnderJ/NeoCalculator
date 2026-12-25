// SPDX-License-Identifier: GPL-3.0-or-later
// The emulator's operator new, so that GiacTimeLimit works in it too. The
// calculator has its own, in PSRAM (GiacAlloc.cpp). Apart from src/math: the
// host tests that count allocations bring theirs.
#include <cstdlib>
#include <new>

#include "../math/giac/GiacTimeLimit.h"

#if !defined(ARDUINO)
void* operator new(std::size_t size) {
    numos::GiacTimeLimit::check();
    if (void* p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
#endif
