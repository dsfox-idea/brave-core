/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <memory>
#include <string>
#include <string_view>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/test/task_environment.h"
#include "base/values.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "brave/components/growser_storage_crypto/leveldb_env.h"
#include "components/value_store/leveldb_value_store.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser_storage_crypto {

namespace {

constexpr char kKey[] = "settings-key-of-an-extension";
constexpr char kValue[] = "a value only the extension may read";

bool AnyFileContains(const base::FilePath& dir, std::string_view needle) {
  base::FileEnumerator files(dir, true, base::FileEnumerator::FILES);
  for (base::FilePath f = files.Next(); !f.empty(); f = files.Next()) {
    std::string bytes;
    if (base::ReadFileToString(f, &bytes) &&
        bytes.find(needle) != std::string::npos) {
      return true;
    }
  }
  return false;
}

}  // namespace

class GrowserValueStoreCryptoTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    dir_ = temp_.GetPath()
               .AppendASCII("Local Extension Settings")
               .AppendASCII("abcdefghijklmnopabcdefghijklmnop");
    key_.fill(2);
  }
  void TearDown() override { ResetStorageCryptoForTesting(); }

  std::unique_ptr<value_store::LeveldbValueStore> Open() {
    return std::make_unique<value_store::LeveldbValueStore>("Test", dir_);
  }

  // What the store holds under kKey, "" when nothing.
  std::string Read() {
    auto store = Open();
    auto result = store->Get(kKey);
    if (!result.status().ok()) {
      return "<error>";
    }
    const std::string* value = result.settings().FindString(kKey);
    return value ? *value : "";
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir temp_;
  base::FilePath dir_;
  DataKey key_;
};

TEST_F(GrowserValueStoreCryptoTest, ExtensionStorageIsEncryptedOnDisk) {
  SetStorageCrypto(StorageCrypto(true, key_));
  {
    auto store = Open();
    ASSERT_TRUE(store
                    ->Set(value_store::ValueStore::DEFAULTS, kKey,
                          base::Value(kValue))
                    .status()
                    .ok());
  }
  EXPECT_FALSE(AnyFileContains(dir_, "only the extension"));
  EXPECT_FALSE(AnyFileContains(dir_, kKey));
  EXPECT_EQ(kValue, Read());

  SetStorageCrypto(StorageCrypto(false, key_));
  EXPECT_EQ(kValue, Read());
  EXPECT_TRUE(AnyFileContains(dir_, "only the extension"));
}

// Without the key the store works in memory; a write there, and the store's
// own recovery, never reach the data on disk.
TEST_F(GrowserValueStoreCryptoTest, WithoutTheKeyTheDiskWaits) {
  SetStorageCrypto(StorageCrypto(true, key_));
  {
    auto store = Open();
    ASSERT_TRUE(store
                    ->Set(value_store::ValueStore::DEFAULTS, kKey,
                          base::Value(kValue))
                    .status()
                    .ok());
  }
  SetStorageCrypto(StorageCrypto(true, std::nullopt));
  {
    auto store = Open();
    EXPECT_EQ(0u, store->Get().settings().size());
    ASSERT_TRUE(store
                    ->Set(value_store::ValueStore::DEFAULTS, kKey,
                          base::Value("other"))
                    .status()
                    .ok());
    EXPECT_TRUE(store->Clear().status().ok());
  }
  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_EQ(kValue, Read());
}

// A value store the start-up move does not list opens as without us: were
// it encrypted, turning the setting off would never bring it back.
TEST_F(GrowserValueStoreCryptoTest, AStoreOutsideTheListStaysAsItIs) {
  dir_ = temp_.GetPath().AppendASCII("AdBlock Custom Resources");
  SetStorageCrypto(StorageCrypto(true, key_));
  {
    auto store = Open();
    ASSERT_TRUE(store
                    ->Set(value_store::ValueStore::DEFAULTS, kKey,
                          base::Value(kValue))
                    .status()
                    .ok());
  }
  EXPECT_TRUE(AnyFileContains(dir_, "only the extension"));
}

}  // namespace growser_storage_crypto
