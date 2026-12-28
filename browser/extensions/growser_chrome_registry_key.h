/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_EXTENSIONS_GROWSER_CHROME_REGISTRY_KEY_H_
#define BRAVE_BROWSER_EXTENSIONS_GROWSER_CHROME_REGISTRY_KEY_H_

#include "base/values.h"
#include "extensions/common/mojom/manifest.mojom-shared.h"

namespace extensions {
class ExtensionRegistry;
}  // namespace extensions

namespace growser {

// growser#512: marks an external extension entry that comes from Google
// Chrome's registry key rather than Growser's.
inline constexpr char kFromChromeRegistryKey[] = "growser_from_chrome_key";

// Keeps a tagged entry only for an extension already installed where the
// entry would install it (`crx_location` for a crx file,
// `download_location` for an update URL), so extensions accepted from
// Google Chrome's key before stay and that key installs nothing new. Drops
// the tag from what it keeps.
void KeepInstalledFromChromeKey(
    base::DictValue& prefs,
    const extensions::ExtensionRegistry* registry,
    extensions::mojom::ManifestLocation crx_location,
    extensions::mojom::ManifestLocation download_location);

}  // namespace growser

#endif  // BRAVE_BROWSER_EXTENSIONS_GROWSER_CHROME_REGISTRY_KEY_H_
