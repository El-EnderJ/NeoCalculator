#include "ProductionKeypadScanner.h"

#include "../math/LongTask.h"

namespace numos::input {

ProductionKeypadScanner::ProductionKeypadScanner(
    const ProductionScannerConfig config)
    : _config(config) {
    if (_config.debounceIntegratorMax == 0) {
        _config.debounceIntegratorMax = 1;
    }
}

void ProductionKeypadScanner::ingestRow(const uint8_t row,
                                        const uint16_t pressedColumns,
                                        const uint32_t nowMs) {
    if (row >= kRows) return;
    for (uint8_t column = 0; column < kColumns; ++column) {
        const std::size_t i = index(row, column);
        auto& key = _states[i];
        const bool raw = (pressedColumns & (1U << column)) != 0;
        key.raw = raw;
        if (key.inhibitUntilReleased) {
            if (!raw) {
                key.inhibitUntilReleased = false;
                key.integrator = 0;
            }
            continue;
        }
        if (raw) {
            if (key.integrator < _config.debounceIntegratorMax) {
                ++key.integrator;
            }
        } else if (key.integrator > 0) {
            --key.integrator;
        }

        if (!key.debounced &&
            key.integrator == _config.debounceIntegratorMax) {
            transition(i, true, nowMs);
        } else if (key.debounced && key.integrator == 0) {
            transition(i, false, nowMs);
        }

        if (!key.debounced || !raw || !key.mayRepeat || _queueCount ||
            LongTask::active()) {
            continue;
        }
        const uint32_t elapsed = nowMs - key.lastRepeatMs;
        const uint32_t threshold =
            key.repeatStarted ? _config.repeatIntervalMs
                              : _config.repeatInitialDelayMs;
        if (elapsed >= threshold) {
            pushEvent(i, KeyAction::REPEAT);
            key.repeatStarted = true;
            key.lastRepeatMs = nowMs; // No burst catch-up after a stalled frame.
        }
    }
}

void ProductionKeypadScanner::transition(const std::size_t keyIndex,
                                         const bool pressed,
                                         const uint32_t nowMs) {
    auto& key = _states[keyIndex];
    key.debounced = pressed;
    key.repeatStarted = false;
    if (pressed) {
        key.pressedAtMs = nowMs;
        key.lastRepeatMs = nowMs;
        key.mayRepeat = kProductionKeypadMap[keyIndex].repeatable;
        key.suppressRelease = !acceptPress(keyIndex);
    } else {
        if (!key.suppressRelease) {
            pushEvent(keyIndex, KeyAction::RELEASE);
        }
        key.suppressRelease = false;
    }
}

// What a press does while something is being calculated is decided in LongTask,
// the same for every application.
bool ProductionKeypadScanner::acceptPress(const std::size_t keyIndex) {
    const KeyCode code = kProductionKeypadMap[keyIndex].keyCode;
    const LongTask::KeyFate fate = LongTask::press(code, LongTask::isExe(_lastPress));
    _lastPress = code;
    if (fate == LongTask::KeyFate::Cancel) {
        // SHIFT AC during a calculation: the SHIFT belongs to this AC.
        for (std::size_t i = _queueCount; i-- > 0;) {
            if (_queue[i].action != KeyAction::PRESS) continue;
            const KeyCode before = kProductionKeypadMap[_queue[i].key].keyCode;
            if (before == KeyCode::SHIFT || before == KeyCode::ALPHA) {
                dropPress(i);
            }
            break;
        }
    }
    if (fate == LongTask::KeyFate::Cancel || fate == LongTask::KeyFate::Ignore) {
        _states[keyIndex].mayRepeat = false;
        return false;
    }
    return pushEvent(keyIndex, KeyAction::PRESS);
}

bool ProductionKeypadScanner::injectEvent(const uint8_t row,
                                          const uint8_t column,
                                          const KeyAction action) {
    if (row >= kRows || column >= kColumns) return false;
    const std::size_t i = index(row, column);
    if (action == KeyAction::PRESS) {
        _states[i].suppressRelease = !acceptPress(i);
        return !_states[i].suppressRelease;
    }
    if (action == KeyAction::RELEASE && _states[i].suppressRelease) {
        _states[i].suppressRelease = false;
        return false;
    }
    return pushEvent(i, action);
}

bool ProductionKeypadScanner::pushEvent(const std::size_t keyIndex,
                                        const KeyAction action) {
    const Queued event{static_cast<uint8_t>(keyIndex), action};
    if (_queueCount < kQueueCapacity) {
        _queue[_queueCount++] = event;
        return true;
    }

    ++_overflowCount;
    if (action == KeyAction::REPEAT) return false;

    if (action == KeyAction::RELEASE) {
        // If PRESS was never dispatched, collapse the pair. No logical state
        // was exposed, so fabricating a RELEASE would be incorrect.
        if (removeQueuedPress(keyIndex)) return true;
        if (removeOldestRepeat() || removeUndispatchedPress()) {
            _queue[_queueCount++] = event;
            return true;
        }
        return false;
    }

    // A dropped PRESS is remembered so its later physical release is also
    // suppressed. This prevents release-without-down fabrication.
    return false;
}

void ProductionKeypadScanner::eraseQueueIndex(const std::size_t queueIndex) {
    if (queueIndex >= _queueCount) return;
    for (std::size_t i = queueIndex + 1; i < _queueCount; ++i) {
        _queue[i - 1] = _queue[i];
    }
    --_queueCount;
}

// The press that this release belongs to, with its repeats: the last one. An
// earlier press of the same key has its own release in the queue.
bool ProductionKeypadScanner::removeQueuedPress(
    const std::size_t keyIndex) {
    for (std::size_t i = _queueCount; i-- > 0;) {
        if (_queue[i].key != keyIndex) continue;
        const KeyAction action = _queue[i].action;
        if (action == KeyAction::RELEASE) return false;
        eraseQueueIndex(i);
        if (action == KeyAction::PRESS) return true;
    }
    return false;
}

// Takes out one press that nobody has seen, with its release.
void ProductionKeypadScanner::dropPress(const std::size_t queueIndex) {
    const uint8_t key = _queue[queueIndex].key;
    eraseQueueIndex(queueIndex);
    for (std::size_t i = queueIndex; i < _queueCount; ++i) {
        if (_queue[i].key != key || _queue[i].action != KeyAction::RELEASE)
            continue;
        eraseQueueIndex(i);
        return;
    }
    _states[key].suppressRelease = true;   // it is still down
}

bool ProductionKeypadScanner::removeOldestRepeat() {
    for (std::size_t i = 0; i < _queueCount; ++i) {
        if (_queue[i].action == KeyAction::REPEAT) {
            eraseQueueIndex(i);
            return true;
        }
    }
    return false;
}

bool ProductionKeypadScanner::removeUndispatchedPress() {
    for (std::size_t i = 0; i < _queueCount; ++i) {
        if (_queue[i].action != KeyAction::PRESS) continue;
        dropPress(i);
        return true;
    }
    return false;
}

bool ProductionKeypadScanner::pollEvent(KeyEvent& event) {
    if (_queueCount == 0) return false;
    const std::size_t keyIndex = _queue[0].key;
    const auto& mapping = kProductionKeypadMap[keyIndex];
    event = KeyEvent{mapping.keyCode, _queue[0].action, mapping.electricalRow,
                     mapping.electricalColumn};
    eraseQueueIndex(0);
    if (event.action == KeyAction::PRESS) {
        _states[keyIndex].dispatchedDown = true;
    } else if (event.action == KeyAction::RELEASE) {
        _states[keyIndex].dispatchedDown = false;
    }
    return true;
}

void ProductionKeypadScanner::forceReleaseAll(const uint32_t nowMs) {
    (void)nowMs;
    // Transition is a hard input boundary. Discard queued PRESS/REPEAT events
    // from the old application, then emit releases only for presses that were
    // actually dispatched. This prevents both post-transition repeats and
    // release-without-down fabrication.
    _queueCount = 0;
    for (std::size_t i = 0; i < _states.size(); ++i) {
        auto& key = _states[i];
        if (key.dispatchedDown && !key.suppressRelease) {
            pushEvent(i, KeyAction::RELEASE);
        }
        const bool wasActive = key.raw || key.debounced;
        key.raw = false;
        key.debounced = false;
        key.integrator = 0;
        key.repeatStarted = false;
        key.suppressRelease = false;
        key.inhibitUntilReleased = wasActive;
    }
}

void ProductionKeypadScanner::stopRepeats() {
    while (removeOldestRepeat()) {}
    for (auto& key : _states) key.mayRepeat = false;
}

void ProductionKeypadScanner::reset() {
    _states = {};
    _lastPress = KeyCode::NONE;
    _queueCount = 0;
    _overflowCount = 0;
}

const ProductionKeyState& ProductionKeypadScanner::state(
    const uint8_t row,
    const uint8_t column) const {
    static constexpr ProductionKeyState kInvalid{};
    if (row >= kRows || column >= kColumns) return kInvalid;
    return _states[index(row, column)];
}

uint16_t ProductionKeypadScanner::activeColumns(const uint8_t row) const {
    if (row >= kRows) return 0;
    uint16_t mask = 0;
    for (uint8_t column = 0; column < kColumns; ++column) {
        if (_states[index(row, column)].debounced) {
            mask |= static_cast<uint16_t>(1U << column);
        }
    }
    return mask;
}

} // namespace numos::input
