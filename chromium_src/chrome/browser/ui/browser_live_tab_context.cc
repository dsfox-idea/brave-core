// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include <map>
#include <string>
#include <utility>  // Growser-gh61

#include "base/feature_list.h"
#include "brave/browser/sessions/brave_session_keys.h"  // Growser-gh61
#include "brave/browser/ui/tabs/public/shared_pinned_tab_utils.h"  // Growser-gh77
#include "brave/browser/ui/tabs/tree_tab_session_manager.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"  // Growser-gh77
#include "chrome/browser/profiles/profile.h"  // Growser-gh77
#include "chrome/browser/ui/tabs/tab_strip_model.h"  // Growser-gh77
#include "components/sessions/core/tab_restore_types.h"  // Growser-gh77
#include "chrome/browser/ui/tabs/features.h"
#include "components/tabs/public/tab_interface.h"  // Growser-gh61
#include "content/public/browser/web_contents.h"   // Growser-gh61
#include "url/gurl.h"                              // Growser-gh61

// Growser-gh61
namespace sidebar {

const GURL* GetPinnedTabHomeURL(content::WebContents* contents);
std::string SerializePinnedTabAppearance(content::WebContents* contents);
void FinishSidebarPinWindowRestore(BrowserWindowInterface* browser);

}  // namespace sidebar

namespace {

// Growser-gh61: window restore uses this snapshot, independently of the session
// service.
void PopulateSidebarPinExtraData(
    const tabs::TabInterface& tab,
    std::map<std::string, std::string>& extra_data) {
  if (!tab.IsPinned()) {
    return;
  }
  auto* contents = tab.GetContents();
  if (const auto* home = sidebar::GetPinnedTabHomeURL(contents)) {
    extra_data[sidebar::kPinnedTabHomeURLKey] = home->spec();
    if (std::string appearance =
            sidebar::SerializePinnedTabAppearance(contents);
        !appearance.empty()) {
      extra_data[sidebar::kPinnedTabAppearanceKey] = std::move(appearance);
    }
  }
}

// Growser-gh77: shared pins live in every regular window of the profile. A
// reopened window's own pins are already held by the others and reach it from
// the shared-pin service, so restoring them as well doubled every pin.
bool IsSharedPinHeldElsewhere(BrowserWindowInterface* browser,
                              const sessions::tab_restore::Tab& tab) {
  if (!tab.pinned ||
      !brave_tabs::IsSharedPinnedTabEnabled(browser->GetProfile())) {
    return false;
  }
  bool held = false;
  ProfileBrowserCollection::GetForProfile(browser->GetProfile())
      ->ForEach([browser, &held](BrowserWindowInterface* other) {
        held = other != browser &&
               other->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
               other->GetTabStripModel()->IndexOfFirstNonPinnedTab() > 0;
        return !held;
      });
  return held;
}

// Growser-gh61
bool IsSuspendedSidebarPin(content::WebContents* contents) {
  return contents->WasDiscarded() && sidebar::GetPinnedTabHomeURL(contents);
}

// Called from BrowserLiveTabContext::GetExtraDataForTab to record the tree-tab
// position of the tab being closed. Writes kBraveTreeNodeIdKey and
// kBraveTreeParentNodeIdKey, and kBraveTreeNodeCollapsedKey into |extra_data|.
void MaybePopulateTreeTabExtraData(
    BrowserWindowInterface& browser,
    int index,
    std::map<std::string, std::string>& extra_data) {
  if (!base::FeatureList::IsEnabled(tabs::kBraveTreeTab)) {
    return;
  }

  auto* tree_tab_session_manager = TreeTabSessionManager::From(&browser);
  if (!tree_tab_session_manager) {
    // Can be null if the browser isn't a normal browser.
    return;
  }

  tree_tab_session_manager->MaybePopulateTreeTabExtraData(index, &extra_data);
}

}  // namespace

#include <chrome/browser/ui/browser_live_tab_context.cc>
