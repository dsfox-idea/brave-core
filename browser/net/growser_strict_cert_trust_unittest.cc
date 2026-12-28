/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#500: roots installed in the system are not trusted unless the
// setting or the CAPlatformIntegrationEnabled policy turns them on. Read where
// the network context takes it from.

#include <memory>

#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/net/profile_network_context_service.h"
#include "chrome/common/pref_names.h"
#include "chrome/test/base/testing_profile.h"
#include "components/sync_preferences/testing_pref_service_syncable.h"
#include "components/variations/scoped_variations_ids_provider.h"
#include "content/public/test/browser_task_environment.h"
#include "testing/gtest/include/gtest/gtest.h"

#if !BUILDFLAG(IS_ANDROID)

namespace {

bool IncludesSystemRoots(TestingProfile* profile) {
  ProfileNetworkContextService service(profile);
  return service.GetCertificatePolicyForView()
      .certificate_policies->include_system_trust_store;
}

}  // namespace

TEST(GrowserStrictCertTrustTest, SystemRootsAreOffUntilTurnedOn) {
  content::BrowserTaskEnvironment task_environment;
  variations::test::ScopedVariationsIdsProvider variations_ids_provider{
      variations::VariationsIdsProvider::Mode::kUseSignedInState};
  std::unique_ptr<TestingProfile> profile = TestingProfile::Builder().Build();

  EXPECT_FALSE(IncludesSystemRoots(profile.get()));

  profile->GetPrefs()->SetBoolean(prefs::kCAPlatformIntegrationEnabled, true);
  EXPECT_TRUE(IncludesSystemRoots(profile.get()));

  profile->GetTestingPrefService()->SetManagedPref(
      prefs::kCAPlatformIntegrationEnabled,
      std::make_unique<base::Value>(false));
  EXPECT_FALSE(IncludesSystemRoots(profile.get()));
}

#endif  // !BUILDFLAG(IS_ANDROID)
