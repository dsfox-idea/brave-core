/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "chrome/browser/ui/startup/startup_browser_creator_impl.h"

#include <memory>       // Growser-gh61
#include <optional>     // Growser-gh61
#include <string_view>  // Growser-gh61
#include <utility>      // Growser-gh61
#include <vector>       // Growser-gh61

#include "base/command_line.h"      // Growser-gh61
// Growser-gh88
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "base/json/json_writer.h"  // Growser-gh61
#include "base/values.h"            // Growser-gh61
#include "brave/browser/ui/startup/brave_startup_tab_provider_impl.h"
#include "brave/components/containers/buildflags/buildflags.h"
// Growser-gh88
#include "brave/components/sidebar/browser/pref_names.h"
#include "brave/components/sidebar/browser/sidebar_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_tabstrip.h"  // Growser-gh61
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
// Growser-gh61
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/startup/startup_browser_creator.h"
#include "chrome/browser/ui/startup/startup_tab_provider.h"
#include "chrome/browser/ui/tabs/pinned_tab_codec.h"       // Growser-gh61
#include "chrome/browser/ui/tabs/tab_enums.h"              // Growser-gh61
#include "chrome/browser/ui/tabs/tab_strip_model.h"        // Growser-gh61
#include "chrome/common/chrome_switches.h"                 // Growser-gh61
#include "components/prefs/pref_service.h"  // Growser-gh88
#include "content/public/browser/navigation_controller.h"  // Growser-gh61
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_entry_restore_context.h"  // Growser-gh61       // Growser-gh61
#include "content/public/browser/web_contents.h"           // Growser-gh61
#include "content/public/common/referrer.h"                // Growser-gh61
// Growser-gh61
#include "third_party/blink/public/common/page_state/page_state.h"  // Growser-gh61
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "url/gurl.h"
#include "url/url_constants.h"  // Growser-gh61

#if BUILDFLAG(ENABLE_CONTAINERS)
#include "brave/browser/containers/container_specifier_utils.h"
#include "content/public/browser/site_instance.h"  // Growser-gh61
#endif  // BUILDFLAG(ENABLE_CONTAINERS)

// Returns true if ephemeral storage for |url|'s domain is scheduled for
// cleanup, in which case |url| is skipped when opening startup tabs.
// Defined in
// browser/ephemeral_storage/ephemeral_storage_session_restore_helpers.cc so the
// startup target does not depend on Brave ephemeral storage.
bool BraveIsScheduledForCleanup(const GURL& url, Profile* profile);

// Growser-gh61
namespace sidebar {

// Growser-gh88
std::optional<StartupTab> DecodeSuspendedSidebarPin(const base::Value& value);
void UpdateSidebarPinsForShowPreference(
    base::WeakPtr<BrowserWindowInterface> browser);
void SetPinnedTabHomeURL(content::WebContents* contents, const GURL& url);
void RestorePinnedTabAppearance(content::WebContents* contents,
                                std::string_view appearance);
content::WebContents* DiscardSidebarPin(BrowserWindowInterface* browser,
                                        content::WebContents* contents);

}  // namespace sidebar

