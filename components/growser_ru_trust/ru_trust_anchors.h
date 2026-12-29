/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_RU_TRUST_RU_TRUST_ANCHORS_H_
#define BRAVE_COMPONENTS_GROWSER_RU_TRUST_RU_TRUST_ANCHORS_H_

#include <string_view>

#include "base/values.h"

class PrefService;

namespace growser_ru_trust {

// The default value of the kCACertificatesWithConstraints pref: the Russian
// Ministry of Digital Development root ("Russian Trusted Root CA"), trusted
// only for an allowlist of domains. Outside that list the root vouches for
// nothing, so it cannot be used to impersonate an arbitrary site (growser#36).
//
// The shape is the one the CACertificatesWithConstraints enterprise policy
// uses:
// [{"certificate": <base64 DER>, "constraints": {"permitted_dns_names": [...]}}]
// growser (#95): `extra_domains` are the ones fetched from our backend
// since the build. They are added to the bundled list, never substituted
// for it - a truncated or hostile payload can only widen what already
// works, never take away a domain the user relies on.
// growser#452: `withdrawn_domains` come from the same signed payload, under
// their own key, and are removed from both lists. Taking a domain away needs a
// payload that names it; a short or empty one still removes nothing.
// growser#526: an empty list when no name is left.
base::ListValue GetTrustAnchorsPrefDefault(
    const base::ListValue* extra_domains = nullptr,
    const base::ListValue* withdrawn_domains = nullptr);

// growser#500: the same from local state, with the fetched halves there; an
// empty list - the root trusted nowhere - while RuTrustUpdater::AnchorsActive()
// is false (growser#508, #515) or there is no local state.
base::ListValue GetTrustAnchorsPrefDefault(const PrefService* local_state);

// Whether |host| is a listed domain or under one: what the name constraints
// above let the root vouch for.
bool IsListedHost(std::string_view host,
                  const base::ListValue* extra_domains,
                  const base::ListValue* withdrawn_domains);

}  // namespace growser_ru_trust

#endif  // BRAVE_COMPONENTS_GROWSER_RU_TRUST_RU_TRUST_ANCHORS_H_
