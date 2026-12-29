/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <string_view>

#include "base/strings/strcat.h"
#include "brave/components/growser_cert_hint/cert_hint.h"
#include "components/grit/brave_components_strings.h"
#include "net/cert/x509_certificate.h"

// growser (#95, #500): say which setting would open the site, if one would.
//
// Certificate trust is strict (#500): a chain has to end at a public root.
// Roots installed in the system and the Russian national CA (#36) are trusted
// only through switches in "Browser protection", and a refused site would
// otherwise get the generic "your connection is not private", which tells
// the user nothing. The hint was worked out before the page was built
// (brave/browser/growser_cert_hint_ssl.h); only a setting that would actually
// help is named.
namespace {

int GrowserCertHintMessage(std::string_view host,
                           const net::X509Certificate* cert) {
  if (!cert) {
    return 0;
  }
  switch (growser_cert_hint::GetCertHint(host, *cert)) {
    case growser_cert_hint::CertHint::kNone:
      return 0;
    case growser_cert_hint::CertHint::kSystemRoots:
      return IDS_GROWSER_CERT_ERROR_SYSTEM_ROOTS;
    case growser_cert_hint::CertHint::kRuTrustOff:
      return IDS_GROWSER_CERT_ERROR_RU_TRUST_OFF;
    case growser_cert_hint::CertHint::kRuTrustNotListed:
      return IDS_GROWSER_CERT_ERROR_RU_TRUST_NOT_LISTED;
    case growser_cert_hint::CertHint::kRuTrustWaiting:
      return IDS_GROWSER_CERT_ERROR_RU_TRUST_WAITING;
  }
  return 0;
}

}  // namespace

#define BRAVE_SSL_ERROR_INFO_AUTHORITY_INVALID                             \
  if (int hint = GrowserCertHintMessage(request_url.host(), cert)) {       \
    details =                                                              \
        base::StrCat({details, u"\n\n", l10n_util::GetStringUTF16(hint)}); \
  }

#include <components/ssl_errors/error_info.cc>

#undef BRAVE_SSL_ERROR_INFO_AUTHORITY_INVALID
