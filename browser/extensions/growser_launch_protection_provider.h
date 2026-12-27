/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_EXTENSIONS_GROWSER_LAUNCH_PROTECTION_PROVIDER_H_
#define BRAVE_BROWSER_EXTENSIONS_GROWSER_LAUNCH_PROTECTION_PROVIDER_H_

#include <string>

#include "extensions/browser/management_policy.h"

namespace extensions {

// growser#499: with strict launch protection on, unpacked extensions and those
// from the command line stay disabled, for the reason Chromium gives them
// without developer mode.
class GrowserLaunchProtectionProvider : public ManagementPolicy::Provider {
 public:
  GrowserLaunchProtectionProvider() = default;
  GrowserLaunchProtectionProvider(const GrowserLaunchProtectionProvider&) =
      delete;
  GrowserLaunchProtectionProvider& operator=(
      const GrowserLaunchProtectionProvider&) = delete;
  ~GrowserLaunchProtectionProvider() override = default;

  std::string GetDebugPolicyProviderName() const override;
  bool MustRemainDisabled(const Extension* extension,
                          disable_reason::DisableReason* reason) const override;
};

}  // namespace extensions

#endif  // BRAVE_BROWSER_EXTENSIONS_GROWSER_LAUNCH_PROTECTION_PROVIDER_H_
