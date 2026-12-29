/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_cert_hint/cert_hint.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/base64.h"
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
#include "net/base/ip_address.h"
#include "net/cert/cert_net_fetcher.h"
#include "net/cert/cert_verify_proc.h"
#include "net/cert/cert_verify_proc_builtin.h"
#include "net/cert/cert_verify_result.h"
#include "net/cert/crl_set.h"
#include "net/cert/ct_policy_enforcer.h"
#include "net/cert/do_nothing_ct_verifier.h"
#include "net/cert/internal/system_trust_store.h"
#include "net/cert/internal/trust_store_chrome.h"
#include "net/cert/x509_util.h"
#include "net/log/net_log_with_source.h"
#endif

namespace growser_cert_hint {

namespace {

constexpr size_t kKeptHints = 16;

SystemStoreCheck& TestCheck() {
  static base::NoDestructor<SystemStoreCheck> check;
  return *check;
}

AnchorsCheck& TestAnchorsCheck() {
  static base::NoDestructor<AnchorsCheck> check;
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

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
// The site opens only if the chain is valid in every other way too: an
// unknown authority hides an expired certificate or a wrong name.
bool Verifies(scoped_refptr<net::X509Certificate> chain,
              const std::string& host,
              std::unique_ptr<net::SystemTrustStore> trust_store,
              net::CertVerifyProc::InstanceParams params) {
  scoped_refptr<net::CertVerifyProc> proc = net::CreateCertVerifyProcBuiltin(
      /*net_fetcher=*/nullptr, net::CRLSet::BuiltinCRLSet(),
      std::make_unique<net::DoNothingCTVerifier>(),
      base::MakeRefCounted<net::DefaultCTPolicyEnforcer>(),
      std::move(trust_store), params, std::nullopt);
  net::CertVerifyResult result;
  return proc->Verify(chain.get(), host, /*ocsp_response=*/std::string(),
                      /*sct_list=*/std::string(), /*flags=*/0, &result,
                      net::NetLogWithSource()) == net::OK;
}
#endif

}  // namespace

CertHint ChooseCertHint(bool russian_issuer,
                        bool ru_trust_listed,
                        RuTrustState ru_trust,
                        bool setting_would_trust) {
  if (russian_issuer) {
    if (!ru_trust_listed) {
      return CertHint::kRuTrustNotListed;
    }
    if (!setting_would_trust) {
      return CertHint::kNone;
    }
    switch (ru_trust) {
      case RuTrustState::kOff:
        return CertHint::kRuTrustOff;
      case RuTrustState::kWaiting:
        return CertHint::kRuTrustWaiting;
      case RuTrustState::kActive:
        return CertHint::kNone;
    }
    return CertHint::kNone;
  }
  return setting_would_trust ? CertHint::kSystemRoots : CertHint::kNone;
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
  return Verifies(std::move(chain), host,
                  net::CreateSslSystemTrustStoreChromeRoot(
                      std::make_unique<net::TrustStoreChrome>()),
                  net::CertVerifyProc::InstanceParams());
#else
  return false;
#endif
}

bool AnchorsWouldTrust(scoped_refptr<net::X509Certificate> chain,
                       const std::string& host,
                       const base::ListValue& anchors) {
  if (TestAnchorsCheck()) {
    return TestAnchorsCheck().Run(std::move(chain), host, anchors);
  }
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
  // The anchors as the pref hands them to the network service.
  net::CertVerifyProc::InstanceParams params;
  for (const base::Value& entry : anchors) {
    const base::DictValue* dict = entry.GetIfDict();
    const std::string* der_base64 =
        dict ? dict->FindString("certificate") : nullptr;
    const base::DictValue* constraints =
        dict ? dict->FindDict("constraints") : nullptr;
    std::optional<std::vector<uint8_t>> der =
        der_base64 ? base::Base64Decode(*der_base64) : std::nullopt;
    if (!der || !constraints) {
      continue;
    }
    net::CertVerifyProc::CertificateWithConstraints anchor;
    anchor.certificate = net::x509_util::CreateParsedCertificate(
        net::x509_util::CreateCryptoBuffer(*der), nullptr);
    if (!anchor.certificate) {
      continue;
    }
    if (const base::ListValue* names =
            constraints->FindList("permitted_dns_names")) {
      for (const base::Value& name : *names) {
        if (name.is_string()) {
          anchor.permitted_dns_names.push_back(name.GetString());
        }
      }
    }
    if (const base::ListValue* cidrs = constraints->FindList("permitted_cidrs")) {
      for (const base::Value& cidr : *cidrs) {
        net::CertVerifyProc::CIDR parsed;
        size_t prefix_length = 0;
        if (cidr.is_string() &&
            net::ParseCIDRBlock(cidr.GetString(), &parsed.ip,
                                &prefix_length) &&
            (parsed.ip.IsIPv4()
                 ? net::IPAddress::CreateIPv4Mask(&parsed.mask, prefix_length)
                 : net::IPAddress::CreateIPv6Mask(&parsed.mask,
                                                  prefix_length))) {
          anchor.permitted_cidrs.push_back(parsed);
        }
      }
    }
    params.additional_trust_anchors_with_constraints.push_back(
        std::move(anchor));
  }
  return Verifies(std::move(chain), host,
                  net::CreateChromeOnlySystemTrustStore(
                      std::make_unique<net::TrustStoreChrome>()),
                  std::move(params));
#else
  return false;
#endif
}

void SetSystemStoreCheckForTesting(SystemStoreCheck check) {
  TestCheck() = std::move(check);
}

void SetAnchorsCheckForTesting(AnchorsCheck check) {
  TestAnchorsCheck() = std::move(check);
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
