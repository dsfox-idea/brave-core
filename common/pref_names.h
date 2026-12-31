/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMMON_PREF_NAMES_H_
#define BRAVE_COMMON_PREF_NAMES_H_

// Boolean pref indicating whether the main web view areas in normal browser
// windows are given margins and rounded corners. The main web view areas
// include the primary tab contents, split view tab contents, and side panel
// contents.
inline constexpr char kWebViewRoundedCorners[] =
    "brave.web_view_rounded_corners";

// Boolean pref indicating whether the app menu button should use the subtle
// (outline-only) Brave logo instead of the full color logo.
inline constexpr char kBraveSubtleAppMenuLogo[] = "brave.subtle_app_menu_logo";

// Growser-gh115: local-state boolean. When false, the browser's own updater
// (Sparkle on macOS) makes no automatic version checks; the user can still
// run one from Settings > System.
inline constexpr char kGrowserUpdatesEnabled[] = "growser.updates_enabled";

// Growser-499: local-state boolean, off by default. Strict launch protection:
// read from the Local State file at start-up and applied until the next one.
inline constexpr char kGrowserStrictLaunchProtection[] =
    "growser.protection.strict_launch";

// Growser-501: local-state boolean, off by default. An accepted extension
// prompt that grants permissions first asks the OS to confirm the user
// (Touch ID, Windows Hello, or the system password).
inline constexpr char kGrowserConfirmExtensionInstalls[] =
    "growser.protection.confirm_extension_installs";

// Growser-505: local-state boolean, set by every run on the default user data
// directory and never cleared. The switch gate reads it from the Local State
// file, so the main profile stays the main profile when a launcher moves the
// default (XDG_CONFIG_HOME, HOME, CFFIXED_USER_HOME).
inline constexpr char kGrowserMainProfile[] = "growser.main_profile";

// Growser-502: local-state boolean, off by default. Site data and history are
// encrypted on disk with a key wrapped by the OS (os_crypt). Read at start-up,
// before the first profile, and applied until the next start.
inline constexpr char kGrowserEncryptStorage[] =
    "growser.protection.encrypt_storage";

// Growser-502: local-state boolean. The last start with the setting on left
// encrypted data no key it had could read; a start with the setting now off
// deletes that data - the user turned it off having been told so.
inline constexpr char kGrowserEncryptStorageLeftWaiting[] =
    "growser.protection.encrypt_storage_left_waiting";

// Growser-502: local-state boolean. A discard the user agreed to could not
// delete everything; the next start goes on with it, the setting on or off.
inline constexpr char kGrowserEncryptStorageDiscardPending[] =
    "growser.protection.encrypt_storage_discard_pending";

// Growser-502: local-state boolean. The setting has been on at some start, so
// a session may exist only encrypted. Never cleared.
inline constexpr char kGrowserEncryptStorageWasOn[] =
    "growser.protection.encrypt_storage_was_on";

#endif  // BRAVE_COMMON_PREF_NAMES_H_
