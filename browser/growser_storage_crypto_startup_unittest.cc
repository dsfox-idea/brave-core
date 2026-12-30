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
// follows a start which had no key either - never because a key is late.
TEST(GrowserStorageCryptoDiscardTest, OnlyAfterARunWithoutTheKey) {
  using growser_storage_crypto::DataKey;
  using growser_storage_crypto::StorageCrypto;
  TestingPrefServiceSimple local_state;
  local_state.registry()->RegisterBooleanPref(kGrowserEncryptStorageNoKey,
                                              false);
  DataKey key;
  key.fill(1);
  const StorageCrypto off_no_key(false, std::nullopt);

  // Off, and the key is late: the data waits.
  EXPECT_FALSE(DecideDiscard(off_no_key, local_state));
  // On without the key: the row warns, and the run is remembered.
  EXPECT_FALSE(DecideDiscard(StorageCrypto(true, std::nullopt), local_state));
  EXPECT_TRUE(local_state.GetBoolean(kGrowserEncryptStorageNoKey));
  // Turned off from there: dropped.
  EXPECT_TRUE(DecideDiscard(off_no_key, local_state));

  // A run with the key clears the memory of the one without.
  EXPECT_FALSE(DecideDiscard(StorageCrypto(true, key), local_state));
  EXPECT_FALSE(local_state.GetBoolean(kGrowserEncryptStorageNoKey));
  EXPECT_FALSE(DecideDiscard(off_no_key, local_state));
}

// Where os_crypt keeps nothing secret, no key is made: the data stays plain.
TEST_F(GrowserStorageCryptoStartupTest, NoProtectionMakesNoKey) {
  const auto crypto = DecideStorageCrypto(
      true, key_file_, os_crypt_async::GetTestEncryptorWithoutKeysForTesting());
  EXPECT_FALSE(crypto.key);
  EXPECT_FALSE(base::PathExists(key_file_));
}

}  // namespace growser
