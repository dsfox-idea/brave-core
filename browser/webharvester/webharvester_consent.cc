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
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/simple_message_box.h"
#include "chrome/browser/ui/startup/automation_infobar_delegate.h"
#include "components/prefs/pref_service.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"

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
  // Anchored to a browser window: with no parent the message box is the
  // platform's own, which blocks the UI thread - DevTools included, the very
  // channel the agent asking for consent talks over. No window, no question:
  // the extension stays off and the next launch asks.
  BrowserWindowInterface* browser =
      ProfileBrowserCollection::GetForProfile(profile)->GetLastActiveBrowser();
  if (!browser) {
    return;
  }
  chrome::ShowQuestionMessageBoxAsync(
      browser->GetWindow()->GetNativeWindow(),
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
