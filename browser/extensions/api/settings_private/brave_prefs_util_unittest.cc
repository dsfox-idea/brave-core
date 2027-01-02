/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/api/settings_private/brave_prefs_util.h"

#include "base/values.h"
#include "brave/common/pref_names.h"
#include "brave/components/growser_ru_trust/ru_trust_updater.h"
#include "brave/components/ntp_background_images/common/pref_names.h"
#include "brave/components/sidebar/browser/pref_names.h"
#include "brave/components/webharvester/webharvester.h"
#include "build/build_config.h"
#include "chrome/common/pref_names.h"
#include "chrome/test/base/testing_profile.h"
#include "content/public/test/browser_task_environment.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace extensions {

// A settings row binds a control to a pref by name, and settingsPrivate serves
// only the prefs on this list. A row bound to a pref that is missing here reads
// as "off" whatever the pref says and does nothing when clicked - with no error
// anywhere. That shipped once (growser#140, caught by looking at the page), so
// the sidebar's rows are pinned here.
class BravePrefsUtilTest : public testing::Test {
 protected:
  content::BrowserTaskEnvironment task_environment_;
  TestingProfile profile_;
};

TEST_F(BravePrefsUtilTest, SidebarSettingsRowsAreReachableFromSettings) {
  BravePrefsUtil prefs_util(&profile_);
  const auto& allowlist = prefs_util.GetAllowlistedKeys();

  EXPECT_TRUE(allowlist.contains(sidebar::kSidebarShowOption));
  EXPECT_TRUE(allowlist.contains(sidebar::kSidebarShowPinnedTabs));
}

// The new tab page's background toggle (growser#392) is bound by name too.
TEST_F(BravePrefsUtilTest, NewTabBackgroundRowIsReachableFromSettings) {
  BravePrefsUtil prefs_util(&profile_);
  EXPECT_TRUE(prefs_util.GetAllowlistedKeys().contains(
      ntp_background_images::prefs::kNewTabPageShowBackgroundImage));
}

// brave-core#6: the Extensions page withdraws webharvester consent by name.
TEST_F(BravePrefsUtilTest, WebharvesterConsentRowIsReachableFromSettings) {
  BravePrefsUtil prefs_util(&profile_);
  EXPECT_TRUE(prefs_util.GetAllowlistedKeys().contains(
      webharvester::kConsentPref));
}

#if BUILDFLAG(IS_MAC)
// Growser-gh115: the System page's "Update the browser" row.
TEST_F(BravePrefsUtilTest, UpdatesRowIsReachableFromSettings) {
  BravePrefsUtil prefs_util(&profile_);
  EXPECT_TRUE(
      prefs_util.GetAllowlistedKeys().contains(kGrowserUpdatesEnabled));
}
#endif

// growser#499: Privacy and security > Browser protection (local state).
TEST_F(BravePrefsUtilTest, StrictLaunchProtectionRowIsReachableFromSettings) {
  BravePrefsUtil prefs_util(&profile_);
  EXPECT_TRUE(
      prefs_util.GetAllowlistedKeys().contains(kGrowserStrictLaunchProtection));
}

// growser#500: the certificate trust rows of the same section.
TEST_F(BravePrefsUtilTest, CertificateTrustRowsAreReachableFromSettings) {
  BravePrefsUtil prefs_util(&profile_);
  EXPECT_TRUE(prefs_util.GetAllowlistedKeys().contains(
      prefs::kCAPlatformIntegrationEnabled));
  EXPECT_TRUE(prefs_util.GetAllowlistedKeys().contains(
      growser_ru_trust::kRuTrustEnabledPref));
}

// growser#501: and the row that confirms extension installs.
TEST_F(BravePrefsUtilTest, ConfirmExtensionInstallsRowIsReachableFromSettings) {
  BravePrefsUtil prefs_util(&profile_);
  EXPECT_TRUE(prefs_util.GetAllowlistedKeys().contains(
      kGrowserConfirmExtensionInstalls));
}

// growser#502: and the row that encrypts site data and history.
TEST_F(BravePrefsUtilTest, EncryptStorageRowIsReachableFromSettings) {
  BravePrefsUtil prefs_util(&profile_);
  EXPECT_TRUE(prefs_util.GetAllowlistedKeys().contains(kGrowserEncryptStorage));
}

// growser#501: the page reads it, but only Settings' handler, which asks the
// OS first, may turn it off; a write through settingsPrivate is refused.
TEST_F(BravePrefsUtilTest, ConfirmExtensionInstallsIsReadOnlyForTheApi) {
  BravePrefsUtil prefs_util(&profile_);
  EXPECT_TRUE(prefs_util.GetPref(kGrowserConfirmExtensionInstalls));
  const base::Value off(false);
  EXPECT_EQ(prefs_util.SetPref(kGrowserConfirmExtensionInstalls, &off),
            settings_private::SetPrefResult::PREF_NOT_MODIFIABLE);
}

}  // namespace extensions
