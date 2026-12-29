/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/growser_ru_trust_profiles.h"

#include "base/values.h"
#include "brave/components/growser_ru_trust/ru_trust_anchors.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"

namespace growser_ru_trust {

AnchorsForProfiles::AnchorsForProfiles(PrefService* local_state)
    : local_state_(local_state) {}

AnchorsForProfiles::~AnchorsForProfiles() = default;

void AnchorsForProfiles::Start(ProfileManager* profile_manager) {
  for (Profile* profile : profile_manager->GetLoadedProfiles()) {
    OnProfileAdded(profile);
  }
  observation_.Observe(profile_manager);
}

void AnchorsForProfiles::OnProfileAdded(Profile* profile) {
  profile->GetPrefs()->SetDefaultPrefValue(
      prefs::kCACertificatesWithConstraints,
      base::Value(GetTrustAnchorsPrefDefault(local_state_)));
}

void AnchorsForProfiles::OnProfileManagerDestroying() {
  observation_.Reset();
}

}  // namespace growser_ru_trust
