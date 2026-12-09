// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/sidebar/sidebar_pinned_tab_data.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/containers/flat_set.h"
#include "base/containers/span.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/numerics/byte_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/supports_user_data.h"
#include "base/task/sequenced_task_runner.h"
#include "base/unguessable_token.h"
#include "base/values.h"
#include "brave/browser/sessions/brave_session_keys.h"
#include "brave/browser/ui/sidebar/sidebar_controller.h"
#include "brave/browser/ui/sidebar/sidebar_utils.h"
#include "brave/browser/ui/tabs/public/shared_pinned_tab_utils.h"
#include "brave/browser/ui/tabs/public/vertical_tab_controller.h"
#include "brave/components/containers/buildflags/buildflags.h"
#include "brave/components/sidebar/browser/pref_names.h"
#include "brave/components/sidebar/browser/sidebar_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/tabs/pinned_tab_codec.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "content/public/common/referrer.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/page_transition_types.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image_skia.h"
#include "url/gurl.h"
#include "url/url_constants.h"

#if BUILDFLAG(ENABLE_CONTAINERS)
#include "brave/browser/containers/container_specifier_utils.h"
#include "brave/browser/containers/containers_service_factory.h"
#include "brave/components/containers/content/browser/containers_web_contents_user_data.h"
#include "brave/components/containers/content/browser/storage_partition_utils.h"
#include "brave/components/containers/core/browser/containers_service.h"
#include "brave/components/containers/core/common/features.h"
#include "brave/components/containers/core/mojom/containers.mojom.h"
#include "content/public/browser/navigation_entry_restore_context.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition_config.h"
#include "third_party/blink/public/common/page_state/page_state.h"

namespace brave_tabs {
content::WebContents* ResolveSharedPinnedTab(content::WebContents* contents);
}  // namespace brave_tabs
#endif

namespace sidebar {

std::optional<base::Value> EncodeSuspendedSidebarPin(
    content::WebContents* contents);
void RestoreSuspendedSidebarPins(BrowserWindowInterface* browser);

namespace {

const char kRestoreFallbackTabKey = 0;
constexpr size_t kMaxPinLabelLength = 256;
constexpr size_t kMaxEncodedIconSize = 16 * 1024;
constexpr uint32_t kMaxIconDimension = 64;

gfx::ImageSkia DecodePinIcon(const std::string& encoded) {
  std::string png;
  if (encoded.empty() || encoded.size() > kMaxEncodedIconSize ||
      !base::Base64Decode(encoded, &png) || png.size() < 24) {
    return {};
  }

  // PNG starts with the signature and IHDR. Bound dimensions before the
  // decoder allocates a bitmap, even when reading old profile data.
  if (!png.starts_with("\x89PNG\r\n\x1a\n") ||
      png.compare(12, 4, "IHDR") != 0) {
    return {};
  }
  const auto bytes = base::as_byte_span(png);
  if (base::U32FromBigEndian(bytes.subspan<16, 4>()) > kMaxIconDimension ||
      base::U32FromBigEndian(bytes.subspan<20, 4>()) > kMaxIconDimension) {
    return {};
  }
  const SkBitmap bitmap = gfx::PNGCodec::Decode(bytes);
  return bitmap.drawsNothing() ? gfx::ImageSkia()
                               : gfx::ImageSkia::CreateFrom1xBitmap(bitmap);
}

class SidebarPinnedTabData
    : public content::WebContentsUserData<SidebarPinnedTabData> {
 public:
  static void Remove(content::WebContents* contents) {
    contents->RemoveUserData(UserDataKey());
  }

  void SetAppearance(const std::u16string& new_label,
                     const std::string& new_icon) {
    label = new_label.substr(0, kMaxPinLabelLength);
    if (new_icon == encoded_icon) {
      return;
    }
    icon = DecodePinIcon(new_icon);
    encoded_icon = icon.isNull() ? std::string() : new_icon;
  }

  GURL url;
  std::u16string label;
  std::string encoded_icon;
  gfx::ImageSkia icon;
  bool reopen_at_home = false;

 private:
  friend class content::WebContentsUserData<SidebarPinnedTabData>;
  WEB_CONTENTS_USER_DATA_KEY_DECL();

  SidebarPinnedTabData(content::WebContents* contents, const GURL& home)
      : WebContentsUserData(*contents), url(home) {}
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(SidebarPinnedTabData);

// Identifies the saved row for a pin whose standard close can show a dialog.
// The ID is independent of the URL so cancelling one close preserves any
// other pins that have the same appearance and starting URL.
constexpr char kSuspendedPinCloseId[] = "sidebar_pin_close_id";

class PendingSidebarPinClose
    : public content::WebContentsObserver,
      public content::WebContentsUserData<PendingSidebarPinClose> {
 public:
  void BeforeUnloadFired(bool proceed) override {
    if (proceed) {
      return;
    }

    auto* contents = web_contents();
    auto* profile = Profile::FromBrowserContext(contents->GetBrowserContext());
    {
      ScopedListPrefUpdate saved(profile->GetPrefs(), kSidebarSuspendedPins);
      saved->EraseIf([this](const base::Value& row) {
        const auto* dict = row.GetIfDict();
        const auto* id = dict ? dict->FindString(kSuspendedPinCloseId) : nullptr;
        return id && *id == id_;
      });
    }
    ResumeRestore();
    contents->RemoveUserData(UserDataKey());
  }

  void WebContentsDestroyed() override { ResumeRestore(); }

 private:
  friend class content::WebContentsUserData<PendingSidebarPinClose>;
  WEB_CONTENTS_USER_DATA_KEY_DECL();

  PendingSidebarPinClose(content::WebContents* contents,
                         base::WeakPtr<BrowserWindowInterface> browser,
                         std::string id)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<PendingSidebarPinClose>(*contents),
        browser_(std::move(browser)),
        id_(std::move(id)) {}

  void ResumeRestore() {
    if (browser_ &&
        browser_->GetProfile()->GetPrefs()->GetInteger(kSidebarShowOption) !=
            static_cast<int>(SidebarService::ShowSidebarOption::kShowNever)) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&UpdateSidebarPinsForShowPreference, browser_));
    }
  }

