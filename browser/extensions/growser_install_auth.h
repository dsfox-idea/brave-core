/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_EXTENSIONS_GROWSER_INSTALL_AUTH_H_
#define BRAVE_BROWSER_EXTENSIONS_GROWSER_INSTALL_AUTH_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "extensions/browser/extension_install_prompt_client.h"

class Profile;

namespace content {
class BrowserContext;
}

namespace device_reauth {
class DeviceAuthenticator;
}

namespace extensions {
class Extension;
class InstallPromptData;
}

// growser#501: "Confirm extensions with Touch ID / Windows Hello", a
// browser-wide setting, off by default (kGrowserConfirmExtensionInstalls).
namespace growser {

// Whether settings offer the switch: where the OS can confirm the user with
// biometrics or its screen lock (macOS and Windows), and wherever the switch
// is on, so that a user whose OS lost that ability can still turn it off.
bool ExtensionInstallAuthAvailable();

// Returns `done` itself unless the setting is on and `prompt` gives an
// extension permissions it warns about (install, re-enable, a later request).
// Then an accept first asks the OS to confirm the user; a check that fails or
// is cancelled answers USER_CANCELED instead.
extensions::ExtensionInstallPromptClient::DoneCallback WrapWithDeviceAuth(
    Profile* profile,
    const extensions::InstallPromptData& prompt,
    extensions::ExtensionInstallPromptClient::DoneCallback done);

// The app-menu bubble re-enables an extension whose permissions grew without
// that prompt. With the setting on, `enable` runs only once the OS has
// confirmed the user; otherwise it runs at once.
base::OnceClosure AfterDeviceAuth(Profile* profile,
                                  const std::u16string& extension_name,
                                  base::OnceClosure enable);

// Grants `extension` its permissions and enables it. With the setting on, an
// extension that waits as an unacknowledged external install gets them only
// once the OS has confirmed the user, and only in the version confirmed; a no
// leaves it installed and disabled. Called by the external-install alert's
// accept (its bubble or app-menu dialog) and by chrome.management.setEnabled,
// which the extensions page's toggle uses and which shows no prompt for it.
void GrantAfterDeviceAuth(content::BrowserContext* context,
                          const extensions::Extension& extension);

// The settings switch. Turning it on takes effect at once. Turning it off
// first asks the OS to confirm the user, so that whoever sits at an unlocked
// computer cannot switch the check off and then install; where the OS cannot
// check anyone, it goes off without asking. `done` gets the value the setting
// holds afterwards.
void SetConfirmExtensions(Profile* profile,
                          bool on,
                          base::OnceCallback<void(bool)> done);

using AuthenticatorFactory =base::RepeatingCallback<
    std::unique_ptr<device_reauth::DeviceAuthenticator>()>;
void SetAuthenticatorFactoryForTesting(AuthenticatorFactory factory);

}  // namespace growser

#endif  // BRAVE_BROWSER_EXTENSIONS_GROWSER_INSTALL_AUTH_H_
