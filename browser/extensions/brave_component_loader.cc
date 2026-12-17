/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/brave_component_loader.h"

#include <optional>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/command_line.h"
#include "base/no_destructor.h"
#include "brave/components/webharvester/grit/webharvester.h"
#include "brave/components/webharvester/webharvester.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/extension_registry.h"
#include "ui/base/resource/resource_bundle.h"

namespace extensions {

namespace {

// Growser-gh6
base::RepeatingClosure& WebharvesterAddedCallback() {
  static base::NoDestructor<base::RepeatingClosure> callback;
  return *callback;
}

}  // namespace

BraveComponentLoader::BraveComponentLoader(Profile* profile)
    : ComponentLoader(profile),
      profile_(profile),
      profile_prefs_(profile->GetPrefs()) {
  pref_change_registrar_.Init(profile_prefs_);
  // Growser-212: webharvester is off by default. Growser-gh6: consent given
  // while the browser runs loads it at once.
  pref_change_registrar_.Add(
      webharvester::kConsentPref,  // Growser-gh6
      base::BindRepeating(&BraveComponentLoader::UpdateWebharvesterExtension,
                          base::Unretained(this)));
}

BraveComponentLoader::~BraveComponentLoader() = default;

void BraveComponentLoader::AddDefaultComponentExtensions(
    bool skip_session_components) {
  ComponentLoader::AddDefaultComponentExtensions(skip_session_components);
  UpdateWebharvesterExtension();
}

// Growser-212: webharvester travels with the browser but does not run until
// somebody says so. Growser-gh6: an agent asks with the switch for one launch,
// and the user's consent, given once per profile, has to be there as well.
bool BraveComponentLoader::WebharvesterEnabled() const {
  return base::CommandLine::ForCurrentProcess()->HasSwitch(
             webharvester::kEnableSwitch) &&                    // Growser-gh6
         profile_prefs_->GetBoolean(webharvester::kConsentPref);  // Growser-gh6
}

void BraveComponentLoader::UpdateWebharvesterExtension() {
  ExtensionRegistry* registry = ExtensionRegistry::Get(profile_);
  const bool installed =
      registry->GetInstalledExtension(webharvester::kExtensionId) != nullptr;
  const bool wanted = WebharvesterEnabled();
  if (installed == wanted) {
    return;
  }
  if (!wanted) {
    Remove(webharvester::kExtensionId);
    return;
  }

  std::optional<base::DictValue> manifest = base::JSONReader::ReadDict(
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
          IDR_WEBHARVESTER_MANIFEST),
      base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  CHECK(manifest) << "invalid webharvester manifest";

  // The root must match the resource_path prefix in the extension's grd; the
  // resource manager serves its files by that name.
  const auto id = Add(std::move(*manifest),
                      base::FilePath::FromASCII(webharvester::kExtensionRoot));
  CHECK_EQ(id, webharvester::kExtensionId);
  // Growser-gh6
  if (!WebharvesterAddedCallback().is_null()) {
    WebharvesterAddedCallback().Run();
  }
}

// Growser-gh6
// static
void BraveComponentLoader::SetWebharvesterAddedCallback(
    base::RepeatingClosure callback) {
  WebharvesterAddedCallback() = std::move(callback);
}

}  // namespace extensions
