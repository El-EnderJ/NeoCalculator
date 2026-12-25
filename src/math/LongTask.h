// SPDX-License-Identifier: GPL-3.0-or-later
// LongTask.h — a calculation that the user can stop, and what the keys do
// while it runs. The same piece for all the applications.
#pragma once

#include <cstdint>

#include "../input/KeyCodes.h"

namespace numos {

// An application computes like this:
//
//     LongTask task(LongTask::Kind::Asked);
//     if (!task.run([&] { result = engine.solve(...); })) { show "stopped"; return; }
//
// Between the two, AC or BACK stops the call to Giac (the keypad is read by its
// own task on the calculator, and by whileRunning() in the emulator), a notice
// appears after NOTICE_MS, and no other key is lost.
//
// How it stops: operator new calls check(), which throws Stopped in the task
// that computes. Not giac::ctrl_c: part of Giac answers it with an error value
// instead of an exception, and its matrix code then reads that value as a number
// (it crashed in mrref). An exception from an allocation unwinds as bad_alloc
// does. What does not allocate through C++ (one product of very large numbers)
// still runs to its end. Loops of NumOS without Giac ask stopping().
//
// One at a time: a LongTask inside another belongs to the outer one.
class LongTask {
public:
    struct Stopped {};                               // not a std::exception: Giac must not catch it

    enum class Kind : uint8_t {
        Asked,         // the user is waiting for it: AC and BACK only stop it, another EXE is ignored
        Background,    // a redraw: AC and BACK stop it and also do their normal work, unless the
                       // notice was already telling that they cancel
        Quiet          // the same without a notice: the application already tells it
    };

    explicit LongTask(Kind kind, uint32_t limitMs = 0);   // 0: no limit
    ~LongTask() { finish(); }
    LongTask(const LongTask&) = delete;
    LongTask& operator=(const LongTask&) = delete;

    // True when the work ended by itself. False: whatever it left is not a result.
    template <class Work> bool run(Work&& work) {
        try { work(); } catch (const Stopped&) {}
        return finish();
    }
    bool finish();                                   // the same, for work that is not a function
    bool cancelled() const { return _byKey; }        // after finish(): a key, not the limit

    // ── Inside the work ─────────────────────────────────────────────────────
    // Cheap enough for every step of a loop. False outside a LongTask.
    static bool stopping() { return _running && ask(); }
    // From operator new.
    static void check() { if (_armed) look(); }
    // Only a call to an engine may be left by an exception.
    struct EngineCall {
        EngineCall();
        ~EngineCall() { _armed = _before; }
        EngineCall(const EngineCall&) = delete;
        EngineCall& operator=(const EngineCall&) = delete;
    private:
        bool _before;
    };
    // A short step inside an EngineCall that always ends: reading a text (the
    // parser is C code and frees nothing when an exception crosses it).
    struct Whole {
        Whole() : _before(_armed) { _armed = false; }
        ~Whole() { _armed = _before; }
        Whole(const Whole&) = delete;
        Whole& operator=(const Whole&) = delete;
    private:
        bool _before;
    };

    // ── Keys, from any task ─────────────────────────────────────────────────
    enum class KeyFate : uint8_t { Deliver, Ignore, Cancel, CancelAndDeliver };
    // `repeated`: the press before this one was EXE too.
    static KeyFate press(KeyCode code, bool repeated);
    static bool isExe(KeyCode code) { return code == KeyCode::EXE || code == KeyCode::ENTER; }
    static bool active();                            // held keys do not repeat meanwhile

    // ── What the platform adds. None may throw ─────────
    static constexpr uint32_t NOTICE_MS = 300;
    static void (*whileRunning)();                   // every few milliseconds, in the task that computes
    static void (*notice)(bool visible);             // "Calculating…  AC cancels"
    static void (*afterStop)();                      // the engine starts again: an exception left it half way

    static void stopAfterAllocations(uint32_t n);    // tests: the next LongTask stops there
    static uint32_t allocations();                   // tests: seen by the last LongTask

private:
    static bool ask();
    static void look();
    static void tick();

    static volatile bool _armed, _running;
    bool _outer = false, _done = false, _ok = true, _byKey = false;
};

}  // namespace numos