  base::WeakPtr<BrowserWindowInterface> browser_;
  std::string id_;
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(PendingSidebarPinClose);

bool HasPendingSidebarPinClose(Profile* profile) {
  bool pending = false;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        if (window->GetProfile() == profile) {
          pending = std::ranges::any_of(
              *window->GetTabStripModel(), [](tabs::TabInterface* tab) {
                return PendingSidebarPinClose::FromWebContents(
                           tab->GetContents()) != nullptr;
              });
        }
        return !pending;
      });
  return pending;
}

void SavePinSessionData(BrowserWindowInterface* browser,
                        content::WebContents* contents) {
  auto* service =
      SessionServiceFactory::GetForProfileIfExisting(browser->GetProfile());
  const auto tab_id = sessions::SessionTabHelper::IdForTab(contents);
  if (service && tab_id.is_valid()) {
    const auto* home = GetPinnedTabHomeURL(contents);
    service->AddTabExtraData(browser->GetSessionID(), tab_id,
                             kPinnedTabHomeURLKey, home ? home->spec() : "");
    service->AddTabExtraData(browser->GetSessionID(), tab_id,
                             kPinnedTabAppearanceKey,
                             SerializePinnedTabAppearance(contents));
  }
}

void DiscardPins(base::WeakPtr<BrowserWindowInterface> browser,
                 std::vector<tabs::TabHandle> pins) {
  if (!browser) {
    return;
  }
  auto* model = browser->GetTabStripModel();
  if (model->closing_all()) {
    return;
  }

  base::flat_set<tabs::TabHandle> discarding;
  for (auto handle : pins) {
    auto* tab = handle.Get();
    if (tab && tab->GetBrowserWindowInterface() == browser.get() &&
        tab->IsPinned() && !IsWebPanelTab(browser.get(), tab->GetContents())) {
      discarding.insert(handle);
    }
  }

  if (auto* active = model->GetActiveTab();
      active && discarding.contains(active->GetHandle())) {
    const int active_index = model->active_index();
    const int count = model->count();
    auto can_activate = [&](tabs::TabInterface* next) {
      return !discarding.contains(next->GetHandle()) &&
             !(next->IsPinned() && next->GetContents()->WasDiscarded()) &&
             !IsWebPanelTab(browser.get(), next->GetContents());
    };
    int next_index = -1;
    // Keep the surviving pane in view if the active split pin is closing.
    for (auto* foreground_tab : model->GetForegroundTabs()) {
      if (can_activate(foreground_tab)) {
        next_index = model->GetIndexOfTab(foreground_tab);
        break;
      }
    }
    if (next_index < 0) {
      if (auto* partner = GetPinSplitPartner(browser.get(), active);
          partner && partner->GetBrowserWindowInterface() == browser.get() &&
          can_activate(partner)) {
        next_index = model->GetIndexOfTab(partner);
      }
    }
    for (int offset = 1; next_index < 0 && offset < count; ++offset) {
      const int index = (active_index + offset) % count;
      if (can_activate(model->GetTabAtIndex(index))) {
        next_index = index;
      }
    }
    if (auto split = active->GetSplit()) {
      model->RemoveSplit(*split);
    }
    if (next_index >= 0) {
      model->ActivateTabAt(next_index);
    } else {
      model->delegate()->AddTabAt(GURL(), -1, /*foreground=*/true);
    }
  }

  for (auto handle : pins) {
    auto* tab = handle.Get();
    if (!discarding.contains(handle) || !tab || tab->IsActivated() ||
        tab->GetBrowserWindowInterface() != browser.get()) {
      continue;
    }

    // A discard keeps the tab in the model. Separate the split first so its
    // view no longer hosts the page that is about to be discarded.
    if (auto split = tab->GetSplit()) {
      model->RemoveSplit(*split);
    } else {
      SeparatePinSplitForTab(browser.get(), tab);
    }
    auto* contents = tab->GetContents();
    RememberPinnedTabHomeURL(browser.get(), contents);
    DiscardSidebarPin(browser.get(), contents);
  }
}

