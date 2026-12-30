/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#501: the patched line in the original asks the OS to confirm the
// user before an externally installed extension gets its permissions
// (growser_install_auth.h).
#include "brave/browser/extensions/growser_install_auth.h"

#include <chrome/browser/extensions/external_install_error_desktop.cc>
