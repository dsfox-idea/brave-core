/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/growser_launch_protection.h"

namespace growser {

namespace {
bool g_strict_launch_protection = false;
bool g_main_profile = false;
}  // namespace

bool StrictLaunchProtectionAtStartup() {
  return g_strict_launch_protection;
}

void SetStrictLaunchProtectionAtStartup(bool on) {
  g_strict_launch_protection = on;
}

bool MainProfileAtStartup() {
  return g_main_profile;
}

void SetMainProfileAtStartup(bool main_profile) {
  g_main_profile = main_profile;
}

}  // namespace growser
