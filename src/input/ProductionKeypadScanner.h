#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "KeyCodes.h"
#include "generated/ProductionKeypadMap.generated.h"

namespace numos::input {

struct ProductionScannerConfig {
    uint8_t debounceIntegratorMax = 4;
    uint32_t repeatInitialDelayMs = 500;
    uint32_t repeatIntervalMs = 80;
};

struct ProductionKeyState {
    bool raw = false;
    bool debounced = false;
    bool dispatchedDown = false;
    bool suppressRelease = false;
    bool inhibitUntilReleased = false;
    bool repeatStarted = false;
    bool mayRepeat = false;
    uint8_t integrator = 0;
    uint32_t pressedAtMs = 0;
    uint32_t lastRepeatMs = 0;
};

class ProductionKeypadScanner {
public:
    static constexpr std::size_t kRows = 5;
    static constexpr std::size_t kColumns = 10;
    static constexpr std::size_t kKeyCount = 50;
    // Keys pressed during a calculation of any length wait here: more than a
    // hundred of them, with their releases. Two bytes each, static.
    static constexpr std::size_t kQueueCapacity = 256;

    explicit ProductionKeypadScanner(
        ProductionScannerConfig config = ProductionScannerConfig{});

    // One call supplies all ten samples for one electrical row. Bit c set
    // means the switch at (row,c) is electrically pressed.
    // A held key repeats only when the queue is empty and nothing is being
    // calculated: a slow screen or a long calculation leaves no burst behind.
    void ingestRow(uint8_t row, uint16_t pressedColumns, uint32_t nowMs);

    bool pollEvent(KeyEvent& event);
    // Test seam: queue one event for (row,column) exactly as the debouncer
    // would after a stable transition. The event then takes the same path as
    // a pressed key (resolver, SystemApp, application).
    bool injectEvent(uint8_t row, uint8_t column, KeyAction action);
    void forceReleaseAll(uint32_t nowMs);
    // The screen has changed: what is held stops repeating until it is released.
    // Keys already pressed after it stay in the queue.
    void stopRepeats();
    void reset();

    const ProductionKeyState& state(uint8_t row, uint8_t column) const;
    uint16_t activeColumns(uint8_t row) const;
    uint32_t overflowCount() const { return _overflowCount; }
    std::size_t queuedEventCount() const { return _queueCount; }
    const ProductionScannerConfig& config() const { return _config; }

private:
    static constexpr std::size_t index(uint8_t row, uint8_t column) {
        return static_cast<std::size_t>(row) * kColumns + column;
    }

    struct Queued {
        uint8_t key;
        KeyAction action;
    };

    void transition(std::size_t keyIndex, bool pressed, uint32_t nowMs);
    bool acceptPress(std::size_t keyIndex);
    bool pushEvent(std::size_t keyIndex, KeyAction action);
    void eraseQueueIndex(std::size_t queueIndex);
    bool removeQueuedPress(std::size_t keyIndex);
    void dropPress(std::size_t queueIndex);
    bool removeOldestRepeat();
    bool removeUndispatchedPress();

    ProductionScannerConfig _config;
    std::array<ProductionKeyState, kKeyCount> _states{};
    std::array<Queued, kQueueCapacity> _queue{};
    KeyCode _lastPress = KeyCode::NONE;
    std::size_t _queueCount = 0;
    uint32_t _overflowCount = 0;
};

} // namespace numos::input
