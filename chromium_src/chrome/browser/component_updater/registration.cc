/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "chrome/browser/component_updater/registration.h"

#include "base/feature_list.h"
#include "base/functional/bind.h"
// Growser-174: base::OnceClosure and base::DoNothing are used by our
// TranslateKit registration below (#70). They used to arrive transitively
// through `#include <chrome/browser/component_updater/registration.cc>`, which
// upstream moved to the bottom of this file - and upstream never noticed,
// because that registration is ours and sits behind a flag their own build
// does not turn on.
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"

// growser: drop the Media Engagement Index preload component.
//
// It is a list Google curates of sites allowed to autoplay with sound - an
// editorial policy, not a privacy or security mechanism, and the only one of
// the components that install successfully for us that buys the user nothing.
// The header comes first so the declaration is parsed before the name turns
// into a macro; the call inside registration.cc then compiles away.
#include "chrome/browser/component_updater/mei_preload_component_installer.h"
#define RegisterMediaEngagementPreloadComponent(...) ((void)0)

// growser (#106): drop more registrations, each serving a feature that
// is compiled out or force-disabled in this fork. They cost every user a
// poll of our backend proxy per update cycle and disk for payloads nothing
// reads: Optimization Hints (remote fetching stubbed to false), OnDeviceHeadSuggest
// (Google-search suggestions; our search is different), CrowdDeny
// (notification crowd data for a Google service), CommerceHeuristics
// (commerce::* features all off), ActorSafetyLists (agent features off).
// Same idiom as MEI above: header first, then the name becomes a macro.
// Growser-404: First-Party Sets left this list because Chromium 158 removed
// the component itself (845d377ebe5dc, "Remove Related Website Sets core
// internals"), so there is no registration left to drop.
#include "chrome/browser/component_updater/commerce_heuristics_component_installer.h"
#include "chrome/browser/component_updater/crowd_deny_component_installer.h"
#include "components/component_updater/installer_policies/actor_safety_lists_component_installer.h"
#include "components/component_updater/installer_policies/on_device_head_suggest_component_installer.h"
#include "components/component_updater/installer_policies/optimization_hints_component_installer.h"
#define RegisterCommerceHeuristicsComponent(...) ((void)0)
#define RegisterCrowdDenyComponent(...) ((void)0)
#define RegisterActorSafetyListsComponent(...) ((void)0)
#define RegisterOnDeviceHeadSuggestComponent(...) ((void)0)
#define RegisterOptimizationHintsComponent(...) ((void)0)

// Growser-174: upstream moved `#include <...registration.cc>` from here to the
// end of the file and dropped the _ChromiumImpl redefinition with it, so only
// the macros above stay at the top - they still have to be defined before that
// include is reached. The matching #undefs now sit after it.

#include "brave/browser/brave_browser_process.h"
#include "brave/browser/brave_global_features.h"
#include "brave/components/ai_chat/core/common/buildflags/buildflags.h"
#include "brave/components/brave_wallet/common/buildflags/buildflags.h"
#include "brave/components/extension_malware_blocklist/browser/extension_malware_blocklist_component_installer.h"
#include "brave/components/local_ai/buildflags/buildflags.h"
#include "brave/components/p3a/buildflags/buildflags.h"
#if BUILDFLAG(ENABLE_P3A)
#include "brave/components/p3a/component_installer.h"
#endif
#include "brave/components/psst/buildflags/buildflags.h"
#include "brave/components/query_filter/browser/query_filter_component_installer.h"
#include "brave/components/icon_pack/icon_pack_component_installer.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/component_updater/component_updater_utils.h"
#include "chrome/browser/global_features.h"
// Growser-174: included explicitly now. This flag used to arrive transitively
// through `#include <chrome/browser/component_updater/registration.cc>`, which
// upstream moved from the top of this file to the bottom - so by the time the
// guard below is reached, nothing has defined it any more.
#include "components/on_device_translation/buildflags/buildflags.h"
#include "extensions/buildflags/buildflags.h"

#if BUILDFLAG(ENABLE_ON_DEVICE_TRANSLATION)
#include "chrome/browser/component_updater/translate_kit_component_installer.h"
#include "components/on_device_translation/features.h"
#endif  // BUILDFLAG(ENABLE_ON_DEVICE_TRANSLATION)

#if BUILDFLAG(ENABLE_PSST)
#include "brave/components/psst/core/browser/psst_component_installer.h"
#endif

#if BUILDFLAG(ENABLE_AI_CHAT)
#include "brave/components/ai_chat/core/common/features.h"
#include "brave/components/web_mcp/core/browser/web_mcp_component_installer.h"
#include "third_party/blink/public/common/features.h"
#endif

#if BUILDFLAG(IS_ANDROID)
#include "chrome/browser/component_updater/zxcvbn_data_component_installer.h"
#endif  // BUILDFLAG(IS_ANDROID)

#if BUILDFLAG(ENABLE_BRAVE_WALLET)
#include "brave/components/brave_wallet/browser/wallet_data_files_installer.h"
#endif  // BUILDFLAG(ENABLE_BRAVE_WALLET)

#if BUILDFLAG(ENABLE_LOCAL_AI)
#include <optional>
#include <string>

