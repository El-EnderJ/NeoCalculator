// SPDX-License-Identifier: GPL-3.0-or-later
#include "ListStore.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>

namespace numos::data {
namespace {

constexpr uint8_t kMagic[4] = {'N', 'L', 'S', 'T'};
constexpr uint8_t kVersion = 1;
const double kBlank = std::numeric_limits<double>::quiet_NaN();

uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

// Names and labels: 1..max bytes, no control characters, no spaces in names.
bool goodText(const char* s, int max, bool allowSpace) {
    if (!s) return false;
    const size_t n = std::strlen(s);
    if (n == 0 || n > static_cast<size_t>(max)) return false;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x20 || c == 0x7F || (!allowSpace && c == ' ')) return false;
    }
    return true;
}

struct Writer {
    std::vector<uint8_t> out;
    void u8(uint8_t v) { out.push_back(v); }
    void u16(uint16_t v) { u8(v & 0xFF); u8(v >> 8); }
    void u32(uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); }
    void bytes(const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        out.insert(out.end(), b, b + n);
    }
};

struct Reader {
    const uint8_t* p;
    size_t n, at = 0;
    bool ok = true;
    bool need(size_t k) { ok = ok && at + k <= n; return ok; }
    uint8_t u8() { return need(1) ? p[at++] : 0; }
    uint16_t u16() { const uint16_t lo = u8(); return static_cast<uint16_t>(lo | (u8() << 8)); }
    void bytes(void* dst, size_t k) {
        if (k == 0 || !need(k)) return;  // an empty list has no buffer: dst may be null
        std::memcpy(dst, p + at, k);
        at += k;
    }
};

}  // namespace

// The store holds ~4.8 KB of names and labels: build it once in PSRAM (it is
// never destroyed) so it does not take internal RAM as a static object would.
ListStore& ListStore::instance() {
    static ListStore* store = [] {
        cas::PSRAMAllocator<ListStore> alloc;
        return new (alloc.allocate(1)) ListStore();
    }();
    return *store;
}

ListStore::ListStore() { reset(); }

const char* ListStore::defaultName(int list) {
    static const char* const names[kMaxLists] = {"L1",  "L2",  "L3",  "L4",  "L5",  "L6",  "L7",
                                                 "L8",  "L9",  "L10", "L11", "L12", "L13", "L14",
                                                 "L15", "L16", "L17", "L18", "L19", "L20"};
    return list >= 0 && list < kMaxLists ? names[list] : "";
}

void ListStore::reset() {
    for (int i = 0; i < kMaxLists; ++i) {
        List& l = _lists[i];
        l.values.clear();
        l.values.shrink_to_fit();
        l.muted.clear();
        l.muted.shrink_to_fit();
        std::snprintf(l.name, sizeof(l.name), "%s", defaultName(i));
        l.kind = ListKind::Numeric;
        l.labelCount = 0;
        std::memset(l.labels, 0, sizeof(l.labels));
        touch(i);
    }
}

void ListStore::touch(int list) {
    ++_lists[list].revision;
    ++_revision;
}

int ListStore::rows(int list) const { return valid(list) ? static_cast<int>(_lists[list].values.size()) : 0; }

bool ListStore::has(int list, int row) const {
    return valid(list) && row >= 0 && row < rows(list) && !std::isnan(_lists[list].values[row]);
}

double ListStore::value(int list, int row) const { return has(list, row) ? _lists[list].values[row] : kBlank; }

bool ListStore::muted(int list, int row) const {
    return valid(list) && row >= 0 && row < rows(list) && _lists[list].muted[row] != 0;
}

int ListStore::mutedCount(int list) const {
    int n = 0;
    for (int r = 0; r < rows(list); ++r) n += muted(list, r);
    return n;
}

ListKind ListStore::kind(int list) const { return valid(list) ? _lists[list].kind : ListKind::Numeric; }
const char* ListStore::name(int list) const { return valid(list) ? _lists[list].name : ""; }
int ListStore::labelCount(int list) const { return valid(list) ? _lists[list].labelCount : 0; }

const char* ListStore::label(int list, int index) const {
    return valid(list) && index >= 0 && index < _lists[list].labelCount ? _lists[list].labels[index] : "";
}

