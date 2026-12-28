/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/growser_chrome_registry_key.h"

#include <string>
#include <vector>

#include "chrome/browser/extensions/external_provider_impl.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"

namespace growser {

void KeepInstalledFromChromeKey(
    base::DictValue& prefs,
    const extensions::ExtensionRegistry* registry,
    extensions::mojom::ManifestLocation crx_location,
    extensions::mojom::ManifestLocation download_location) {
  std::vector<std::string> dropped;
  for (auto [id, entry] : prefs) {
    base::DictValue* dict = entry.GetIfDict();
    if (!dict || !dict->Remove(kFromChromeRegistryKey)) {
      continue;
    }
    // The location the entry would install the extension at, as
    // ExternalProviderImpl::HasExtensionWithLocation() reads it.
    const extensions::mojom::ManifestLocation location =
        dict->contains(extensions::ExternalProviderImpl::kExternalUpdateUrl)
            ? download_location
            : crx_location;
    const extensions::Extension* installed =
        registry ? registry->GetInstalledExtension(id) : nullptr;
    if (!installed || installed->location() != location) {
      dropped.push_back(id);
    }
  }
  for (const std::string& id : dropped) {
    prefs.Remove(id);
  }
}

}  // namespace growser