namespace {

// Growser-gh61
void RestoreStartupPinData(const StartupTab& tab,
                           content::WebContents* contents) {
  sidebar::SetPinnedTabHomeURL(contents, tab.url);
  sidebar::RestorePinnedTabAppearance(contents, tab.sidebar_pin_appearance);
}

// Growser-gh61
StartupTabs GetDefaultSidebarPins() {
  constexpr struct {
    const char* label;
    const char* url;
  } kPins[] = {
      {"Gmail", "https://mail.google.com/"},
      {"Calendar", "https://calendar.google.com/calendar/u/0"},
      {"Notion", "https://app.notion.com"},
      {"ChatGPT", "https://chatgpt.com/"},
      {"Claude", "https://claude.ai/new"},
      {"Telegram", "https://web.telegram.org/k/"},
      {"WhatsApp", "https://web.whatsapp.com/"},
  };
  StartupTabs tabs;
  for (const auto& pin : kPins) {
    auto& tab = tabs.emplace_back(GURL(pin.url), StartupTab::Type::kPinned);
    tab.is_sidebar_pinned = true;
    base::DictValue appearance;
    appearance.Set("label", pin.label);
    tab.sidebar_pin_appearance = base::WriteJson(appearance).value_or("");
  }
  return tabs;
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
  // Growser-gh61
  if (!(params.tabstrip_add_types & ADD_PINNED)) {
    Navigate(&params);
    return;
  }

  if (!tab.url.is_valid() || tab.url.SchemeIs(url::kJavaScriptScheme)) {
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
  // Growser-gh61: a page state, as session restore gives an entry that has
  // none. Without it the entry's document sequence number stays unset, the
  // next session saves it so, and the renderer that later commits it is
  // killed (RFH_INVALID_DOCUMENT_SEQUENCE_NUMBER).
  auto restore_context = content::NavigationEntryRestoreContext::Create();
  entries.back()->SetPageState(
      blink::PageState::CreateFromURL(entries.back()->GetURL()),
      restore_context.get());
  contents->GetController().Restore(0, content::RestoreType::kRestored,
                                    &entries);
  RestoreStartupPinData(tab, contents.get());

  // Supplying contents lets Navigate insert the tab without loading its URL.
  params.disposition = ui::mojom::WindowOpenDisposition::kNewBackgroundTab;
  params.tabstrip_index = model->IndexOfFirstNonPinnedTab();
  params.tabstrip_add_types &= ~AddTabTypes::ADD_ACTIVE;
  params.contents_to_insert = std::move(contents);
  Navigate(&params);
  // Growser-gh61
  if (auto* inserted = params.navigated_or_inserted_contents.get()) {
    params.navigated_or_inserted_contents = nullptr;
    params.navigated_or_inserted_contents =
        sidebar::DiscardSidebarPin(browser, inserted);
  }
}

}  // namespace

// Growser-gh61
namespace sidebar {

// Growser-gh88: these rows represent pins that actually closed, so a currently
// open pin with identical URL and metadata is still a distinct pin.
void RestoreSuspendedSidebarPins(BrowserWindowInterface* browser) {
  auto* profile = browser->GetProfile();
  auto* prefs = profile->GetPrefs();
  const auto& saved = prefs->GetList(kSidebarSuspendedPins);
  if (saved.empty()) {
    return;
  }

  base::ListValue remaining;
  for (const auto& value : saved) {
    const auto tab = DecodeSuspendedSidebarPin(value);
    if (!tab || !tab->url.is_valid() ||
        tab->url.SchemeIs(url::kJavaScriptScheme)) {
      continue;
    }
    if (BraveIsScheduledForCleanup(tab->url, profile)) {
      remaining.Append(value.Clone());
      continue;
    }
    NavigateParams params(browser, tab->url, ui::PAGE_TRANSITION_AUTO_TOPLEVEL);
    params.tabstrip_add_types = AddTabTypes::ADD_PINNED;
    BraveNavigateStartupTab(*tab, browser, params);
    if (!params.navigated_or_inserted_contents) {
      remaining.Append(value.Clone());
    }
  }

  PinnedTabCodec::WritePinnedTabs(profile);
  prefs->SetList(kSidebarSuspendedPins, std::move(remaining));
  prefs->CommitPendingWrite();
}

void RestoreStartupSidebarPins(BrowserWindowInterface* browser,
                               bool restore_defaults) {
  auto* profile = browser->GetProfile();
  if (profile->IsOffTheRecord() ||
      // Growser-gh88
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    return;
  }

  // Restore suspended pins after window initialization when the sidebar is
  // enabled. Live pins in an existing Never profile stay in the tab strip
  // until the user explicitly changes the setting.
  if (profile->GetPrefs()->GetInteger(kSidebarShowOption) !=
      static_cast<int>(SidebarService::ShowSidebarOption::kShowNever)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&UpdateSidebarPinsForShowPreference,
                                  browser->GetWeakPtr()));
  }
  if (browser->GetTabStripModel()->IndexOfFirstNonPinnedTab() > 0) {
    return;
  }

  // The profile has one saved pin list. Leave pins in their existing window.
  bool has_open_pins = false;
  ForEachCurrentAndNewBrowserWindowInterfaceOrderedByActivation(
      [browser, profile, &has_open_pins](BrowserWindowInterface* other) {
        has_open_pins =
            other != browser && other->GetProfile() == profile &&
            other->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
            !other->IsDeleteScheduled() &&
            !other->GetTabStripModel()->closing_all() &&
            other->GetTabStripModel()->IndexOfFirstNonPinnedTab() > 0;
        return !has_open_pins;
      });
  if (has_open_pins) {
    return;
  }

  auto tabs = PinnedTabCodec::ReadPinnedTabs(profile);
  // Growser-gh61: the defaults are a new profile's starting set, offered once.
  // An empty list later is the user's choice, and an existing profile that
  // updates keeps the list it had.
  if (tabs.empty() && restore_defaults && profile->IsNewProfile() &&
      !base::CommandLine::ForCurrentProcess()->HasSwitch(
          switches::kDisableDefaultApps)) {
    tabs = GetDefaultSidebarPins();
  }

  for (const StartupTab& tab : tabs) {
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
