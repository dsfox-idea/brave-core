/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_ru_trust/ru_trust_anchors.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "base/base64.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/test/task_environment.h"
#include "brave/components/growser_ru_trust/ru_trust_updater.h"
#include "build/build_config.h"
#include "components/prefs/testing_pref_service.h"
#include "net/base/ip_address.h"
#include "net/base/net_errors.h"
#include "net/cert/cert_net_fetcher.h"
#include "net/cert/cert_verify_proc.h"
#include "net/cert/cert_verify_proc_builtin.h"
#include "net/cert/cert_verify_result.h"
#include "net/cert/crl_set.h"
#include "net/cert/ct_policy_enforcer.h"
#include "net/cert/do_nothing_ct_verifier.h"
#include "net/cert/internal/system_trust_store.h"
#include "net/cert/internal/trust_store_chrome.h"
#include "net/cert/x509_certificate.h"
#include "net/cert/x509_util.h"
#include "net/log/net_log_with_source.h"
#include "net/test/cert_builder.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser_ru_trust {

namespace {

// SHA-256 fingerprint of "Russian Trusted Root CA".
constexpr char kExpectedRootSha256[] =
    "D26D2D0231B7C39F92CC738512BA54103519E4405D68B5BD703E9788CA8ECF31";

const base::DictValue& GetOnlyAnchor(const base::ListValue& anchors) {
  return anchors.front().GetDict();
}

std::vector<std::string> GetPermittedDnsNames(const base::ListValue& anchors) {
  std::vector<std::string> names;
  const base::ListValue* list = GetOnlyAnchor(anchors)
                                      .FindDict("constraints")
                                      ->FindList("permitted_dns_names");
  for (const base::Value& name : *list) {
    names.push_back(name.GetString());
  }
  return names;
}

}  // namespace

// The default has the shape ProfileNetworkContextService expects when it
// reads kCACertificatesWithConstraints: exactly one anchor, with a
// certificate and a non-empty set of constraints.
TEST(GrowserRuTrustAnchorsTest, PrefDefaultHasExpectedShape) {
  base::ListValue anchors = GetTrustAnchorsPrefDefault();
  ASSERT_EQ(1u, anchors.size());

  const base::DictValue& anchor = GetOnlyAnchor(anchors);
  EXPECT_NE(nullptr, anchor.FindString("certificate"));

  const base::DictValue* constraints = anchor.FindDict("constraints");
  ASSERT_NE(nullptr, constraints);
  const base::ListValue* dns_names =
      constraints->FindList("permitted_dns_names");
  ASSERT_NE(nullptr, dns_names);
  EXPECT_FALSE(dns_names->empty());
}

// The bundled certificate really is that root, and parses as valid X.509.
TEST(GrowserRuTrustAnchorsTest, CertificateIsRussianTrustedRootCa) {
  base::ListValue anchors = GetTrustAnchorsPrefDefault();
  const std::string* cert_b64 = GetOnlyAnchor(anchors).FindString("certificate");
  ASSERT_NE(nullptr, cert_b64);

  std::optional<std::vector<uint8_t>> der = base::Base64Decode(*cert_b64);
  ASSERT_TRUE(der.has_value());

  scoped_refptr<net::X509Certificate> cert =
      net::X509Certificate::CreateFromBytes(*der);
  ASSERT_TRUE(cert);
  EXPECT_EQ("Russian Trusted Root CA", cert->subject().common_name);
  EXPECT_EQ(kExpectedRootSha256,
            base::HexEncode(cert->CalculateChainFingerprint256()));
}

// Every constraint passes the validation ProfileNetworkContextService does
// (IsValidDNSConstraint: ASCII, no longer than 255 characters). One that
// does not would make it drop the whole anchor, silently.
TEST(GrowserRuTrustAnchorsTest, AllDnsConstraintsAreValid) {
  for (const std::string& name : GetPermittedDnsNames(GetTrustAnchorsPrefDefault())) {
    EXPECT_TRUE(base::IsStringASCII(name)) << name;
    EXPECT_LE(name.length(), 255u) << name;
    EXPECT_FALSE(name.empty());
    // A wildcard or a leading dot in permittedSubtrees would widen the trust
    // beyond what is intended.
    EXPECT_EQ(std::string::npos, name.find('*')) << name;
    EXPECT_NE('.', name.front()) << name;
  }
}

