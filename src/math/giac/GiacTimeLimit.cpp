// SPDX-License-Identifier: GPL-3.0-or-later
#include "GiacTimeLimit.h"

#if defined(ARDUINO)
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#elif !defined(__EMSCRIPTEN__)
#include <condition_variable>
#include <mutex>
#include <thread>
#endif

namespace giac {
extern volatile bool ctrl_c, interrupted;                  // global.h, without the rest of Giac
}

namespace numos {

namespace {
volatile bool g_expired = false;
#if defined(ARDUINO)
portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;
volatile bool g_running = false;
esp_timer_handle_t g_timer = nullptr;

void fire(void*) {
    portENTER_CRITICAL(&g_lock);
    if (g_running) g_expired = giac::ctrl_c = true;
    portEXIT_CRITICAL(&g_lock);
}
#elif !defined(__EMSCRIPTEN__)
std::mutex g_mutex;
std::condition_variable g_wake;
bool g_running = false;
std::thread g_thread;
#endif
}  // namespace

GiacTimeLimit::GiacTimeLimit(uint32_t milliseconds) {
    g_expired = false;
#if defined(ARDUINO)
    g_running = true;
    if (!g_timer) {
        esp_timer_create_args_t args = {};
        args.callback = fire;
        args.name = "giac-limit";
        esp_timer_create(&args, &g_timer);
    }
    if (g_timer) esp_timer_start_once(g_timer, static_cast<uint64_t>(milliseconds) * 1000);
#elif !defined(__EMSCRIPTEN__)
    g_running = true;
    g_thread = std::thread([milliseconds] {
        std::unique_lock<std::mutex> lock(g_mutex);
        if (!g_wake.wait_for(lock, std::chrono::milliseconds(milliseconds), [] { return !g_running; })) g_expired = giac::ctrl_c = true;
    });
#else
    (void)milliseconds;                                    // one thread: nobody could set the flag
#endif
}

GiacTimeLimit::~GiacTimeLimit() {
#if defined(ARDUINO)
    if (g_timer) esp_timer_stop(g_timer);
    portENTER_CRITICAL(&g_lock);
    g_running = false;
    portEXIT_CRITICAL(&g_lock);
#elif !defined(__EMSCRIPTEN__)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_running = false;
    }
    g_wake.notify_all();
    g_thread.join();
#endif
    giac::ctrl_c = giac::interrupted = false;
}

bool GiacTimeLimit::expired() const { return g_expired; }

}  // namespace numos