// Growser-gh61: whether the sidebar shows |tab| right now. Pins that do not
// fit, and every pin while a mouse-over sidebar is hidden, are on the tab
// strip: a close there must close them, as it does any other tab.
bool IsShownInSidebar(BrowserWindowInterface* browser, tabs::TabInterface* tab) {
  auto* controller = SidebarController::From(browser);
  if (!controller || !tab->IsPinned()) {
    return false;
  }
  const int index = browser->GetTabStripModel()->GetIndexOfTab(tab);
  return index >= 0 && index < controller->pinned_tab_count_hosted_by_sidebar();
}

bool ShouldDiscardSidebarPinOnClose(BrowserWindowInterface* browser,
                                    tabs::TabInterface* tab) {
  return browser && tab && IsShownInSidebar(browser, tab) &&
         ShouldHostSidebarPinnedTabs(browser) &&
         !IsWebPanelTab(browser, tab->GetContents());
}

#if BUILDFLAG(ENABLE_CONTAINERS)
// Growser-gh15: a shared pin can live in another window of this profile.
tabs::TabInterface* GetContainerEditablePin(BrowserWindowInterface* browser,
                                            content::WebContents* contents) {
  if (!browser || !browser->GetProfile()->IsRegularProfile() ||
      !base::FeatureList::IsEnabled(containers::features::kContainers)) {
    return nullptr;
  }
  auto* service = ContainersServiceFactory::GetForProfile(browser->GetProfile());
  if (!service || !service->ShouldShowContainerControls()) {
    return nullptr;
  }
  contents = brave_tabs::ResolveSharedPinnedTab(contents);
  if (!contents || contents->GetBrowserContext() != browser->GetProfile()) {
    return nullptr;
  }
  auto* tab = tabs::TabInterface::MaybeGetFromContents(contents);
  const auto* home = GetPinnedTabHomeURL(contents);
  if (!tab || !tab->IsPinned() || !home || !home->SchemeIsHTTPOrHTTPS()) {
    return nullptr;
  }
  auto* owner = tab->GetBrowserWindowInterface();
  return owner && !owner->GetTabStripModel()->closing_all() ? tab : nullptr;
}
#endif

void SchedulePinnedTabPreferencesSave(BrowserWindowInterface* browser) {
  // Save after the model or startup transaction, when the window and all of
  // its newly pinned tabs are visible to the profile's pinned-tab codec.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<BrowserWindowInterface> window) {
                       if (!window ||
                           window->GetTabStripModel()->closing_all() ||
                           window->GetProfile()->IsOffTheRecord()) {
                         return;
                       }
                       auto* profile = window->GetProfile();
                       PinnedTabCodec::WritePinnedTabs(profile);
                       profile->GetPrefs()->CommitPendingWrite();
                     },
                     browser->GetWeakPtr()));
}

}  // namespace

bool ShouldHostSidebarPinnedTabs(BrowserWindowInterface* browser) {
  if (!browser || !CanUseSidebar(browser)) {
    return false;
  }
  const auto* prefs = browser->GetProfile()->GetPrefs();
  if (!prefs->GetBoolean(kSidebarShowPinnedTabs)) {
    return false;
  }

  auto* vertical_tabs = VerticalTabController::From(browser);
  return !vertical_tabs || !vertical_tabs->ShouldShowBraveVerticalTabs();
}

