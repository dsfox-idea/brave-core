/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <chrome/browser/extensions/external_registry_loader_win.cc>

#include <tuple>

#include "brave/browser/extensions/growser_chrome_registry_key.h"

namespace extensions {

namespace {
constexpr wchar_t kGrowserChromeKey[] = L"Software\\Google\\Chrome\\Extensions";
}  // namespace

// growser#518: the upstream watch above, for Google Chrome's key. Opened,
// never created: the browser writes nothing into Google's namespace, and a
// key that is not there has no entries to lose.
void ExternalRegistryLoader::GrowserWatchChromeKeys() {
  for (auto [root, key, access] :
       {std::tuple(HKEY_LOCAL_MACHINE, &growser_chrome_hklm_key_,
                   KEY_NOTIFY | KEY_WOW64_32KEY),
        std::tuple(HKEY_CURRENT_USER, &growser_chrome_hkcu_key_,
                   KEY_NOTIFY)}) {
    if (key->Open(root, kGrowserChromeKey, access) == ERROR_SUCCESS) {
      key->StartWatching(
          base::BindOnce(&ExternalRegistryLoader::OnRegistryKeyChanged,
                         base::Unretained(this), base::Unretained(key)));
    }
  }
}

// growser#512: Growser's own key, then the ids that only Google Chrome's key
// lists, tagged. ExternalProviderImpl keeps a tagged entry only for an
// extension already installed from it, so nothing new comes from that key
// and nothing installed before is dropped.
base::DictValue ExternalRegistryLoader::LoadPrefsOnBlockingThread() {
  base::DictValue prefs = GrowserLoadPrefsFromKey(kRegistryExtensions);
  base::DictValue chrome_key_prefs =
      GrowserLoadPrefsFromKey(kGrowserChromeKey);
  for (auto [id, entry] : chrome_key_prefs) {
    if (base::DictValue* ours = prefs.FindDict(id)) {
      ours->Set(growser::kAlsoInChromeRegistryKey, true);  // growser#519
      continue;
    }
    if (!entry.is_dict()) {
      continue;
    }
    entry.GetDict().Set(growser::kFromChromeRegistryKey, true);
    prefs.Set(id, std::move(entry));
  }
  return prefs;
}

}  // namespace extensions
