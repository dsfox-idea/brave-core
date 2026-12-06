/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/constants/pref_names.h"
#include "build/build_config.h"
#include "chrome/test/base/testing_profile.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_task_environment.h"
#include "testing/gtest/include/gtest/gtest.h"

// growser: the prefs as a real profile registers them. Cookie encryption is
// opt-in only on macOS, where the first navigation would wait on the login
// keychain; everywhere else cookies are encrypted from the start
// (growser#451).
class GrowserCookieEncryptionPrefsTest : public testing::Test {
 protected:
  content::BrowserTaskEnvironment task_environment_;
  TestingProfile profile_;
};

TEST_F(GrowserCookieEncryptionPrefsTest, EncryptionOptInOnlyOnMac) {
  const PrefService* prefs = profile_.GetPrefs();
#if BUILDFLAG(IS_MAC)
  EXPECT_FALSE(prefs->GetBoolean(kGrowserCookieEncryptionEnabled));
#else
  EXPECT_TRUE(prefs->GetBoolean(kGrowserCookieEncryptionEnabled));
#endif
  EXPECT_TRUE(prefs->FindPreference(kGrowserCookieEncryptionEnabled)
                  ->IsDefaultValue());
}

// A choice the user stored wins over the default.
TEST_F(GrowserCookieEncryptionPrefsTest, StoredChoiceWins) {
  PrefService* prefs = profile_.GetPrefs();
  prefs->SetBoolean(kGrowserCookieEncryptionEnabled, false);
  EXPECT_FALSE(prefs->GetBoolean(kGrowserCookieEncryptionEnabled));
  prefs->SetBoolean(kGrowserCookieEncryptionEnabled, true);
  EXPECT_TRUE(prefs->GetBoolean(kGrowserCookieEncryptionEnabled));
}

TEST_F(GrowserCookieEncryptionPrefsTest, PromoNotDismissedByDefault) {
  EXPECT_FALSE(
      profile_.GetPrefs()->GetBoolean(kGrowserCookieEncryptionPromoDismissed));
}
