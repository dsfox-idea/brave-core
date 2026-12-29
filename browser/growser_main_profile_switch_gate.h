// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_GROWSER_MAIN_PROFILE_SWITCH_GATE_H_
#define BRAVE_BROWSER_GROWSER_MAIN_PROFILE_SWITCH_GATE_H_

#include <string>
#include <vector>

namespace base {
class CommandLine;
class FilePath;
}  // namespace base

class PrefService;

// brave-core#122: switches that hand the main profile to whoever starts the
// browser (a debugging port, extensions, a replaced DevTools front-end,
// programs launched in place of the browser's own processes, ...) are
// removed when the browser runs on the default user data directory - from
// its own command line before anything reads them, and from a command line a
// second launch relays to it. A directory the default once was keeps the
// protection (growser#505). Any other --user-data-dir keeps them, which is
// how tests and our tools run.
namespace growser {

// Whether |a| and |b| are one existing directory, however each is spelled:
// letter case, short names, junctions and symbolic links all compare equal.
bool IsSameDirectory(const base::FilePath& a, const base::FilePath& b);

// |default_dir| when |user_data_dir| is that directory spelled another way,
// |user_data_dir| otherwise.
base::FilePath SpellLikeDefault(const base::FilePath& user_data_dir,
                                const base::FilePath& default_dir);

// What the Local State file in |user_data_dir| says about the launch. Read
// from the file because start-up gates the switches before anything loads
// Local State. Both are false when the file is missing, does not set them, or
// cannot be parsed; both are true when it is there but cannot be read.
// GuardMainProfileAtStartup() records them in growser_launch_protection.h.
struct LaunchFlags {
  // growser#499: the "Strict launch protection" setting.
  bool strict = false;
  // growser#505: a run on the default directory has used this one.
  bool main_profile = false;
};
LaunchFlags ReadLaunchFlags(const base::FilePath& user_data_dir);

// growser#505: marks |local_state| as the main profile's when this run is on
// the default user data directory. Never clears the mark.
void RecordMainProfile(PrefService& local_state);

// Removes every gated switch from |command_line|, and with |strict| the
// strict-protection switches too (also --no-sandbox on Linux outside the
// snap) and puts Brave's origin-trial keys in place of any other; returns the
// names removed or replaced.
std::vector<std::string> RemoveMainProfileSwitches(
    base::CommandLine& command_line,
    bool strict);

// Browser process start-up, once DIR_USER_DATA is set: spells DIR_USER_DATA
// the way the default directory is spelled when the two are one directory,
// so chrome::IsUsingDefaultDataDirectory() answers for the directory, reads
// the strict protection setting from it, then calls GuardCommandLine(). With
// strict protection on, the SSLKEYLOGFILE variable leaves this process's
// environment too, and a windowless launch is refused: false means the
// browser must not start.
bool GuardMainProfileAtStartup(base::CommandLine& command_line);

// Removes the gated switches from |command_line| - its own command line at
// start-up, and a command line a second launch relays to it: the
// brave-core#122 ones when this browser runs on the default user data
// directory or on one marked as the main profile (growser#505), all of them
// on any directory that turned strict protection on.
void GuardCommandLine(base::CommandLine& command_line);

}  // namespace growser

#endif  // BRAVE_BROWSER_GROWSER_MAIN_PROFILE_SWITCH_GATE_H_
