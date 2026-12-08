/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_WEBHARVESTER_WEBHARVESTER_CONSENT_H_
#define BRAVE_BROWSER_WEBHARVESTER_WEBHARVESTER_CONSENT_H_

class Profile;

// brave-core#6: webharvester runs only with the user's consent, asked once per
// profile, and shows that it runs while it does.
namespace webharvester {

// Before any profile loads: whenever the component loader adds the extension,
// every window shows the "controlled by automated software" bar.
void InstallActiveIndicator();

// After startup: a launch with --enable-webharvester on a profile that has not
// agreed yet asks the user. Agreeing stores the consent, and the component
// loader then adds the extension.
void MaybeAskForConsent(Profile* profile);

}  // namespace webharvester

#endif  // BRAVE_BROWSER_WEBHARVESTER_WEBHARVESTER_CONSENT_H_
