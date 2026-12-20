// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "components/services/storage/dom_storage/local_storage_encryption.h"

#include <memory>

#include "base/files/scoped_temp_dir.h"
#include "base/memory/weak_ptr.h"
#include "base/test/bind.h"
#include "base/test/test_future.h"
#include "base/test/gmock_expected_support.h"
#include "base/test/scoped_feature_list.h"
#include "base/test/task_environment.h"
#include "brave/components/storage_crypto/storage_crypto.h"
#include "components/services/storage/dom_storage/features.h"
#include "components/services/storage/dom_storage/leveldb/local_storage_leveldb.h"
#include "components/services/storage/dom_storage/sqlite/local_storage_sqlite.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace storage {

using local_storage_encryption::ReadMap;
using local_storage_encryption::SealUpdates;

TEST(LocalStorageEncryptionTestRecovery, WaitsForUnlockAndDeliversOnce) {
  base::test::TaskEnvironment tasks(
      base::test::TaskEnvironment::TimeSource::MOCK_TIME);
  int attempts = 0;
  base::test::TestFuture<std::vector<uint8_t>> ready;
  growser::storage_crypto::WaitForLocalStorageKeyForTesting(
      ready.GetCallback(), base::BindLambdaForTesting([&] {
        ++attempts;
        return attempts < 3 ? std::vector<uint8_t>()
                            : std::vector<uint8_t>(32, 42);
      }));
  tasks.RunUntilIdle();
  EXPECT_FALSE(ready.IsReady());
  tasks.FastForwardBy(base::Seconds(5));
  EXPECT_FALSE(ready.IsReady());
  tasks.FastForwardBy(base::Seconds(5));
  ASSERT_TRUE(ready.IsReady());
  EXPECT_EQ(ready.Get(), std::vector<uint8_t>(32, 42));
  tasks.FastForwardBy(base::Minutes(1));
  EXPECT_EQ(attempts, 3);
}

TEST(LocalStorageEncryptionTestRecovery, RequiresValidKeyForPageAccess) {
  EXPECT_FALSE(growser::storage_crypto::HasLocalStorageKey());
  growser::storage_crypto::InstallLocalStorageKey({});
  EXPECT_FALSE(growser::storage_crypto::HasLocalStorageKey());
  growser::storage_crypto::ScopedTestKey keys;
  EXPECT_TRUE(growser::storage_crypto::HasLocalStorageKey());
}

TEST(LocalStorageEncryptionTestRecovery, PersistentFailureReleasesRequests) {
  base::test::TaskEnvironment tasks(
      base::test::TaskEnvironment::TimeSource::MOCK_TIME);
  int attempts = 0;
  base::test::TestFuture<std::vector<uint8_t>> ready;
  growser::storage_crypto::WaitForLocalStorageKeyForTesting(
      ready.GetCallback(), base::BindLambdaForTesting([&] {
        ++attempts;
        return std::vector<uint8_t>();
      }));
  tasks.RunUntilIdle();
  tasks.FastForwardBy(base::Seconds(10));
  ASSERT_TRUE(ready.IsReady());
  EXPECT_TRUE(ready.Get().empty());
  tasks.FastForwardBy(base::Minutes(1));
  EXPECT_EQ(attempts, 3);
}

TEST(LocalStorageEncryptionTestRecovery, ShutdownCancelsPendingRetry) {
  base::test::TaskEnvironment tasks(
      base::test::TaskEnvironment::TimeSource::MOCK_TIME);
  struct Receiver {
    void Bind(std::vector<uint8_t>) { ADD_FAILURE(); }
    base::WeakPtrFactory<Receiver> weak_factory{this};
  };
  Receiver receiver;
  int attempts = 0;
  growser::storage_crypto::WaitForLocalStorageKeyForTesting(
      base::BindOnce(&Receiver::Bind, receiver.weak_factory.GetWeakPtr()),
      base::BindLambdaForTesting([&] {
        ++attempts;
        return std::vector<uint8_t>();
      }));
  tasks.RunUntilIdle();
  receiver.weak_factory.InvalidateWeakPtrs();
  tasks.FastForwardBy(base::Minutes(1));
  EXPECT_EQ(attempts, 1);
}

