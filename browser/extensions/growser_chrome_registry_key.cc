/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/growser_chrome_registry_key.h"

#include <string>
#include <vector>

#include "chrome/browser/extensions/external_provider_impl.h"
#include "components/prefs/pref_service.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"

namespace growser {

void KeepInstalledFromChromeKey(
    base::DictValue& prefs,
    content::BrowserContext* context,
    extensions::mojom::ManifestLocation crx_location,
    extensions::mojom::ManifestLocation download_location) {
  // Only the Windows registry provider reads Google Chrome's key.
  if (crx_location != extensions::mojom::ManifestLocation::kExternalRegistry) {
    return;
  }
  const auto* registry = extensions::ExtensionRegistry::Get(context);
  auto* extension_prefs = extensions::ExtensionPrefs::Get(context);
  PrefService* profile_prefs = user_prefs::UserPrefs::Get(context);
  const bool migrated =
      profile_prefs->GetBoolean(kChromeKeyProvenanceRecordedPref);
  std::vector<std::string> dropped;
  for (auto [id, entry] : prefs) {
    base::DictValue* dict = entry.GetIfDict();
    if (!dict) {
      continue;
    }
    const bool tagged = dict->Remove(kFromChromeRegistryKey);
    const bool also_in_chrome_key = dict->Remove(kAlsoInChromeRegistryKey);
    // The location the entry would install the extension at, as
    // ExternalProviderImpl::HasExtensionWithLocation() reads it.
    const extensions::mojom::ManifestLocation location =
        dict->contains(extensions::ExternalProviderImpl::kExternalUpdateUrl)
            ? download_location
            : crx_location;
    const extensions::Extension* installed =
        registry->GetInstalledExtension(id);
    if (!installed || installed->location() != location) {
      if (tagged) {
        dropped.push_back(id);
      }
      continue;
    }
    // growser#519: which key installed it, recorded the first time it is seen
    // installed. An extension installed before this was recorded at all may
    // have come from Google Chrome's key if that key lists it, and it stays
    // as it did. One installed since came from Growser's key, because Google
    // Chrome's key installs nothing new, and that key cannot claim it later.
    bool from_chrome_key = false;
    if (!extension_prefs->ReadPrefAsBoolean(id, kInstalledFromChromeKeyPref,
                                            &from_chrome_key)) {
      from_chrome_key = !migrated && (tagged || also_in_chrome_key);
      extension_prefs->UpdateExtensionPref(id, kInstalledFromChromeKeyPref,
                                           base::Value(from_chrome_key));
    }
    if (tagged && !from_chrome_key) {
      dropped.push_back(id);
    }
  }
  for (const std::string& id : dropped) {
    prefs.Remove(id);
  }
  profile_prefs->SetBoolean(kChromeKeyProvenanceRecordedPref, true);
}

}  // namespace growser