void UpdateSidebarPinsForShowPreference(
    base::WeakPtr<BrowserWindowInterface> browser) {
  if (!browser || !CanUseSidebar(browser.get()) ||
      browser->IsDeleteScheduled() ||
      browser->GetTabStripModel()->closing_all()) {
    return;
  }
  auto* profile = browser->GetProfile();
  if (profile->IsOffTheRecord() || profile->ShutdownStarted()) {
    return;
  }

  auto* prefs = profile->GetPrefs();
  if (prefs->GetInteger(kSidebarShowOption) !=
      static_cast<int>(SidebarService::ShowSidebarOption::kShowNever)) {
    prefs->ClearPref(kSidebarPinsSuspendedForNever);
    // Let pending closes settle before restoring the ordered snapshot. If a
    // close is cancelled, the original tab keeps its pin.
    if (!HasPendingSidebarPinClose(profile)) {
      RestoreSuspendedSidebarPins(browser.get());
    }
    return;
  }

  // Growser: handle the transition once, even when several windows observe it.
  // A later window can contain ordinary pins added while Never is selected.
  if (prefs->GetBoolean(kSidebarPinsSuspendedForNever)) {
    return;
  }

  std::vector<tabs::TabHandle> pins;
  base::flat_set<content::WebContents*> seen;
  std::vector<base::WeakPtr<BrowserWindowInterface>> pin_only_windows;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        if (window->GetProfile() != profile ||
            !ShouldHostSidebarPinnedTabs(window) ||
            window->IsDeleteScheduled()) {
          return true;
        }
        auto* model = window->GetTabStripModel();
        if (model->closing_all()) {
          return true;
        }

        int closable_pins = 0;
        for (auto* tab : *model) {
          if (!tab->IsPinned()) {
            break;
          }
          if (IsWebPanelTab(window, tab->GetContents()) ||
              !model->IsTabClosable(tab)) {
            continue;
          }
          auto* contents = brave_tabs::ResolveSharedPinnedTab(tab->GetContents());
          if (!contents ||
              PendingSidebarPinClose::FromWebContents(contents)) {
            continue;
          }
          ++closable_pins;
          if (seen.insert(contents).second) {
            // Close the live page so any beforeunload handler gets the
            // standard browser close flow before the shared pin is removed.
            auto* owner_tab = tabs::TabInterface::MaybeGetFromContents(contents);
            pins.push_back((owner_tab ? owner_tab : tab)->GetHandle());
          }
        }
        if (closable_pins > 0 && closable_pins == model->count()) {
          pin_only_windows.push_back(window->GetWeakPtr());
        }
        return true;
      });

  if (pins.empty()) {
    prefs->SetBoolean(kSidebarPinsSuspendedForNever, true);
    prefs->CommitPendingWrite();
    return;
  }

  // Closing a shared pin also removes the matching rows in other windows.
  for (const auto& window : pin_only_windows) {
    if (window) {
      chrome::AddTabAt(window.get(), GURL(), -1, /*foreground=*/true);
    }
  }

  auto saved = prefs->GetList(kSidebarSuspendedPins).Clone();
  std::vector<tabs::TabHandle> pins_to_close;
  for (const auto& handle : pins) {
    auto* tab = handle.Get();
    if (!tab || !tab->IsPinned()) {
      continue;
    }
    auto* window = tab->GetBrowserWindowInterface();
    if (!window || window->IsDeleteScheduled()) {
      continue;
    }
    auto* model = window->GetTabStripModel();
    auto* contents = brave_tabs::ResolveSharedPinnedTab(tab->GetContents());
    if (!contents || !model->IsTabClosable(tab)) {
      continue;
    }
    auto entry = EncodeSuspendedSidebarPin(contents);
    if (!entry || model->count() <= 1) {
      continue;
    }

    if (contents == tab->GetContents() && contents->NeedToFireBeforeUnload()) {
      std::string id = base::UnguessableToken::Create().ToString();
      entry->GetDict().Set(kSuspendedPinCloseId, id);
      PendingSidebarPinClose::CreateForWebContents(
          contents, window->GetWeakPtr(), std::move(id));
    }
    saved.Append(std::move(*entry));
    pins_to_close.push_back(handle);
  }

  // Save the configuration in pin order before any close can run unload
  // handlers or notify another window. Whether the page closes immediately
  // has no bearing on whether its pin should be restored.
  prefs->SetList(kSidebarSuspendedPins, std::move(saved));
  prefs->SetBoolean(kSidebarPinsSuspendedForNever, true);
  for (const auto& handle : pins_to_close) {
    auto* tab = handle.Get();
    if (!tab || !tab->IsPinned()) {
      continue;
    }
    auto* window = tab->GetBrowserWindowInterface();
    if (!window || window->IsDeleteScheduled()) {
      continue;
    }
    auto* model = window->GetTabStripModel();
    model->CloseWebContentsAt(model->GetIndexOfTab(tab),
                              TabCloseTypes::CLOSE_NONE);
  }
  PinnedTabCodec::WritePinnedTabs(profile);
  prefs->CommitPendingWrite();
}