class LocalStorageEncryptionTest : public testing::TestWithParam<bool> {
 protected:
  void SetUp() override {
    ASSERT_TRUE(directory_.CreateUniqueTempDir());
    const auto pass_key = DomStorageDatabaseFactory::CreatePassKeyForTesting();
    if (GetParam()) {
      features_.InitAndEnableFeature(kDomStorageSqlite);
      database_ = std::make_unique<LocalStorageSqlite>(pass_key);
    } else {
      features_.InitAndDisableFeature(kDomStorageSqlite);
      database_ = std::make_unique<LocalStorageLevelDB>(pass_key, false);
    }
    ASSERT_TRUE(database_->Open(directory_.GetPath().AppendASCII("testdb"),
                                std::nullopt).ok());
  }

  base::test::TaskEnvironment task_environment_;
  base::test::ScopedFeatureList features_;
  growser::storage_crypto::ScopedTestKey test_key_;
  base::ScopedTempDir directory_;
  std::unique_ptr<DomStorageDatabase> database_;
  const DomStorageDatabase::MapLocator locator_{
      blink::StorageKey::CreateFromStringForTesting("https://example.test")};
};

TEST_P(LocalStorageEncryptionTest, AuthenticatesRowsAndMigratesLegacyValues) {
  const DomStorageDatabase::Key key{1, 'k', 0, 'y'};
  const DomStorageDatabase::Key legacy_key{1, 'l'};
  const DomStorageDatabase::Value value{1, 'a', 0, 'b'};
  const DomStorageDatabase::Value legacy_value{0, 'a', 0};
  std::vector<DomStorageDatabase::MapBatchUpdate> writes;
  writes.emplace_back(locator_.Clone());
  writes.back().entries_to_add.emplace_back(key, value);
  ASSERT_TRUE(SealUpdates(writes).ok());
  writes.back().entries_to_add.emplace_back(legacy_key, legacy_value);
  ASSERT_TRUE(database_->UpdateMaps(std::move(writes)).ok());

  ASSERT_OK_AND_ASSIGN(auto opened, ReadMap(database_.get(), locator_.Clone()));
  EXPECT_EQ(value, opened.at(key));
  EXPECT_EQ(legacy_value, opened.at(legacy_key));
  ASSERT_OK_AND_ASSIGN(auto raw, database_->ReadMapKeyValues(locator_.Clone()));
  EXPECT_NE(value, raw.at(key));
  EXPECT_NE(legacy_value, raw.at(legacy_key));
  ASSERT_OK_AND_ASSIGN(auto reopened,
                       ReadMap(database_.get(), locator_.Clone()));
  EXPECT_EQ(opened, reopened);

  // Moving a valid ciphertext to another row must fail authentication without
  // deleting the source map or rewriting a single record.
  std::vector<DomStorageDatabase::MapBatchUpdate> tamper;
  tamper.emplace_back(locator_.Clone());
  tamper.back().entries_to_add.emplace_back(key, raw.at(legacy_key));
  ASSERT_TRUE(database_->UpdateMaps(std::move(tamper)).ok());
  EXPECT_FALSE(ReadMap(database_.get(), locator_.Clone()).has_value());
  ASSERT_OK_AND_ASSIGN(auto preserved,
                       database_->ReadMapKeyValues(locator_.Clone()));
  EXPECT_EQ(raw.at(legacy_key), preserved.at(key));
  EXPECT_EQ(raw.at(legacy_key), preserved.at(legacy_key));
}

INSTANTIATE_TEST_SUITE_P(Backends, LocalStorageEncryptionTest, testing::Bool());

}  // namespace storage
