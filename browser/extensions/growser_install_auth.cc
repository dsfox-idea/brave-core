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
#include "base/version.h"
#include "brave/common/pref_names.h"
#include "brave/grit/brave_generated_resources.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "components/device_reauth/device_authenticator.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/disable_reason.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registrar.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/install_prompt_data.h"
#include "extensions/browser/ui_util.h"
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

// The OS dialog's text for an extension. The name is cut the way Chromium's
// own extension UI cuts it, so a long one cannot crowd out the rest.
std::u16string ExtensionMessage(const std::u16string& extension_name) {
  return l10n_util::GetStringFUTF16(
      IDS_GROWSER_EXTENSION_AUTH_PROMPT,
      extensions::ui_util::GetFixupExtensionNameForUIDisplay(extension_name));
}

// Asks the OS, then runs `then` with its answer. No profile any more is a no.
// So is no authenticator, or no way for the OS to check the user, unless
// `yes_if_os_cannot_check`: Windows confirms anyone at once when the account
// has no password, Hello or PIN. The authenticator stays alive until it has
// answered, and is deleted after its callback returns.
void Authenticate(base::WeakPtr<Profile> profile,
                  const std::u16string& message,
                  bool yes_if_os_cannot_check,
                  base::OnceCallback<void(bool)> then) {
  if (!profile) {
    std::move(then).Run(false);
    return;
  }
  std::unique_ptr<device_reauth::DeviceAuthenticator> authenticator =
      NewAuthenticator();
  if (!authenticator ||
      !authenticator->CanAuthenticateWithBiometricOrScreenLock()) {
    std::move(then).Run(yes_if_os_cannot_check);
    return;
  }
  device_reauth::DeviceAuthenticator* raw = authenticator.get();
  raw->AuthenticateWithMessage(
      message,
      base::BindOnce(
          [](std::unique_ptr<device_reauth::DeviceAuthenticator> owned,
             base::WeakPtr<Profile> profile,
             base::OnceCallback<void(bool)> then, bool authenticated) {
            base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
                FROM_HERE, std::move(owned));
            // A profile that closed while the OS asked grants nothing.
            std::move(then).Run(authenticated && profile);
          },
          std::move(authenticator), profile, std::move(then)));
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
            profile, ExtensionMessage(name), /*yes_if_os_cannot_check=*/false,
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
        Authenticate(profile, ExtensionMessage(name),
                     /*yes_if_os_cannot_check=*/false,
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

void GrantAfterDeviceAuth(content::BrowserContext* context,
                          const extensions::Extension& extension) {
  if (!SettingOn() ||
      !extensions::ExtensionPrefs::Get(context)->HasDisableReason(
          extension.id(),
          extensions::disable_reason::DISABLE_EXTERNAL_EXTENSION)) {
    extensions::ExtensionRegistrar::Get(context)
        ->GrantPermissionsAndEnableExtension(extension);
    return;
  }
  Profile* profile = Profile::FromBrowserContext(context);
  Authenticate(
      profile->GetWeakPtr(),
      ExtensionMessage(base::UTF8ToUTF16(extension.name())),
      /*yes_if_os_cannot_check=*/false,
      base::BindOnce(
          [](base::WeakPtr<Profile> profile, extensions::ExtensionId id,
             base::Version version, bool authenticated) {
            if (!authenticated || !profile) {
              return;
            }
            // Looked up again: it may have gone while the OS asked. A newer
            // version that arrived meanwhile is not what the user confirmed.
            const extensions::Extension* extension =
                extensions::ExtensionRegistry::Get(profile.get())
                    ->disabled_extensions()
                    .GetByID(id);
            if (extension && extension->version() == version) {
              extensions::ExtensionRegistrar::Get(profile.get())
                  ->GrantPermissionsAndEnableExtension(*extension);
            }
          },
          profile->GetWeakPtr(), extension.id(), extension.version()));
}

void SetConfirmExtensions(Profile* profile,
                          bool on,
                          base::OnceCallback<void(bool)> done) {
  // Counts the requests, so that a turn-off the OS confirms after a newer
  // request does not undo it.
  static int requests = 0;
  const int request = ++requests;
  if (on || !SettingOn()) {
    g_browser_process->local_state()->SetBoolean(
        kGrowserConfirmExtensionInstalls, on);
    std::move(done).Run(on);
    return;
  }
  Authenticate(
      profile ? profile->GetWeakPtr() : nullptr,
      l10n_util::GetStringUTF16(IDS_GROWSER_EXTENSION_AUTH_TURN_OFF_PROMPT),
      /*yes_if_os_cannot_check=*/true,
      base::BindOnce(
          [](int request, base::OnceCallback<void(bool)> done,
             bool authenticated) {
            if (authenticated && request == requests) {
              g_browser_process->local_state()->SetBoolean(
                  kGrowserConfirmExtensionInstalls, false);
            }
            std::move(done).Run(SettingOn());
          },
          request, std::move(done)));
}

void SetAuthenticatorFactoryForTesting(AuthenticatorFactory factory) {
  FactoryForTesting() = std::move(factory);
}

}  // namespace growser
