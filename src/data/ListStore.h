// SPDX-License-Identifier: GPL-3.0-or-later
// ListStore: the data lists shared by Statistics, Regression and the other data
// apps (STATISTICS-REVAMP-01). One owner, so a list typed in one app is the
// same list in every other one. Pure C++ (no LVGL, no Arduino): the LittleFS
// glue lives in ListStoreFile.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "../math/cas/PSRAMAllocator.h"

namespace numos::data {

enum class ListKind : uint8_t { Numeric = 0, Categorical = 1 };

class ListStore {
public:
    static constexpr int kMaxLists = 20;
    static constexpr int kMaxRows = 1000;
    static constexpr int kNameLen = 8;      // bytes, UTF-8, without the terminator
    static constexpr int kMaxLabels = 15;   // per categorical list
    static constexpr int kLabelLen = 12;    // bytes, UTF-8, without the terminator

    static ListStore& instance();

    ListStore();

    // ── Reading ─────────────────────────────────────────────────────────
    // Length = last non-blank row + 1 (blank rows inside the list count).
    int rows(int list) const;
    bool has(int list, int row) const;
    // The number, or NaN for a blank cell. A categorical cell reads as its
    // label index (0-based) so the same accessor serves group codes.
    double value(int list, int row) const;
    bool muted(int list, int row) const;
    int mutedCount(int list) const;
    ListKind kind(int list) const;
    const char* name(int list) const;
    static const char* defaultName(int list);   // "L1".."L20"
    int labelCount(int list) const;
    const char* label(int list, int index) const;
    int findLabel(int list, const char* text) const;   // -1 when absent
    int findList(const char* name) const;              // -1 when absent

    // ── Writing (false: refused, nothing changed) ───────────────────────
    bool setValue(int list, int row, double v);        // finite numbers only, numeric lists
    bool setCategory(int list, int row, int labelIndex);
    bool clearCell(int list, int row);
    bool setMuted(int list, int row, bool muted);
    bool insertRow(int list, int row);                 // blank row at `row`, the rest move down
    bool deleteRow(int list, int row);                 // the rest move up
    bool clearList(int list);                          // values, mutes and labels; keeps name and kind
    bool sort(int list, bool descending);              // stable; marks move with values, blanks go last
    bool setValues(int list, const double* v, int n);  // replace a whole numeric list (blanks = NaN)
    bool rename(int list, const char* name);           // 1..kNameLen bytes, unique, printable
    bool setKind(int list, ListKind kind);             // only while the list is empty
    int addLabel(int list, const char* text);          // index, existing one if already there, -1 if full
    void reset();                                      // every list empty with its default name

    // ── Change tracking ─────────────────────────────────────────────────
    uint32_t revision(int list) const;   // grows on every change of that list
    uint32_t revision() const;           // grows on every change of any list

    // ── Persistence (format v1, little endian, CRC-32 trailer) ──────────
    std::vector<uint8_t> serialize() const;
    bool deserialize(const uint8_t* bytes, size_t size);   // false: store left unchanged

private:
    using Values = std::vector<double, cas::PSRAMAllocator<double>>;
    using Flags = std::vector<uint8_t, cas::PSRAMAllocator<uint8_t>>;
    struct List {
        char name[kNameLen + 1] = {};
        ListKind kind = ListKind::Numeric;
        Values values;        // NaN = blank; categorical: label index
        Flags muted;          // same length as values
        char labels[kMaxLabels][kLabelLen + 1] = {};
        int labelCount = 0;
        uint32_t revision = 0;
    };
    List _lists[kMaxLists];
    uint32_t _revision = 0;

    bool valid(int list) const { return list >= 0 && list < kMaxLists; }
    bool grow(List& l, int row);   // make `row` addressable; false on bad row or no memory
    void trim(List& l);            // drop trailing blank, unmuted rows
    void touch(int list);
};

}  // namespace numos::data
