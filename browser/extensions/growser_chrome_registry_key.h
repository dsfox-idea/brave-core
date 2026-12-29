/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_EXTENSIONS_GROWSER_CHROME_REGISTRY_KEY_H_
#define BRAVE_BROWSER_EXTENSIONS_GROWSER_CHROME_REGISTRY_KEY_H_

#include "base/values.h"
#include "extensions/common/mojom/manifest.mojom-shared.h"

namespace content {
class BrowserContext;
}  // namespace content

namespace growser {

// growser#512: marks an external extension entry that comes from Google
// Chrome's registry key rather than Growser's.
inline constexpr char kFromChromeRegistryKey[] = "growser_from_chrome_key";

// growser#519: marks a Growser key entry that Google Chrome's key lists too.
inline constexpr char kAlsoInChromeRegistryKey[] = "growser_also_in_chrome_key";

// growser#519: an extension pref, set the first time an extension of the
// registry provider is seen installed: whether Google Chrome's key installed
// it.
inline constexpr char kInstalledFromChromeKeyPref[] =
    "growser_installed_from_chrome_key";

// growser#519: a profile pref, set once the registry provider has recorded
// what was installed before kInstalledFromChromeKeyPref existed.
inline constexpr char kChromeKeyProvenanceRecordedPref[] =
    "growser.extensions.chrome_key_provenance_recorded";

// Keeps a tagged entry only for an extension already installed where the
// entry would install it (`crx_location` for a crx file,
// `download_location` for an update URL) and installed from Google Chrome's
// key, so extensions accepted from that key before stay and it installs
// nothing new and claims nothing Growser's key installed. Drops the tag from
// what it keeps.
void KeepInstalledFromChromeKey(
    base::DictValue& prefs,
    content::BrowserContext* context,
    extensions::mojom::ManifestLocation crx_location,
    extensions::mojom::ManifestLocation download_location);

}  // namespace growser

#endif  // BRAVE_BROWSER_EXTENSIONS_GROWSER_CHROME_REGISTRY_KEY_H_
