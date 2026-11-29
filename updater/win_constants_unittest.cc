/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "chrome/updater/win/win_constants.h"

#include <string_view>

#include "testing/gtest/include/gtest/gtest.h"

namespace updater {

// These values must match our Omaha 3 fork so that Omaha 4 can shut down, take
// over from, and clean up Omaha 3.
// Growser-424: Growser has no Omaha 3, and Brave's values would point our
// updater at Brave's. Ours must differ from every one of them.
TEST(BraveWinConstantsTest, MatchOmaha3) {
  EXPECT_NE(std::wstring_view(kShutdownEvent),  // Growser-424
            L"{4613C8D6-D26E-4F10-B494-72CFF6F0BF0B}");
  EXPECT_NE(std::wstring_view(kLegacyExeName), L"BraveUpdate.exe");  // Growser-424
  EXPECT_NE(std::wstring_view(kLegacyServiceNamePrefix), L"brave");  // Growser-424
  EXPECT_NE(std::wstring_view(kLegacyServiceDisplayNamePrefix),  // Growser-424
            L"Brave Update Service");
  EXPECT_NE(std::wstring_view(kLegacyRunValuePrefix), L"BraveSoftware Update");  // Growser-424
  EXPECT_NE(std::wstring_view(kLegacyTaskNamePrefixSystem),  // Growser-424
            L"BraveSoftwareUpdateTaskMachine");
  EXPECT_NE(std::wstring_view(kLegacyTaskNamePrefixUser),  // Growser-424
            L"BraveSoftwareUpdateTaskUser");
  EXPECT_NE(std::wstring_view(kLegacyGoogleUpdateAppID),  // Growser-424
            L"{B131C935-9BE6-41DA-9599-1F776BEB8019}");
}

}  // namespace updater
