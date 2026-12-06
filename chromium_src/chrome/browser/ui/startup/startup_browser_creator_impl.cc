/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "chrome/browser/ui/startup/startup_browser_creator_impl.h"

#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "brave/browser/ui/startup/brave_startup_tab_provider_impl.h"
#include "brave/components/containers/buildflags/buildflags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/startup/startup_browser_creator.h"
#include "chrome/browser/ui/startup/startup_tab_provider.h"
#include "chrome/browser/ui/tabs/pinned_tab_codec.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/referrer.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "url/gurl.h"

#if BUILDFLAG(ENABLE_CONTAINERS)
#include "brave/browser/containers/container_specifier_utils.h"
#include "content/public/browser/site_instance.h"
#endif  // BUILDFLAG(ENABLE_CONTAINERS)

// Returns true if ephemeral storage for |url|'s domain is scheduled for
// cleanup, in which case |url| is skipped when opening startup tabs.
// Defined in
// browser/ephemeral_storage/ephemeral_storage_session_restore_helpers.cc so the
// startup target does not depend on Brave ephemeral storage.
bool BraveIsScheduledForCleanup(const GURL& url, Profile* profile);

namespace sidebar {

bool ShouldHostSidebarPinnedTabs(BrowserWindowInterface* browser);
void SetPinnedTabHomeURL(content::WebContents* contents, const GURL& url);
void RestorePinnedTabAppearance(content::WebContents* contents,
                                std::string_view appearance);
content::WebContents* DiscardSidebarPin(BrowserWindowInterface* browser,
                                        content::WebContents* contents);

}  // namespace sidebar

namespace {

void RestoreStartupPinData(const StartupTab& tab,
                           content::WebContents* contents) {
  sidebar::SetPinnedTabHomeURL(contents, tab.url);
  sidebar::RestorePinnedTabAppearance(contents, tab.sidebar_pin_appearance);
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
  if (!(params.tabstrip_add_types & ADD_PINNED)) {
    Navigate(&params);
    return;
  }

  if (!sidebar::ShouldHostSidebarPinnedTabs(browser)) {
    Navigate(&params);
    if (tab.is_sidebar_pinned && params.navigated_or_inserted_contents) {
      RestoreStartupPinData(tab, params.navigated_or_inserted_contents);
    }
    return;
  }

  if (!tab.url.is_valid()) {
    return;
  }

  auto* model = browser->GetTabStripModel();
  // The model activates its first tab even when inserted in the background.
  if (model->empty()) {
    chrome::AddTabAt(browser, GURL(), -1, /*foreground=*/true);
  }

  auto* profile = browser->GetProfile();
  content::WebContents::CreateParams create_params(profile);
  create_params.initially_hidden = true;
  create_params.desired_renderer_state =
      content::WebContents::CreateParams::kNoRendererProcess;
#if BUILDFLAG(ENABLE_CONTAINERS)
  if (params.storage_partition_config &&
      !params.storage_partition_config->is_default()) {
    create_params.site_instance =
        content::SiteInstance::CreateForFixedStoragePartition(
            profile, tab.url, *params.storage_partition_config);
  }
#endif

  auto contents = content::WebContents::Create(create_params);
  std::vector<std::unique_ptr<content::NavigationEntry>> entries;
  entries.push_back(content::NavigationController::CreateNavigationEntry(
      tab.url, content::Referrer(), params.initiator_origin,
      /*initiator_base_url=*/std::nullopt, params.transition,
      /*is_renderer_initiated=*/false, params.extra_headers, profile,
      /*blob_url_loader_factory=*/nullptr));
  contents->GetController().Restore(0, content::RestoreType::kRestored,
                                    &entries);
  RestoreStartupPinData(tab, contents.get());

  // Supplying contents lets Navigate insert the tab without loading its URL.
  params.disposition = ui::mojom::WindowOpenDisposition::kNewBackgroundTab;
  params.tabstrip_index = model->IndexOfFirstNonPinnedTab();
  params.tabstrip_add_types &= ~AddTabTypes::ADD_ACTIVE;
  params.contents_to_insert = std::move(contents);
  Navigate(&params);
  if (auto* inserted = params.navigated_or_inserted_contents.get()) {
    params.navigated_or_inserted_contents = nullptr;
    params.navigated_or_inserted_contents =
        sidebar::DiscardSidebarPin(browser, inserted);
  }
}

}  // namespace

namespace sidebar {

void RestoreStartupSidebarPins(BrowserWindowInterface* browser) {
  auto* profile = browser->GetProfile();
  if (profile->IsOffTheRecord() || !browser->GetTabStripModel()->empty() ||
      !ShouldHostSidebarPinnedTabs(browser)) {
    return;
  }

  // A new window alongside an existing one should not duplicate its app bar.
  bool has_other_window = false;
  ForEachCurrentAndNewBrowserWindowInterfaceOrderedByActivation(
      [browser, profile, &has_other_window](BrowserWindowInterface* other) {
        has_other_window =
            other != browser && other->GetProfile() == profile &&
            other->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
            !other->IsDeleteScheduled() &&
            !other->GetTabStripModel()->closing_all();
        return !has_other_window;
      });
  if (has_other_window) {
    return;
  }

  for (const StartupTab& tab : PinnedTabCodec::ReadPinnedTabs(profile)) {
    if (tab.type != StartupTab::Type::kPinned || !tab.url.is_valid() ||
        BraveIsScheduledForCleanup(tab.url, profile)) {
      continue;
    }
    NavigateParams params(browser, tab.url, ui::PAGE_TRANSITION_AUTO_TOPLEVEL);
    params.tabstrip_add_types = AddTabTypes::ADD_PINNED;
    BraveNavigateStartupTab(tab, browser, params);
  }
}

}  // namespace sidebar

#define StartupTabProviderImpl BraveStartupTabProviderImpl

#include <chrome/browser/ui/startup/startup_browser_creator_impl.cc>

#undef StartupTabProviderImpl
