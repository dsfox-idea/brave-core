/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/brave_component_loader.h"

#include <optional>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "brave/components/webharvester/grit/webharvester.h"
#include "brave/components/webharvester/webharvester.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/extension_registry.h"
#include "ui/base/resource/resource_bundle.h"

namespace extensions {

BraveComponentLoader::BraveComponentLoader(Profile* profile)
    : ComponentLoader(profile),
      profile_(profile),
      profile_prefs_(profile->GetPrefs()) {
  pref_change_registrar_.Init(profile_prefs_);
  // Growser-212: webharvester is off by default and the pref is the switch.
  pref_change_registrar_.Add(
      webharvester::kEnabledPref,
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
// somebody says so. The pref is the durable answer; the switch is for an agent
// that launches the browser itself and wants the grant to end with the session.
bool BraveComponentLoader::WebharvesterEnabled() const {
  return base::CommandLine::ForCurrentProcess()->HasSwitch(
             webharvester::kEnableSwitch) ||
         profile_prefs_->GetBoolean(webharvester::kEnabledPref);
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
}

}  // namespace extensions
