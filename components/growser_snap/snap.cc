/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_snap/snap.h"

#include <string>

#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "build/build_config.h"

namespace growser {

bool IsRunningInSnap(base::Environment* env) {
  auto value = env->GetVar("GROWSER_SNAP");
  return value && *value == "1";
}

bool IsSnapConfinementLabel(std::string_view label) {
  return label.starts_with("snap.growser.");
}

bool IsConfinedBySnap() {
#if BUILDFLAG(IS_LINUX)
  // The first is the AppArmor-specific file of newer kernels; the second
  // holds the label of whichever security module is the major one.
  for (const char* path :
       {"/proc/self/attr/apparmor/current", "/proc/self/attr/current"}) {
    std::string label;
    if (base::ReadFileToString(base::FilePath(path), &label) &&
        !label.empty()) {
      return IsSnapConfinementLabel(label);
    }
  }
#endif
  return false;
}

}  // namespace growser
