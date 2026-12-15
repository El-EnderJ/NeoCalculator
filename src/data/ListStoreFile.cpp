// SPDX-License-Identifier: GPL-3.0-or-later
#include "ListStoreFile.h"

#include "ListStore.h"
#include "../Config.h"

#include <cstdint>
#include <vector>

#if NUMOS_BOARD_PROD_WROOM1U_N16R8
#if NUMOS_PRODUCTION_DEMO_PROFILE
#include "../demo/DemoBootHealth.h"
#endif
#include <FS.h>
#include <LittleFS.h>
#define LISTSTORE_HAS_FS 1
#elif defined(NATIVE_SIM) || defined(__EMSCRIPTEN__)
#include "../hal/FileSystem.h"
#define LISTSTORE_HAS_FS 1
#else
#define LISTSTORE_HAS_FS 0
#endif

namespace numos::data {
namespace {

constexpr const char* kPath = "/lists.dat";
constexpr const char* kTemp = "/lists.tmp";
bool g_loaded = false;
uint32_t g_savedRevision = 0;

}  // namespace

void loadListStoreOnce() {
    if (g_loaded) return;
    g_loaded = true;
    ListStore& store = ListStore::instance();
#if LISTSTORE_HAS_FS
    // exists() first: opening a missing file logs an [E] line on the device.
    if (LittleFS.exists(kPath)) {
        auto file = LittleFS.open(kPath, "r");
        if (file) {
            const size_t size = file.size();
            std::vector<uint8_t> bytes;
            bool complete = false;
            if (size > 0 && size < 400000) {
                bytes.resize(size);
                complete = file.read(bytes.data(), size) == size;
            }
            file.close();
            if (complete) store.deserialize(bytes.data(), bytes.size());   // bad file: empty store
        }
    }
#endif
    g_savedRevision = store.revision();
}

bool saveListStoreIfChanged() {
    ListStore& store = ListStore::instance();
    if (!g_loaded || store.revision() == g_savedRevision) return true;
#if LISTSTORE_HAS_FS
#if NUMOS_BOARD_PROD_WROOM1U_N16R8 && NUMOS_PRODUCTION_DEMO_PROFILE
    if (numos::demo::safeModeActive()) return true;
#endif
    const std::vector<uint8_t> bytes = store.serialize();
    if (LittleFS.exists(kTemp)) LittleFS.remove(kTemp);
    auto file = LittleFS.open(kTemp, "w");
    if (!file) return false;
    const bool complete = file.write(bytes.data(), bytes.size()) == bytes.size();
    file.close();
    if (!complete) {
        LittleFS.remove(kTemp);
        return false;
    }
    if (LittleFS.exists(kPath)) LittleFS.remove(kPath);
    if (!LittleFS.rename(kTemp, kPath)) return false;
#endif
    g_savedRevision = store.revision();
    return true;
}

}  // namespace numos::data
