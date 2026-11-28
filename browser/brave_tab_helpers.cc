/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/browser/brave_tab_helpers.h"

#include "brave/browser/new_tab/board_hosts.h"
#include "chrome/browser/profiles/profile.h"  // Growser-90
#include "components/favicon/content/content_favicon_driver.h"

#include <memory>
#include <utility>

#include "base/command_line.h"
#include "base/feature_list.h"
#include "brave/browser/brave_browser_process.h"
#include "brave/browser/brave_shields/brave_shields_web_contents_observer.h"
#include "brave/browser/ephemeral_storage/ephemeral_storage_service_factory.h"
#include "brave/browser/ephemeral_storage/ephemeral_storage_tab_helper.h"
#include "brave/components/brave_ads/buildflags/buildflags.h"
#include "build/build_config.h"  // Growser-424
#include "chrome/browser/browser_process.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/content_settings/page_specific_content_settings_delegate.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "components/content_settings/browser/page_specific_content_settings.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "extensions/buildflags/buildflags.h"
#include "net/base/features.h"

namespace brave {

void AttachTabHelpers(content::WebContents* web_contents) {
  // If your TabHelper is related to privacy consider whether it belongs in this
  // method, so it can also be attached to background WebContents.
  AttachPrivacySensitiveTabHelpers(web_contents);

#if !BUILDFLAG(IS_ANDROID)
  // growser (#90): the new tab board draws an icon far larger than the 16 dip
  // favicon the desktop browser collects, and only the sites the board shows
  // need one. Telling the favicon driver which those are is what keeps the
  // extra request off every other page - see brave/browser/new_tab/
  // board_hosts.h. Growser-424: since 159 this runs from BraveTabFeatures::Init
  // (b34db1dfffe), after TabFeatures::Init has created the driver.
  if (auto* favicon_driver =
          favicon::ContentFaviconDriver::FromWebContents(web_contents)) {
    favicon_driver->SetLargeIconPolicy(
        brave_new_tab::BoardHosts::PolicyFor(Profile::FromBrowserContext(
            web_contents->GetBrowserContext())->GetOriginalProfile()));
  }
#endif
}

void AttachPrivacySensitiveTabHelpers(content::WebContents* web_contents) {
  if (!content_settings::PageSpecificContentSettings::GetDelegateForWebContents(
          web_contents)) {
    content_settings::PageSpecificContentSettings::CreateForWebContents(
        web_contents,
        std::make_unique<PageSpecificContentSettingsDelegate>(web_contents));
  }
  brave_shields::BraveShieldsWebContentsObserver::CreateForWebContents(
      web_contents);
  if (auto* ephemeral_storage_service =
          EphemeralStorageServiceFactory::GetForContext(
              web_contents->GetBrowserContext())) {
    ephemeral_storage::EphemeralStorageTabHelper::CreateForWebContents(
        web_contents, ephemeral_storage_service);
  }
}

}  // namespace brave
