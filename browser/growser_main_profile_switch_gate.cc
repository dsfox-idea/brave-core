// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/growser_main_profile_switch_gate.h"

#include <cstdint>
#include <optional>
#include <utility>

#include "apps/switches.h"
#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/environment.h"
#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/values.h"
#include "brave/browser/growser_launch_protection.h"
#include "brave/common/growser_origin_trials.h"
#include "brave/common/pref_names.h"
#include "brave/components/growser_snap/snap.h"
#include "brave/components/webharvester/webharvester.h"
#include "build/build_config.h"
#include "chrome/common/chrome_constants.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_paths_internal.h"
#include "chrome/common/chrome_switches.h"
#include "components/embedder_support/switches.h"
#include "components/headless/command_handler/headless_command_switches.h"
#include "components/network_session_configurator/common/network_switches.h"
#include "components/prefs/pref_service.h"
#include "components/tracing/common/tracing_switches.h"
#include "components/variations/variations_switches.h"
#include "content/public/common/content_switches.h"
#include "extensions/common/switches.h"
#include "gpu/config/gpu_switches.h"
#include "net/base/switches.h"
#include "sandbox/policy/switches.h"
#include "services/network/public/cpp/network_switches.h"
#include "third_party/blink/public/common/switches.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace growser {

namespace {

// The owner's choice on brave-core#122: switches that give another program
// control over the main profile or its pages. Proxy, host-resolver and
// feature switches stay: a program of the user's can change the system proxy
// and the chrome://flags list without them, and Linux users set them on
// purpose.
const char* const kMainProfileSwitches[] = {
    // A debugging connection to the browser.
    switches::kRemoteDebuggingPort,
    switches::kRemoteDebuggingPipe,
#if BUILDFLAG(IS_WIN)
    switches::kRemoteDebuggingIoPipes,
#endif
    switches::kRemoteAllowOrigins,
    // Extensions and apps from the command line.
    extensions::switches::kLoadExtension,
    extensions::switches::kDisableExtensionsExcept,
    apps::kLoadAndLaunchApp,
    switches::kSilentDebuggerExtensionAPI,
    // A DevTools front-end of somebody else's, opened on every tab.
    switches::kCustomDevtoolsFrontend,
    switches::kAutoOpenDevToolsForTabs,
    // Another program launched in place of the browser's own processes.
    // growser#517: content does not export these three, so a component
    // build cannot link switches::kRendererCmdPrefix, kUtilityCmdPrefix and
    // kGpuLauncher.
    "renderer-cmd-prefix",
    "utility-cmd-prefix",
    "gpu-launcher",
    switches::kBrowserSubprocessPath,
    switches::kZygoteCmdPrefix,
    // Page code and the web's own protections.
    blink::switches::kJavaScriptFlags,
    switches::kDisableWebSecurity,
    switches::kIgnoreCertificateErrors,
    network::switches::kIgnoreCertificateErrorsSPKIList,
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
    // The snap needs it on Linux (#1); elsewhere it only takes protection
    // away.
    sandbox::policy::switches::kNoSandbox,
#endif
};

// growser#499: added by strict launch protection, a setting the user turns
// on. These are the switches brave-core#122 left to the user - features,
// host rules - and those that weaken a page's protections, the sandboxes or
// write secrets to disk. Feature lists go whole: chrome://flags stays.
const char* const kStrictLaunchSwitches[] = {
    // What a windowless browser prints, saves or dumps. --headless itself is
    // past removing by now (ChromeMain starts that mode before this gate);
    // GuardMainProfileAtStartup() refuses the launch instead.
    headless::switches::kDumpDom,
    headless::switches::kPrintToPDF,
    headless::switches::kScreenshot,
    // Features and field trials, whatever they name.
    switches::kEnableFeatures,
    switches::kDisableFeatures,
    switches::kForceFieldTrials,
    variations::switches::kForceFieldTrialParams,
    switches::kEnableBlinkFeatures,
    switches::kDisableBlinkFeatures,
    switches::kEnableExperimentalWebPlatformFeatures,
    switches::kEnableBlinkTestFeatures,
    switches::kEnableUnsafeWebGPU,
    embedder_support::kOriginTrialDisabledFeatures,
    blink::switches::kBlinkSettings,
    // Where host names resolve.
    network::switches::kHostResolverRules,
    network::switches::kHostRules,
    // A page's own protections.
    switches::kAllowRunningInsecureContent,
    network::switches::kUnsafelyTreatInsecureOriginAsSecure,
    switches::kAllowInsecureLocalhost,
    switches::kAllowFileAccessFromFiles,
    switches::kDisableSiteIsolation,
    switches::kSingleProcess,
    switches::kInProcessGPU,
    switches::kForceWebRtcIPHandlingPolicy,
    extensions::switches::kExtensionsOnChromeURLs,
    // Camera, microphone or the screen without asking.
    switches::kUseFakeUIForMediaStream,
    switches::kAutoAcceptCameraAndMicrophoneCapture,
    switches::kAutoSelectDesktopCaptureSource,
    switches::kAutoSelectTabCaptureSourceByTitle,
    switches::kAutoSelectWindowCaptureSourceByTitle,
    switches::kThisTabCaptureAutoAccept,
    // Sandboxes. --no-sandbox: the list above, and on Linux
    // RemoveMainProfileSwitches().
    sandbox::policy::switches::kDisableGpuSandbox,
    sandbox::policy::switches::kDisableLandlockSandbox,
    sandbox::policy::switches::kDisableNamespaceSandbox,
    sandbox::policy::switches::kDisableSeccompFilterSandbox,
    sandbox::policy::switches::kDisableSetuidSandbox,
    sandbox::policy::switches::kDisableWebNNCompilerSandbox,
#if BUILDFLAG(IS_LINUX)
    sandbox::policy::switches::kNoZygoteSandbox,
#endif
#if BUILDFLAG(IS_WIN)
    sandbox::policy::switches::kAllowThirdPartyModules,
#endif
    // Secrets written to disk: the network log and TLS session keys.
    net::switches::kLogNetLog,
    network::switches::kSSLKeyLogFile,
    // Start-up tracing, which can record the same network log.
    switches::kTraceStartup,
    switches::kTraceStartupFile,
    switches::kEnableTracing,
    switches::kEnableTracingOutput,
    // The all-permissions extension, asked for by whoever starts the browser.
    webharvester::kEnableSwitch,
};

// What the file system says a directory is, independent of its spelling.
std::optional<std::pair<uint64_t, uint64_t>> DirectoryIdentity(
    const base::FilePath& path) {
#if BUILDFLAG(IS_WIN)
  base::File directory(path, base::File::FLAG_OPEN | base::File::FLAG_READ |
                                 base::File::FLAG_WIN_SHARE_DELETE |
                                 base::File::FLAG_WIN_BACKUP_SEMANTICS);
  BY_HANDLE_FILE_INFORMATION info;
  if (!directory.IsValid() ||
      !::GetFileInformationByHandle(directory.GetPlatformFile(), &info)) {
    return std::nullopt;
  }
  return std::make_pair(
      static_cast<uint64_t>(info.dwVolumeSerialNumber),
      (static_cast<uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow);
#else
  base::stat_wrapper_t info;
  if (base::File::Stat(path, &info) != 0) {
    return std::nullopt;
  }
  return std::make_pair(static_cast<uint64_t>(info.st_dev),
                        static_cast<uint64_t>(info.st_ino));
#endif
}

// Headless mode starts in ChromeMain before this gate, so the switch cannot be
// taken off; on Linux the headless display platform alone makes the same
// windowless browser.
bool IsWindowless(const base::CommandLine& command_line) {
  // "ozone-platform" is ::switches::kOzonePlatform, whose target is not
  // visible from here.
  return command_line.HasSwitch(embedder_support::kHeadless) ||
         command_line.GetSwitchValueASCII("ozone-platform") == "headless";
}

#if BUILDFLAG(IS_LINUX)
// Asked once, at start-up, where blocking is allowed: a relayed command line
// reaches the gate on the UI thread.
bool ConfinedBySnap() {
  static const bool confined = IsConfinedBySnap();
  return confined;
}
#endif

}  // namespace

bool IsSameDirectory(const base::FilePath& a, const base::FilePath& b) {
  const auto identity_a = DirectoryIdentity(a);
  return identity_a.has_value() && identity_a == DirectoryIdentity(b);
}

base::FilePath SpellLikeDefault(const base::FilePath& user_data_dir,
                                const base::FilePath& default_dir) {
  if (user_data_dir != default_dir &&
      IsSameDirectory(user_data_dir, default_dir)) {
    return default_dir;
  }
  return user_data_dir;
}

LaunchFlags ReadLaunchFlags(const base::FilePath& user_data_dir) {
  if (user_data_dir.empty()) {
    return {};
  }
  const base::FilePath path = user_data_dir.Append(chrome::kLocalStateFilename);
  if (!base::PathExists(path)) {
    return {};  // A first run.
  }
  // A file that is there but cannot be read may be held shut by another
  // program; it reads as on, for this launch.
  std::string contents;
  if (!base::ReadFileToString(path, &contents)) {
    LOG(ERROR) << "Cannot read " << path << "; strict launch protection is on.";
    return {.strict = true, .main_profile = true};
  }
  // A broken one takes writing to the profile, which is out of reach for a
  // launcher, and Chromium replaces it during this run - unless strict
  // protection refused the run, which would then refuse every one after.
  const std::optional<base::DictValue> local_state =
      base::JSONReader::ReadDict(contents, base::JSON_PARSE_RFC);
  if (!local_state) {
    LOG(ERROR) << "Cannot parse " << path
               << "; strict launch protection is off.";
    return {};
  }
  return {
      .strict =
          local_state->FindBoolByDottedPath(kGrowserStrictLaunchProtection)
              .value_or(false),
      .main_profile = local_state->FindBoolByDottedPath(kGrowserMainProfile)
                          .value_or(false),
  };
}

void RecordMainProfile(PrefService& local_state) {
  if (chrome::IsUsingDefaultDataDirectory().value_or(false)) {
    local_state.SetBoolean(kGrowserMainProfile, true);
  }
}

std::vector<std::string> RemoveMainProfileSwitches(
    base::CommandLine& command_line,
    bool strict) {
  std::vector<std::string> removed;
  const auto remove = [&](const char* name) {
    if (command_line.HasSwitch(name)) {
      command_line.RemoveSwitch(name);
      removed.emplace_back(name);
    }
  };
  for (const char* name : kMainProfileSwitches) {
    remove(name);
  }
  if (!strict) {
    return removed;
  }
  for (const char* name : kStrictLaunchSwitches) {
    remove(name);
  }
#if BUILDFLAG(IS_LINUX)
  // The snap's confinement leaves the sandbox nothing to work with, so the
  // snap starts with this switch (#226). Anywhere else the sandbox works.
  // --no-zygote goes with it: content refuses to start with it alone.
  if (!ConfinedBySnap()) {
    remove(sandbox::policy::switches::kNoSandbox);
    remove(switches::kNoZygote);
  }
#endif
  // Brave puts its own keys here before this runs, and only when the launch
  // gave none, so another key would sign trials for whoever passed it.
  const char* const key = embedder_support::kOriginTrialPublicKey;
  if (command_line.HasSwitch(key) &&
      command_line.GetSwitchValueASCII(key) != kBraveOriginTrialsPublicKey) {
    command_line.RemoveSwitch(key);
    command_line.AppendSwitchASCII(key, kBraveOriginTrialsPublicKey);
    removed.emplace_back(key);
  }
  return removed;
}

bool GuardMainProfileAtStartup(base::CommandLine& command_line) {
#if BUILDFLAG(IS_LINUX)
  ConfinedBySnap();
#endif
  base::FilePath user_data_dir;
  base::FilePath default_dir;
  if (base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir) &&
      chrome::GetDefaultUserDataDirectory(&default_dir)) {
    const base::FilePath spelled = SpellLikeDefault(user_data_dir, default_dir);
    if (spelled != user_data_dir) {
      LOG(WARNING) << "The user data directory " << user_data_dir
                   << " is the default one, " << spelled << ".";
      // Taken as is: making it absolute would resolve links on POSIX and
      // spell it differently again.
      base::PathService::OverrideAndCreateIfNeeded(
          chrome::DIR_USER_DATA, spelled, /*is_absolute=*/true,
          /*create=*/false);
    }
  }
  const LaunchFlags flags = ReadLaunchFlags(user_data_dir);
  SetStrictLaunchProtectionAtStartup(flags.strict);
  SetMainProfileAtStartup(flags.main_profile);
  if (StrictLaunchProtectionAtStartup()) {
    if (IsWindowless(command_line)) {
      LOG(ERROR) << "A windowless launch is refused under strict launch "
                    "protection.";
      return false;
    }
    // The network service reads it when no --ssl-key-log-file is given.
    base::Environment::Create()->UnSetVar("SSLKEYLOGFILE");
  }
  GuardCommandLine(command_line);
  return true;
}

void GuardCommandLine(base::CommandLine& command_line) {
  // Strict protection and the main-profile mark (growser#505) hold the
  // directory whose Local State carries them, whichever it is: the default
  // directory is whatever XDG_CONFIG_HOME and HOME (Linux) or
  // CFFIXED_USER_HOME (macOS) say, and those are the launcher's to set.
  const bool strict = StrictLaunchProtectionAtStartup();
  if (!strict && !MainProfileAtStartup() &&
      !chrome::IsUsingDefaultDataDirectory().value_or(true)) {
    return;
  }
  for (const std::string& name :
       RemoveMainProfileSwitches(command_line, strict)) {
    LOG(WARNING) << "--" << name << " is ignored on this user data directory.";
  }
}

}  // namespace growser
