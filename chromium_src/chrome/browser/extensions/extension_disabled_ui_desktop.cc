/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#501: the patched line in the original asks the OS to confirm the
// user before an extension gets permissions (growser_install_auth.h).
#include "base/strings/utf_string_conversions.h"
#include "brave/browser/extensions/growser_install_auth.h"

#include <chrome/browser/extensions/extension_disabled_ui_desktop.cc>
