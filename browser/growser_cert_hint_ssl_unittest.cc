/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/growser_cert_hint_ssl.h"

#include <string>

#include "base/run_loop.h"
#include "base/test/bind.h"
#include "brave/components/growser_cert_hint/cert_hint.h"
#include "brave/components/growser_ru_trust/ru_trust_updater.h"
#include "chrome/test/base/testing_browser_process.h"
#include "components/prefs/testing_pref_service.h"
#include "content/public/test/browser_task_environment.h"
#include "net/base/net_errors.h"
#include "net/cert/x509_certificate.h"
#include "net/ssl/ssl_info.h"
#include "net/test/cert_builder.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace growser {

namespace {

using growser_cert_hint::CertHint;
using growser_ru_trust::RuTrustUpdater;

class GrowserCertHintSslTest : public testing::Test {
 protected:
  void SetUp() override {
    auto [leaf, root] = net::CertBuilder::CreateSimpleChain2();
    root->SetSubjectCommonName("Russian Trusted Sub CA");
    leaf->SetSubjectAltName(kHost);
    ssl_info_.cert = leaf->GetX509CertificateChain();
    ssl_info_.unverified_cert = ssl_info_.cert;
    ASSERT_TRUE(growser_cert_hint::IsRussianTrustedIssuer(*ssl_info_.cert));

    growser_cert_hint::SetAnchorsCheckForTesting(base::BindLambdaForTesting(
        [this](scoped_refptr<net::X509Certificate>, const std::string&,
               const base::ListValue&) {
          ++anchor_checks_;
          return true;
        }));
  }

  void TearDown() override {
    growser_cert_hint::SetAnchorsCheckForTesting({});
    // The next test starts from a run with the switch off.
    LocalState()->SetBoolean(growser_ru_trust::kRuTrustEnabledPref, false);
    RuTrustUpdater::SnapshotAtStartup(LocalState());
  }

  TestingPrefServiceSimple* LocalState() {
    return TestingBrowserProcess::GetGlobal()->GetTestingLocalState();
  }

  // A run that starts with the switch on after a run with it off: its list is
  // stale, so it waits for a fresh one (growser#515).
  void StartWaitingRun() {
    LocalState()->SetBoolean(growser_ru_trust::kRuTrustEnabledPref, false);
    RuTrustUpdater::SnapshotAtStartup(LocalState());
    LocalState()->SetBoolean(growser_ru_trust::kRuTrustEnabledPref, true);
    RuTrustUpdater::SnapshotAtStartup(LocalState());
  }

  CertHint Prepare() {
    base::RunLoop run_loop;
    PrepareCertHint(/*web_contents=*/nullptr, net::ERR_CERT_AUTHORITY_INVALID,
                    ssl_info_, GURL(std::string("https://") + kHost + "/"),
                    run_loop.QuitClosure());
    run_loop.Run();
    return growser_cert_hint::GetCertHint(kHost, *ssl_info_.cert);
  }

  // On the bundled list.
  static constexpr char kHost[] = "sberbank.ru";

  content::BrowserTaskEnvironment task_environment_;
  net::SSLInfo ssl_info_;
  int anchor_checks_ = 0;
};

// growser#525: switched on, the run trusts the Russian root only once it has a
// fresh list. Until then a chain the anchor would trust gets a page that says
// so, instead of none.
TEST_F(GrowserCertHintSslTest, WaitingForTheListIsSaid) {
  StartWaitingRun();
  ASSERT_TRUE(RuTrustUpdater::EnabledAtStartup());
  ASSERT_FALSE(RuTrustUpdater::AnchorsActive());

  EXPECT_EQ(CertHint::kRuTrustWaiting, Prepare());
  EXPECT_EQ(1, anchor_checks_);
}

// Switched off while waiting: the list will not turn it on, so the page names
// the switch.
TEST_F(GrowserCertHintSslTest, SwitchedOffWhileWaitingNamesTheSwitch) {
  StartWaitingRun();
  LocalState()->SetBoolean(growser_ru_trust::kRuTrustEnabledPref, false);
  ASSERT_TRUE(RuTrustUpdater::EnabledAtStartup());

  EXPECT_EQ(CertHint::kRuTrustOff, Prepare());
}

TEST_F(GrowserCertHintSslTest, NothingToSayOnceTheRootIsTrusted) {
  StartWaitingRun();
  RuTrustUpdater updater(LocalState(), nullptr);
  updater.ApplyVerifiedForTesting(R"({"version": 1, "domains": ["a.ru"]})");
  ASSERT_TRUE(RuTrustUpdater::AnchorsActive());

  EXPECT_EQ(CertHint::kNone, Prepare());
  EXPECT_EQ(0, anchor_checks_);
}

TEST_F(GrowserCertHintSslTest, SwitchedOffNamesTheSwitch) {
  LocalState()->SetBoolean(growser_ru_trust::kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(LocalState());

  EXPECT_EQ(CertHint::kRuTrustOff, Prepare());
  EXPECT_EQ(1, anchor_checks_);
}

}  // namespace

}  // namespace growser
