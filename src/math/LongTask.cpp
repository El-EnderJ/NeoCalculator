// SPDX-License-Identifier: GPL-3.0-or-later
#include "LongTask.h"

#include <atomic>
#include <exception>

#if defined(ARDUINO)
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#else
#include <chrono>
#include <thread>
#endif

namespace numos {

volatile bool LongTask::_armed = false;
volatile bool LongTask::_running = false;
void (*LongTask::whileRunning)() = nullptr;
void (*LongTask::notice)(bool) = nullptr;
void (*LongTask::afterStop)() = nullptr;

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

// The only thing shared with the keypad task. A key and the end of the
// calculation both change it with one atomic operation, so that an AC always
// belongs to one side: it stops the calculation, or it is a normal key.
enum class State : uint8_t { Idle, Asked, Background, BackgroundWithNotice, Stopped, StoppedBackground };
std::atomic<State> g_state{State::Idle};
bool stopped(State s) { return s == State::Stopped || s == State::StoppedBackground; }

Owner g_owner;
constexpr int64_t SERVICE_US = 5000;
int64_t g_start = 0, g_deadline = 0, g_nextService = 0;     // no deadline: 0
uint32_t g_count = 0, g_testNext = 0, g_testStop = 0;
bool g_quiet = false, g_late = false, g_noticed = false, g_thrown = false;
}  // namespace

LongTask::LongTask(Kind kind, uint32_t limitMs) {
    if (_running) return;                            // inside another one, which decides
    _outer = true;
    g_owner = self();
    g_start = microseconds();
    g_deadline = limitMs ? g_start + static_cast<int64_t>(limitMs) * 1000 : 0;
    g_nextService = g_start;                         // the first look is at once: a test does not depend on the speed of the machine
    g_count = 0;
    g_testStop = g_testNext;
    g_testNext = 0;
    g_quiet = kind == Kind::Quiet;
    g_late = g_noticed = g_thrown = false;
    g_state = kind == Kind::Asked ? State::Asked : State::Background;
    _running = true;
}

bool LongTask::finish() {
    if (_done) return _ok;
    if (!_outer) return !stopping();
    _done = true;
    _running = false;
    _byKey = stopped(g_state.exchange(State::Idle));
    _ok = !_byKey && !g_late;
    if (g_noticed && notice) notice(false);
    if (g_thrown && afterStop) afterStop();
    return _ok;
}

LongTask::EngineCall::EngineCall() : _before(_armed) { if (_running && self() == g_owner) _armed = true; }

void LongTask::tick() {
    const int64_t now = microseconds();
    if (g_deadline && now > g_deadline) g_late = true;
    if (now < g_nextService) return;
    const bool armed = _armed;
    _armed = false;
    if (whileRunning) whileRunning();
    if (!g_noticed && !g_quiet && notice && now - g_start >= static_cast<int64_t>(NOTICE_MS) * 1000) {
        g_noticed = true;
        notice(true);
        State background = State::Background;
        g_state.compare_exchange_strong(background, State::BackgroundWithNotice);
    }
    _armed = armed;
    g_nextService = microseconds() + SERVICE_US;
}

bool LongTask::ask() {
    if (self() != g_owner) return false;
    if (stopped(g_state) || g_late) return true;
    tick();
    return stopped(g_state) || g_late;
}

void LongTask::look() {
    if (self() != g_owner) return;
    ++g_count;
    if (g_testStop && g_count >= g_testStop) g_late = true;
    if (!g_late && !stopped(g_state) && (g_count & 31) == 0) tick();
    if (!g_late && !stopped(g_state)) return;
    // A destructor that allocates while the exception goes up must not throw another.
    if (std::uncaught_exceptions()) return;
    g_thrown = true;
    throw Stopped();
}

bool LongTask::active() { return g_state != State::Idle; }

LongTask::KeyFate LongTask::press(KeyCode code, bool repeated) {
    State s = g_state;
    if (s == State::Idle) return KeyFate::Deliver;
    if (isExe(code)) return s == State::Asked && repeated ? KeyFate::Ignore : KeyFate::Deliver;
    if (code != KeyCode::AC && code != KeyCode::BACK) return KeyFate::Deliver;
    while (s != State::Idle && !stopped(s)) {
        const bool deliver = s == State::Background;
        if (g_state.compare_exchange_weak(s, deliver ? State::StoppedBackground : State::Stopped))
            return deliver ? KeyFate::CancelAndDeliver : KeyFate::Cancel;
    }
    return s == State::Stopped ? KeyFate::Ignore : KeyFate::Deliver;     // it ended just now
}

void LongTask::stopAfterAllocations(uint32_t n) { g_testNext = n; }
uint32_t LongTask::allocations() { return g_count; }

}  // namespace numos
