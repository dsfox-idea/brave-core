// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_SIDEBAR_SIDEBAR_PINNED_TAB_DATA_H_
#define BRAVE_BROWSER_UI_SIDEBAR_SIDEBAR_PINNED_TAB_DATA_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace base {
template <typename T>
class WeakPtr;
}

class BrowserWindowInterface;
class GURL;
struct NavigateParams;

namespace content {
class NavigationThrottleRegistry;
class WebContents;
}

namespace gfx {
class ImageSkia;
}

namespace tabs {
class TabInterface;
}

namespace sidebar {

bool ShouldHostSidebarPinnedTabs(BrowserWindowInterface* browser);

// Counts tabs in the tab strip, including pinned tabs that the sidebar
// does not host.
int CountTabStripTabs(BrowserWindowInterface* browser);

void MaybeAddSidebarPinNavigationThrottle(
    content::NavigationThrottleRegistry& registry);
void MaybeRouteSidebarPinBrowserNavigation(NavigateParams& params);

// Applies the display preference after window and tab model initialization.
void UpdateSidebarPinsForShowPreference(
    base::WeakPtr<BrowserWindowInterface> browser);

// Returns true if the close shortcut can discard the active sidebar pin
// without closing any selected pins in the tab strip.
bool CanCloseSidebarPinWithShortcut(BrowserWindowInterface* browser,
                                    tabs::TabInterface* active_tab);

// Closes one sidebar pin's page and keeps the pin when it belongs to a split.
bool CloseSplitSidebarPin(BrowserWindowInterface* browser,
                          tabs::TabInterface* tab);

// Returns true when the selection contains exactly the active view-only pair.
bool IsOnlyActivePinSplitSelected(BrowserWindowInterface* browser);

// Returns the other tab in a view-only pin split in this window.
tabs::TabInterface* GetPinSplitPartner(BrowserWindowInterface* browser,
                                      tabs::TabInterface* tab);

void SeparatePinSplitForTab(BrowserWindowInterface* browser,
                            tabs::TabInterface* tab);

// Returns true if closing the indicated tabs would leave only discarded pins.
bool ShouldCloseWindowForSidebarPins(BrowserWindowInterface* browser,
                                     bool active_tab_only);

const GURL* GetPinnedTabHomeURL(content::WebContents* contents);
void SetPinnedTabHomeURL(content::WebContents* contents, const GURL& url);
const std::u16string* GetPinnedTabLabel(content::WebContents* contents);
gfx::ImageSkia GetPinnedTabCustomIcon(content::WebContents* contents);
std::string GetPinnedTabEncodedIcon(content::WebContents* contents);
std::string SerializePinnedTabAppearance(content::WebContents* contents);
void RestorePinnedTabAppearance(content::WebContents* contents,
                                std::string_view appearance);
// Growser-gh15: select a Brave Container for this sidebar pin.
struct PinContainerSelection {
  std::vector<std::pair<std::string, std::u16string>> containers;
  std::string selected_id;
};

std::optional<PinContainerSelection> GetPinnedTabContainerSelection(
    BrowserWindowInterface* browser,
    content::WebContents* contents);
bool SetPinnedTabContainer(BrowserWindowInterface* browser,
                           content::WebContents* contents,
                           const std::string& container_id);

void EditSidebarPin(BrowserWindowInterface* browser,
                    content::WebContents* contents,
                    const std::u16string& label,
                    const GURL& home,
                    const std::string& custom_icon);

// Saves the pin's last committed URL without navigating. Returns an empty URL
// if the pin or its current URL is unavailable.
GURL SetSidebarPinHomeToCurrentURL(tabs::TabInterface* tab);

void RememberPinnedTabHomeURL(BrowserWindowInterface* browser,
                              content::WebContents* contents);
void OnPinnedTabStateChanged(tabs::TabInterface* tab);
void OnPinnedTabMoved(tabs::TabInterface* tab);
void CopyPinnedTabHomeURL(content::WebContents* old_contents,
                          content::WebContents* new_contents);

// Removes sidebar pins from a user-initiated close and queues them for
// discard after the tab strip's close transaction ends.
void SchedulePinnedTabDiscards(
    BrowserWindowInterface* browser,
    uint32_t close_types,
    std::vector<content::WebContents*>& closing_contents);

// The legacy discard path can replace the original WebContents.
content::WebContents* DiscardSidebarPin(BrowserWindowInterface* browser,
                                        content::WebContents* contents);

// Runs before activation observers can reload a discarded tab.
void ReopenDiscardedSidebarPin(tabs::TabInterface* tab);

}  // namespace sidebar

#endif  // BRAVE_BROWSER_UI_SIDEBAR_SIDEBAR_PINNED_TAB_DATA_H_
