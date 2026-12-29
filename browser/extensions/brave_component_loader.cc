/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/brave_component_loader.h"

#include <string>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
// Growser-503
#include "brave/components/brave_extension/buildflags/buildflags.h"
#include "brave/components/growser_webstore/grit/growser_webstore.h"
#include "brave/components/growser_webstore/growser_webstore.h"
#include "brave/components/constants/brave_switches.h"
#include "brave/components/constants/pref_names.h"
// Growser-212
#include "base/files/file_path.h"
#include "base/no_destructor.h"  // Growser-gh6
#include "brave/components/webharvester/grit/webharvester.h"
#include "brave/components/webharvester/webharvester.h"
#include "brave/components/web_discovery/buildflags/buildflags.h"
#include "chrome/browser/extensions/extension_service.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_system.h"
#include "extensions/common/constants.h"
#include "extensions/common/mojom/manifest.mojom.h"
#include "ui/base/resource/resource_bundle.h"

#if BUILDFLAG(ENABLE_WEB_DISCOVERY_NATIVE)
#include "brave/components/web_discovery/common/features.h"
#endif

#if BUILDFLAG(ENABLE_BRAVE_EXTENSION)  // Growser-503
#include "brave/components/brave_extension/grit/brave_extension.h"
#endif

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
#if BUILDFLAG(ENABLE_WEB_DISCOVERY)
  pref_change_registrar_.Add(
      kWebDiscoveryEnabled,
      base::BindRepeating(&BraveComponentLoader::UpdateBraveExtension,
                          base::Unretained(this)));
#endif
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
#if BUILDFLAG(ENABLE_BRAVE_EXTENSION)  // Growser-503
  UpdateBraveExtension();
#endif
  AddGrowserWebstoreExtension();  // Growser-503
  UpdateWebharvesterExtension();
}

#if BUILDFLAG(ENABLE_BRAVE_EXTENSION)  // Growser-503
bool BraveComponentLoader::UseBraveExtensionBackgroundPage() {
#if BUILDFLAG(ENABLE_WEB_DISCOVERY)
  bool native_enabled = false;
#if BUILDFLAG(ENABLE_WEB_DISCOVERY_NATIVE)
  native_enabled = base::FeatureList::IsEnabled(
      web_discovery::features::kBraveWebDiscoveryNative);
#endif
  return !native_enabled && profile_prefs_->GetBoolean(kWebDiscoveryEnabled);
#else
  return false;
#endif  // BUILDFLAG(ENABLE_WEB_DISCOVERY)
}

void BraveComponentLoader::UpdateBraveExtension() {
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  if (command_line.HasSwitch(switches::kDisableBraveExtension)) {
    return;
  }

  base::FilePath brave_extension_path(FILE_PATH_LITERAL(""));
  brave_extension_path =
      brave_extension_path.Append(FILE_PATH_LITERAL("brave_extension"));
  auto& resource_bundle = ui::ResourceBundle::GetSharedInstance();
  std::optional<base::DictValue> manifest = base::JSONReader::ReadDict(
      resource_bundle.LoadDataResourceString(IDR_BRAVE_EXTENSION),
      base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  CHECK(manifest) << "invalid Brave Extension manifest";

  // The background page is a conditional. Replace MAYBE_background in the
  // manifest to "background" or remove it.
  auto background_value = manifest->Extract("MAYBE_background");
  if (UseBraveExtensionBackgroundPage() && background_value) {
    manifest->Set("background", std::move(*background_value));
  }

  extensions::ExtensionRegistry* registry =
      extensions::ExtensionRegistry::Get(profile_);
  const Extension* current_extension =
      registry->GetInstalledExtension(brave_extension_id);

  if (current_extension) {
    const auto* current_manifest = current_extension->manifest();
    if (current_manifest && *current_manifest->value() == *manifest) {
      return;  // Skip reload, nothing is actually changed.
    }
    Remove(brave_extension_id);
  }

  const auto id = Add(std::move(*manifest), brave_extension_path);
  CHECK_EQ(id, brave_extension_id);
}
#endif  // BUILDFLAG(ENABLE_BRAVE_EXTENSION)

// Growser-503: relabels the Web Store button for this browser. Always on: it
// asks for no permissions and runs only on the Web Store's own pages.
void BraveComponentLoader::AddGrowserWebstoreExtension() {
  std::optional<base::DictValue> manifest = base::JSONReader::ReadDict(
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
          IDR_GROWSER_WEBSTORE_MANIFEST),
      base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  CHECK(manifest) << "invalid Growser Web Store manifest";
  const auto id =
      Add(std::move(*manifest),
          base::FilePath::FromASCII(growser_webstore::kExtensionRoot));
  CHECK_EQ(id, growser_webstore::kExtensionId);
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
