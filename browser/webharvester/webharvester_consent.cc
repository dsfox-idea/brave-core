/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/webharvester/webharvester_consent.h"

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "brave/browser/extensions/brave_component_loader.h"
#include "brave/components/webharvester/webharvester.h"
#include "brave/grit/brave_generated_resources.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/simple_message_box.h"
#include "chrome/browser/ui/startup/automation_infobar_delegate.h"
#include "components/prefs/pref_service.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/native_ui_types.h"

namespace webharvester {

void InstallActiveIndicator() {
  extensions::BraveComponentLoader::SetWebharvesterAddedCallback(
      base::BindRepeating([] { AutomationInfoBarDelegate::Create(); }));
}

void MaybeAskForConsent(Profile* profile) {
  if (!profile || !base::CommandLine::ForCurrentProcess()->HasSwitch(
                      kEnableSwitch) ||
      profile->GetPrefs()->GetBoolean(kConsentPref)) {
    return;
  }
  chrome::ShowQuestionMessageBoxAsync(
      gfx::NativeWindow(),
      l10n_util::GetStringUTF16(IDS_WEBHARVESTER_CONSENT_TITLE),
      l10n_util::GetStringUTF16(IDS_WEBHARVESTER_CONSENT_MESSAGE),
      base::BindOnce(
          [](base::WeakPtr<Profile> profile, chrome::MessageBoxResult result) {
            // Refusing stores nothing: the next launch that asks, asks again.
            if (profile && result == chrome::MESSAGE_BOX_RESULT_YES) {
              profile->GetPrefs()->SetBoolean(kConsentPref, true);
            }
          },
          profile->GetWeakPtr()));
}

}  // namespace webharvester
