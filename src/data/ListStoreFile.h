// SPDX-License-Identifier: GPL-3.0-or-later
// ListStore ⇄ LittleFS (/lists.dat), written atomically (temp file + rename).
#pragma once

namespace numos::data {

// Load /lists.dat into ListStore::instance() once per boot; a missing or bad
// file leaves the empty store. Safe to call from every app's begin().
void loadListStoreOnce();

// Write the store if it changed since the last load or save. Apps call it
// when they leave or switch tabs, not per keystroke (flash wear).
// Returns false only when a write was needed and failed.
bool saveListStoreIfChanged();

}  // namespace numos::data
