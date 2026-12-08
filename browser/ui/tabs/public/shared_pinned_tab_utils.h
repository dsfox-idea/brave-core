/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_UI_TABS_PUBLIC_SHARED_PINNED_TAB_UTILS_H_
#define BRAVE_BROWSER_UI_TABS_PUBLIC_SHARED_PINNED_TAB_UTILS_H_

class BrowserWindowInterface;
class Profile;  // Growser-gh12

// Growser-gh12
namespace content {
class WebContents;
}

namespace brave_tabs {

// Growser-gh12: standard Incognito uses window-local pinned tabs.
bool IsSharedPinnedTabEnabled(const Profile* profile);

// Growser-gh12
// Returns the live contents a shared pin represents, or contents itself for
// an ordinary tab.
content::WebContents* ResolveSharedPinnedTab(content::WebContents* contents);

// Called after a tab of `browser` closes. When only shared pinned tabs remain
// and the profile has another window, closes `browser` without asking, as its
// shared pinned tabs also live in the other window.
void MaybeCloseWindowWithOnlySharedPinnedTabs(BrowserWindowInterface* browser);

}  // namespace brave_tabs

#endif  // BRAVE_BROWSER_UI_TABS_PUBLIC_SHARED_PINNED_TAB_UTILS_H_
