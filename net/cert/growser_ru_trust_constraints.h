/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_NET_CERT_GROWSER_RU_TRUST_CONSTRAINTS_H_
#define BRAVE_NET_CERT_GROWSER_RU_TRUST_CONSTRAINTS_H_

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "crypto/hash.h"
#include "net/base/url_util.h"
#include "third_party/boringssl/src/pki/cert_errors.h"
#include "third_party/boringssl/src/pki/common_cert_errors.h"
#include "third_party/boringssl/src/pki/parsed_certificate.h"
#include "third_party/boringssl/src/pki/path_builder.h"
#include "url/url_canon.h"

namespace net {

inline void CheckGrowserRuTrustConstraints(
    std::string_view hostname,
    bssl::CertPathBuilderResultPath& path) {
  if (!path.IsValid() || path.trust_anchor.MTCAnchor()) {
    return;
  }

  // SHA-256 of the SPKI in the bundled Russian Trusted Root CA. Match the key
  // so the restriction also applies to another certificate for that root.
  constexpr std::array<uint8_t, crypto::hash::kSha256Size> kMinTsifrySpki = {
      0x02, 0xb8, 0x22, 0x0c, 0x07, 0x07, 0x28, 0xdb, 0x77, 0x1d, 0x9a,
      0xc5, 0x9e, 0x54, 0x52, 0x1c, 0x4e, 0xdd, 0xad, 0x21, 0xa7, 0x83,
      0xbb, 0x26, 0xcf, 0xdf, 0x19, 0xc1, 0xdb, 0x0f, 0xae, 0x37};
  if (crypto::hash::Sha256(path.certs.back()->tbs().spki_tlv) !=
      kMinTsifrySpki) {
    return;
  }

  // Apply the scope to the requested host, including when the certificate only
  // has an IP SAN and the existing DNS name constraints do not apply.
  url::CanonHostInfo host_info;
  const std::string canonical_host = CanonicalizeHost(hostname, &host_info);
  if (host_info.family == url::CanonHostInfo::NEUTRAL &&
      IsCanonicalizedHostCompliant(canonical_host)) {
    std::string_view dns_name = canonical_host;
    if (dns_name.ends_with('.')) {
      dns_name.remove_suffix(1);
    }
    // xn--p1ai is the ASCII form of the Cyrillic TLD ".рф".
    if (dns_name.ends_with(".ru") || dns_name.ends_with(".xn--p1ai") ||
        dns_name.ends_with(".kz") || dns_name.ends_with(".by")) {
      return;
    }
  }

  path.errors.GetErrorsForCert(0)->AddError(
      bssl::cert_errors::kNotPermittedByNameConstraints);
}

}  // namespace net

#endif  // BRAVE_NET_CERT_GROWSER_RU_TRUST_CONSTRAINTS_H_
