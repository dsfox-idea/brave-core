// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "components/favicon/content/content_favicon_driver.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"

namespace sidebar {

void PreserveSidebarPinStoragePartition(
    content::WebContents* contents,
    content::WebContents::CreateParams& params);

}  // namespace sidebar

namespace {

void RestoreDiscardedTabFavicon(content::WebContents* contents) {
  auto* driver = favicon::ContentFaviconDriver::FromWebContents(contents);
  if (!driver || driver->FaviconIsValid()) {
    return;
  }

  const GURL url = driver->GetActiveURL();
  if (url.is_valid()) {
    // With no renderer candidates, the driver reads the icon from history.
    driver->FetchFavicon(url, /*is_same_document=*/false);
  }
}

}  // namespace

#include <chrome/browser/resource_coordinator/tab_lifecycle_unit.cc>

namespace resource_coordinator {

bool DiscardUnloadedRestoredTab(content::WebContents* contents) {
  auto* unit = static_cast<TabLifecycleUnitSource::TabLifecycleUnit*>(
      TabLifecycleUnitSource::GetTabLifecycleUnitExternal(contents));
  if (!unit || unit->GetLoadingState() != LifecycleUnitLoadingState::UNLOADED) {
    return false;
  }

  // Keep the restored WebContents and its storage namespace and history.
  contents->SetWasDiscarded(true);
  unit->last_discard_time_ = NowTicks();
  unit->is_discarded_ = true;
  unit->RecomputeLifecycleUnitState();
  contents->NotifyWasDiscarded();
  unit->tab_strip_model_->UpdateWebContentsState(contents, TabChangeType::kAll);
  return true;
}

}  // namespace resource_coordinator
