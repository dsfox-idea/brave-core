/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_cert_hint/cert_hint.h"

#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/strings/string_number_conversions.h"
#include "base/test/task_environment.h"
#include "base/values.h"
#include "build/build_config.h"
#include "net/cert/test_root_certs.h"
#include "net/test/cert_builder.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser_cert_hint {

TEST(GrowserCertHintTest, OnlyASettingThatHelpsIsNamed) {
  constexpr RuTrustState kOff = RuTrustState::kOff;
  constexpr RuTrustState kActive = RuTrustState::kActive;
  // Off the Russian root: the system store decides.
  EXPECT_EQ(CertHint::kSystemRoots, ChooseCertHint(false, false, kOff, true));
  EXPECT_EQ(CertHint::kNone, ChooseCertHint(false, false, kOff, false));
  // On it: the list and the switch decide, whatever the system store says -
  // trusting the system would trust that root for every site.
  EXPECT_EQ(CertHint::kRuTrustOff, ChooseCertHint(true, true, kOff, true));
  // growser#507: the issuer's name alone is not enough - the switch is named
  // only if the chain verifies against the anchor it would trust.
  EXPECT_EQ(CertHint::kNone, ChooseCertHint(true, true, kOff, false));
  EXPECT_EQ(CertHint::kRuTrustNotListed,
            ChooseCertHint(true, false, kOff, true));
  EXPECT_EQ(CertHint::kRuTrustNotListed,
            ChooseCertHint(true, false, kActive, false));
  EXPECT_EQ(CertHint::kNone, ChooseCertHint(true, true, kActive, false));
  EXPECT_EQ(CertHint::kNone, ChooseCertHint(true, true, kActive, true));
}

// growser#525: switched on, the run trusts the root only once it has a fresh
// list; until then a chain the anchor would trust says so.
TEST(GrowserCertHintTest, WaitingForTheListIsSaid) {
  constexpr RuTrustState kWaiting = RuTrustState::kWaiting;
  EXPECT_EQ(CertHint::kRuTrustWaiting,
            ChooseCertHint(true, true, kWaiting, true));
  EXPECT_EQ(CertHint::kNone, ChooseCertHint(true, true, kWaiting, false));
  EXPECT_EQ(CertHint::kRuTrustNotListed,
            ChooseCertHint(true, false, kWaiting, false));
  // Off the Russian root the state does not matter.
  EXPECT_EQ(CertHint::kSystemRoots,
            ChooseCertHint(false, false, kWaiting, true));
}

TEST(GrowserCertHintTest, RecognisesTheRussianIssuer) {
  auto [leaf, root] = net::CertBuilder::CreateSimpleChain2();
  EXPECT_FALSE(IsRussianTrustedIssuer(*leaf->GetX509Certificate()));

  auto [russian_leaf, russian_root] = net::CertBuilder::CreateSimpleChain2();
  russian_root->SetSubjectCommonName("Russian Trusted Sub CA");
  EXPECT_TRUE(IsRussianTrustedIssuer(*russian_leaf->GetX509Certificate()));
}

TEST(GrowserCertHintTest, KeepsTheHintPerHostAndCertificate) {
  auto [leaf, root] = net::CertBuilder::CreateSimpleChain2();
  auto [other_leaf, other_root] = net::CertBuilder::CreateSimpleChain2();
  scoped_refptr<net::X509Certificate> cert = leaf->GetX509Certificate();
  scoped_refptr<net::X509Certificate> other = other_leaf->GetX509Certificate();

  EXPECT_EQ(CertHint::kNone, GetCertHint("a.test", *cert));
  SetCertHint("a.test", *cert, CertHint::kSystemRoots);
  EXPECT_EQ(CertHint::kSystemRoots, GetCertHint("a.test", *cert));
  EXPECT_EQ(CertHint::kNone, GetCertHint("b.test", *cert));
  EXPECT_EQ(CertHint::kNone, GetCertHint("a.test", *other));
  SetCertHint("a.test", *cert, CertHint::kNone);
  EXPECT_EQ(CertHint::kNone, GetCertHint("a.test", *cert));

  // Only the latest few are kept.
  SetCertHint("a.test", *cert, CertHint::kRuTrustOff);
  for (int i = 0; i < 16; ++i) {
    SetCertHint("h" + base::NumberToString(i) + ".test", *other,
                CertHint::kSystemRoots);
  }
  EXPECT_EQ(CertHint::kNone, GetCertHint("a.test", *cert));
}

