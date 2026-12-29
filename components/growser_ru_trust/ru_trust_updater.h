/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_RU_TRUST_RU_TRUST_UPDATER_H_
#define BRAVE_COMPONENTS_GROWSER_RU_TRUST_RU_TRUST_UPDATER_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"

class PrefRegistrySimple;
class PrefService;

namespace network {
class SharedURLLoaderFactory;
class SimpleURLLoader;
}  // namespace network

namespace growser_ru_trust {

// Where the fetched list is kept. Local state, not a profile pref: the list
// is a property of the installation, not of who is browsing.
extern const char kRuTrustDomainsPref[];
extern const char kRuTrustVersionPref[];
// growser#452: domains the signed payload withdraws, bundled ones included.
extern const char kRuTrustWithdrawnPref[];
// growser#500: whether the Russian national CA is trusted for the listed
// sites ("Browser protection" in settings). Off on desktop; on Android, which
// has no such setting, it stays on. Read at start-up, like the list.
extern const char kRuTrustEnabledPref[];
// growser#515: set by a run with the switch off, cleared by a verified fetch.
// While the switch is off nothing is fetched, so the first run after turning
// it on must not build the anchors from what may be months old.
extern const char kRuTrustListStalePref[];

// growser (#95): keeps the Russian CA domain allowlist current between
// releases.
//
// The build carries a list generated from CT logs, and it is exactly as old as
// the build. A site that moves to that root afterwards fails to open, and the
// user cannot tell that from an attack. This fetches a newer list, signed on
// the release machine, and keeps it in local state.
//
// Three things it deliberately does NOT do:
//   - trust an unsigned payload. The signature is checked against the key
//     below, which is compiled in; a server we run is not a reason to skip it,
//     because the payload decides what a state-controlled CA may vouch for.
//   - shrink the list by omission. What arrives is merged with what the build
//     carries, so a truncated payload can only ever ADD domains, never remove
//     the ones a user already relies on. A domain goes away only when the
//     signed payload names it under "removed" (growser#452).
//   - apply mid-session. The fetched list is read when profile prefs are
//     registered, so it takes effect on the next start. Rewriting certificate
//     trust under a running network context buys a day and costs a class of
//     bug we would rather not own. The one exception is growser#515: a run
//     that starts with a list not refreshed since the switch was off trusts
//     the root nowhere until its first fetch, and then once, through
//     SetOnAnchorsReady().
class RuTrustUpdater {
 public:
  RuTrustUpdater(PrefService* local_state,
                 scoped_refptr<network::SharedURLLoaderFactory> loader);
  RuTrustUpdater(const RuTrustUpdater&) = delete;
  RuTrustUpdater& operator=(const RuTrustUpdater&) = delete;
  ~RuTrustUpdater();

  static void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

  // Fetches now and then once a day; nothing while the switch was off at
  // start-up, so a browser that does not trust the CA does not ask for its
  // list.
  void Start();

  // growser#508: takes kRuTrustEnabledPref once per run. The browser calls it
  // before the first profile registers its prefs, so every profile of the run,
  // the updater and the settings page see one value. growser#515: a run with
  // the switch off marks the list stale.
  static void SnapshotAtStartup(PrefService* local_state);

  // kRuTrustEnabledPref as SnapshotAtStartup() found it: what this run trusts,
  // so settings offer a restart only while the switch differs from it.
  static bool EnabledAtStartup();

  // growser#515: whether the anchors are in force now - the switch was on at
  // start-up and the list was not stale, or this run has fetched it since.
  static bool AnchorsActive();

  // growser#515: run once, when the first fetch of a run that started with a
  // stale list makes the anchors active. The browser hands the new pref
  // default to the profiles already open.
  void SetOnAnchorsReady(base::OnceClosure callback);

  // Verifies a payload the way Start() does. Exposed for tests, which is the
  // only way to check the rejection paths without a server.
  static bool VerifyForTesting(const std::string& payload,
                               const std::string& signature_base64);

  // Stores a payload whose signature has already been checked; false when it
  // is refused. Exposed for tests of what reaches local state.
  static bool StoreVerifiedForTesting(PrefService* local_state,
                                      const std::string& payload);

  // What a fetch does with a payload whose signature verified. Exposed for
  // tests: payloads other than the one fixture cannot be signed here.
  void ApplyVerifiedForTesting(const std::string& payload) {
    ApplyVerified(payload);
  }

 private:
  void Fetch();
  void StartTimer();
  void OnFetched(std::optional<std::string> body);
  void ApplyVerified(std::string_view body);

  raw_ptr<PrefService> local_state_;
  scoped_refptr<network::SharedURLLoaderFactory> loader_factory_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  base::RepeatingTimer timer_;
  base::OnceClosure on_anchors_ready_;
  base::WeakPtrFactory<RuTrustUpdater> weak_factory_{this};
};

}  // namespace growser_ru_trust

#endif  // BRAVE_COMPONENTS_GROWSER_RU_TRUST_RU_TRUST_UPDATER_H_
