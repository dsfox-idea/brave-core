/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "chrome/browser/extensions/component_extensions_allowlist/allowlist.h"

#include "chrome/common/extensions/extension_constants.h"
#include "components/grit/brave_components_resources.h"
#include "extensions/buildflags/buildflags.h"
#include "extensions/common/constants.h"

#if BUILDFLAG(ENABLE_EXTENSIONS)
// Growser-503
#include "brave/components/brave_extension/buildflags/buildflags.h"
#include "brave/components/growser_webstore/grit/growser_webstore.h"
#include "brave/components/growser_webstore/growser_webstore.h"
#if BUILDFLAG(ENABLE_BRAVE_EXTENSION)
#include "brave/components/brave_extension/grit/brave_extension.h"
#endif
// Growser-212
#include "brave/components/webharvester/grit/webharvester.h"
#include "brave/components/webharvester/webharvester.h"
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)

namespace extensions {

namespace {

bool IsComponentExtensionAllowlistedBraveImpl(const std::string& extension_id) {
  // Growser-212: webharvester. This allowlist is a real control - a
  // component extension is granted everything it declares with no prompt -
  // so being on it is deliberate, and it is only half the decision: the
  // other half is the pref in BraveComponentLoader, which is false by
  // default. Allowlisted means "may be loaded", not "is loaded".
  const char* const kAllowed[] = {
#if BUILDFLAG(ENABLE_BRAVE_EXTENSION)  // Growser-503
      brave_extension_id,
#endif
      growser_webstore::kExtensionId,  // Growser-503
      webharvester::kExtensionId};

  for (const auto* id : kAllowed) {
    if (extension_id == id) {
      return true;
    }
  }

  return false;
}

bool IsComponentExtensionDenylistedBraveImpl(const std::string& extension_id) {
  const char* const kDenied[] = {extension_misc::kGlicExtensionId};

  for (const auto* id : kDenied) {
    if (extension_id == id) {
      return true;
    }
  }

  return false;
}

bool IsComponentExtensionAllowlistedBraveImpl(int manifest_resource_id) {
#if BUILDFLAG(ENABLE_EXTENSIONS)
  switch (manifest_resource_id) {
    // Please keep the list in alphabetical order.
#if BUILDFLAG(ENABLE_BRAVE_EXTENSION)  // Growser-503
    case IDR_BRAVE_EXTENSION:
      return true;
#endif
    case IDR_GROWSER_WEBSTORE_MANIFEST:  // Growser-503
      return true;
    case IDR_WEBHARVESTER_MANIFEST:  // Growser-212
      return true;
  }
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)

  return false;
}

}  // namespace

}  // namespace extensions

#include <chrome/browser/extensions/component_extensions_allowlist/allowlist.cc>
