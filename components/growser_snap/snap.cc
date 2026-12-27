/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_snap/snap.h"

#include <string>

#include "base/base_paths.h"
#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "build/build_config.h"

namespace growser {

bool IsRunningInSnap(base::Environment* env) {
  auto value = env->GetVar("GROWSER_SNAP");
  return value && *value == "1";
}

// A parallel install is the instance "growser_<key>".
bool IsSnapConfinementLabel(std::string_view label) {
  return label.starts_with("snap.growser.") ||
         label.starts_with("snap.growser_");
}

bool IsSnapExecutablePath(std::string_view path) {
  return path.starts_with("/snap/growser/") ||
         path.starts_with("/snap/growser_");
}

bool IsConfinedBySnap() {
#if BUILDFLAG(IS_LINUX)
  std::string apparmor;
  if (base::ReadFileToString(
          base::FilePath("/sys/module/apparmor/parameters/enabled"),
          &apparmor) &&
      apparmor.starts_with("Y")) {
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
    return false;
  }
  // Without AppArmor snapd confines with seccomp alone and leaves no label.
  // What is left is the binary: only root can put one under /snap, and the
  // snap's has no sandbox helper (#226).
  base::FilePath exe;
  return base::PathService::Get(base::FILE_EXE, &exe) &&
         IsSnapExecutablePath(exe.value());
#else
  return false;
#endif
}

}  // namespace growser
