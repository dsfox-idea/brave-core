/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/growser_storage_crypto_startup.h"

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "brave/common/pref_names.h"
#include "brave/components/growser_storage_crypto/storage_key.h"
#include "components/os_crypt/async/browser/test_utils.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser {

class GrowserStorageCryptoStartupTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    key_file_ = temp_.GetPath().Append(growser_storage_crypto::kKeyFileName);
  }

  base::ScopedTempDir temp_;
  base::FilePath key_file_;
};

TEST_F(GrowserStorageCryptoStartupTest, OffAndNeverOnMakesNoKey) {
  const auto crypto = DecideStorageCrypto(
      false, key_file_, os_crypt_async::GetTestEncryptorForTesting());
  EXPECT_FALSE(crypto.encrypt);
  EXPECT_FALSE(crypto.key);
  EXPECT_FALSE(base::PathExists(key_file_));
}

TEST_F(GrowserStorageCryptoStartupTest, OnMakesTheKeyAndOffStillReadsIt) {
  const auto encryptor = os_crypt_async::GetTestEncryptorForTesting();
  const auto on = DecideStorageCrypto(true, key_file_, encryptor);
  EXPECT_TRUE(on.encrypt);
  ASSERT_TRUE(on.key);
  EXPECT_TRUE(base::PathExists(key_file_));

  // Off: the key is still read, so the data can be brought back to plaintext.
  const auto off = DecideStorageCrypto(false, key_file_, encryptor);
  EXPECT_FALSE(off.encrypt);
  EXPECT_EQ(on.key, off.key);
}

// Encrypted data is deleted only by a start with the setting off that
// follows a start with it on which left data waiting - never because a key
// is late while the setting was off all along.
TEST(GrowserStorageCryptoDiscardTest, OnlyAfterARunThatLeftDataWaiting) {
  using growser_storage_crypto::DataKey;
  using growser_storage_crypto::StorageCrypto;
  TestingPrefServiceSimple local_state;
  local_state.registry()->RegisterBooleanPref(kGrowserEncryptStorageLeftWaiting,
                                              false);
  DataKey key;
  key.fill(1);
  const StorageCrypto off_no_key(false, std::nullopt);
  const StorageCrypto on_no_key(true, std::nullopt);
  const StorageCrypto on(true, key);
  const StorageCrypto off(false, key);

  // Off, and the key is late: the data waits, and the row says so.
  EXPECT_FALSE(DecideDiscard(off_no_key, local_state));
  RecordStores(off_no_key, false, /*waits=*/true, local_state);
  EXPECT_TRUE(StorageDataWaitsForKey());
  EXPECT_FALSE(DecideDiscard(off_no_key, local_state));

  // On without the key: nothing moves, and the run is remembered.
  EXPECT_FALSE(DecideDiscard(on_no_key, local_state));
  RecordStores(on_no_key, false, /*waits=*/true, local_state);
  EXPECT_FALSE(StorageDataWaitsForKey());
  // Turned off from there: dropped, once.
  EXPECT_TRUE(DecideDiscard(off_no_key, local_state));
  RecordStores(off_no_key, true, /*waits=*/false, local_state);
  EXPECT_FALSE(DecideDiscard(off_no_key, local_state));

  // A key file gone with the data under it: turning the setting on makes a
  // new key, which leaves the old data waiting - and turning it off drops it.
  RecordStores(on, false, /*waits=*/true, local_state);
  EXPECT_TRUE(DecideDiscard(off, local_state));

  // A run with the key that moved everything clears the memory.
  RecordStores(on, false, /*waits=*/false, local_state);
  EXPECT_FALSE(DecideDiscard(off, local_state));
}

// Where os_crypt keeps nothing secret, no key is made: the data stays plain.
TEST_F(GrowserStorageCryptoStartupTest, NoProtectionMakesNoKey) {
  const auto crypto = DecideStorageCrypto(
      true, key_file_, os_crypt_async::GetTestEncryptorWithoutKeysForTesting());
  EXPECT_FALSE(crypto.key);
  EXPECT_FALSE(base::PathExists(key_file_));
}

}  // namespace growser
