// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_GROWSER_LINUX_KEY_H_
#define BRAVE_BROWSER_GROWSER_LINUX_KEY_H_

class PrefService;

namespace growser {

// growser#480: Growser on Linux kept the key of its cookies and passwords in
// the desktop's secret store under Brave's names, and shared it with Brave.
// True when this person may have such a key, so the key provider should look for
// it once when there is none under our name. False for someone who starts with
// Growser now; the answer is remembered in |local_state|, because the first
// start may end before a key exists.
bool MayUseOldLinuxKey(PrefService& local_state);

}  // namespace growser

#endif  // BRAVE_BROWSER_GROWSER_LINUX_KEY_H_