// The point of the exercise: the banks that moved to this root are covered.
TEST(GrowserRuTrustAnchorsTest, CoversKnownRussianBankDomains) {
  std::vector<std::string> names =
      GetPermittedDnsNames(GetTrustAnchorsPrefDefault());
  for (std::string_view expected :
       {"sberbank.ru", "vtb.ru", "alfabank.ru", "gosuslugi.ru", "mkb.ru",
        "gazprombank.ru", "tinkoff.ru", "nalog.ru"}) {
    EXPECT_TRUE(std::ranges::contains(names, expected)) << expected;
  }
}

// growser#452: a withdrawn name leaves the constraints whether it came with
// the build or with an update; everything else stays.
TEST(GrowserRuTrustAnchorsTest, WithdrawnDomainsAreRemovedFromBothLists) {
  base::ListValue fetched;
  fetched.Append("fetched-only.example");
  fetched.Append("kept-fetched.example");
  base::ListValue withdrawn;
  withdrawn.Append("sberbank.ru");
  withdrawn.Append("fetched-only.example");
  withdrawn.Append(42);

  const std::vector<std::string> before =
      GetPermittedDnsNames(GetTrustAnchorsPrefDefault(&fetched));
  const std::vector<std::string> after =
      GetPermittedDnsNames(GetTrustAnchorsPrefDefault(&fetched, &withdrawn));

  ASSERT_TRUE(std::ranges::contains(before, "sberbank.ru"));
  ASSERT_TRUE(std::ranges::contains(before, "fetched-only.example"));
  EXPECT_FALSE(std::ranges::contains(after, "sberbank.ru"));
  EXPECT_FALSE(std::ranges::contains(after, "fetched-only.example"));
  EXPECT_TRUE(std::ranges::contains(after, "kept-fetched.example"));
  EXPECT_TRUE(std::ranges::contains(after, "vtb.ru"));
  EXPECT_EQ(before.size() - 2, after.size());
}

// brave-core#127: an update may widen the list by domains only - a public
// suffix, ICANN or private, would put a whole zone under the anchor.
TEST(GrowserRuTrustAnchorsTest, UpdateCannotAddPublicSuffixes) {
  base::ListValue fetched;
  fetched.Append("com");
  fetched.Append("co.uk");
  fetched.Append("github.io");
  // growser#507: one such name would make the network service drop the whole
  // anchor.
  fetched.Append("пример.рф");
  fetched.Append(std::string(253, 'a') + ".ru");
  fetched.Append("example.ru");

  const std::vector<std::string> bundled =
      GetPermittedDnsNames(GetTrustAnchorsPrefDefault());
  const std::vector<std::string> updated =
      GetPermittedDnsNames(GetTrustAnchorsPrefDefault(&fetched));

  ASSERT_FALSE(std::ranges::contains(bundled, "example.ru"));
  EXPECT_TRUE(std::ranges::contains(updated, "example.ru"));
  EXPECT_FALSE(std::ranges::contains(updated, "com"));
  EXPECT_FALSE(std::ranges::contains(updated, "co.uk"));
  EXPECT_FALSE(std::ranges::contains(updated, "github.io"));
  EXPECT_EQ(bundled.size() + 1, updated.size());
}

// growser#526: an anchor with no DNS name left would be constrained by IP only
// and trusted for every domain, so there is none.
TEST(GrowserRuTrustAnchorsTest, NoAnchorOnceEveryNameIsWithdrawn) {
  base::ListValue withdrawn;
  for (const std::string& name :
       GetPermittedDnsNames(GetTrustAnchorsPrefDefault())) {
    withdrawn.Append(name);
  }
  ASSERT_FALSE(withdrawn.empty());
  EXPECT_TRUE(GetTrustAnchorsPrefDefault(nullptr, &withdrawn).empty());

  // One name left keeps the anchor, constrained to it.
  base::ListValue fetched;
  fetched.Append("example.ru");
  EXPECT_EQ(
      std::vector<std::string>{"example.ru"},
      GetPermittedDnsNames(GetTrustAnchorsPrefDefault(&fetched, &withdrawn)));
}

