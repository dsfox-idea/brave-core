/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser (#95): the list served from our backend is only as good as the
// signature check that guards it. These fixtures were signed with the real
// release key, so a failure here means the key compiled into the browser and
// the key that signs the list have drifted apart - after which every browser
// discards every update in silence and keeps an ageing list.

#include "brave/components/growser_ru_trust/ru_trust_updater.h"

#include <string>
#include <vector>

#include "base/functional/bind.h"
#include "base/test/task_environment.h"
#include "base/time/time.h"
#include "base/values.h"
#include "brave/components/growser_ru_trust/ru_trust_anchors.h"
#include "components/prefs/testing_pref_service.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_status_code.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/cpp/weak_wrapper_shared_url_loader_factory.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "services/network/test/test_utils.h"
#include "url/gurl.h"
#include "services/network/test/test_url_loader_factory.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser_ru_trust {

namespace {

// Signed with ../growser-keys/ru-trust.der, the key that signs the real list.
constexpr char kPayload[] =
    R"({"domains":["example.ru","sberbank.ru"],"generated":"2026-01-01","version":20260101})";

constexpr char kSignature[] =
    "MEUCIGVZGkVYjExLBH+CQRlDQ8ynWCXUqAw1UNm1hTfUGKyFAiEA317DSjVSbtdSL0TxggaPsAaPDnzZipyVD3gGJeRcTIA=";

}  // namespace

TEST(RuTrustUpdaterTest, AcceptsAPayloadSignedWithTheReleaseKey) {
  EXPECT_TRUE(RuTrustUpdater::VerifyForTesting(kPayload, kSignature));
}

TEST(RuTrustUpdaterTest, RejectsAnAddedDomain) {
  // The attack this signature exists to stop: one more domain, which would
  // let that CA vouch for one more site.
  std::string tampered(kPayload);
  const std::string opening = "[";
  tampered.replace(tampered.find(opening), opening.size(),
                   R"([\"evil.example\",)");
  EXPECT_FALSE(RuTrustUpdater::VerifyForTesting(tampered, kSignature));
}

TEST(RuTrustUpdaterTest, RejectsRubbishInsteadOfASignature) {
  EXPECT_FALSE(RuTrustUpdater::VerifyForTesting(kPayload, "not-base64"));
  EXPECT_FALSE(RuTrustUpdater::VerifyForTesting(kPayload, ""));
}

// growser#452: what a verified payload leaves in local state.
class RuTrustStoreTest : public testing::Test {
 protected:
  RuTrustStoreTest() {
    RuTrustUpdater::RegisterLocalStatePrefs(local_state_.registry());
  }
  // The run state is process-wide; the next test starts from the switch off.
  void TearDown() override {
    local_state_.SetBoolean(kRuTrustEnabledPref, false);
    RuTrustUpdater::SnapshotAtStartup(&local_state_);
  }
  std::vector<std::string> Withdrawn() const {
    std::vector<std::string> names;
    for (const base::Value& value :
         local_state_.GetList(kRuTrustWithdrawnPref)) {
      names.push_back(value.GetString());
    }
    return names;
  }
  TestingPrefServiceSimple local_state_;
};

TEST_F(RuTrustStoreTest, KeepsTheWithdrawnNames) {
  ASSERT_TRUE(RuTrustUpdater::StoreVerifiedForTesting(
      &local_state_,
      R"({"domains":["vtb.ru"],"removed":["sberbank.ru"],"version":2})"));
  EXPECT_EQ(std::vector<std::string>{"sberbank.ru"}, Withdrawn());
  EXPECT_EQ(2, local_state_.GetInteger(kRuTrustVersionPref));
}

// A newer payload without "removed" gives back what an older one withdrew.
TEST_F(RuTrustStoreTest, NewerPayloadWithoutRemovedClearsWithdrawals) {
  ASSERT_TRUE(RuTrustUpdater::StoreVerifiedForTesting(
      &local_state_,
      R"({"domains":["vtb.ru"],"removed":["sberbank.ru"],"version":2})"));
  ASSERT_TRUE(RuTrustUpdater::StoreVerifiedForTesting(
      &local_state_, R"({"domains":["vtb.ru"],"version":3})"));
  EXPECT_TRUE(Withdrawn().empty());
}

// An older or equal version changes nothing, withdrawals included.
TEST_F(RuTrustStoreTest, StalePayloadWithdrawsNothing) {
  ASSERT_TRUE(RuTrustUpdater::StoreVerifiedForTesting(
      &local_state_, R"({"domains":["vtb.ru"],"version":5})"));
  EXPECT_FALSE(RuTrustUpdater::StoreVerifiedForTesting(
      &local_state_,
      R"({"domains":["vtb.ru"],"removed":["sberbank.ru"],"version":5})"));
  EXPECT_TRUE(Withdrawn().empty());
}

// "removed" alone, with no domains, is refused like any payload without them.
TEST_F(RuTrustStoreTest, WithdrawalWithoutDomainsIsRefused) {
  EXPECT_FALSE(RuTrustUpdater::StoreVerifiedForTesting(
      &local_state_, R"({"domains":[],"removed":["sberbank.ru"],"version":9})"));
  EXPECT_TRUE(Withdrawn().empty());
}

// growser#500: a browser that does not trust the CA does not ask for its list.
TEST_F(RuTrustStoreTest, FetchesOnlyWhenSwitchedOn) {
  base::test::TaskEnvironment task_environment;
  network::TestURLLoaderFactory factory;
  auto shared =
      base::MakeRefCounted<network::WeakWrapperSharedURLLoaderFactory>(
          &factory);

  local_state_.SetBoolean(kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  RuTrustUpdater off(&local_state_, shared);
  off.Start();
  EXPECT_EQ(0, factory.NumPending());

  local_state_.SetBoolean(kRuTrustEnabledPref, true);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  RuTrustUpdater on(&local_state_, shared);
  on.Start();
  EXPECT_EQ(1, factory.NumPending());
}

// growser#515: the first run after the switch was off trusts the root only
// once the list it builds the anchors from has been fetched, and then without
// a restart.
TEST_F(RuTrustStoreTest, TrustsAStaleListOnlyAfterTheFetch) {
  base::test::TaskEnvironment task_environment;
  network::TestURLLoaderFactory factory;

  local_state_.SetBoolean(kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  EXPECT_TRUE(local_state_.GetBoolean(kRuTrustListStalePref));

  local_state_.SetBoolean(kRuTrustEnabledPref, true);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  EXPECT_TRUE(RuTrustUpdater::EnabledAtStartup());
  EXPECT_FALSE(RuTrustUpdater::AnchorsActive());
  EXPECT_TRUE(GetTrustAnchorsPrefDefault(&local_state_).empty());

  bool ready = false;
  RuTrustUpdater updater(
      &local_state_,
      base::MakeRefCounted<network::WeakWrapperSharedURLLoaderFactory>(
          &factory));
  updater.SetOnAnchorsReady(
      base::BindOnce([](bool* ready) { *ready = true; }, &ready));
  updater.Start();
  ASSERT_EQ(1, factory.NumPending());

  auto head = network::CreateURLResponseHead(net::HTTP_OK);
  head->headers->SetHeader("x-ru-trust-signature", kSignature);
  factory.AddResponse(GURL("https://backend.growser.org/ru-trust"),
                      std::move(head), kPayload,
                      network::URLLoaderCompletionStatus(net::OK));
  task_environment.RunUntilIdle();

  EXPECT_TRUE(ready);
  EXPECT_TRUE(RuTrustUpdater::AnchorsActive());
  EXPECT_FALSE(local_state_.GetBoolean(kRuTrustListStalePref));
  EXPECT_FALSE(GetTrustAnchorsPrefDefault(&local_state_).empty());

  // The next run starts trusting.
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  EXPECT_TRUE(RuTrustUpdater::AnchorsActive());
}

// A signed answer that is not a list proves nothing about the one kept: the
// stale list stays unused. One that is a list, even not newer, frees it.
TEST_F(RuTrustStoreTest, AMalformedListLeavesTheStaleOneUnused) {
  local_state_.SetBoolean(kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  local_state_.SetBoolean(kRuTrustEnabledPref, true);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  ASSERT_TRUE(RuTrustUpdater::StoreVerifiedForTesting(&local_state_, kPayload));

  bool ready = false;
  RuTrustUpdater updater(&local_state_, nullptr);
  updater.SetOnAnchorsReady(
      base::BindOnce([](bool* ready) { *ready = true; }, &ready));

  for (const char* malformed : {"[]", "{}", R"({"version": 99})",
                                R"({"version": 99, "domains": []})"}) {
    updater.ApplyVerifiedForTesting(malformed);
    EXPECT_FALSE(ready) << malformed;
    EXPECT_FALSE(RuTrustUpdater::AnchorsActive()) << malformed;
    EXPECT_TRUE(local_state_.GetBoolean(kRuTrustListStalePref)) << malformed;
  }

  updater.ApplyVerifiedForTesting(kPayload);
  EXPECT_TRUE(ready);
  EXPECT_TRUE(RuTrustUpdater::AnchorsActive());
}

// Turned off in settings while the run waited for its list: the list that
// arrives later does not turn trust on.
TEST_F(RuTrustStoreTest, SwitchedOffWhileWaitingStaysOff) {
  local_state_.SetBoolean(kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  local_state_.SetBoolean(kRuTrustEnabledPref, true);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);

  bool ready = false;
  RuTrustUpdater updater(&local_state_, nullptr);
  updater.SetOnAnchorsReady(
      base::BindOnce([](bool* ready) { *ready = true; }, &ready));
  local_state_.SetBoolean(kRuTrustEnabledPref, false);
  updater.ApplyVerifiedForTesting(kPayload);

  EXPECT_FALSE(ready);
  EXPECT_FALSE(RuTrustUpdater::AnchorsActive());
}

// A run waiting for its list does not wait a day after a failed fetch.
TEST_F(RuTrustStoreTest, RetriesSoonWhileWaiting) {
  base::test::TaskEnvironment task_environment(
      base::test::TaskEnvironment::TimeSource::MOCK_TIME);
  network::TestURLLoaderFactory factory;
  local_state_.SetBoolean(kRuTrustEnabledPref, false);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);
  local_state_.SetBoolean(kRuTrustEnabledPref, true);
  RuTrustUpdater::SnapshotAtStartup(&local_state_);

  RuTrustUpdater updater(
      &local_state_,
      base::MakeRefCounted<network::WeakWrapperSharedURLLoaderFactory>(
          &factory));
  updater.Start();
  ASSERT_EQ(1, factory.NumPending());
  factory.SimulateResponseForPendingRequest(
      GURL("https://backend.growser.org/ru-trust"),
      network::URLLoaderCompletionStatus(net::ERR_CONNECTION_REFUSED),
      network::mojom::URLResponseHead::New(), "");
  task_environment.RunUntilIdle();
  ASSERT_EQ(0, factory.NumPending());

  task_environment.FastForwardBy(base::Minutes(5));
  EXPECT_EQ(1, factory.NumPending());
}

}  // namespace growser_ru_trust
