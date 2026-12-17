/* Copyright (c) 2020 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "build/android_buildflags.h"
#include "extensions/buildflags/buildflags.h"

#if BUILDFLAG(ENABLE_EXTENSIONS)
// Growser-212: webharvester's files, served by path from the pak.
#include "brave/components/webharvester/grit/webharvester_resources_map.h"
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)

#include <chrome/browser/extensions/chrome_component_extension_resource_manager.cc>
