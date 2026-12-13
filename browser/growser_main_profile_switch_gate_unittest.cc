// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/growser_main_profile_switch_gate.h"

#include <optional>
#include <string>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/path_service.h"
#include "base/test/scoped_path_override.h"
#include "build/build_config.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_paths_internal.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(IS_WIN)
#include "base/strings/string_util_win.h"
#else
#include "base/scoped_environment_variable_override.h"
#endif

namespace growser {

namespace {

// The owner's list on brave-core#122.
constexpr const char* kRefusedOnMainProfile[] = {
    "remote-debugging-port",
    "remote-debugging-pipe",
#if BUILDFLAG(IS_WIN)
    "remote-debugging-io-pipes",
#endif
    "remote-allow-origins",
    "load-extension",
    "disable-extensions-except",
    "load-and-launch-app",
    "silent-debugger-extension-api",
    "custom-devtools-frontend",
    "auto-open-devtools-for-tabs",
    "renderer-cmd-prefix",
    "utility-cmd-prefix",
    "gpu-launcher",
    "browser-subprocess-path",
    "zygote-cmd-prefix",
    "js-flags",
    "disable-web-security",
    "ignore-certificate-errors",
    "ignore-certificate-errors-spki-list",
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
    "no-sandbox",
#endif
};

// Kept: Brave's own start-up switches, and what users set on purpose.
constexpr const char* kKeptOnMainProfile[] = {
    "origin-trial-public-key",
    "component-updater",
    "proxy-server",
    "host-resolver-rules",
    "enable-features",
    "disable-features",
    "lang",
#if BUILDFLAG(IS_LINUX)
    "no-sandbox",
#endif
};

base::CommandLine CommandLineWithEverySwitch() {
  base::CommandLine command_line(base::CommandLine::NO_PROGRAM);
  for (const char* name : kRefusedOnMainProfile) {
    command_line.AppendSwitchASCII(name, "1");
  }
  for (const char* name : kKeptOnMainProfile) {
    command_line.AppendSwitchASCII(name, "1");
  }
  return command_line;
}

void ExpectRefusedSwitchesGone(const base::CommandLine& command_line) {
  for (const char* name : kRefusedOnMainProfile) {
    EXPECT_FALSE(command_line.HasSwitch(name)) << name;
  }
  for (const char* name : kKeptOnMainProfile) {
    EXPECT_TRUE(command_line.HasSwitch(name)) << name;
  }
}

void ExpectEverySwitchKept(const base::CommandLine& command_line) {
  for (const char* name : kRefusedOnMainProfile) {
    EXPECT_TRUE(command_line.HasSwitch(name)) << name;
  }
  for (const char* name : kKeptOnMainProfile) {
    EXPECT_TRUE(command_line.HasSwitch(name)) << name;
  }
}

class GrowserMainProfileSwitchGateTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_dir_.CreateUniqueTempDir());
    // The default user data directory, moved into the temporary one.
#if BUILDFLAG(IS_WIN)
    default_root_.emplace(base::DIR_LOCAL_APP_DATA, temp_dir_.GetPath());
#elif BUILDFLAG(IS_MAC)
    default_root_.emplace(base::DIR_APP_DATA, temp_dir_.GetPath());
#else
    xdg_config_home_.emplace("XDG_CONFIG_HOME", temp_dir_.GetPath().value());
#endif
    ASSERT_TRUE(chrome::GetDefaultUserDataDirectory(&default_dir_));
    ASSERT_TRUE(base::CreateDirectory(default_dir_));
  }

  // The default directory as a launcher could spell it: in other letter case
  // on Windows, through a symbolic link elsewhere.
  base::FilePath DefaultDirSpelledAnotherWay() {
#if BUILDFLAG(IS_WIN)
    return base::FilePath(base::ToUpperASCII(default_dir_.value()));
#else
    const base::FilePath link =
        temp_dir_.GetPath().Append(FILE_PATH_LITERAL("link"));
    CHECK(base::CreateSymbolicLink(default_dir_, link));
    return link;
#endif
  }

  base::FilePath OtherDir() {
    const base::FilePath other =
        temp_dir_.GetPath().Append(FILE_PATH_LITERAL("other"));
    CHECK(base::CreateDirectory(other));
    return other;
  }

  base::FilePath UserDataDir() {
    return base::PathService::CheckedGet(chrome::DIR_USER_DATA);
  }

  base::ScopedTempDir temp_dir_;
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
  std::optional<base::ScopedPathOverride> default_root_;
