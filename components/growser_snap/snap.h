/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_SNAP_SNAP_H_
#define BRAVE_COMPONENTS_GROWSER_SNAP_SNAP_H_

#include <string_view>

namespace base {
class Environment;
}

namespace growser {

// The snap (src/brave/snapcraft.yaml) sets GROWSER_SNAP=1 for the app;
// nothing else does. This is the one place the variable's name lives.
bool IsRunningInSnap(base::Environment* env);

// growser#499: whether an AppArmor label is the confinement snapd gives our
// snap's apps ("snap.growser.growser (enforce)"). Unlike the variable above,
// whoever starts the browser cannot give a process this label without
// starting it through the snap.
bool IsSnapConfinementLabel(std::string_view label);

// Whether an executable path is inside our snap ("/snap/growser/...").
bool IsSnapExecutablePath(std::string_view path);

// This process runs as our snap: with AppArmor on, it carries the snap's
// label; without AppArmor, which leaves no label, it is the snap's binary.
// False off Linux. Reads /proc and /sys: call where blocking is allowed.
bool IsConfinedBySnap();

}  // namespace growser

#endif  // BRAVE_COMPONENTS_GROWSER_SNAP_SNAP_H_
