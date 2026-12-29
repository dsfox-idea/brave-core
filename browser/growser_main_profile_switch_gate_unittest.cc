// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/growser_main_profile_switch_gate.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/command_line.h"
#include "base/environment.h"
#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/path_service.h"
#include "base/scoped_environment_variable_override.h"
#include "base/test/scoped_path_override.h"
#include "brave/browser/growser_launch_protection.h"
#include "brave/common/growser_origin_trials.h"
#include "brave/common/pref_names.h"
#include "build/build_config.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_paths_internal.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(IS_WIN)
#include "base/strings/string_util_win.h"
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

// growser#499: strict launch protection also refuses these. Without it the
// main profile keeps them (some are in kKeptOnMainProfile).
constexpr const char* kRefusedOnlyWhenStrict[] = {
    "dump-dom",
    "print-to-pdf",
    "screenshot",
    "enable-features",
    "disable-features",
    "host-resolver-rules",
    "blink-settings",
    "allow-running-insecure-content",
    "disable-site-isolation-trials",
    "single-process",
    "enable-experimental-web-platform-features",
    "enable-unsafe-webgpu",
    "trace-startup",
    "force-webrtc-ip-handling-policy",
    "extensions-on-chrome-urls",
    "use-fake-ui-for-media-stream",
    "auto-accept-camera-and-microphone-capture",
    "auto-select-desktop-capture-source",
    "auto-accept-this-tab-capture",
    "disable-gpu-sandbox",
    "log-net-log",
    "ssl-key-log-file",
    "enable-webharvester",
#if BUILDFLAG(IS_LINUX)
    // Tests do not run inside the snap. --no-zygote with it: content exits
    // when it stays alone.
    "no-sandbox",
    "no-zygote",
#endif
};

// Kept under strict protection too; the origin-trial key with Brave's value.
constexpr const char* kKeptWhenStrict[] = {
    "origin-trial-public-key",
    "component-updater",
    "proxy-server",
    "lang",
};

base::CommandLine CommandLineWithStrictSwitches() {
  base::CommandLine command_line(base::CommandLine::NO_PROGRAM);
  for (const char* name : kRefusedOnlyWhenStrict) {
    command_line.AppendSwitchASCII(name, "1");
  }
  for (const char* name : kKeptWhenStrict) {
    command_line.AppendSwitchASCII(name, "1");
  }
  return command_line;
}

class GrowserStrictLaunchProtectionTest
    : public GrowserMainProfileSwitchGateTest {
 protected:
  void TearDown() override {
    SetStrictLaunchProtectionAtStartup(false);
    SetMainProfileAtStartup(false);
    GrowserMainProfileSwitchGateTest::TearDown();
  }

  void WriteLocalState(const base::FilePath& dir, std::string_view contents) {
    ASSERT_TRUE(base::WriteFile(dir.Append(FILE_PATH_LITERAL("Local State")),
                                contents));
  }

  base::ScopedEnvironmentVariableOverride ssl_key_log_file_{"SSLKEYLOGFILE",
                                                            "keys.log"};
};

constexpr char kStrictOn[] =
    R"({"growser": {"protection": {"strict_launch": true}}})";
constexpr char kMainProfile[] = R"({"growser": {"main_profile": true}})";

TEST_F(GrowserStrictLaunchProtectionTest, ReadsTheSettingFromLocalState) {
  EXPECT_FALSE(ReadLaunchFlags(default_dir_).strict);  // No file.
  WriteLocalState(default_dir_, "{not json");
  // A broken file reads as off: it takes writing to the profile, and a
  // refused run would never let Chromium replace it.
  EXPECT_FALSE(ReadLaunchFlags(default_dir_).strict);
  WriteLocalState(default_dir_,
                  R"({"growser": {"protection": {"strict_launch": false}}})");
  EXPECT_FALSE(ReadLaunchFlags(default_dir_).strict);
  WriteLocalState(default_dir_, R"({"growser": {}})");
  EXPECT_FALSE(ReadLaunchFlags(default_dir_).strict);
  WriteLocalState(default_dir_, kStrictOn);
  EXPECT_TRUE(ReadLaunchFlags(default_dir_).strict);
  EXPECT_FALSE(ReadLaunchFlags(default_dir_).main_profile);
  WriteLocalState(default_dir_, kMainProfile);
  EXPECT_FALSE(ReadLaunchFlags(default_dir_).strict);
  EXPECT_TRUE(ReadLaunchFlags(default_dir_).main_profile);
}