// An empty withdrawal list changes nothing.
TEST(GrowserRuTrustAnchorsTest, EmptyWithdrawalChangesNothing) {
  base::ListValue withdrawn;
  EXPECT_EQ(GetPermittedDnsNames(GetTrustAnchorsPrefDefault()),
            GetPermittedDnsNames(GetTrustAnchorsPrefDefault(nullptr, &withdrawn)));
}

// The invariant that matters: this root must never be able to vouch for the
// global services. The test is here to catch a careless edit of the domain
// list, which is the way that would happen.
TEST(GrowserRuTrustAnchorsTest, DoesNotCoverGlobalServices) {
  std::vector<std::string> names =
      GetPermittedDnsNames(GetTrustAnchorsPrefDefault());
  for (std::string_view forbidden :
       {"google.com", "gmail.com", "youtube.com", "apple.com", "icloud.com",
        "microsoft.com", "github.com", "cloudflare.com", "mozilla.org",
        "facebook.com", "telegram.org", "whatsapp.com", "amazon.com",
        "brave.com", "com", "ru", "org", "net"}) {
    EXPECT_FALSE(std::ranges::contains(names, forbidden)) << forbidden;
  }
}

// brave-core#70: the constraints of the pref default, put on a test root and
// handed to the certificate verifier the way ProfileNetworkContextService
// does, decide which leaves that root may vouch for.
class GrowserRuTrustConstraintsVerifyTest : public testing::Test {
 protected:
  // Verifies a leaf with the given SANs for `hostname`, chained to a test
  // root that carries the constraints of GetTrustAnchorsPrefDefault().
  int Verify(const std::vector<std::string>& dns_names,
             const std::vector<net::IPAddress>& ip_addresses,
             const std::string& hostname) {
    auto [leaf, root] = net::CertBuilder::CreateSimpleChain2();
    leaf->SetSubjectAltNames(dns_names, ip_addresses);

    net::CertVerifyProc::CertificateWithConstraints anchor;
    anchor.certificate = net::x509_util::CreateParsedCertificate(
        bssl::UpRef(root->GetX509Certificate()->cert_buffer()), nullptr);
    if (!anchor.certificate) {
      ADD_FAILURE() << "test root does not parse";
      return net::ERR_UNEXPECTED;
    }
    const base::ListValue anchors = GetTrustAnchorsPrefDefault();
    const base::DictValue* constraints =
        GetOnlyAnchor(anchors).FindDict("constraints");
    for (const base::Value& name :
         *constraints->FindList("permitted_dns_names")) {
      anchor.permitted_dns_names.push_back(name.GetString());
    }
    if (const base::ListValue* cidrs =
            constraints->FindList("permitted_cidrs")) {
      for (const base::Value& cidr : *cidrs) {
        net::CertVerifyProc::CIDR parsed;
        size_t prefix_length = 0;
        // ProfileNetworkContextService drops the whole anchor, silently, on
        // a CIDR that does not parse; here it is a failure.
        if (!net::ParseCIDRBlock(cidr.GetString(), &parsed.ip,
                                 &prefix_length) ||
            !(parsed.ip.IsIPv4()
                  ? net::IPAddress::CreateIPv4Mask(&parsed.mask, prefix_length)
                  : net::IPAddress::CreateIPv6Mask(&parsed.mask,
                                                   prefix_length))) {
          ADD_FAILURE() << "CIDR does not parse: " << cidr.GetString();
          return net::ERR_UNEXPECTED;
        }
        anchor.permitted_cidrs.push_back(parsed);
      }
    }

    net::CertVerifyProc::InstanceParams params;
    params.additional_trust_anchors_with_constraints.push_back(
        std::move(anchor));
    scoped_refptr<net::CertVerifyProc> verify_proc =
        net::CreateCertVerifyProcBuiltin(
            /*net_fetcher=*/nullptr, net::CRLSet::EmptyCRLSetForTesting(),
            std::make_unique<net::DoNothingCTVerifier>(),
            base::MakeRefCounted<net::DefaultCTPolicyEnforcer>(),
            net::CreateChromeOnlySystemTrustStore(
                std::make_unique<net::TrustStoreChrome>()),
            params, std::nullopt);

    net::CertVerifyResult result;
    return verify_proc->Verify(leaf->GetX509CertificateChain().get(),
                               hostname, /*ocsp_response=*/std::string(),
                               /*sct_list=*/std::string(), /*flags=*/0,
                               &result, net::NetLogWithSource());
  }

