// SPDX-License-Identifier: GPL-3.0-or-later
#include "GiacTimeLimit.h"

#include <cstdlib>
#include <exception>
#include <new>

#if defined(ARDUINO)
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#else
#include <chrono>
#include <thread>
#endif

namespace numos {

volatile bool GiacTimeLimit::_armed = false;
void (*GiacTimeLimit::whileRunning)() = nullptr;

namespace {
#if defined(ARDUINO)
using Owner = TaskHandle_t;
Owner self() { return xTaskGetCurrentTaskHandle(); }
int64_t microseconds() { return esp_timer_get_time(); }
#else
using Owner = std::thread::id;
Owner self() { return std::this_thread::get_id(); }
int64_t microseconds() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
#endif
Owner g_owner;
int64_t g_deadline = 0;                              // 0: only the count
uint32_t g_left = 0, g_count = 0;                    // allocations until it expires; seen
bool g_expired = false;
constexpr int64_t SERVICE_US = 2000;
int64_t g_nextService = 0;
}  // namespace

GiacTimeLimit::GiacTimeLimit(uint32_t milliseconds) : GiacTimeLimit(milliseconds, 0) {}

GiacTimeLimit::GiacTimeLimit(uint32_t milliseconds, uint32_t allocations) {
    g_owner = self();
    g_deadline = allocations ? 0 : microseconds() + static_cast<int64_t>(milliseconds) * 1000;
    g_left = allocations;
    g_count = 0;
    g_expired = false;
    _armed = true;
}

GiacTimeLimit::~GiacTimeLimit() { _armed = false; }

bool GiacTimeLimit::expired() const { return g_expired; }

void GiacTimeLimit::look() {
    if (self() != g_owner) return;
    if (!g_expired) {
        ++g_count;
        if (!g_deadline) g_expired = g_count > g_left;
        else if ((g_count & 31) == 0) {
            const int64_t now = microseconds();
            if (whileRunning && now >= g_nextService) { whileRunning(); g_nextService = now + SERVICE_US; }
            g_expired = now > g_deadline;
        }
    }
    // A destructor that allocates while the exception goes up must not throw another.
    if (g_expired && std::uncaught_exceptions() == 0) throw Expired();
}

}  // namespace numos

// The calculator has its own operator new, in PSRAM (GiacAlloc.cpp).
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