#else
  std::optional<base::ScopedEnvironmentVariableOverride> xdg_config_home_;
#endif
  base::FilePath default_dir_;
};

TEST_F(GrowserMainProfileSwitchGateTest, SameDirectoryHoweverSpelled) {
  EXPECT_TRUE(IsSameDirectory(default_dir_, default_dir_));
  EXPECT_TRUE(IsSameDirectory(DefaultDirSpelledAnotherWay(), default_dir_));
  EXPECT_FALSE(IsSameDirectory(OtherDir(), default_dir_));
  EXPECT_FALSE(IsSameDirectory(
      temp_dir_.GetPath().Append(FILE_PATH_LITERAL("missing")),
      temp_dir_.GetPath().Append(FILE_PATH_LITERAL("missing"))));
}

TEST_F(GrowserMainProfileSwitchGateTest, DefaultDirectoryRefusesSwitches) {
  base::ScopedPathOverride user_data_dir(chrome::DIR_USER_DATA, default_dir_,
                                         /*is_absolute=*/true,
                                         /*create=*/false);
  base::CommandLine command_line = CommandLineWithEverySwitch();
  GuardMainProfileAtStartup(command_line);
  ExpectRefusedSwitchesGone(command_line);
}

// brave-core#122 (A1): the default directory under another spelling used to
// count as another directory and kept every switch.
TEST_F(GrowserMainProfileSwitchGateTest,
       DefaultDirectorySpelledAnotherWayRefusesSwitches) {
  base::ScopedPathOverride user_data_dir(
      chrome::DIR_USER_DATA, DefaultDirSpelledAnotherWay(),
      /*is_absolute=*/true, /*create=*/false);
  base::CommandLine command_line = CommandLineWithEverySwitch();
  GuardMainProfileAtStartup(command_line);
  EXPECT_EQ(UserDataDir(), default_dir_);
  EXPECT_TRUE(chrome::IsUsingDefaultDataDirectory().value_or(false));
  ExpectRefusedSwitchesGone(command_line);
}

TEST_F(GrowserMainProfileSwitchGateTest, OtherDirectoryKeepsSwitches) {
  const base::FilePath other = OtherDir();
  base::ScopedPathOverride user_data_dir(chrome::DIR_USER_DATA, other,
                                         /*is_absolute=*/true,
                                         /*create=*/false);
  base::CommandLine command_line = CommandLineWithEverySwitch();
  GuardMainProfileAtStartup(command_line);
  EXPECT_EQ(UserDataDir(), other);
  ExpectEverySwitchKept(command_line);
}

// A second launch relays its command line to the running browser.
TEST_F(GrowserMainProfileSwitchGateTest, RelayedCommandLine) {
  chrome::SetUsingDefaultUserDataDirectoryForTesting(true);
  base::CommandLine to_main_profile = CommandLineWithEverySwitch();
  GuardCommandLine(to_main_profile);
  ExpectRefusedSwitchesGone(to_main_profile);

  chrome::SetUsingDefaultUserDataDirectoryForTesting(false);
  base::CommandLine to_other_profile = CommandLineWithEverySwitch();
  GuardCommandLine(to_other_profile);
  ExpectEverySwitchKept(to_other_profile);

  chrome::SetUsingDefaultUserDataDirectoryForTesting(std::nullopt);
}

}  // namespace

}  // namespace growser
