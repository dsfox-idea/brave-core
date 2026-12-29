/* Copyright (c) 2020 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "build/android_buildflags.h"
#include "extensions/buildflags/buildflags.h"

// The Brave extension is desktop-only.
#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "brave/components/brave_extension/buildflags/buildflags.h"  // Growser-503
#if BUILDFLAG(ENABLE_BRAVE_EXTENSION)  // Growser-503
#include "brave/components/brave_extension/grit/brave_extension_generated_map.h"
#include "brave/components/brave_extension/grit/brave_extension_resources_map.h"
#endif
// Growser-503: the Web Store label's files.
#include "brave/components/growser_webstore/grit/growser_webstore_resources_map.h"
// Growser-212: webharvester's files, served by path from the pak.
#include "brave/components/webharvester/grit/webharvester_resources_map.h"
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)

#include <chrome/browser/extensions/chrome_component_extension_resource_manager.cc>
