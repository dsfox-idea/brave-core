/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_cert_hint/cert_hint.h"

#include <memory>
#include <utility>

#include "base/containers/lru_cache.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "build/build_config.h"
#include "net/base/net_errors.h"
#include "net/cert/x509_certificate.h"

// The builtin verifier with the Chrome Root Store; elsewhere the system store
// is not asked.
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
#include "net/cert/cert_net_fetcher.h"
#include "net/cert/cert_verify_proc.h"
#include "net/cert/cert_verify_proc_builtin.h"
#include "net/cert/cert_verify_result.h"
#include "net/cert/crl_set.h"
#include "net/cert/ct_policy_enforcer.h"
#include "net/cert/do_nothing_ct_verifier.h"
#include "net/cert/internal/system_trust_store.h"
#include "net/cert/internal/trust_store_chrome.h"
#include "net/log/net_log_with_source.h"
#endif

namespace growser_cert_hint {

namespace {

constexpr size_t kKeptHints = 16;

SystemStoreCheck& TestCheck() {
  static base::NoDestructor<SystemStoreCheck> check;
  return *check;
}

base::LRUCache<std::string, CertHint>& Hints() {
  static base::NoDestructor<base::LRUCache<std::string, CertHint>> hints(
      kKeptHints);
  return *hints;
}

std::string Key(std::string_view host, const net::X509Certificate& cert) {
  return base::StrCat(
      {host, "/",
       base::HexEncode(
           net::X509Certificate::CalculateFingerprint256(cert.cert_buffer()))});
}

}  // namespace

CertHint ChooseCertHint(bool russian_issuer,
                        bool ru_trust_listed,
                        bool ru_trust_on,
                        bool system_store_trusts) {
  if (russian_issuer) {
    if (!ru_trust_listed) {
      return CertHint::kRuTrustNotListed;
    }
    return ru_trust_on ? CertHint::kNone : CertHint::kRuTrustOff;
  }
  return system_store_trusts ? CertHint::kSystemRoots : CertHint::kNone;
}

bool IsRussianTrustedIssuer(const net::X509Certificate& cert) {
  return cert.issuer().common_name.starts_with("Russian Trusted");
}

bool SystemStoreWouldTrust(scoped_refptr<net::X509Certificate> chain,
                           const std::string& host) {
  if (TestCheck()) {
    return TestCheck().Run(std::move(chain), host);
  }
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
  // The system's stores load on first use; this runs where blocking is fine.
  scoped_refptr<net::CertVerifyProc> proc = net::CreateCertVerifyProcBuiltin(
      /*net_fetcher=*/nullptr, net::CRLSet::BuiltinCRLSet(),
      std::make_unique<net::DoNothingCTVerifier>(),
      base::MakeRefCounted<net::DefaultCTPolicyEnforcer>(),
      net::CreateSslSystemTrustStoreChromeRoot(
          std::make_unique<net::TrustStoreChrome>()),
      net::CertVerifyProc::InstanceParams(), std::nullopt);
  // The site opens only if the chain is valid in every other way too: an
  // unknown authority hides an expired certificate or a wrong name.
  net::CertVerifyResult result;
  return proc->Verify(chain.get(), host, /*ocsp_response=*/std::string(),
                      /*sct_list=*/std::string(), /*flags=*/0, &result,
                      net::NetLogWithSource()) == net::OK;
#else
  return false;
#endif
}

void SetSystemStoreCheckForTesting(SystemStoreCheck check) {
  TestCheck() = std::move(check);
}

void SetCertHint(std::string_view host,
                 const net::X509Certificate& cert,
                 CertHint hint) {
  Hints().Put(Key(host, cert), hint);
}

CertHint GetCertHint(std::string_view host, const net::X509Certificate& cert) {
  auto it = Hints().Get(Key(host, cert));
  return it == Hints().end() ? CertHint::kNone : it->second;
}

}  // namespace growser_cert_hint
