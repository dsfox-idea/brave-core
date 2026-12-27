/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/growser_launch_protection_provider.h"

#include "brave/browser/growser_launch_protection.h"
#include "extensions/common/extension_builder.h"
#include "extensions/common/mojom/manifest.mojom-shared.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace extensions {

namespace {

scoped_refptr<const Extension> ExtensionFrom(mojom::ManifestLocation location) {
  return ExtensionBuilder("test").SetLocation(location).Build();
}

class GrowserLaunchProtectionProviderTest : public testing::Test {
 protected:
  void TearDown() override {
    growser::SetStrictLaunchProtectionAtStartup(false);
  }

  GrowserLaunchProtectionProvider provider_;
};

TEST_F(GrowserLaunchProtectionProviderTest, StrictDisablesUnpacked) {
  growser::SetStrictLaunchProtectionAtStartup(true);
  for (auto location : {mojom::ManifestLocation::kUnpacked,
                        mojom::ManifestLocation::kCommandLine}) {
    disable_reason::DisableReason reason = disable_reason::DISABLE_NONE;
    EXPECT_TRUE(
        provider_.MustRemainDisabled(ExtensionFrom(location).get(), &reason));
    EXPECT_EQ(reason, disable_reason::DISABLE_BLOCKED_BY_POLICY);
  }
}

TEST_F(GrowserLaunchProtectionProviderTest, StrictKeepsInstalledExtensions) {
  growser::SetStrictLaunchProtectionAtStartup(true);
  for (auto location :
       {mojom::ManifestLocation::kInternal, mojom::ManifestLocation::kComponent,
        mojom::ManifestLocation::kExternalPolicyDownload}) {
    EXPECT_FALSE(
        provider_.MustRemainDisabled(ExtensionFrom(location).get(), nullptr));
  }
}

TEST_F(GrowserLaunchProtectionProviderTest, OffKeepsUnpacked) {
  EXPECT_FALSE(provider_.MustRemainDisabled(
      ExtensionFrom(mojom::ManifestLocation::kUnpacked).get(), nullptr));
}

}  // namespace

}  // namespace extensions
