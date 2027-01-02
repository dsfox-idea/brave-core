/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/config.h"

#include <memory>
#include <string>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "brave/components/growser_storage_crypto/leveldb_env.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/leveldatabase/env_chromium.h"
#include "third_party/leveldatabase/src/include/leveldb/db.h"

namespace growser_storage_crypto {

class GrowserStorageCryptoConfigTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    key_.fill(5);
  }
  void TearDown() override { ResetStorageCryptoForTesting(); }

  std::string Dir() { return temp_.GetPath().AppendASCII("db").AsUTF8Unsafe(); }

  // Opens the database the way a store does after ConfigureLevelDB(), writes
  // `value` under "k" when given, and returns what "k" holds.
  std::string OpenAndPut(const std::string& value) {
    leveldb_env::Options options;
    options.create_if_missing = true;
    std::unique_ptr<leveldb::Env> owned;
    ConfigureLevelDB(Dir(), options, owned);
    std::unique_ptr<leveldb::DB> db;
    EXPECT_TRUE(leveldb_env::OpenDB(options, Dir(), &db).ok());
    if (!db) {
      return "<not open>";
    }
    if (!value.empty()) {
      EXPECT_TRUE(db->Put(leveldb::WriteOptions(), "k", value).ok());
    }
    std::string got;
    db->Get(leveldb::ReadOptions(), "k", &got);
    return got;
  }

  LevelDBState State(const DataKey* key) {
    return GetLevelDBState(leveldb::Env::Default(), Dir(), key);
  }

  base::ScopedTempDir temp_;
  DataKey key_;
};

TEST_F(GrowserStorageCryptoConfigTest, EncryptsAndDecryptsByTheConfig) {
  EXPECT_EQ("v1", OpenAndPut("v1"));
  EXPECT_EQ(LevelDBState::kPlain, State(&key_));

  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_EQ("v1", OpenAndPut(""));
  EXPECT_EQ(LevelDBState::kEncrypted, State(&key_));
  EXPECT_EQ("v2", OpenAndPut("v2"));

  SetStorageCrypto(StorageCrypto(false, key_));
  EXPECT_EQ("v2", OpenAndPut(""));
  EXPECT_EQ(LevelDBState::kPlain, State(&key_));
}

// No key: the session lives in memory and the disk keeps what it had.
TEST_F(GrowserStorageCryptoConfigTest, NoKeyKeepsTheSessionInMemory) {
  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_EQ("v1", OpenAndPut("v1"));

  SetStorageCrypto(StorageCrypto(true, std::nullopt));
  EXPECT_EQ("other", OpenAndPut("other"));
  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_EQ("v1", OpenAndPut(""));
}

// A process that was never told (a test, a tool) does not open encrypted data
// with the plain Env - leveldb would call it corrupt and stores delete that.
TEST_F(GrowserStorageCryptoConfigTest, UnconfiguredLeavesEncryptedDataAlone) {
  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_EQ("v1", OpenAndPut("v1"));
  ResetStorageCryptoForTesting();
  EXPECT_EQ("", OpenAndPut(""));
  EXPECT_EQ(LevelDBState::kEncrypted, State(&key_));
}

TEST_F(GrowserStorageCryptoConfigTest, MojoCarriesOnlyAWholeKey) {
  const StorageCrypto crypto(true, key_);
  const StorageCrypto back = FromMojo(true, KeyBytes(crypto));
  EXPECT_EQ(key_, back.key);
  EXPECT_TRUE(back.encrypt);
  EXPECT_FALSE(FromMojo(true, std::vector<uint8_t>(31, 1)).key);
  EXPECT_FALSE(FromMojo(false, std::nullopt).key);
}

}  // namespace growser_storage_crypto
