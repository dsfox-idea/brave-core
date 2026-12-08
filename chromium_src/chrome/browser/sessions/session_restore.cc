/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <algorithm>  // Growser-gh61
#include <iterator>   // Growser-gh61
#include <vector>     // Growser-gh61

#include "brave/browser/sessions/brave_session_keys.h"  // Growser-gh61
#include "brave/components/containers/buildflags/buildflags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/resource_coordinator/tab_lifecycle_unit_external.h"  // Growser-gh77
#include "chrome/browser/sessions/session_restore.h"  // Growser-gh29
// Growser-gh61
#include "chrome/browser/sessions/session_restore_delegate.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/startup/startup_tab.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/sessions/core/session_types.h"
#include "components/tabs/public/tab_interface.h"  // Growser-gh29
#include "content/public/browser/navigation_controller.h"  // Growser-gh29
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#include "url/url_constants.h"  // Growser-gh61

#if BUILDFLAG(ENABLE_CONTAINERS)
#include "brave/browser/containers/container_specifier_utils.h"
#endif  // BUILDFLAG(ENABLE_CONTAINERS)

// Returns true if the ephemeral storage for |url|'s domain is scheduled for
// cleanup, in which case the tab should not be restored.
// Implemented in
// browser/ephemeral_storage/ephemeral_storage_session_restore_helpers.cc so
// that the upstream sessions target does not depend on Brave ephemeral storage.
bool BraveIsScheduledForCleanup(const GURL& url, Profile* profile);

// Growser-gh61
namespace sidebar {

const GURL* GetPinnedTabHomeURL(content::WebContents* contents);
void FinishSidebarPinWindowRestore(BrowserWindowInterface* browser);
bool ShouldHostSidebarPinnedTabs(BrowserWindowInterface* browser);
void RestoreStartupSidebarPins(BrowserWindowInterface* browser,
                               bool restore_defaults);

}  // namespace sidebar

// Growser-gh29
namespace resource_coordinator {

bool DiscardUnloadedRestoredTab(content::WebContents* contents);

}  // namespace resource_coordinator

namespace {

// Growser-gh61
bool IsSuspendedSidebarPin(content::WebContents* contents) {
  return contents->WasDiscarded() && sidebar::GetPinnedTabHomeURL(contents);
}

// Growser-gh61
bool IsSidebarPinInSavedWindow(const sessions::SessionTab& tab) {
  const auto it = tab.extra_data.find(sidebar::kPinnedTabHomeURLKey);
  if (!tab.pinned || it == tab.extra_data.end()) {
    return false;
  }
  const GURL home(it->second);
  return home.is_valid() && !home.SchemeIs(url::kJavaScriptScheme);
}

// Growser-gh61
int GetSelectedTabIndexForSidebarPinRestore(
    const sessions::SessionWindow& window,
    BrowserWindowInterface* browser,
    int selected_tab_index,
    bool restore_pins_from_preferences) {
  const bool hosts_sidebar_pins = sidebar::ShouldHostSidebarPinnedTabs(browser);
  const auto needs_ordinary_tab = [&](const sessions::SessionTab& tab) {
    return (restore_pins_from_preferences && tab.pinned) ||
           (hosts_sidebar_pins && IsSidebarPinInSavedWindow(tab));
  };
  if (!needs_ordinary_tab(*window.tabs[selected_tab_index])) {
    return selected_tab_index;
  }

  const auto next = std::ranges::find_if(window.tabs, [&](const auto& tab) {
    return !tab->navigations.empty() && !needs_ordinary_tab(*tab);
  });
  return next == window.tabs.end()
             ? TabStripModel::kNoTab
             : static_cast<int>(std::distance(window.tabs.begin(), next));
}

// Growser-gh29: startup restore leaves background tabs unloaded (discarded)
// until they are activated.
bool ShouldDiscardRestoredTab(content::WebContents* contents) {
  const auto* tab = tabs::TabInterface::MaybeGetFromContents(contents);
  const auto* browser = tab ? tab->GetBrowserWindowInterface() : nullptr;
  return browser && browser->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
         !tab->IsActivated() &&
         contents->GetVisibility() == content::Visibility::HIDDEN;
}

// Growser-gh77: a window's first restored tab is active for a moment - the
// strip activates the first tab it gets - and starts loading before the
// selected tab takes over, so it is no longer an unloaded tab to discard in
// place. Discard it like any other loaded background tab.
bool DeferRestoredTab(content::WebContents* contents) {
  if (contents->GetController().NeedsReload()) {
    return resource_coordinator::DiscardUnloadedRestoredTab(contents);
  }
  auto* unit =
      resource_coordinator::TabLifecycleUnitExternal::FromWebContents(contents);
  return unit && unit->DiscardTab(
                     resource_coordinator::mojom::LifecycleUnitDiscardReason::
                         EXTERNAL);
}

// Growser-gh61, Growser-gh29
void LoadRestoredTabs(
    const std::vector<SessionRestoreDelegate::RestoredTab>& restored_tabs,
    base::TimeTicks restore_started,
    bool defer_background_tabs) {
  std::vector<SessionRestoreDelegate::RestoredTab> tabs_to_load;
  tabs_to_load.reserve(restored_tabs.size());
  for (const auto& tab : restored_tabs) {
    auto* contents = tab.contents();
    if (IsSuspendedSidebarPin(contents) ||
        (defer_background_tabs && ShouldDiscardRestoredTab(contents) &&
         DeferRestoredTab(contents))) {  // Growser-gh77
      continue;
    }
    tabs_to_load.push_back(tab);
  }
  if (defer_background_tabs && tabs_to_load.empty() && !restored_tabs.empty()) {
    SessionRestore::OnTabLoaderFinishedLoadingTabs();
    return;
  }
  SessionRestoreDelegate::RestoreTabs(tabs_to_load, restore_started);
}

void BraveNavigateStartupTab(const StartupTab& tab,
                             BrowserWindowInterface* browser,
                             NavigateParams& params) {
#if BUILDFLAG(ENABLE_CONTAINERS)
  if (!params.storage_partition_config) {
    params.storage_partition_config =
        containers::GetStoragePartitionConfigForContainerSpecifier(
            browser->GetProfile(), tab.container);
  }
#endif
  Navigate(&params);
}

// Returns the index of the first tab to be made an active if the active tab is
// deleted, or simply the index of the existing active tab. The index of the
// newly added fallback tab if the tab strip was empty, or kNoTab as a fail
// state.
int MaybeAddFallbackTabIfEmpty(BrowserWindowInterface* browser) {
  if (!browser->GetTabStripModel()->empty()) {
    auto index = browser->GetTabStripModel()->active_index();
    return index == TabStripModel::kNoTab ? 0 : index;
  }
  if (const auto* contents =
          chrome::AddAndReturnTabAt(browser, GURL(), -1, true)) {
    return browser->GetTabStripModel()->GetIndexOfWebContents(contents);
  }

  return TabStripModel::kNoTab;
}

}  // namespace

#include <chrome/browser/sessions/session_restore.cc>