#include "base/containers/flat_set.h"
#include "brave/components/local_ai/core/local_models_updater.h"
#include "brave/components/local_ai/core/on_device_speech_models_component_installer.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#endif

namespace component_updater {

namespace {

#if BUILDFLAG(ENABLE_LOCAL_AI)
// Base names of the profiles that still exist. Profiles deleted in an earlier
// session are gone from storage by the time components are registered.
std::optional<base::flat_set<std::string>> GetProfileNames() {
  ProfileManager* profile_manager = g_browser_process->profile_manager();
  if (!profile_manager) {
    return std::nullopt;
  }
  base::flat_set<std::string> names;
  for (const ProfileAttributesEntry* entry :
       profile_manager->GetProfileAttributesStorage()
           .GetAllProfilesAttributes()) {
    names.insert(entry->GetPath().BaseName().AsUTF8Unsafe());
  }
  return names;
}
#endif  // BUILDFLAG(ENABLE_LOCAL_AI)

void RegisterBraveComponentsForUpdate() {
  ComponentUpdateService* cus = g_browser_process->component_updater();
#if BUILDFLAG(ENABLE_BRAVE_WALLET)
  brave_wallet::WalletDataFilesInstaller::GetInstance()
      .MaybeRegisterWalletDataFilesComponent(cus,
                                             g_browser_process->local_state());
#endif  // BUILDFLAG(ENABLE_BRAVE_WALLET)
#if BUILDFLAG(ENABLE_PSST)
  psst::RegisterPsstComponent(cus);
#endif
#if BUILDFLAG(ENABLE_AI_CHAT)
  // Only fetch WebMCP tool scripts when AI Chat is enabled and the WebMCP
  // feature is enabled. Note: this is the process-wide feature/policy state,
  // not per-profile as components are shared across all profiles.
  if (ai_chat::features::IsAIChatEnabled() &&
      base::FeatureList::IsEnabled(blink::features::kWebMCP)) {
    web_mcp::RegisterWebMcpComponent(cus);
  }
#endif
#if BUILDFLAG(ENABLE_P3A)
  p3a::MaybeToggleP3AComponent(cus, g_brave_browser_process->p3a_service());
#endif
#if BUILDFLAG(IS_ANDROID)
  // Currently behind !BUILDFLAG(IS_ANDROID) in upstream.
  RegisterZxcvbnDataComponent(cus);
#endif  // BUILDFLAG(IS_ANDROID)
  // growser: Brave's user-agent exceptions component is not registered. It
  // lists sites where Brave has to soften its own user agent; ours is already
  // Chrome's, byte for byte, because sites must not be able to tell us apart -
  // so there is nothing for the exceptions to fix.
#if BUILDFLAG(ENABLE_EXTENSIONS)
  extension_malware_blocklist::RegisterExtensionMalwareBlocklistComponent(
      cus, g_browser_process->GetFeatures()
               ->brave_global_features()
               ->extension_malware_blocklist());
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)
#if BUILDFLAG(ENABLE_LOCAL_AI)
  local_ai::ManageLocalModelsComponentRegistration(
      cus, g_browser_process->local_state(), GetProfileNames());
  local_ai::ManageOnDeviceSpeechModelsComponentRegistration(
      cus, g_browser_process->local_state());
#endif
  RegisterQueryFilterComponent(cus);

  // Growser-190: the new tab board's icon pack. Registered here rather than
  // when a board is drawn - the point of the component is that a pack newer
  // than the built-in one is already on disk by the time somebody opens a tab.
  icon_pack::RegisterIconPackComponent(cus);

#if BUILDFLAG(ENABLE_ON_DEVICE_TRANSLATION)
  // growser (#70): install the translation ENGINE, not only the language packs.
  //
  // Upstream registers TranslateKit with force_install=false, which does
  // nothing until something has already asked for it once - and the only thing
  // that asks is the Translator API, which refuses to install anything without
  // a user gesture in the page. Our translation starts from browser UI, which
  // gives the page no gesture, so that first ask can never happen: measured as
  // NotAllowedError with the language pack already sitting on disk and
  // availability() answering "downloadable" forever.
  //
  // The packs are pre-installed too (see the features.cc override), and a pack
  // without the engine that reads it is 56 MB of nothing - so the two belong
  // together, gated on the same feature.
  if (base::FeatureList::IsEnabled(
          on_device_translation::kAutoDownloadTranslateLanguagePacks)) {
    RegisterTranslateKitComponent(cus, g_browser_process->local_state(),
                                  /*force_install=*/true,
                                  /*registered_callback=*/base::OnceClosure(),
                                  /*on_ready_callback=*/base::DoNothing());
  }
#endif  // BUILDFLAG(ENABLE_ON_DEVICE_TRANSLATION)
}

}  // namespace

}  // namespace component_updater

#include <chrome/browser/component_updater/registration.cc>

#undef RegisterMediaEngagementPreloadComponent
#undef RegisterCommerceHeuristicsComponent
#undef RegisterCrowdDenyComponent
#undef RegisterActorSafetyListsComponent
#undef RegisterOnDeviceHeadSuggestComponent
#undef RegisterOptimizationHintsComponent
