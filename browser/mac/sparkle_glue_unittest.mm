/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#import "brave/browser/mac/sparkle_glue.h"

#include "base/test/task_environment.h"
#import "brave/browser/mac/fake_sparkle.h"
#include "testing/gtest/include/gtest/gtest.h"

class SparkleGlueTest : public testing::Test {
 protected:
  void SetUp() override {
    glue_ = [[SparkleGlue alloc] init];
    updater_ = [[FakeSUUpdater alloc] init];
    updater_.driver = [[FakeSUUpdateDriver alloc] init];
  }

  // Sparkle's callback posts a status update to the thread pool.
  void TearDown() override { task_environment_.RunUntilIdle(); }

  base::test::TaskEnvironment task_environment_{
      base::test::TaskEnvironment::MainThreadType::UI};
  SparkleGlue* __strong glue_;
  FakeSUUpdater* __strong updater_;
};

// A downloaded update is installed by Sparkle, which then relaunches the new
// version.
TEST_F(SparkleGlueTest, RelaunchInstallsPendingUpdate) {
  SimulateSparkleUpdateWillBeInstalledOnQuit(glue_, updater_);

  EXPECT_TRUE([glue_ relaunch]);
  EXPECT_EQ(1, updater_.driver.installCount);
  EXPECT_TRUE(updater_.driver.lastRelaunch);
  EXPECT_FALSE(updater_.driver.lastShowUI);
}

TEST_F(SparkleGlueTest, RelaunchWithoutPendingUpdateLeavesItToChromium) {
  [glue_ setUpdaterForTesting:updater_];

  EXPECT_FALSE([glue_ relaunch]);
  EXPECT_EQ(0, updater_.driver.installCount);
}

TEST_F(SparkleGlueTest, RelaunchWithoutDriverLeavesItToChromium) {
  SimulateSparkleUpdateWillBeInstalledOnQuit(glue_, updater_);
  FakeSUUpdateDriver* driver = updater_.driver;
  updater_.driver = nil;

  EXPECT_FALSE([glue_ relaunch]);
  EXPECT_EQ(0, driver.installCount);
}

// brave-core#115: the "Update the browser" setting.

TEST_F(SparkleGlueTest, AutomaticUpdatesAreOnByDefault) {
  EXPECT_TRUE([glue_ automaticUpdatesEnabled]);
}

TEST_F(SparkleGlueTest, StartupCheckRunsWhileUpdatesAreOn) {
  [glue_ setUpdaterForTesting:updater_];
  [glue_ runStartupCheck];
  EXPECT_EQ(1, updater_.checkCount);
}

TEST_F(SparkleGlueTest, TurningUpdatesOffStopsEveryAutomaticCheck) {
  [glue_ setUpdaterForTesting:updater_];
  [glue_ setAutomaticUpdatesEnabled:NO];

  EXPECT_EQ(1, updater_.automaticallyChecksCalls);
  EXPECT_FALSE(updater_.automaticallyChecks);
  [glue_ runStartupCheck];
  EXPECT_EQ(0, updater_.checkCount);
}

TEST_F(SparkleGlueTest, TurningUpdatesOffDropsThePendingInstall) {
  SimulateSparkleUpdateWillBeInstalledOnQuit(glue_, updater_);
  [glue_ setAutomaticUpdatesEnabled:NO];

  EXPECT_EQ(1, updater_.driver.abortCount);
  EXPECT_FALSE([glue_ relaunch]);
  EXPECT_EQ(0, updater_.driver.installCount);
}

// A check already running when the user turned updates off.
TEST_F(SparkleGlueTest, AnAutomaticDownloadFinishingWhileOffIsDropped) {
  [glue_ setUpdaterForTesting:updater_];
  [glue_ setAutomaticUpdatesEnabled:NO];
  SimulateSparkleUpdateWillBeInstalledOnQuit(glue_, updater_);

  EXPECT_EQ(1, updater_.driver.abortCount);
  EXPECT_FALSE([glue_ relaunch]);
}

TEST_F(SparkleGlueTest, CheckNowWhileOffInstallsWhatItFinds) {
  [glue_ setUpdaterForTesting:updater_];
  [glue_ setAutomaticUpdatesEnabled:NO];
  [glue_ checkForUpdatesNow];
  EXPECT_EQ(1, updater_.checkCount);

  SimulateSparkleUpdateWillBeInstalledOnQuit(glue_, updater_);
  EXPECT_EQ(0, updater_.driver.abortCount);
  EXPECT_TRUE([glue_ relaunch]);
}

// The user's check is one check: once it ends, a later download is not theirs.
TEST_F(SparkleGlueTest, CheckNowCoversOnlyItsOwnCheck) {
  [glue_ setUpdaterForTesting:updater_];
  [glue_ setAutomaticUpdatesEnabled:NO];
  [glue_ checkForUpdatesNow];
  SimulateSparkleDidNotFindUpdate(glue_, updater_);

  SimulateSparkleUpdateWillBeInstalledOnQuit(glue_, updater_);
  EXPECT_EQ(1, updater_.driver.abortCount);
}

TEST_F(SparkleGlueTest, TurningUpdatesBackOnChecksOnceRightAway) {
  [glue_ setUpdaterForTesting:updater_];
  [glue_ setAutomaticUpdatesEnabled:NO];
  [glue_ setAutomaticUpdatesEnabled:YES];

  EXPECT_TRUE(updater_.automaticallyChecks);
  EXPECT_EQ(1, updater_.checkCount);
}
