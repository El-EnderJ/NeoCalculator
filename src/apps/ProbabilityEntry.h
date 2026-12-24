/*
 * NeoCalculator - NumOS
 * Copyright (C) 2026 Juan Ramon
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

// ProbabilityEntry.h — a short expression typed in a field ("1/6", "2√3", "5%")
// and its value. Fixed size, no heap and no LVGL: a keystroke allocates nothing
// and the host checks can test it (tests/host/probability_entry_checks.cpp).

#pragma once

#include <cstdint>

namespace numos::prob {

// One byte per key: digits . E(×10ˣ) + - * / ^ ( ) and e, p = π, q = √, n = ln,
// g = log, s = ², %, ! and C, P (10C3 = combinations, 10P3 = permutations). The text is stored and saved exactly as typed.
struct Entry {
    static constexpr int CAP = 22;
    char text[CAP + 1] = {};
    uint8_t len = 0;

    bool add(char c);             // false when full or when `c` cannot go there
    bool erase();                 // the last key
    void clear() { len = 0; text[0] = '\0'; }
    void set(const char* s);      // text in the same one-byte form
    void setNumber(double v);     // up to 12 significant digits
    bool operator==(const Entry& o) const;
};

enum class EntryError : uint8_t { NONE, EMPTY, UNFINISHED, UNDEFINED };
EntryError evaluate(const Entry& e, double& value);

// What the user sees: UTF-8 with −, ×, √, π, ². At most 3 bytes per key.
constexpr int DISPLAY_CAP = Entry::CAP * 3 + 1;
void display(const Entry& e, char* out);

}  // namespace numos::prob
