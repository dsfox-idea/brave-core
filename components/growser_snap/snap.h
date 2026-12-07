/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_SNAP_SNAP_H_
#define BRAVE_COMPONENTS_GROWSER_SNAP_SNAP_H_

namespace base {
class Environment;
}

namespace growser {

// The snap (src/brave/snapcraft.yaml) sets GROWSER_SNAP=1 for the app;
// nothing else does. This is the one place the variable's name lives.
bool IsRunningInSnap(base::Environment* env);

}  // namespace growser

#endif  // BRAVE_COMPONENTS_GROWSER_SNAP_SNAP_H_
