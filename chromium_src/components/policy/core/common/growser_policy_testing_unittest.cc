/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#456: policy testing runs on the local test policy provider, which a
// build without external policy never creates (#358). Its gate must say no on
// every channel: growser://policy/test crashed the browser wherever it said
// yes (the default channel, canary, dev; beta on iOS).

#include "brave/components/growser_policy/buildflags/buildflags.h"
#include "components/policy/core/common/policy_utils.h"
#include "components/version_info/channel.h"
#include "testing/gtest/include/gtest/gtest.h"

#if !BUILDFLAG(GROWSER_ENABLE_EXTERNAL_POLICY)
TEST(GrowserPolicyTestingTest, OffOnEveryChannel) {
  for (version_info::Channel channel :
       {version_info::Channel::UNKNOWN, version_info::Channel::CANARY,
        version_info::Channel::DEV, version_info::Channel::BETA,
        version_info::Channel::STABLE}) {
    EXPECT_FALSE(policy::utils::IsPolicyTestingEnabled(nullptr, channel))
        << "channel " << static_cast<int>(channel);
  }
}
#endif
