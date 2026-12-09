<!-- Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
This Source Code Form is subject to the terms of the Mozilla Public
License, v. 2.0. If a copy of the MPL was not distributed with this file,
You can obtain one at https://mozilla.org/MPL/2.0/. -->

# External services and credentials in Growser

Every browser feature that talks to an outside service, who runs that
service, and which credential it needs. Secret values are never written
here, in the client, or in the tracker.

A credential can live in one of three places:

- **Build settings**: `src/brave/.env`, local to the build machine and never
  committed. The product settings that are not secret are in the tracked
  `growser.env`.
- **Backend secret**: a secret of the Growser backend (a Cloudflare Worker at
  `backend.growser.org`). The browser sends its requests there, and the
  backend adds the key, so the key is not inside the browser binary.
- **Offline key**: a signing key kept outside every repository. Only its
  public half or its signatures ship.

Platforms: desktop (Windows, macOS, Linux) and Android are built from the same
build settings. iOS has not been audited row by row yet.

## Features

| Feature | Service | Credential and where it lives | Without it, or today |
|---|---|---|---|
| Page translation | Pairs with an on-device model translate on the device. Other pairs go through the backend to Yandex Cloud Translate | Backend secret `YANDEX_API_KEY` | **Not provisioned yet (#35)**: cloud pairs fail, on-device pairs work |
| Safe Browsing (dangerous sites) | Google Safe Browsing v4, through the backend | Backend secret `GOOGLE_API_KEY`. The browser sends Chromium's placeholder key | Provisioned. Without it, the lists do not update and there is no protection |
| Safe Browsing download and extension checks | Google | Google refuses these services to our key | Switched off: the browser does not send these requests |
| Chromium components (certificate revocation list, Widevine, origin trials and others) | Google's update service, through the backend | None | Working |
| Brave's components (query filter, ad-block resources, local data, list catalogue) | Brave's updater, which requires Brave's paid services key | A fork has no Brave services key | Brave's updater refuses us. We bundle this data into the build and refresh it with each release |
| Ad-block filter lists | The lists' own publishers, directly | None | Working |
| Remote feature switches (variations seed) | The backend serves a seed we publish | Offline key signs the seed. The backend holds no private key | If the URL is empty, nothing is fetched and the built-in defaults apply |
| Crash reports | Self-hosted GlitchTip | Its DSN public key is in the binary; Sentry's design makes it public. The symbol-upload token is in the build settings | Sent only with the user's consent (welcome screen or settings) |
| Sync | Brave's sync server (`sync-v2.brave.com`) | None | No traffic until the user creates a sync chain. Running our own server is open in #33 |
| Geolocation | The operating system's location service | None. The network location provider, which would need a Google key, is never selected | Working |
| Speech recognition for web pages (Web Speech API) | Brave's speech-to-text service | Brave's paid services key, which we do not have | Unavailable. Not measured in a running browser |
| AI chat | Brave | Not applicable | Compiled out |
| Signing in to the browser with a Google account | Google | No OAuth client provisioned | Browser sign-in is off by default. Not offered |
| Push messages from sites | Google Cloud Messaging | We provision none | Off until the user turns on Google's push service in settings. Behaviour after that is not measured |
| Usage statistics ping | Brave | Not applicable | Compiled out |
| Page-script failure reports | The backend stores them | None | Working |
| Site icons (new tab, sidebar) | A bundled icon pack, plus the backend for unknown domains | None | Working |
| Favicons of history and bookmarks, autofill data | Google's static hosts, through the backend | None | Working |
| Russian certificate authorities list | The backend serves a signed list | Offline key signs the list | Working |
| Installing extensions from the Chrome Web Store | Google, directly. Update checks for installed extensions go through the backend | None | Working |

## Browser updates and release signing

| Platform | How the browser updates | Credential and where it lives |
|---|---|---|
| Windows | Microsoft Store | Store account |
| macOS | Sparkle, from `growser.org/mac/` | Offline EdDSA key signs each update; the public key is in the build settings. Apple Developer ID signing and notarisation credentials are in the build settings |
| Linux | The apt and rpm repositories on the backend | Offline OpenPGP key signs the apt `Release` and every `.rpm`. Its passphrase is in a local, uncommitted file |
| Android | The browser checks `growser.org/android/` and offers the newest APK | Release keystore. Its path and passwords are in the build settings |
| iOS | TestFlight | App Store Connect API key, referenced from a local, uncommitted file |
