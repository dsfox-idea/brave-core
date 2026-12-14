/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <optional>
#include <string>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "brave/components/growser_devtools/buildflags/buildflags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_paths_internal.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/common/content_constants.h"
#include "content/public/common/content_switches.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/test_utils.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/switches.h"

// brave-core#95: on the default user data directory the browser opens no
// DevTools port and takes no extensions from the command line, so a program
// that can start it cannot reach the main profile's sessions. Any other
// --user-data-dir keeps those switches. Each test runs on both: the parameter
// says whether the browser believes it runs on the default directory.

namespace {

// The name in chrome/test/data/extensions/api_test/simple_all_urls.
constexpr char kTestExtensionName[] = "All Urls Extension";

base::FilePath TestExtensionPath() {
  base::FilePath test_data;
  CHECK(base::PathService::Get(chrome::DIR_TEST_DATA, &test_data));
  return test_data.AppendASCII("extensions")
      .AppendASCII("api_test")
      .AppendASCII("simple_all_urls");
}

class GrowserDefaultProfileSwitchesTest
    : public InProcessBrowserTest,
      public testing::WithParamInterface<bool> {
 protected:
  bool OnDefaultDirectory() const { return GetParam(); }

  void SetUpInProcessBrowserTestFixture() override {
    chrome::SetUsingDefaultUserDataDirectoryForTesting(OnDefaultDirectory());
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
  }

  void TearDownInProcessBrowserTestFixture() override {
    InProcessBrowserTest::TearDownInProcessBrowserTestFixture();
    chrome::SetUsingDefaultUserDataDirectoryForTesting(std::nullopt);
  }

  bool HasTestExtension() {
    const auto& extensions =
        extensions::ExtensionRegistry::Get(browser()->GetProfile())
            ->enabled_extensions();
    for (const auto& extension : extensions) {
      if (extension->name() == kTestExtensionName) {
        return true;
      }
    }
    return false;
  }

  // On another directory the extension loads, asynchronously; on the default
  // one it must still be absent once every pending task has run.
  void ExpectTestExtensionOnlyOffTheDefaultDirectory() {
    if (OnDefaultDirectory()) {
      content::RunAllTasksUntilIdle();
      EXPECT_FALSE(HasTestExtension());
    } else {
      EXPECT_TRUE(base::test::RunUntil([&] { return HasTestExtension(); }));
    }
  }
};

std::string DirectoryName(const testing::TestParamInfo<bool>& info) {
  return info.param ? "DefaultDirectory" : "OtherDirectory";
}

class GrowserLoadExtensionSwitchTest
    : public GrowserDefaultProfileSwitchesTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    command_line->AppendSwitchPath(extensions::switches::kLoadExtension,
                                   TestExtensionPath());
  }
};

IN_PROC_BROWSER_TEST_P(GrowserLoadExtensionSwitchTest,
                       LoadsOnlyOffTheDefaultDirectory) {
  ExpectTestExtensionOnlyOffTheDefaultDirectory();
}

INSTANTIATE_TEST_SUITE_P(,
                         GrowserLoadExtensionSwitchTest,
                         testing::Bool(),
                         DirectoryName);

class GrowserDisableExtensionsExceptSwitchTest
    : public GrowserDefaultProfileSwitchesTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    command_line->AppendSwitchPath(
        extensions::switches::kDisableExtensionsExcept, TestExtensionPath());
  }
};

IN_PROC_BROWSER_TEST_P(GrowserDisableExtensionsExceptSwitchTest,
                       LoadsOnlyOffTheDefaultDirectory) {
  ExpectTestExtensionOnlyOffTheDefaultDirectory();
}

INSTANTIATE_TEST_SUITE_P(,
                         GrowserDisableExtensionsExceptSwitchTest,
                         testing::Bool(),
                         DirectoryName);

class GrowserRemoteDebuggingPortSwitchTest
    : public GrowserDefaultProfileSwitchesTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    // Port 0 makes the server write the port it chose to DevToolsActivePort
    // in the user data directory, which shows whether it started.
    command_line->AppendSwitchASCII(::switches::kRemoteDebuggingPort, "0");
  }

  bool HasActivePortFile() {
    base::FilePath user_data_dir;
    CHECK(base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir));
    base::ScopedAllowBlockingForTesting allow_blocking;
    return base::PathExists(
        user_data_dir.Append(content::kDevToolsActivePortFileName));
  }
};

IN_PROC_BROWSER_TEST_P(GrowserRemoteDebuggingPortSwitchTest,
                       ListensOnlyOffTheDefaultDirectory) {
  // Growser-gh120: a build without DevTools listens on no directory.
  const bool expect_listening =
      !OnDefaultDirectory() && BUILDFLAG(GROWSER_ENABLE_DEVTOOLS);
  if (expect_listening) {
    EXPECT_TRUE(base::test::RunUntil([&] { return HasActivePortFile(); }));
  } else {
    content::RunAllTasksUntilIdle();
    EXPECT_FALSE(HasActivePortFile());
  }
}

INSTANTIATE_TEST_SUITE_P(,
                         GrowserRemoteDebuggingPortSwitchTest,
                         testing::Bool(),
                         DirectoryName);

}  // namespace