TEST(GrowserCertHintTest, AnUnknownRootIsNotTrustedByTheSystem) {
  // The system trust store watches for changes on the thread pool.
  base::test::TaskEnvironment task_environment;
  auto [leaf, root] = net::CertBuilder::CreateSimpleChain2();
  leaf->SetSubjectAltName("a.test");
  EXPECT_FALSE(
      SystemStoreWouldTrust(leaf->GetX509CertificateChain(), "a.test"));

  SetSystemStoreCheckForTesting(base::BindRepeating(
      [](scoped_refptr<net::X509Certificate>, const std::string& host) {
        return host == "a.test";
      }));
  EXPECT_TRUE(SystemStoreWouldTrust(leaf->GetX509CertificateChain(), "a.test"));
  SetSystemStoreCheckForTesting(SystemStoreCheck());
}

// The system store is asked only where the Chrome Root Store verifier is.
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
TEST(GrowserCertHintTest, SystemRootsAreNamedOnlyIfTheSiteWouldOpen) {
  base::test::TaskEnvironment task_environment;
  auto [leaf, root] = net::CertBuilder::CreateSimpleChain2();
  leaf->SetSubjectAltName("a.test");
  // The root as if installed in the system.
  net::ScopedTestRoot system_root(root->GetX509Certificate());
  EXPECT_TRUE(SystemStoreWouldTrust(leaf->GetX509CertificateChain(), "a.test"));
  // Trusting the root fixes the authority, not a certificate for another name.
  EXPECT_FALSE(
      SystemStoreWouldTrust(leaf->GetX509CertificateChain(), "b.test"));
}

// growser#507: the anchor list in the pref's shape, the one the ru_trust switch
// would hand to the network service.
base::ListValue AnchorsFor(net::CertBuilder& root,
                           std::vector<std::string> names) {
  base::ListValue permitted;
  for (std::string& name : names) {
    permitted.Append(std::move(name));
  }
  return base::ListValue().Append(
      base::DictValue()
          .Set("certificate",
               base::Base64Encode(root.GetX509Certificate()->cert_span()))
          .Set("constraints",
               base::DictValue()
                   .Set("permitted_dns_names", std::move(permitted))
                   .Set("permitted_cidrs", base::ListValue()
                                               .Append("0.0.0.0/32")
                                               .Append("::/128"))));
}

TEST(GrowserCertHintTest, TheRussianAnchorDecidesNotTheIssuerName) {
  base::test::TaskEnvironment task_environment;
  auto [leaf, root] = net::CertBuilder::CreateSimpleChain2();
  root->SetSubjectCommonName("Russian Trusted Root CA");
  leaf->SetSubjectAltName("www.bank.test");
  auto [other_leaf, other_root] = net::CertBuilder::CreateSimpleChain2();
  other_root->SetSubjectCommonName("Russian Trusted Root CA");

  // Under the anchor and inside its constraints.
  EXPECT_TRUE(AnchorsWouldTrust(leaf->GetX509CertificateChain(),
                                "www.bank.test", AnchorsFor(*root, {"bank.test"})));
  // The same issuer name under another root.
  EXPECT_FALSE(AnchorsWouldTrust(leaf->GetX509CertificateChain(),
                                 "www.bank.test",
                                 AnchorsFor(*other_root, {"bank.test"})));
  // A host the constraints leave out.
  EXPECT_FALSE(AnchorsWouldTrust(leaf->GetX509CertificateChain(),
                                 "www.bank.test",
                                 AnchorsFor(*root, {"other.test"})));
  // No anchor at all.
  EXPECT_FALSE(AnchorsWouldTrust(leaf->GetX509CertificateChain(),
                                 "www.bank.test", base::ListValue()));
}
#endif

}  // namespace growser_cert_hint
