/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/growser_ru_trust_profiles.h"

#include <memory>

#include "brave/components/growser_ru_trust/ru_trust_updater.h"
#include "chrome/common/pref_names.h"
#include "chrome/test/base/testing_profile.h"
#include "components/prefs/testing_pref_service.h"
#include "content/public/test/browser_task_environment.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser_ru_trust {

// growser#515: a profile created while the run waited for its list, but
// loaded only after the list arrived, is not among the loaded profiles at
// that moment; the profile manager's word that it has loaded hands it the
// anchors.
TEST(GrowserRuTrustProfilesTest, AProfileLoadedLaterGetsTheAnchors) {
  content::BrowserTaskEnvironment task_environment;
  TestingPrefServiceSimple local_state;
  RuTrustUpdater::RegisterLocalStatePrefs(local_state.registry());
  local_state.SetBoolean(kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(&local_state);
  local_state.SetBoolean(kRuTrustEnabledPref, true);
  RuTrustUpdater::SnapshotAtStartup(&local_state);

  std::unique_ptr<TestingProfile> profile = TestingProfile::Builder().Build();
  ASSERT_TRUE(profile->GetPrefs()
                  ->GetList(prefs::kCACertificatesWithConstraints)
                  .empty());

  RuTrustUpdater updater(&local_state, nullptr);
  updater.ApplyVerifiedForTesting(R"({"version": 1, "domains": ["a.ru"]})");
  ASSERT_TRUE(RuTrustUpdater::AnchorsActive());

  AnchorsForProfiles anchors(&local_state);
  anchors.OnProfileAdded(profile.get());
  EXPECT_FALSE(profile->GetPrefs()
                   ->GetList(prefs::kCACertificatesWithConstraints)
                   .empty());

  // The next test starts from a run with the switch off.
  local_state.SetBoolean(kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(&local_state);
}

}  // namespace growser_ru_trust
