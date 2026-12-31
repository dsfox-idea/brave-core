/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <string>
#include <string_view>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/string_view_util.h"
#include "base/test/task_environment.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "components/services/storage/dom_storage/dom_storage_database.h"
#include "components/services/storage/dom_storage/leveldb/dom_storage_database_leveldb.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser_storage_crypto {

namespace {

constexpr char kKeyChars[] = "_https://site.example\x00\x01secret-key";
constexpr std::string_view kKey(kKeyChars, sizeof(kKeyChars) - 1);
constexpr std::string_view kValue = "secret-value-of-local-storage";

base::span<const uint8_t> Bytes(std::string_view s) {
  return base::as_byte_span(s);
}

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

class GrowserDomStorageCryptoTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    dir_ = temp_.GetPath().AppendASCII("leveldb");
  }
  void TearDown() override { ResetStorageCryptoForTesting(); }

  auto Open() {
    return storage::DomStorageDatabaseLevelDB::Open(
        storage::StorageType::kLocalStorage, dir_, std::nullopt,
        Bytes("VERSION"), 1, 1, /*write_tag_file=*/false);
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir temp_;
  base::FilePath dir_;
};

// The Local and Session Storage database opens through the configured Env.
TEST_F(GrowserDomStorageCryptoTest, LocalStorageIsEncryptedOnDisk) {
  DataKey key;
  key.fill(9);
  SetStorageCrypto(StorageCrypto(true, key));
  {
    auto db = Open();
    ASSERT_TRUE(db.has_value());
    ASSERT_TRUE((*db)->Put(Bytes(kKey), Bytes(kValue)).ok());
  }
  EXPECT_FALSE(AnyFileContains(dir_, kValue));
  EXPECT_FALSE(AnyFileContains(dir_, "site.example"));
  {
    auto db = Open();
    ASSERT_TRUE(db.has_value());
    auto value = (*db)->Get(Bytes(kKey));
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(kValue, base::as_string_view(*value));
  }

  // Off again: the data comes back to plaintext, readable on disk.
  SetStorageCrypto(StorageCrypto(false, key));
  {
    auto db = Open();
    ASSERT_TRUE(db.has_value());
    auto value = (*db)->Get(Bytes(kKey));
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(kValue, base::as_string_view(*value));
  }
  EXPECT_TRUE(AnyFileContains(dir_, kValue));
}

}  // namespace growser_storage_crypto
