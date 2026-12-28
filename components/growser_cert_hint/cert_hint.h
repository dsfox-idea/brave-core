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
};

// For an ERR_CERT_AUTHORITY_INVALID failure. |system_store_trusts| matters
// only off the Russian root: that root in the system store would be trusted
// for every site, the ru_trust switch only for the listed ones.
CertHint ChooseCertHint(bool russian_issuer,
                        bool ru_trust_listed,
                        bool ru_trust_on,
                        bool system_store_trusts);

// The leaf is issued under "Russian Trusted Root CA" ("Russian Trusted Sub
// CA" today; the prefix keeps matching another intermediate).
bool IsRussianTrustedIssuer(const net::X509Certificate& cert);

// Blocking. Whether |chain|, as the server sent it, verifies for |host| when
// the roots installed in the system are trusted too. No network fetches.
bool SystemStoreWouldTrust(scoped_refptr<net::X509Certificate> chain,
                           const std::string& host);

using SystemStoreCheck =
    base::RepeatingCallback<bool(scoped_refptr<net::X509Certificate>,
                                 const std::string&)>;
// Replaces SystemStoreWouldTrust(); a null callback restores it.
void SetSystemStoreCheckForTesting(SystemStoreCheck check);

// The hint for an error page, kept for the latest few certificates. Call on
// the UI thread.
void SetCertHint(std::string_view host,
                 const net::X509Certificate& cert,
                 CertHint hint);
CertHint GetCertHint(std::string_view host, const net::X509Certificate& cert);

}  // namespace growser_cert_hint

#endif  // BRAVE_COMPONENTS_GROWSER_CERT_HINT_CERT_HINT_H_