int ListStore::findLabel(int list, const char* text) const {
    if (!valid(list) || !text) return -1;
    for (int i = 0; i < _lists[list].labelCount; ++i)
        if (std::strcmp(_lists[list].labels[i], text) == 0) return i;
    return -1;
}

int ListStore::findList(const char* text) const {
    if (!text) return -1;
    for (int i = 0; i < kMaxLists; ++i)
        if (std::strcmp(_lists[i].name, text) == 0) return i;
    return -1;
}

bool ListStore::grow(List& l, int row) {
    if (row < 0 || row >= kMaxRows) return false;
    if (row < static_cast<int>(l.values.size())) return true;
    try {
        l.values.resize(static_cast<size_t>(row) + 1, kBlank);
        l.muted.resize(static_cast<size_t>(row) + 1, 0);
    } catch (const std::bad_alloc&) {
        l.muted.resize(l.values.size() < l.muted.size() ? l.values.size() : l.muted.size());
        l.values.resize(l.muted.size());
        return false;
    }
    return true;
}

void ListStore::trim(List& l) {
    size_t n = l.values.size();
    while (n > 0 && std::isnan(l.values[n - 1])) --n;
    l.values.resize(n);
    l.muted.resize(n);
}

bool ListStore::setValue(int list, int row, double v) {
    if (!valid(list) || _lists[list].kind != ListKind::Numeric || !std::isfinite(v)) return false;
    List& l = _lists[list];
    if (!grow(l, row)) return false;
    l.values[row] = v;
    touch(list);
    return true;
}

bool ListStore::setCategory(int list, int row, int labelIndex) {
    if (!valid(list) || _lists[list].kind != ListKind::Categorical) return false;
    List& l = _lists[list];
    if (labelIndex < 0 || labelIndex >= l.labelCount || !grow(l, row)) return false;
    l.values[row] = labelIndex;
    touch(list);
    return true;
}

bool ListStore::clearCell(int list, int row) {
    if (!valid(list) || row < 0 || row >= rows(list)) return false;
    List& l = _lists[list];
    l.values[row] = kBlank;
    l.muted[row] = 0;   // a blank cell has nothing to mute
    trim(l);
    touch(list);
    return true;
}

bool ListStore::setMuted(int list, int row, bool m) {
    if (!has(list, row)) return false;
    _lists[list].muted[row] = m ? 1 : 0;
    touch(list);
    return true;
}

bool ListStore::insertRow(int list, int row) {
    if (!valid(list) || row < 0 || row > rows(list)) return false;
    List& l = _lists[list];
    if (row == rows(list)) return true;   // past the end everything is blank already
    if (rows(list) >= kMaxRows && std::isnan(l.values.back()) == false) return false;   // last value would fall off
    try {
        l.values.insert(l.values.begin() + row, kBlank);
        l.muted.insert(l.muted.begin() + row, 0);
    } catch (const std::bad_alloc&) {
        return false;
    }
    if (static_cast<int>(l.values.size()) > kMaxRows) {
        l.values.resize(kMaxRows);
        l.muted.resize(kMaxRows);
    }
    trim(l);
    touch(list);
    return true;
}

bool ListStore::deleteRow(int list, int row) {
    if (!valid(list) || row < 0 || row >= rows(list)) return false;
    List& l = _lists[list];
    l.values.erase(l.values.begin() + row);
    l.muted.erase(l.muted.begin() + row);
    trim(l);
    touch(list);
    return true;
}