// growser#505: a launcher moves the default directory (XDG_CONFIG_HOME, HOME,
// CFFIXED_USER_HOME) and names the real profile with --user-data-dir. The
// real profile is "another directory" then, and only its mark tells.
TEST_F(GrowserStrictLaunchProtectionTest,
       MarkedMainProfileRefusesSwitchesWhereverTheDefaultIs) {
  const base::FilePath real_profile = OtherDir();
  WriteLocalState(real_profile, kMainProfile);
  base::ScopedPathOverride user_data_dir(chrome::DIR_USER_DATA, real_profile,
                                         /*is_absolute=*/true,
                                         /*create=*/false);
  base::CommandLine command_line = CommandLineWithEverySwitch();
  EXPECT_TRUE(GuardMainProfileAtStartup(command_line));
  EXPECT_FALSE(chrome::IsUsingDefaultDataDirectory().value_or(true));
  EXPECT_TRUE(MainProfileAtStartup());
  EXPECT_FALSE(StrictLaunchProtectionAtStartup());
  ExpectRefusedSwitchesGone(command_line);
}

TEST(GrowserMainProfileMarkTest, OnlyTheDefaultDirectorySetsItAndNoneClears) {
  TestingPrefServiceSimple local_state;
  local_state.registry()->RegisterBooleanPref(kGrowserMainProfile, false);

  chrome::SetUsingDefaultUserDataDirectoryForTesting(false);
  RecordMainProfile(local_state);
  EXPECT_FALSE(local_state.GetBoolean(kGrowserMainProfile));

  chrome::SetUsingDefaultUserDataDirectoryForTesting(true);
  RecordMainProfile(local_state);
  EXPECT_TRUE(local_state.GetBoolean(kGrowserMainProfile));

  // A run on another directory - a moved default too - keeps the mark.
  chrome::SetUsingDefaultUserDataDirectoryForTesting(false);
  RecordMainProfile(local_state);
  EXPECT_TRUE(local_state.GetBoolean(kGrowserMainProfile));

  chrome::SetUsingDefaultUserDataDirectoryForTesting(std::nullopt);
}

TEST_F(GrowserStrictLaunchProtectionTest, OnRefusesMoreOnTheDefaultDirectory) {
  WriteLocalState(default_dir_, kStrictOn);
  base::ScopedPathOverride user_data_dir(chrome::DIR_USER_DATA, default_dir_,
                                         /*is_absolute=*/true,
                                         /*create=*/false);
  base::CommandLine command_line = CommandLineWithStrictSwitches();
  EXPECT_TRUE(GuardMainProfileAtStartup(command_line));
  EXPECT_TRUE(StrictLaunchProtectionAtStartup());
  for (const char* name : kRefusedOnlyWhenStrict) {
    EXPECT_FALSE(command_line.HasSwitch(name)) << name;
  }
  for (const char* name : kKeptWhenStrict) {
    EXPECT_TRUE(command_line.HasSwitch(name)) << name;
  }
  EXPECT_EQ(command_line.GetSwitchValueASCII("origin-trial-public-key"),
            kBraveOriginTrialsPublicKey);
  EXPECT_FALSE(base::Environment::Create()->HasVar("SSLKEYLOGFILE"));

  // A second launch, relayed, is held to the same setting.
  chrome::SetUsingDefaultUserDataDirectoryForTesting(true);
  base::CommandLine relayed = CommandLineWithStrictSwitches();
  GuardCommandLine(relayed);
  chrome::SetUsingDefaultUserDataDirectoryForTesting(std::nullopt);
  for (const char* name : kRefusedOnlyWhenStrict) {
    EXPECT_FALSE(relayed.HasSwitch(name)) << name;
  }
}

TEST_F(GrowserStrictLaunchProtectionTest, OffKeepsThem) {
  base::ScopedPathOverride user_data_dir(chrome::DIR_USER_DATA, default_dir_,
                                         /*is_absolute=*/true,
                                         /*create=*/false);
  base::CommandLine command_line = CommandLineWithStrictSwitches();
  EXPECT_TRUE(GuardMainProfileAtStartup(command_line));
  EXPECT_FALSE(StrictLaunchProtectionAtStartup());
  for (const char* name : kRefusedOnlyWhenStrict) {
    EXPECT_TRUE(command_line.HasSwitch(name)) << name;
  }
  EXPECT_EQ(command_line.GetSwitchValueASCII("origin-trial-public-key"), "1");
  EXPECT_TRUE(base::Environment::Create()->HasVar("SSLKEYLOGFILE"));
}