 private:
  base::test::TaskEnvironment task_environment_;
};

TEST_F(GrowserRuTrustConstraintsVerifyTest, AcceptsListedDomain) {
  EXPECT_EQ(net::OK, Verify({"online.sberbank.ru"}, {}, "online.sberbank.ru"));
}

TEST_F(GrowserRuTrustConstraintsVerifyTest, RejectsUnlistedDomain) {
  EXPECT_EQ(net::ERR_CERT_INVALID,
            Verify({"www.example.com"}, {}, "www.example.com"));
}

// A leaf for a bare IP address carries only an IP SAN, which DNS name
// constraints alone do not reach.
TEST_F(GrowserRuTrustConstraintsVerifyTest, RejectsIpAddressLeaf) {
  const net::IPAddress ipv4(192, 0, 2, 1);
  EXPECT_EQ(net::ERR_CERT_INVALID, Verify({}, {ipv4}, ipv4.ToString()));

  net::IPAddress ipv6;
  ASSERT_TRUE(ipv6.AssignFromIPLiteral("2001:db8::1"));
  EXPECT_EQ(net::ERR_CERT_INVALID, Verify({}, {ipv6}, ipv6.ToString()));
}

// growser#500: the root is trusted only while the switch is on.
TEST(GrowserRuTrustSwitchTest, TrustsTheRootOnlyWhenOn) {
  TestingPrefServiceSimple local_state;
  RuTrustUpdater::RegisterLocalStatePrefs(local_state.registry());
#if BUILDFLAG(IS_ANDROID)
  EXPECT_TRUE(local_state.GetBoolean(kRuTrustEnabledPref));
#else
  EXPECT_FALSE(local_state.GetBoolean(kRuTrustEnabledPref));
#endif
  local_state.SetBoolean(kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(&local_state);
  EXPECT_TRUE(GetTrustAnchorsPrefDefault(&local_state).empty());
  local_state.SetBoolean(kRuTrustEnabledPref, true);
  local_state.SetBoolean(kRuTrustListStalePref, false);  // as after a fetch
  RuTrustUpdater::SnapshotAtStartup(&local_state);
  EXPECT_EQ(GetTrustAnchorsPrefDefault(),
            GetTrustAnchorsPrefDefault(&local_state));
  const PrefService* no_local_state = nullptr;
  EXPECT_TRUE(GetTrustAnchorsPrefDefault(no_local_state).empty());
}

// growser#508: a switch flipped during the run changes nothing until the next
// one - a profile opened after the flip trusts what the open ones trust.
TEST(GrowserRuTrustSwitchTest, OneStatePerRun) {
  TestingPrefServiceSimple local_state;
  RuTrustUpdater::RegisterLocalStatePrefs(local_state.registry());

  local_state.SetBoolean(kRuTrustEnabledPref, true);
  RuTrustUpdater::SnapshotAtStartup(&local_state);
  local_state.SetBoolean(kRuTrustEnabledPref, false);
  EXPECT_TRUE(RuTrustUpdater::EnabledAtStartup());
  EXPECT_FALSE(GetTrustAnchorsPrefDefault(&local_state).empty());

  RuTrustUpdater::SnapshotAtStartup(&local_state);
  local_state.SetBoolean(kRuTrustEnabledPref, true);
  EXPECT_FALSE(RuTrustUpdater::EnabledAtStartup());
  EXPECT_TRUE(GetTrustAnchorsPrefDefault(&local_state).empty());
}

TEST(GrowserRuTrustSwitchTest, KnowsTheListedHosts) {
  EXPECT_TRUE(IsListedHost("sberbank.ru", nullptr, nullptr));
  EXPECT_TRUE(IsListedHost("online.sberbank.ru", nullptr, nullptr));
  EXPECT_FALSE(IsListedHost("notsberbank.ru", nullptr, nullptr));
  EXPECT_FALSE(IsListedHost("example.com", nullptr, nullptr));

  const base::ListValue fetched = base::ListValue().Append("example.com");
  EXPECT_TRUE(IsListedHost("www.example.com", &fetched, nullptr));
  const base::ListValue withdrawn = base::ListValue().Append("sberbank.ru");
  EXPECT_FALSE(IsListedHost("online.sberbank.ru", nullptr, &withdrawn));
}

}  // namespace growser_ru_trust
