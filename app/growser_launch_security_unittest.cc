// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/app/growser_launch_security.h"

#include "base/files/file_path.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser::launch_security {

TEST(GrowserLaunchSecurity, RejectsHeadlessProfileAccess) {
  for (const char* arg : {"--headless", "--headless=new", "-dump-dom",
                          "--print-to-pdf=file", "--print-to-pdf-no-header",
                          "--screenshot=file"}) {
    const base::CommandLine command({"Growser", arg});
    EXPECT_TRUE(RejectInitialLaunch(command, false)) << arg;
    EXPECT_TRUE(Reject(command)) << arg;
  }
}

TEST(GrowserLaunchSecurity, RejectsUnsafeBrowserArguments) {
  for (const char* arg :
       {"--no-sandbox",
        "-disable-gpu-sandbox",
        "--single-process",
        "--disable-site-isolation-trials",
        "--disable-site-isolation-for-policy",
        "--ignore-certificate-errors",
        "--test-crs-constraints=test",
        "--ignore-certificate-errors-spki-list=x",
        "--allow-insecure-localhost",
        "--disable-web-security=false",
        "--unsafely-treat-insecure-origin-as-secure=http://example.test",
        "--allow-file-access-from-files",
        "--blink-settings=webSecurityEnabled=false",
        "--ssl-key-log-file=test",
        "--net-log-capture-mode=Everything",
        "--log-net-log=test",
        "--vmodule=net*=2",
        "--v=1",
        "--disable-features=Other, *SitePerProcess<Study",
        "--enable-features=LocalNetworkAccessChecks:warn/true",
        "--enable-features=TestRootStore",
        "--enable-features=NetworkServiceInProcess",
        "--disable-features=NetworkServiceSandbox,Other",
        "--disable-features=UseKeychainKeyProvider"}) {
    EXPECT_TRUE(Reject(base::CommandLine({"Growser", arg}))) << arg;
  }
}

TEST(GrowserLaunchSecurity, BlocksExtensionLaunchesBeforeAndAfterForwarding) {
  for (const char* arg : {
           "--load-extension=/tmp/ext",
           "-disable-extensions-except=/tmp/ext",
           "--load-apps=a,b",
           "--load-and-launch-app=app",
           "--install-chrome-app=id",
           "--load-signin-profile-test-extension=x",
           "--load-guest-mode-test-extension=x",
           "--enable-hangout-services-extension-for-testing",
           "--allow-unpacked-perfetto-extension",
           "--enable-webharvester",
           "--apps-gallery-url=https://example.test/",
           "--apps-gallery-download-url=x",
           "--apps-gallery-update-url=x",
           "--extensions-install-verification=none",
           "--extensions-not-webstore=id",
           "/tmp/test#1.crx",
           "file:///tmp/test%2ECRX?download#fragment",
           "--app=https://example.test/test.crx"}) {
    const base::CommandLine command({"Growser", arg});
    EXPECT_TRUE(RejectInitialLaunch(command, false)) << arg;
    EXPECT_TRUE(Reject(command)) << arg;
  }
  EXPECT_TRUE(Reject(base::CommandLine({"Growser", "--", "test.crx"})));
  EXPECT_FALSE(Reject(base::CommandLine(
      {"Growser", "--disable-extensions", "--app-id=id",
       "https://chromewebstore.google.com/detail/example",
       "https://example.test/?query=test.crx"})));
}

TEST(GrowserLaunchSecurity, ParsesFeatureGroupsLikeChromium) {
  for (const char* arg : {
           "--enable-features=TestRootStore.Group",
           "--enable-features=Other,NetworkServiceInProcess .Group",
           "--enable-features=*TestRootStore<Study.Group:key/value",
           "--enable-features=TestRootStore.Group:key/value",
           "--enable-features=TestRootStore.Group.Extra"}) {
    const base::CommandLine command({"Growser", arg});
    EXPECT_TRUE(RejectInitialLaunch(command, false)) << arg;
    EXPECT_TRUE(Reject(command)) << arg;
  }
  EXPECT_FALSE(Reject(base::CommandLine(
      {"Growser", "--enable-features=Other<Study.Group:key/value"})));
}

TEST(GrowserLaunchSecurity, RejectsEnvironmentAndTrialKeyOverrides) {
  base::CommandLine command(base::FilePath("Growser"));
  EXPECT_FALSE(RejectInitialLaunch(command, false));
  EXPECT_TRUE(RejectInitialLaunch(command, true));
  command.AppendSwitchASCII("origin-trial-public-key", "untrusted");
  EXPECT_TRUE(RejectInitialLaunch(command, false));
}

TEST(GrowserLaunchSecurity, ChecksDuplicateSwitchesAndRespectsTerminator) {
  EXPECT_TRUE(
      Reject(base::CommandLine({"Growser", "--enable-features=TestRootStore",
                                "--enable-features=Other"})));
  EXPECT_FALSE(Reject(base::CommandLine(
      {"Growser", "--new-window", "--profile-directory=Default",
       "--enable-features=Other", "--site-per-process", "--v=0",
       "https://example.test/?value=--no-sandbox", "--", "--no-sandbox"})));
}

}  // namespace growser::launch_security