// Headless mode starts before this gate, so it cannot be taken off the
// command line; the launch is refused instead.
TEST_F(GrowserStrictLaunchProtectionTest, WindowlessLaunchIsRefused) {
  base::CommandLine headless(base::CommandLine::NO_PROGRAM);
  headless.AppendSwitch("headless");
  {
    base::ScopedPathOverride user_data_dir(chrome::DIR_USER_DATA, default_dir_,
                                           /*is_absolute=*/true,
                                           /*create=*/false);
    base::CommandLine off = headless;
    EXPECT_TRUE(GuardMainProfileAtStartup(off));
    WriteLocalState(default_dir_, kStrictOn);
    base::CommandLine on = headless;
    EXPECT_FALSE(GuardMainProfileAtStartup(on));
  }
  // Another directory: refused when it turned strict protection on, as the
  // real profile with the default moved away would have.
  const base::FilePath other = OtherDir();
  base::ScopedPathOverride user_data_dir(chrome::DIR_USER_DATA, other,
                                         /*is_absolute=*/true,
                                         /*create=*/false);
  base::CommandLine elsewhere_off = headless;
  EXPECT_TRUE(GuardMainProfileAtStartup(elsewhere_off));
  WriteLocalState(other, kStrictOn);
  base::CommandLine elsewhere_on = headless;
  EXPECT_FALSE(GuardMainProfileAtStartup(elsewhere_on));

#if BUILDFLAG(IS_LINUX)
  // The headless display platform without --headless is as windowless.
  base::CommandLine ozone(base::CommandLine::NO_PROGRAM);
  ozone.AppendSwitchASCII("ozone-platform", "headless");
  EXPECT_FALSE(GuardMainProfileAtStartup(ozone));
  base::CommandLine wayland(base::CommandLine::NO_PROGRAM);
  wayland.AppendSwitchASCII("ozone-platform", "wayland");
  EXPECT_TRUE(GuardMainProfileAtStartup(wayland));
#endif
}

TEST_F(GrowserStrictLaunchProtectionTest, KeepsBravesOwnOriginTrialKeys) {
  base::CommandLine command_line(base::CommandLine::NO_PROGRAM);
  command_line.AppendSwitchASCII("origin-trial-public-key",
                                 kBraveOriginTrialsPublicKey);
  EXPECT_TRUE(RemoveMainProfileSwitches(command_line, /*strict=*/true).empty());
  EXPECT_EQ(command_line.GetSwitchValueASCII("origin-trial-public-key"),
            kBraveOriginTrialsPublicKey);
}

#if BUILDFLAG(IS_WIN)
// Another program holding Local State open with no sharing must not make the
// setting read as off.
TEST_F(GrowserStrictLaunchProtectionTest, LocalStateHeldShutReadsAsOn) {
  WriteLocalState(default_dir_,
                  R"({"growser": {"protection": {"strict_launch": false}}})");
  EXPECT_FALSE(ReadLaunchFlags(default_dir_).strict);
  base::File held(default_dir_.Append(FILE_PATH_LITERAL("Local State")),
                  base::File::FLAG_OPEN | base::File::FLAG_READ |
                      base::File::FLAG_WIN_EXCLUSIVE_READ |
                      base::File::FLAG_WIN_EXCLUSIVE_WRITE);
  ASSERT_TRUE(held.IsValid());
  EXPECT_TRUE(ReadLaunchFlags(default_dir_).strict);
  EXPECT_TRUE(ReadLaunchFlags(default_dir_).main_profile);
}
#endif

// Strict protection holds the directory that turned it on, default or not: on
// Linux a launcher moves the default with XDG_CONFIG_HOME or HOME, and the
// real profile, named by --user-data-dir, then looks like another directory.
TEST_F(GrowserStrictLaunchProtectionTest, HoldsAnyDirectoryThatTurnedItOn) {
  const base::FilePath other = OtherDir();
  WriteLocalState(other, kStrictOn);
  base::ScopedPathOverride user_data_dir(chrome::DIR_USER_DATA, other,
                                         /*is_absolute=*/true,
                                         /*create=*/false);
  base::CommandLine command_line = CommandLineWithEverySwitch();
  for (const char* name : kRefusedOnlyWhenStrict) {
    command_line.AppendSwitchASCII(name, "1");
  }
  EXPECT_TRUE(GuardMainProfileAtStartup(command_line));
  EXPECT_TRUE(StrictLaunchProtectionAtStartup());
  for (const char* name : kRefusedOnMainProfile) {
    EXPECT_FALSE(command_line.HasSwitch(name)) << name;
  }
  for (const char* name : kRefusedOnlyWhenStrict) {
    EXPECT_FALSE(command_line.HasSwitch(name)) << name;
  }
  EXPECT_FALSE(base::Environment::Create()->HasVar("SSLKEYLOGFILE"));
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

  // growser#505: the running browser is on the marked main profile.
  SetMainProfileAtStartup(true);
  base::CommandLine to_marked_profile = CommandLineWithEverySwitch();
  GuardCommandLine(to_marked_profile);
  ExpectRefusedSwitchesGone(to_marked_profile);
  SetMainProfileAtStartup(false);

  chrome::SetUsingDefaultUserDataDirectoryForTesting(std::nullopt);
}

}  // namespace

}  // namespace growser
