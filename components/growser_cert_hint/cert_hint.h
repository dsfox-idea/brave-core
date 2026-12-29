/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_CERT_HINT_CERT_HINT_H_
#define BRAVE_COMPONENTS_GROWSER_CERT_HINT_CERT_HINT_H_

#include <string>
#include <string_view>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/values.h"

namespace net {
class X509Certificate;
}

// growser#500: the sentence a certificate error page adds when a setting in
// "Browser protection" would let the site open. Only a setting that would
// actually help is named.
namespace growser_cert_hint {

enum class CertHint {
  kNone,
  // The chain ends at a root installed in the system, which strict trust
  // ignores while "Trust certificates installed in the system" is off.
  kSystemRoots,
  // A listed site on the Russian national CA, with that trust switched off.
  kRuTrustOff,
  // A site on the Russian national CA that the list does not have.
  kRuTrustNotListed,
  // growser#525: a listed site on the Russian national CA, with that trust
  // switched on, while the run waits for a fresh list before trusting it.
  kRuTrustWaiting,
};

// The ru_trust switch as this run applies it.
enum class RuTrustState {
  kOff,
  // On, and the run waits for a fresh list (growser#515).
  kWaiting,
  // On, and the Russian anchor is trusted.
  kActive,
};

// For an ERR_CERT_AUTHORITY_INVALID failure. |setting_would_trust|: whether
// the chain verifies with what the named setting adds - the system's roots
// off the Russian root, the constrained Russian anchor on it (growser#507).
// The Russian root is never sent to the system setting: there it would be
// trusted for every site, the ru_trust switch only for the listed ones.
CertHint ChooseCertHint(bool russian_issuer,
                        bool ru_trust_listed,
                        RuTrustState ru_trust,
                        bool setting_would_trust);

// The leaf is issued under "Russian Trusted Root CA" ("Russian Trusted Sub
// CA" today; the prefix keeps matching another intermediate).
bool IsRussianTrustedIssuer(const net::X509Certificate& cert);

// Blocking. Whether |chain|, as the server sent it, verifies for |host| when
// the roots installed in the system are trusted too. No network fetches.
bool SystemStoreWouldTrust(scoped_refptr<net::X509Certificate> chain,
                           const std::string& host);

// Blocking. growser#507: whether |chain| verifies for |host| with |anchors|
// trusted - a list in the shape of the CACertificatesWithConstraints pref,
// constraints applied - next to the Chrome Root Store. No network fetches.
bool AnchorsWouldTrust(scoped_refptr<net::X509Certificate> chain,
                       const std::string& host,
                       const base::ListValue& anchors);

using SystemStoreCheck =
    base::RepeatingCallback<bool(scoped_refptr<net::X509Certificate>,
                                 const std::string&)>;
// Replaces SystemStoreWouldTrust(); a null callback restores it.
void SetSystemStoreCheckForTesting(SystemStoreCheck check);

using AnchorsCheck =
    base::RepeatingCallback<bool(scoped_refptr<net::X509Certificate>,
                                 const std::string&,
                                 const base::ListValue&)>;
// Replaces AnchorsWouldTrust(); a null callback restores it. A test cannot
// sign a chain under the bundled Russian root.
void SetAnchorsCheckForTesting(AnchorsCheck check);

// The hint for an error page, kept for the latest few certificates. Call on
// the UI thread.
void SetCertHint(std::string_view host,
                 const net::X509Certificate& cert,
                 CertHint hint);
CertHint GetCertHint(std::string_view host, const net::X509Certificate& cert);

}  // namespace growser_cert_hint

#endif  // BRAVE_COMPONENTS_GROWSER_CERT_HINT_CERT_HINT_H_
