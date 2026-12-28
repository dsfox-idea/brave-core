/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <chrome/browser/extensions/external_registry_loader_win.cc>

#include "brave/browser/extensions/growser_chrome_registry_key.h"

namespace extensions {

// growser#512: Growser's own key, then the ids that only Google Chrome's key
// lists, tagged. ExternalProviderImpl keeps a tagged entry only for an
// extension already installed from it, so nothing new comes from that key
// and nothing installed before is dropped.
base::DictValue ExternalRegistryLoader::LoadPrefsOnBlockingThread() {
  base::DictValue prefs = GrowserLoadPrefsFromKey(kRegistryExtensions);
  base::DictValue chrome_key_prefs =
      GrowserLoadPrefsFromKey(L"Software\\Google\\Chrome\\Extensions");
  for (auto [id, entry] : chrome_key_prefs) {
    if (prefs.contains(id) || !entry.is_dict()) {
      continue;
    }
    entry.GetDict().Set(growser::kFromChromeRegistryKey, true);
    prefs.Set(id, std::move(entry));
  }
  return prefs;
}

}  // namespace extensions
