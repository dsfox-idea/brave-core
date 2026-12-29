/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_WEBSTORE_GROWSER_WEBSTORE_H_
#define BRAVE_COMPONENTS_GROWSER_WEBSTORE_GROWSER_WEBSTORE_H_

// growser#503: a component extension that only names this browser on the
// Chrome Web Store buttons (#366). It replaces that one job of brave_extension,
// which is compiled out: no permissions, no background, a content script on
// the Web Store's own pages.

namespace growser_webstore {

// Fixed by the "key" in manifest.json: sha256 of the DER public key, first 16
// bytes, each nibble mapped 0-15 to a-p.
inline constexpr char kExtensionId[] = "kgkafmilnldecheffgfleofgmdlhalcj";

// The extension's root as the resource manager serves it. Must equal the
// resource_path prefix in resources.grd.
inline constexpr char kExtensionRoot[] = "growser_webstore";

}  // namespace growser_webstore

#endif  // BRAVE_COMPONENTS_GROWSER_WEBSTORE_GROWSER_WEBSTORE_H_
