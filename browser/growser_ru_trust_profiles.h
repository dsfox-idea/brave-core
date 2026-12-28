/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_GROWSER_RU_TRUST_PROFILES_H_
#define BRAVE_BROWSER_GROWSER_RU_TRUST_PROFILES_H_

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/profiles/profile_manager_observer.h"

class PrefService;
class Profile;

namespace growser_ru_trust {

// growser#515: hands the Russian CA anchors to the profiles of a run that
// started with a stale list, once its fetch makes them active. A profile
// registers the anchors as its pref default when it is created, so one
// created afterwards has them; one created before, loaded or still loading,
// gets them here. Its network context observes the pref. An off-the-record
// profile shares its parent's defaults.
class AnchorsForProfiles : public ProfileManagerObserver {
 public:
  explicit AnchorsForProfiles(PrefService* local_state);
  AnchorsForProfiles(const AnchorsForProfiles&) = delete;
  AnchorsForProfiles& operator=(const AnchorsForProfiles&) = delete;
  ~AnchorsForProfiles() override;

  // To the loaded profiles now, and to each profile that finishes loading.
  void Start(ProfileManager* profile_manager);

  // ProfileManagerObserver:
  void OnProfileAdded(Profile* profile) override;
  void OnProfileManagerDestroying() override;

 private:
  raw_ptr<PrefService> local_state_;
  base::ScopedObservation<ProfileManager, ProfileManagerObserver>
      observation_{this};
};

}  // namespace growser_ru_trust

#endif  // BRAVE_BROWSER_GROWSER_RU_TRUST_PROFILES_H_