// Stable: equal values keep their order. An excluded value keeps its mark;
// blanks move to the end (and are dropped there). Text lists sort by label.
bool ListStore::sort(int list, bool descending) {
    if (!valid(list)) return false;
    List& l = _lists[list];
    const size_t n = l.values.size();
    std::vector<uint16_t, cas::PSRAMAllocator<uint16_t>> order;   // rows <= kMaxRows
    try {
        order.reserve(n);
    } catch (const std::bad_alloc&) {
        return false;
    }
    for (size_t i = 0; i < n; ++i)
        if (!std::isnan(l.values[i])) order.push_back(static_cast<uint16_t>(i));
    const bool text = l.kind == ListKind::Categorical;
    std::stable_sort(order.begin(), order.end(), [&](uint16_t a, uint16_t b) {
        const double x = l.values[a], y = l.values[b];
        if (text) {
            const int c = std::strcmp(l.labels[static_cast<int>(x)], l.labels[static_cast<int>(y)]);
            return descending ? c > 0 : c < 0;
        }
        return descending ? x > y : x < y;
    });
    Values values;
    Flags muted;
    try {
        values.reserve(order.size());
        muted.reserve(order.size());
    } catch (const std::bad_alloc&) {
        return false;
    }
    for (uint16_t i : order) {
        values.push_back(l.values[i]);
        muted.push_back(l.muted[i]);
    }
    l.values.swap(values);
    l.muted.swap(muted);
    touch(list);
    return true;
}

bool ListStore::clearList(int list) {
    if (!valid(list)) return false;
    List& l = _lists[list];
    l.values.clear();
    l.values.shrink_to_fit();
    l.muted.clear();
    l.muted.shrink_to_fit();
    l.labelCount = 0;
    std::memset(l.labels, 0, sizeof(l.labels));
    touch(list);
    return true;
}

bool ListStore::setValues(int list, const double* v, int n) {
    if (!valid(list) || _lists[list].kind != ListKind::Numeric || n < 0 || n > kMaxRows || (n && !v)) return false;
    for (int i = 0; i < n; ++i)
        if (!std::isnan(v[i]) && !std::isfinite(v[i])) return false;
    List& l = _lists[list];
    Values values;
    Flags muted;
    try {
        values.assign(v, v + n);
        muted.assign(static_cast<size_t>(n), 0);
    } catch (const std::bad_alloc&) {
        return false;
    }
    l.values.swap(values);
    l.muted.swap(muted);
    trim(l);
    touch(list);
    return true;
}

bool ListStore::rename(int list, const char* text) {
    if (!valid(list) || !goodText(text, kNameLen, false)) return false;
    const int other = findList(text);
    if (other >= 0 && other != list) return false;
    std::snprintf(_lists[list].name, sizeof(_lists[list].name), "%s", text);
    touch(list);
    return true;
}

bool ListStore::setKind(int list, ListKind k) {
    if (!valid(list) || rows(list) != 0) return false;
    if (_lists[list].kind == k) return true;
    _lists[list].kind = k;
    _lists[list].labelCount = 0;
    std::memset(_lists[list].labels, 0, sizeof(_lists[list].labels));
    touch(list);
    return true;
}

int ListStore::addLabel(int list, const char* text) {
    if (!valid(list) || _lists[list].kind != ListKind::Categorical || !goodText(text, kLabelLen, true)) return -1;
    const int found = findLabel(list, text);
    if (found >= 0) return found;
    List& l = _lists[list];
    if (l.labelCount >= kMaxLabels) return -1;
    std::snprintf(l.labels[l.labelCount], sizeof(l.labels[0]), "%s", text);
    touch(list);
    return l.labelCount++;
}

uint32_t ListStore::revision(int list) const { return valid(list) ? _lists[list].revision : 0; }
uint32_t ListStore::revision() const { return _revision; }

// Layout v1: "NLST" ver count, then per list: name[len8] kind labelCount
// labels[len8 + bytes] rows(u16) values(f64 × rows) mute-bits(⌈rows/8⌉),
// then CRC-32 of everything before it.
std::vector<uint8_t> ListStore::serialize() const {
    Writer w;
    w.bytes(kMagic, 4);
    w.u8(kVersion);
    w.u8(kMaxLists);
    for (const List& l : _lists) {
        const uint8_t nameLen = static_cast<uint8_t>(std::strlen(l.name));
        w.u8(nameLen);
        w.bytes(l.name, nameLen);
        w.u8(static_cast<uint8_t>(l.kind));
        w.u8(static_cast<uint8_t>(l.labelCount));
        for (int i = 0; i < l.labelCount; ++i) {
            const uint8_t len = static_cast<uint8_t>(std::strlen(l.labels[i]));
            w.u8(len);
            w.bytes(l.labels[i], len);
        }
        const uint16_t n = static_cast<uint16_t>(l.values.size());
        w.u16(n);
        w.bytes(l.values.data(), sizeof(double) * n);
        for (int b = 0; b < (n + 7) / 8; ++b) {
            uint8_t bits = 0;
            for (int k = 0; k < 8 && b * 8 + k < n; ++k) bits |= static_cast<uint8_t>((l.muted[b * 8 + k] ? 1 : 0) << k);
            w.u8(bits);
        }
    }
    w.u32(crc32(w.out.data(), w.out.size()));
    return std::move(w.out);
}

