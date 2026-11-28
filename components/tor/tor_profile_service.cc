/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/components/tor/tor_profile_service.h"

#include "base/time/time.h"
#include "brave/components/tor/pref_names.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"

namespace tor {

namespace {

// Restricted .onion requests to Tor windows. Removed 10/2026.
constexpr char kObsoleteOnionOnlyInTorWindows[] =
    "tor.onion_only_in_tor_windows";

}  // namespace

TorProfileService::TorProfileService() = default;

TorProfileService::~TorProfileService() = default;

// static
void TorProfileService::RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  // growser (#78): Tor is off by default. The Tor client itself arrives as a
  // component, and our component updater gets 403 from Brave for want of a
  // service key, so Tor cannot run in this browser at all. Disabling the
  // commands and hiding the settings section was not enough - "open link in
  // Tor window" survived in the page context menu, which is gated on this
  // pref rather than on the commands. This is Brave's own switch (the
  // TorDisabled policy sets the same pref), so every surface that asks
  // IsTorDisabled() is closed at once, including any we did not enumerate.
  // Growser-157: Tor is on again where a client can actually arrive. growser#78
  // turned it off because the client is a component and Brave's server answers
  // a fork 403; we publish our own now (scripts/make-tor-component.py,
  // deploy/growser-backend). Growser-163: macOS has its package too - a client
  // and a transports component with a key pair of their own, served from
  // backend.growser.org and verified from this machine. Growser-202: and now
  // Linux, the last one, so the condition is gone rather than lengthened -
  // every platform we ship has a client of its own to install.
  registry->RegisterBooleanPref(prefs::kTorDisabled, false);
  registry->RegisterDictionaryPref(prefs::kBridgesConfig);
  registry->RegisterTimePref(prefs::kBuiltinBridgesRequestTime, base::Time());
}

// static
void TorProfileService::RegisterProfilePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(prefs::kAutoOnionRedirect, false);
}

// static
void TorProfileService::RegisterProfilePrefsForMigration(
    PrefRegistrySimple* registry) {
  // Added 10/2026
  registry->RegisterBooleanPref(kObsoleteOnionOnlyInTorWindows, true);
}

// static
void TorProfileService::MigrateObsoleteProfilePrefs(PrefService* prefs) {
  // Added 10/2026
  prefs->ClearPref(kObsoleteOnionOnlyInTorWindows);
}

}  // namespace tor
