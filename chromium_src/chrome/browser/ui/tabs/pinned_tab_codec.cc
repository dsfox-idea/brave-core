/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "chrome/browser/ui/tabs/pinned_tab_codec.h"

#include <optional>  // Growser-gh88
#include <string>   // Growser-gh61
#include <utility>  // Growser-gh61

#include "base/containers/flat_set.h"  // Growser-gh12
#include "base/values.h"  // Growser-gh61
// Growser-gh12
#include "brave/browser/ui/tabs/public/shared_pinned_tab_utils.h"
#include "brave/components/containers/buildflags/buildflags.h"

#if BUILDFLAG(ENABLE_CONTAINERS)
#include "brave/browser/containers/container_specifier_utils.h"
#endif

class BrowserWindowInterface;

namespace content {
class WebContents;
}  // namespace content

// Growser-gh15
namespace brave_tabs {

content::WebContents* ResolveSharedPinnedTab(content::WebContents* contents);

}  // namespace brave_tabs

namespace sidebar {

// A sidebar web panel is backed by a pinned tab, but it isn't one of the user's
// pinned tabs, so it must not be written to prefs::kPinnedTabs - otherwise the
// next launch reopens it as an ordinary pinned tab. Filtered here so every
// PinnedTabCodec::WritePinnedTabs() caller is covered, including the OS session
// end path, which never closes tabs.
bool IsWebPanelTab(BrowserWindowInterface* browser,
                   const content::WebContents* contents);

// Growser-gh61
const GURL* GetPinnedTabHomeURL(content::WebContents* contents);
std::string SerializePinnedTabAppearance(content::WebContents* contents);

}  // namespace sidebar

namespace {

// Growser-gh61
constexpr char kSidebarPin[] = "sidebar_pin";
constexpr char kSidebarPinAppearance[] = "sidebar_pin_appearance";

bool BraveShouldSkipPinnedTab(BrowserWindowInterface* browser,
                              content::WebContents* web_contents) {
  return sidebar::IsWebPanelTab(browser, web_contents);
}

void BraveModifyEncodedPinnedTab(content::WebContents* web_contents,
                                 base::Value& value,
                                 const char* url_key) {  // Growser-gh61
  // Growser-gh61
  if (const GURL* home_url = sidebar::GetPinnedTabHomeURL(web_contents)) {
    value.GetDict().Set(url_key, home_url->spec());
    value.GetDict().Set(kSidebarPin, true);
    if (std::string appearance =
            sidebar::SerializePinnedTabAppearance(web_contents);
        !appearance.empty()) {
      value.GetDict().Set(kSidebarPinAppearance, std::move(appearance));
    }
  }
#if BUILDFLAG(ENABLE_CONTAINERS)
  containers::SerializeContainerSpecifier(web_contents, value);
#endif
}

void BraveModifyDecodedPinnedTab(const base::Value& value, StartupTab& tab) {
  // Growser-gh61
  tab.is_sidebar_pinned = value.GetDict().FindBool(kSidebarPin).value_or(false);
  if (tab.is_sidebar_pinned) {
    if (const auto* appearance =
            value.GetDict().FindString(kSidebarPinAppearance)) {
      tab.sidebar_pin_appearance = *appearance;
    }
  }
#if BUILDFLAG(ENABLE_CONTAINERS)
  containers::DeserializeContainerSpecifier(value, tab.container);
#endif
}

}  // namespace

#include <chrome/browser/ui/tabs/pinned_tab_codec.cc>

namespace sidebar {

// Growser-gh88: use the same schema as live pins, including their Container
// assignment and custom appearance.
std::optional<base::Value> EncodeSuspendedSidebarPin(
    content::WebContents* contents) {
  const auto* entry = contents->GetController().GetLastCommittedEntry();
  const GURL& url = entry ? entry->GetURL() : contents->GetVisibleURL();
  const auto* home = GetPinnedTabHomeURL(contents);
  if (!(home ? home->is_valid() : url.is_valid())) {
    return std::nullopt;
  }

  base::Value encoded(EncodeTab(url));
  BraveModifyEncodedPinnedTab(contents, encoded, kURL);
  return encoded;
}

std::optional<StartupTab> DecodeSuspendedSidebarPin(const base::Value& value) {
  if (!value.is_dict()) {
    return std::nullopt;
  }

  auto tab = DecodeTab(value.GetDict());
  if (tab) {
    BraveModifyDecodedPinnedTab(value, *tab);
  }
  return tab;
}

}  // namespace sidebar
