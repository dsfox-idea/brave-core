/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_snap/snap.h"

#include "base/scoped_environment_variable_override.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser {

TEST(GrowserSnapTest, NotInSnapWithoutTheVariable) {
  base::ScopedEnvironmentVariableOverride unset("GROWSER_SNAP");
  EXPECT_FALSE(IsRunningInSnap(unset.GetEnv()));
}

TEST(GrowserSnapTest, InSnapWhenTheVariableIsOne) {
  base::ScopedEnvironmentVariableOverride set("GROWSER_SNAP", "1");
  EXPECT_TRUE(IsRunningInSnap(set.GetEnv()));
}

TEST(GrowserSnapTest, OnlyTheExactValueCounts) {
  base::ScopedEnvironmentVariableOverride set("GROWSER_SNAP", "true");
  EXPECT_FALSE(IsRunningInSnap(set.GetEnv()));
}

// growser#499.
TEST(GrowserSnapTest, ConfinementLabel) {
  EXPECT_TRUE(IsSnapConfinementLabel("snap.growser.growser (enforce)\n"));
  EXPECT_TRUE(IsSnapConfinementLabel("snap.growser.growser"));
  EXPECT_FALSE(IsSnapConfinementLabel("unconfined\n"));
  EXPECT_FALSE(IsSnapConfinementLabel(""));
  EXPECT_FALSE(IsSnapConfinementLabel("snap.chromium.chromium (enforce)"));
  EXPECT_FALSE(IsSnapConfinementLabel("snap.growserx.growser (enforce)"));
  // A parallel install.
  EXPECT_TRUE(IsSnapConfinementLabel("snap.growser_beta.growser (enforce)"));
}

TEST(GrowserSnapTest, ExecutablePath) {
  EXPECT_TRUE(IsSnapExecutablePath("/snap/growser/123/opt/growser/growser"));
  EXPECT_TRUE(IsSnapExecutablePath("/snap/growser_beta/1/opt/growser/growser"));
  EXPECT_FALSE(IsSnapExecutablePath("/opt/growser/growser"));
  EXPECT_FALSE(IsSnapExecutablePath("/snap/growserx/1/opt/growser/growser"));
  EXPECT_FALSE(IsSnapExecutablePath("/home/u/snap/growser/1/growser"));
}

// Tests do not run inside the snap, so a process that set GROWSER_SNAP=1
// itself is still not confined by it.
TEST(GrowserSnapTest, TheVariableDoesNotConfine) {
  base::ScopedEnvironmentVariableOverride set("GROWSER_SNAP", "1");
  EXPECT_FALSE(IsConfinedBySnap());
}

}  // namespace growser
