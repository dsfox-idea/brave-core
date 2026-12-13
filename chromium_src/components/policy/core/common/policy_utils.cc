/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "components/policy/core/common/policy_utils.h"

#include "brave/components/growser_policy/buildflags/buildflags.h"

namespace policy::utils {
bool IsPolicyTestingEnabled_ChromiumImpl(PrefService* pref_service,
                                         version_info::Channel channel);
}  // namespace policy::utils

#define IsPolicyTestingEnabled IsPolicyTestingEnabled_ChromiumImpl
#include <components/policy/core/common/policy_utils.cc>  // IWYU pragma: export
#undef IsPolicyTestingEnabled

namespace policy::utils {

// growser#456: policy testing (growser://policy/test and its handlers) runs on
// the local test policy provider, which a build without external policy never
// creates (#358). Its page dereferenced that null provider and crashed.
bool IsPolicyTestingEnabled(PrefService* pref_service,
                            version_info::Channel channel) {
#if BUILDFLAG(GROWSER_ENABLE_EXTERNAL_POLICY)
  return IsPolicyTestingEnabled_ChromiumImpl(pref_service, channel);
#else
  return false;
#endif
}

}  // namespace policy::utils
