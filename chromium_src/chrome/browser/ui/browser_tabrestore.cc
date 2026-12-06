// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "chrome/browser/ui/browser_tabrestore.h"

#include <map>          // Growser-gh61
#include <memory>       // Growser-gh61
#include <string>       // Growser-gh61
#include <string_view>  // Growser-gh61
#include <utility>      // Growser-gh61
#include <vector>       // Growser-gh61

#include "base/containers/span.h"                       // Growser-gh61
#include "brave/browser/sessions/brave_session_keys.h"  // Growser-gh61
#include "brave/browser/ui/tabs/tree_tab_session_manager.h"
#include "brave/components/containers/buildflags/buildflags.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"  // Growser-gh61
// Growser-gh61
#include "components/sessions/content/content_serialized_navigation_builder.h"
// Growser-gh61
#include "components/sessions/core/serialized_navigation_entry.h"
#include "content/public/browser/navigation_entry.h"  // Growser-gh61
#include "content/public/browser/web_contents.h"      // Growser-gh61
#include "url/gurl.h"                                 // Growser-gh61
#include "url/url_constants.h"                        // Growser-gh61

#if BUILDFLAG(ENABLE_CONTAINERS)
#include "brave/components/containers/content/browser/tab_restore_utils.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_contents/tab_util.h"
#include "chrome/browser/ui/webui/chrome_web_ui_controller_factory.h"
#endif  // BUILDFLAG(ENABLE_CONTAINERS)

// Growser-gh61
namespace sidebar {

const GURL* GetPinnedTabHomeURL(content::WebContents* contents);
void SetPinnedTabHomeURL(content::WebContents* contents, const GURL& url);
void RestorePinnedTabAppearance(content::WebContents* contents,
                                std::string_view appearance);
bool ShouldHostSidebarPinnedTabs(BrowserWindowInterface* browser);
void EnsureSidebarPinRestoreFallback(BrowserWindowInterface* browser);
content::WebContents* DiscardSidebarPin(BrowserWindowInterface* browser,
                                        content::WebContents* contents);

}  // namespace sidebar

namespace {

// Growser-gh61
void RestoreSidebarPinnedTab(
    BrowserWindowInterface* browser,
    content::WebContents* contents,
    const std::map<std::string, std::string>& extra_data,
    int selected_navigation,
    std::vector<std::unique_ptr<content::NavigationEntry>>& entries) {
  if (selected_navigation < 0 ||
      static_cast<size_t>(selected_navigation) >= entries.size()) {
    return;
  }
  auto& selected_entry = entries[selected_navigation];
  const auto it = extra_data.find(sidebar::kPinnedTabHomeURLKey);
  if (it == extra_data.end()) {
    // Older sessions did not persist a separate home URL.
    if (sidebar::ShouldHostSidebarPinnedTabs(browser)) {
      sidebar::SetPinnedTabHomeURL(contents, selected_entry->GetVirtualURL());
    }
    return;
  }

  const GURL home_url(it->second);
  if (!home_url.is_valid() || home_url.SchemeIs(url::kJavaScriptScheme)) {
    return;
  }
  sidebar::SetPinnedTabHomeURL(contents, home_url);
  if (const auto appearance = extra_data.find(sidebar::kPinnedTabAppearanceKey);
      appearance != extra_data.end()) {
    sidebar::RestorePinnedTabAppearance(contents, appearance->second);
  }
  if (selected_entry->GetVirtualURL() == home_url) {
    return;
  }

  // The selected entry's PageState, referrer and POST data belong to the
  // previously visited page. Use a clean navigation for the sidebar pin.
  sessions::SerializedNavigationEntry navigation;
  navigation.set_index(selected_navigation);
  navigation.set_virtual_url(home_url);
  auto home_entries =
      sessions::ContentSerializedNavigationBuilder::ToNavigationEntries(
          base::span_from_ref(navigation), contents->GetBrowserContext());
  selected_entry = std::move(home_entries.front());
}

#if BUILDFLAG(ENABLE_CONTAINERS)
void MaybeSetContainerSiteInstance(
    BrowserWindowInterface* browser,
    base::span<const sessions::SerializedNavigationEntry> navigations,
    int selected_navigation,
    content::WebContents::CreateParams* create_params) {
  auto storage_partition_config =
      containers::GetStoragePartitionConfigToRestore(
          browser->GetProfile(), navigations, selected_navigation);
  if (!storage_partition_config) {
    return;
  }

  // Skips WebUI URLs even when a container partition applies, since eagerly
  // assigning their SiteInstance here would undo https://crrev.com/c/8287626.
  const GURL& url = navigations[selected_navigation].virtual_url();
  if (ChromeWebUIControllerFactory::GetInstance()->UseWebUIForURL(
          browser->GetProfile(), url)) {
    return;
  }
  create_params->site_instance = tab_util::GetSiteInstanceForNewTab(
      browser->GetProfile(), url, std::move(storage_partition_config));
}
#endif  // BUILDFLAG(ENABLE_CONTAINERS)

content::WebContents* MaybeRestoreTabTreeHierarchy(
    BrowserWindowInterface* browser,
    content::WebContents* restored_web_contents,
    const std::map<std::string, std::string>& extra_data) {
  if (auto* tree_tab_session_manager = TreeTabSessionManager::From(browser)) {
    // tree tab session manager is only available when the browser is normal
    // browser.
    tree_tab_session_manager->MaybeRestoreTabTreeHierarchy(
        restored_web_contents, extra_data);
  }
  return restored_web_contents;
}

}  // namespace

#include <chrome/browser/ui/browser_tabrestore.cc>