bool CanCloseSidebarPinWithShortcut(BrowserWindowInterface* browser,
                                    tabs::TabInterface* active_tab) {
  if (!ShouldDiscardSidebarPinOnClose(browser, active_tab)) {
    return false;
  }
  auto* model = browser->GetTabStripModel();
  if (active_tab == model->GetActiveTab() &&
      ((active_tab->IsSplit() && model->selection_model().size() == 2) ||
       IsOnlyActivePinSplitSelected(browser))) {
    // Close Tab targets only the active pane in this selection.
    return true;
  }
  return std::ranges::all_of(
      model->selection_model().selected_tabs(),
      [browser, active_tab](tabs::TabInterface* tab) {
        return tab == active_tab || !tab->IsPinned() ||
               ShouldDiscardSidebarPinOnClose(browser, tab);
      });
}

bool CloseSplitSidebarPin(BrowserWindowInterface* browser,
                          tabs::TabInterface* tab) {
  if (!ShouldDiscardSidebarPinOnClose(browser, tab) ||
      (!tab->IsSplit() && !GetPinSplitPartner(browser, tab))) {
    return false;
  }
  browser->GetTabStripModel()->CloseWebContents(
      tab->GetContents(), TabCloseTypes::CLOSE_USER_GESTURE |
                              TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
  return true;
}

bool IsOnlyActivePinSplitSelected(BrowserWindowInterface* browser) {
  auto* model = browser->GetTabStripModel();
  auto* active = model->GetActiveTab();
  const auto& selection = model->selection_model();
  if (!active || selection.size() != 2 || !selection.IsSelected(active)) {
    return false;
  }
  auto* partner = GetPinSplitPartner(browser, active);
  return partner && selection.IsSelected(partner);
}

bool ShouldCloseWindowForSidebarPins(BrowserWindowInterface* browser,
                                     bool active_tab_only) {
  if (!ShouldHostSidebarPinnedTabs(browser)) {
    return false;
  }

  auto* model = browser->GetTabStripModel();
  auto* active_tab = model->GetActiveTab();
  bool has_discarded_pin = false;
  for (auto* tab : *model) {
    auto* contents = tab->GetContents();
    if (IsWebPanelTab(browser, contents)) {
      continue;
    }
    if (tab->IsPinned()) {
      // Growser-gh61: a pin on the tab strip is a tab the window still shows.
      if (tab == active_tab || !contents->WasDiscarded() ||
          !IsShownInSidebar(browser, tab)) {
        return false;
      }
      has_discarded_pin = true;
      continue;
    }
    const bool will_close =
        active_tab_only ? tab == active_tab
                        : model->selection_model().IsSelected(tab);
    if (!will_close || !model->IsTabClosable(tab)) {
      return false;
    }
  }
  return has_discarded_pin;
}

const GURL* GetPinnedTabHomeURL(content::WebContents* contents) {
  const auto* data = SidebarPinnedTabData::FromWebContents(
      brave_tabs::ResolveSharedPinnedTab(contents));
  return data ? &data->url : nullptr;
}

void SetPinnedTabHomeURL(content::WebContents* contents, const GURL& url) {
  if (!url.is_valid() || url.SchemeIs(url::kJavaScriptScheme)) {
    return;
  }
  SidebarPinnedTabData::GetOrCreateForWebContents(contents, url)->url = url;
}

const std::u16string* GetPinnedTabLabel(content::WebContents* contents) {
  const auto* data = SidebarPinnedTabData::FromWebContents(
      brave_tabs::ResolveSharedPinnedTab(contents));
  return data && !data->label.empty() ? &data->label : nullptr;
}

gfx::ImageSkia GetPinnedTabCustomIcon(content::WebContents* contents) {
  const auto* data = SidebarPinnedTabData::FromWebContents(
      brave_tabs::ResolveSharedPinnedTab(contents));
  return data ? data->icon : gfx::ImageSkia();
}

std::string GetPinnedTabEncodedIcon(content::WebContents* contents) {
  const auto* data = SidebarPinnedTabData::FromWebContents(
      brave_tabs::ResolveSharedPinnedTab(contents));
  return data ? data->encoded_icon : std::string();
}

std::string SerializePinnedTabAppearance(content::WebContents* contents) {
  const auto* data = SidebarPinnedTabData::FromWebContents(contents);
  if (!data || (data->label.empty() && data->encoded_icon.empty())) {
    return {};
  }
  base::DictValue appearance;
  appearance.Set("label", data->label);
  appearance.Set("icon", data->encoded_icon);
  return base::WriteJson(appearance).value_or(std::string());
}

void RestorePinnedTabAppearance(content::WebContents* contents,
                                std::string_view appearance) {
  auto* data = SidebarPinnedTabData::FromWebContents(contents);
  if (!data || appearance.size() > 2 * kMaxEncodedIconSize) {
    return;
  }
  const auto saved =
      base::JSONReader::ReadDict(appearance, base::JSON_PARSE_RFC);
  const auto* label = saved ? saved->FindString("label") : nullptr;
  const auto* icon = saved ? saved->FindString("icon") : nullptr;
  data->SetAppearance(label ? base::UTF8ToUTF16(*label) : std::u16string(),
                      icon ? *icon : std::string());
}

std::optional<PinContainerSelection> GetPinnedTabContainerSelection(
    BrowserWindowInterface* browser,
    content::WebContents* contents) {
#if BUILDFLAG(ENABLE_CONTAINERS)
  auto* tab = GetContainerEditablePin(browser, contents);
  if (!tab) {
    return std::nullopt;
  }
  auto* service = ContainersServiceFactory::GetForProfile(browser->GetProfile());
  PinContainerSelection selection;
  selection.selected_id =
      containers::GetContainerIdForWebContents(tab->GetContents());
  auto named = service->GetContainers();
  // Preserve the current selection even if this pin opened in a temporary
  // Container. The other choices come from the normal Containers list.
  if (!selection.selected_id.empty() &&
      std::ranges::none_of(named, [&](const auto& container) {
        return container->id == selection.selected_id;
      })) {
    if (auto active = service->GetRuntimeContainerById(selection.selected_id)) {
      named.push_back(std::move(active));
    }
  }
  for (const auto& container : named) {
    selection.containers.emplace_back(container->id,
                                      base::UTF8ToUTF16(container->name));
  }
  return selection;
#else
  return std::nullopt;
#endif
}

bool SetPinnedTabContainer(BrowserWindowInterface* browser,
                           content::WebContents* contents,
                           const std::string& container_id) {
#if BUILDFLAG(ENABLE_CONTAINERS)
  auto* tab = GetContainerEditablePin(browser, contents);
  if (!tab) {
    return false;
  }
  contents = tab->GetContents();
  if (containers::GetContainerIdForWebContents(contents) == container_id) {
    return true;
  }
  auto* owner = tab->GetBrowserWindowInterface();
  auto* profile = owner->GetProfile();
  std::optional<content::StoragePartitionConfig> partition;
  if (!container_id.empty()) {
    partition = containers::GetStoragePartitionConfigForContainerSpecifier(
        profile, containers::ContainerId(container_id));
    if (!partition) {
      return false;
    }
  }

  const auto& committed = contents->GetLastCommittedURL();
  auto* data = SidebarPinnedTabData::FromWebContents(contents);
  const GURL url = !contents->WasDiscarded() && committed.SchemeIsHTTPOrHTTPS()
                       ? committed
                       : data->url;
  content::WebContents::CreateParams params(profile);
  params.initially_hidden =
      contents->GetVisibility() == content::Visibility::HIDDEN;
  params.last_active_time = contents->GetLastActiveTime();
  params.last_active_time_ticks = contents->GetLastActiveTimeTicks();
  if (partition) {
    params.site_instance = content::SiteInstance::CreateForFixedStoragePartition(
        profile, url, *partition);
  }
  // An explicit partition change reloads the pinned page in fresh contents.
  auto replacement = content::WebContents::Create(params);
  auto* new_contents = replacement.get();
  containers::ContainersWebContentsUserData::CreateForWebContents(
      new_contents, partition ? partition->partition_name() : std::string());
  new_contents->SetAudioMuted(contents->IsAudioMuted());

  // Give the normal pin and session codecs an entry to save while loading.
  auto entry = content::NavigationController::CreateNavigationEntry(
      url, content::Referrer(), /*initiator_origin=*/std::nullopt,
      /*initiator_base_url=*/std::nullopt, ui::PAGE_TRANSITION_AUTO_BOOKMARK,
      /*is_renderer_initiated=*/false, /*extra_headers=*/{}, profile,
      /*blob_url_loader_factory=*/nullptr);
  auto restore_context = content::NavigationEntryRestoreContext::Create();
  entry->SetPageState(blink::PageState::CreateFromURL(url),
                      restore_context.get());
  if (partition) {
    entry->SetStoragePartitionKeyToRestore(
        std::pair(partition->partition_domain(), partition->partition_name()));
  }
  std::vector<std::unique_ptr<content::NavigationEntry>> entries;
  entries.push_back(std::move(entry));
  new_contents->GetController().Restore(0, content::RestoreType::kRestored,
                                        &entries);
  data->reopen_at_home = false;
  auto previous = owner->GetTabStripModel()->DiscardWebContents(
      contents, std::move(replacement));
  SavePinSessionData(owner, new_contents);
  SchedulePinnedTabPreferencesSave(owner);
  new_contents->GetController().LoadIfNecessary();
  return true;
#else
  return false;
#endif
}

void EditSidebarPin(BrowserWindowInterface* browser,
                    content::WebContents* contents,
                    const std::u16string& label,
                    const GURL& home,
                    const std::string& custom_icon) {
  if (!home.is_valid() || home.SchemeIs(url::kJavaScriptScheme)) {
    return;
  }
  contents = brave_tabs::ResolveSharedPinnedTab(contents);
  const GURL* previous_home = GetPinnedTabHomeURL(contents);
  const bool home_changed = !previous_home || *previous_home != home;
  SetPinnedTabHomeURL(contents, home);
  auto* data = SidebarPinnedTabData::FromWebContents(contents);
  data->SetAppearance(label, custom_icon);
  data->reopen_at_home =
      !home_changed && (data->reopen_at_home || contents->WasDiscarded());
  auto* live_tab = tabs::TabInterface::MaybeGetFromContents(contents);
  auto* owner = live_tab ? live_tab->GetBrowserWindowInterface() : nullptr;
  if (owner) {
    SavePinSessionData(owner, contents);
    owner->GetTabStripModel()->UpdateWebContentsState(contents,
                                                      TabChangeType::kAll);
  } else {
    // The last owner may have closed while other windows still show this pin.
    ProfileBrowserCollection::GetForProfile(browser->GetProfile())
        ->ForEach([contents](BrowserWindowInterface* window) {
          auto* model = window->GetTabStripModel();
          for (int i = 0; i < model->IndexOfFirstNonPinnedTab(); ++i) {
            auto* pin = model->GetWebContentsAt(i);
            if (brave_tabs::ResolveSharedPinnedTab(pin) == contents) {
              model->UpdateWebContentsState(pin, TabChangeType::kAll);
              break;
            }
          }
          return true;
        });
  }
  SchedulePinnedTabPreferencesSave(browser);

  if (home_changed) {
    auto& controller = contents->GetController();
    const auto* pending_entry = controller.GetPendingEntry();
    // Creating a pin can already have started navigation to its home.
    if (!pending_entry || pending_entry->GetVirtualURL() != data->url) {
      controller.LoadURL(data->url, content::Referrer(),
                         ui::PAGE_TRANSITION_AUTO_BOOKMARK, {});
    }
  }
}

void RememberPinnedTabHomeURL(BrowserWindowInterface* browser,
                              content::WebContents* contents) {
  if (brave_tabs::ResolveSharedPinnedTab(contents) != contents ||
      GetPinnedTabHomeURL(contents) || IsWebPanelTab(browser, contents)) {
    return;
  }
  const GURL& committed_url = contents->GetLastCommittedURL();
  SetPinnedTabHomeURL(contents, committed_url.is_valid()
                                    ? committed_url
                                    : contents->GetVisibleURL());
  // Growser-gh61: no label here. A label is only what the user typed; the
  // page's own title, which changes, shows whenever there is none.
  if (SidebarPinnedTabData::FromWebContents(contents)) {
    SavePinSessionData(browser, contents);
    SchedulePinnedTabPreferencesSave(browser);
  }
}

void OnPinnedTabStateChanged(tabs::TabInterface* tab) {
  auto* browser = tab->GetBrowserWindowInterface();
  if (!browser || browser->GetProfile()->IsOffTheRecord() ||
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    return;
  }
  auto* contents = tab->GetContents();
  if (brave_tabs::ResolveSharedPinnedTab(contents) != contents) {
    return;
  }
  if (tab->IsPinned()) {
    RememberPinnedTabHomeURL(browser, contents);
  } else if (GetPinnedTabHomeURL(contents)) {
    SidebarPinnedTabData::Remove(contents);
    SavePinSessionData(browser, contents);
    SchedulePinnedTabPreferencesSave(browser);
  }
}

void OnPinnedTabMoved(tabs::TabInterface* tab) {
  auto* browser = tab->GetBrowserWindowInterface();
  auto* contents = tab->GetContents();
  if (browser && tab->IsPinned() &&
      brave_tabs::ResolveSharedPinnedTab(contents) == contents &&
      GetPinnedTabHomeURL(contents)) {
    SavePinSessionData(browser, contents);
    SchedulePinnedTabPreferencesSave(browser);
  }
}

void CopyPinnedTabHomeURL(content::WebContents* old_contents,
                          content::WebContents* new_contents) {
  // Growser-gh15: moving a shared pin can replace a placeholder with the live
  // contents. Keep the live pin's saved metadata in that case.
  if (SidebarPinnedTabData::FromWebContents(new_contents)) {
    return;
  }
  if (const auto* old = SidebarPinnedTabData::FromWebContents(old_contents)) {
    SetPinnedTabHomeURL(new_contents, old->url);
    auto* data = SidebarPinnedTabData::FromWebContents(new_contents);
    data->label = old->label;
    data->encoded_icon = old->encoded_icon;
    data->icon = old->icon;
    data->reopen_at_home = old->reopen_at_home;
  }
}

void EnsureSidebarPinRestoreFallback(BrowserWindowInterface* browser) {
  if (!browser->GetTabStripModel()->empty()) {
    return;
  }
  if (auto* fallback =
          chrome::AddAndReturnTabAt(browser, GURL(), -1, /*foreground=*/true)) {
    fallback->SetUserData(&kRestoreFallbackTabKey,
                          std::make_unique<base::SupportsUserData::Data>());
  }
}

void FinishSidebarPinWindowRestore(BrowserWindowInterface* browser) {
  auto* model = browser->GetTabStripModel();
  int fallback_index = TabStripModel::kNoTab;
  int ordinary_index = TabStripModel::kNoTab;
  for (int index = model->IndexOfFirstNonPinnedTab(); index < model->count();
       ++index) {
    auto* contents = model->GetWebContentsAt(index);
    if (contents->GetUserData(&kRestoreFallbackTabKey)) {
      fallback_index = index;
      contents->RemoveUserData(&kRestoreFallbackTabKey);
    } else if (ordinary_index == TabStripModel::kNoTab) {
      ordinary_index = index;
    }
  }
  if (fallback_index == TabStripModel::kNoTab ||
      ordinary_index == TabStripModel::kNoTab) {
    return;
  }
  if (model->active_index() == fallback_index) {
    model->ActivateTabAt(ordinary_index);
  }
  model->CloseWebContentsAt(fallback_index, TabCloseTypes::CLOSE_NONE);
}

content::WebContents* DiscardSidebarPin(BrowserWindowInterface* browser,
                                        content::WebContents* contents) {
  auto* tab = browser->GetTabStripModel()->GetTabForWebContents(contents);
  if (!tab || tab->IsActivated()) {
    return contents;
  }
  if (auto* data = SidebarPinnedTabData::FromWebContents(contents)) {
    data->reopen_at_home = true;
  }
  if (contents->WasDiscarded()) {
    return contents;
  }

  auto* tab_list = TabListInterface::From(browser);
  if (!tab_list) {
    return contents;
  }
  contents->Stop();
  auto* discarded_contents = tab_list->DiscardTab(tab->GetHandle());
  if (!discarded_contents) {
    return contents;
  }
  if (GetPinnedTabHomeURL(discarded_contents)) {
    SavePinSessionData(browser, discarded_contents);
    SchedulePinnedTabPreferencesSave(browser);
  }
  return discarded_contents;
}

void PreserveSidebarPinStoragePartition(
    content::WebContents* contents,
    content::WebContents::CreateParams& params) {
#if BUILDFLAG(ENABLE_CONTAINERS)
  const auto* home = GetPinnedTabHomeURL(contents);
  if (!home) {
    return;
  }
  const auto& config = contents->GetSiteInstance()
                           ->GetSecurityPrincipal()
                           .GetStoragePartitionConfig();
  if (containers::IsContainersStoragePartition(config)) {
    params.site_instance =
        content::SiteInstance::CreateForFixedStoragePartition(
            contents->GetBrowserContext(), *home, config);
  }
#endif
}

void SchedulePinnedTabDiscards(
    BrowserWindowInterface* browser,
    uint32_t close_types,
    std::vector<content::WebContents*>& closing_contents) {
  if (!browser || !(close_types & TabCloseTypes::CLOSE_USER_GESTURE)) {
    return;
  }

  auto* model = browser->GetTabStripModel();
  std::vector<tabs::TabHandle> pins;
  std::erase_if(closing_contents, [&](content::WebContents* contents) {
    auto* tab = model->GetTabForWebContents(contents);
    // Growser-gh61: only a pin the sidebar shows is kept; a pin on the tab
    // strip closes.
    if (!ShouldDiscardSidebarPinOnClose(browser, tab)) {
      return false;
    }
    if (brave_tabs::ResolveSharedPinnedTab(contents) != contents) {
      return true;
    }
    pins.push_back(tab->GetHandle());
    return true;
  });
  if (!pins.empty()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&DiscardPins, browser->GetWeakPtr(), std::move(pins)));
  }
}

void ReopenDiscardedSidebarPin(tabs::TabInterface* tab) {
  if (!tab || !tab->IsPinned()) {
    return;
  }
  auto* contents = tab->GetContents();
  auto* data = SidebarPinnedTabData::FromWebContents(contents);
  if (!data || !std::exchange(data->reopen_at_home, false)) {
    return;
  }

  // Explicit navigation clears Chromium's pending discard reload of the URL
  // the user was on when they closed the tab.
  contents->GetController().LoadURL(data->url, content::Referrer(),
                                    ui::PAGE_TRANSITION_AUTO_BOOKMARK, {});
}

}  // namespace sidebar
