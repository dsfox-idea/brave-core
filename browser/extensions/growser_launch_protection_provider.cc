/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/growser_launch_protection_provider.h"

#include "brave/browser/growser_main_profile_switch_gate.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest.h"

namespace extensions {

std::string GrowserLaunchProtectionProvider::GetDebugPolicyProviderName()
    const {
  return "Growser launch protection";
}

bool GrowserLaunchProtectionProvider::MustRemainDisabled(
    const Extension* extension,
    disable_reason::DisableReason* reason) const {
  if (!growser::StrictLaunchProtectionAtStartup() ||
      !Manifest::IsUnpackedLocation(extension->location())) {
    return false;
  }
  if (reason) {
    *reason = disable_reason::DISABLE_UNSUPPORTED_DEVELOPER_EXTENSION;
  }
  return true;
}

}  // namespace extensions