bool ListStore::deserialize(const uint8_t* bytes, size_t size) {
    if (!bytes || size < 10) return false;
    uint32_t stored = 0;
    for (int k = 0; k < 4; ++k) stored |= static_cast<uint32_t>(bytes[size - 4 + k]) << (8 * k);
    if (crc32(bytes, size - 4) != stored) return false;
    Reader r{bytes, size - 4};
    uint8_t magic[4];
    r.bytes(magic, 4);
    if (!r.ok || std::memcmp(magic, kMagic, 4) != 0 || r.u8() != kVersion || r.u8() != kMaxLists) return false;

    // Parse into a scratch store first: a bad file must not leave half a store.
    ListStore* scratch = nullptr;
    try {
        scratch = new ListStore();
    } catch (const std::bad_alloc&) {
        return false;
    }
    bool ok = true;
    for (int i = 0; i < kMaxLists && ok; ++i) {
        List& l = scratch->_lists[i];
        const uint8_t nameLen = r.u8();
        char name[kNameLen + 1] = {};
        if (nameLen > kNameLen) { ok = false; break; }
        r.bytes(name, nameLen);
        const uint8_t kind = r.u8();
        const uint8_t labels = r.u8();
        if (!r.ok || !goodText(name, kNameLen, false) || kind > 1 || labels > kMaxLabels) { ok = false; break; }
        std::memcpy(l.name, name, sizeof(name));
        l.kind = static_cast<ListKind>(kind);
        l.labelCount = labels;
        for (int k = 0; k < labels && ok; ++k) {
            const uint8_t len = r.u8();
            if (len > kLabelLen) { ok = false; break; }
            r.bytes(l.labels[k], len);
            l.labels[k][len] = '\0';
            ok = r.ok && goodText(l.labels[k], kLabelLen, true);
        }
        const uint16_t n = r.u16();
        if (!ok || !r.ok || n > kMaxRows || !r.need(sizeof(double) * n + (n + 7) / 8u)) { ok = false; break; }
        try {
            l.values.resize(n);
            l.muted.resize(n);
        } catch (const std::bad_alloc&) {
            ok = false;
            break;
        }
        r.bytes(l.values.data(), sizeof(double) * n);
        for (int b = 0; b < (n + 7) / 8; ++b) {
            const uint8_t bits = r.u8();
            for (int k = 0; k < 8 && b * 8 + k < n; ++k) l.muted[b * 8 + k] = (bits >> k) & 1;
        }
        for (int k = 0; k < n && ok; ++k) {
            const double v = l.values[k];
            if (std::isnan(v)) { l.muted[k] = 0; continue; }
            ok = std::isfinite(v) &&
                 (l.kind == ListKind::Numeric || (v == std::floor(v) && v >= 0 && v < l.labelCount));
        }
        if (ok) trim(l);
    }
    ok = ok && r.ok && r.at == r.n;
    for (int i = 0; i < kMaxLists && ok; ++i)
        for (int j = i + 1; j < kMaxLists && ok; ++j) ok = std::strcmp(scratch->_lists[i].name, scratch->_lists[j].name) != 0;
    if (ok) {
        for (int i = 0; i < kMaxLists; ++i) {
            List& dst = _lists[i];
            List& src = scratch->_lists[i];
            dst.values.swap(src.values);
            dst.muted.swap(src.muted);
            std::memcpy(dst.name, src.name, sizeof(dst.name));
            dst.kind = src.kind;
            dst.labelCount = src.labelCount;
            std::memcpy(dst.labels, src.labels, sizeof(dst.labels));
            touch(i);
        }
    }
    delete scratch;
    return ok;
}

}  // namespace numos::data
