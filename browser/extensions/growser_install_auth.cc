/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/growser_install_auth.h"

#include <utility>

#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "brave/common/pref_names.h"
#include "brave/grit/brave_generated_resources.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "components/device_reauth/device_authenticator.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/install_prompt_data.h"
#include "extensions/common/extension.h"
#include "ui/base/l10n/l10n_util.h"

#if BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)
#include "chrome/browser/device_reauth/chrome_device_authenticator_factory.h"
#include "components/device_reauth/device_auth_availability_checker.h"
#include "components/device_reauth/device_authenticator_common.h"
#endif
#if BUILDFLAG(IS_MAC)
#include "chrome/browser/device_reauth/mac/authenticator_mac.h"
#include "chrome/browser/device_reauth/mac/device_authenticator_mac.h"
#elif BUILDFLAG(IS_WIN)
#include "chrome/browser/device_reauth/win/authenticator_win.h"
#include "chrome/browser/device_reauth/win/device_authenticator_win.h"
#endif

namespace growser {

namespace {

using Client = extensions::ExtensionInstallPromptClient;
using Prompt = extensions::InstallPromptData;

AuthenticatorFactory& FactoryForTesting() {
  static base::NoDestructor<AuthenticatorFactory> factory;
  return *factory;
}

bool SettingOn() {
  PrefService* local_state = g_browser_process->local_state();
  return local_state &&
         local_state->GetBoolean(kGrowserConfirmExtensionInstalls);
}

// The prompts that give an extension permissions. The others ask a parent
// or an administrator, and grant nothing here.
bool GivesPermissions(const Prompt& prompt) {
  switch (prompt.type()) {
    case Prompt::INSTALL_PROMPT:
    case Prompt::RE_ENABLE_PROMPT:
    case Prompt::PERMISSIONS_PROMPT:
    case Prompt::EXTERNAL_INSTALL_PROMPT:
    case Prompt::REMOTE_INSTALL_PROMPT:
    case Prompt::REPAIR_PROMPT:
      return prompt.GetPermissionCount() > 0;
    default:
      return false;
  }
}

std::unique_ptr<device_reauth::DeviceAuthenticator> NewAuthenticator() {
  if (FactoryForTesting()) {
    return FactoryForTesting().Run();
  }
#if BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)
  // Not the profile's shared proxy from ChromeDeviceAuthenticatorFactory: a
  // confirmed extension would record a good unlock there, and the password
  // manager takes one for five minutes. This proxy is ours alone, and with no
  // validity window an earlier unlock confirms nothing either.
  static base::NoDestructor<DeviceAuthenticatorProxy> proxy;
  const device_reauth::DeviceAuthParams params(
      base::Seconds(0), device_reauth::DeviceAuthSource::kPasswordManager);
#if BUILDFLAG(IS_MAC)
  return std::make_unique<DeviceAuthenticatorMac>(
      std::make_unique<AuthenticatorMac>(), proxy.get(), params);
#else
  return std::make_unique<DeviceAuthenticatorWin>(
      std::make_unique<AuthenticatorWin>(), proxy.get(), params);
#endif
#else
  return nullptr;
#endif
}

// Asks the OS, then runs `then` with its answer. No profile any more, no
// authenticator, or no way for the OS to check the user is a no: Windows
// confirms anyone at once when the account has no password, Hello or PIN.
// The authenticator stays alive until it has answered, and is deleted after
// its callback returns.
void Authenticate(base::WeakPtr<Profile> profile,
                  const std::u16string& extension_name,
                  base::OnceCallback<void(bool)> then) {
  std::unique_ptr<device_reauth::DeviceAuthenticator> authenticator =
      profile ? NewAuthenticator() : nullptr;
  if (!authenticator ||
      !authenticator->CanAuthenticateWithBiometricOrScreenLock()) {
    std::move(then).Run(false);
    return;
  }
  device_reauth::DeviceAuthenticator* raw = authenticator.get();
  raw->AuthenticateWithMessage(
      l10n_util::GetStringFUTF16(IDS_GROWSER_EXTENSION_AUTH_PROMPT,
                                 extension_name),
      base::BindOnce(
          [](std::unique_ptr<device_reauth::DeviceAuthenticator> owned,
             base::OnceCallback<void(bool)> then, bool authenticated) {
            base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
                FROM_HERE, std::move(owned));
            std::move(then).Run(authenticated);
          },
          std::move(authenticator), std::move(then)));
}

}  // namespace

bool ExtensionInstallAuthAvailable() {
  if (SettingOn()) {
    return true;
  }
#if BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)
  return ChromeDeviceAuthenticatorFactory::CreateAvailabilityChecker()
      ->CanAuthenticateWithBiometricOrScreenLock();
#else
  return false;
#endif
}

Client::DoneCallback WrapWithDeviceAuth(Profile* profile,
                                        const Prompt& prompt,
                                        Client::DoneCallback done) {
  if (!GivesPermissions(prompt)) {
    return done;
  }
  // The setting is read when the user answers, not when the prompt opened, so
  // turning it on in another window covers a dialog already on screen.
  return base::BindOnce(
      [](base::WeakPtr<Profile> profile, std::u16string name,
         Client::DoneCallback done,
         Client::DoneCallbackPayload payload) {
        if (!SettingOn() ||
            (payload.result != Client::Result::ACCEPTED &&
             payload.result !=
                 Client::Result::ACCEPTED_WITH_WITHHELD_PERMISSIONS)) {
          std::move(done).Run(std::move(payload));
          return;
        }
        Authenticate(
            profile, name,
            base::BindOnce(
                [](Client::DoneCallback done,
                   Client::DoneCallbackPayload payload, bool authenticated) {
                  std::move(done).Run(
                      authenticated
                          ? std::move(payload)
                          : Client::DoneCallbackPayload(
                                Client::Result::USER_CANCELED));
                },
                std::move(done), std::move(payload)));
      },
      profile ? profile->GetWeakPtr() : nullptr,
      prompt.extension() ? base::UTF8ToUTF16(prompt.extension()->name())
                         : std::u16string(),
      std::move(done));
}

base::OnceClosure AfterDeviceAuth(Profile* profile,
                                  const std::u16string& extension_name,
                                  base::OnceClosure enable) {
  return base::BindOnce(
      [](base::WeakPtr<Profile> profile, std::u16string name,
         base::OnceClosure enable) {
        if (!SettingOn()) {
          std::move(enable).Run();
          return;
        }
        Authenticate(profile, name,
                     base::BindOnce(
                         [](base::OnceClosure enable, bool authenticated) {
                           if (authenticated) {
                             std::move(enable).Run();
                           }
                         },
                         std::move(enable)));
      },
      profile ? profile->GetWeakPtr() : nullptr, extension_name,
      std::move(enable));
}

void SetAuthenticatorFactoryForTesting(AuthenticatorFactory factory) {
  FactoryForTesting() = std::move(factory);
}

}  // namespace growser
