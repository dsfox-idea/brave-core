// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/growser_main_profile_switch_gate.h"

#include <cstdint>
#include <optional>
#include <utility>

#include "apps/switches.h"
#include "base/command_line.h"
#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "build/build_config.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_paths_internal.h"
#include "chrome/common/chrome_switches.h"
#include "components/network_session_configurator/common/network_switches.h"
#include "content/public/common/content_switches.h"
#include "extensions/common/switches.h"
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
    switches::kRendererCmdPrefix,
    switches::kUtilityCmdPrefix,
    switches::kGpuLauncher,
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

std::vector<std::string> RemoveMainProfileSwitches(
    base::CommandLine& command_line) {
  std::vector<std::string> removed;
  for (const char* name : kMainProfileSwitches) {
    if (command_line.HasSwitch(name)) {
      command_line.RemoveSwitch(name);
      removed.emplace_back(name);
    }
  }
  return removed;
}

void GuardMainProfileAtStartup(base::CommandLine& command_line) {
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
  GuardCommandLine(command_line);
}

void GuardCommandLine(base::CommandLine& command_line) {
  if (!chrome::IsUsingDefaultDataDirectory().value_or(true)) {
    return;
  }
  for (const std::string& name : RemoveMainProfileSwitches(command_line)) {
    LOG(WARNING) << "--" << name
                 << " is ignored on the default user data directory.";
  }
}

}  // namespace growser
