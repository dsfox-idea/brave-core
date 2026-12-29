/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_GROWSER_LAUNCH_PROTECTION_H_
#define BRAVE_BROWSER_GROWSER_LAUNCH_PROTECTION_H_

namespace growser {

// growser#499: the "Strict launch protection" setting as start-up read it. It
// applies from one start-up to the next, to the switch gate and to extensions
// alike. Its own target, so both can depend on it.
bool StrictLaunchProtectionAtStartup();
void SetStrictLaunchProtectionAtStartup(bool on);

// growser#505: whether start-up found the main-profile mark in the Local State
// of the directory it opened.
bool MainProfileAtStartup();
void SetMainProfileAtStartup(bool main_profile);

}  // namespace growser

#endif  // BRAVE_BROWSER_GROWSER_LAUNCH_PROTECTION_H_
