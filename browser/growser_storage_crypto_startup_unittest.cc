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
  EXPECT_FALSE(off.key_unreadable);

  // A key file this run cannot read is told apart from no key file.
  ASSERT_TRUE(base::WriteFile(key_file_, "a key this run cannot read"));
  EXPECT_TRUE(DecideStorageCrypto(false, key_file_, encryptor).key_unreadable);
  ASSERT_TRUE(base::DeleteFile(key_file_));
  EXPECT_FALSE(DecideStorageCrypto(false, key_file_, encryptor).key_unreadable);
}

// Encrypted data is deleted only by a start with the setting off that
// follows a start with it on which left data waiting - never because a key
// is late while the setting was off all along. `want` is the setting: where
// os_crypt protects nothing it is on while nothing is encrypted.
TEST(GrowserStorageCryptoDiscardTest, OnlyAfterARunThatLeftDataWaiting) {
  TestingPrefServiceSimple local_state;
  local_state.registry()->RegisterBooleanPref(kGrowserEncryptStorageLeftWaiting,
                                              false);
  local_state.registry()->RegisterBooleanPref(
      kGrowserEncryptStorageDiscardPending, false);
  const bool on = true;
  const bool off = false;

  // Off, and the key is late: the data waits, and the row says so.
  EXPECT_FALSE(DecideDiscard(off, false, local_state));
  RecordStores(off, false, /*waits=*/true, local_state);
  EXPECT_TRUE(StorageDataWaitsForKey());
  EXPECT_FALSE(DecideDiscard(off, false, local_state));

  // On, and data still waits - for a late key, under a lost one beside a new
  // key, or where nothing can be encrypted: the row says so, and the run is
  // remembered.
  EXPECT_FALSE(DecideDiscard(on, false, local_state));
  RecordStores(on, false, /*waits=*/true, local_state);
  EXPECT_TRUE(StorageDataWaitsForKey());
  EXPECT_FALSE(DecideDiscard(on, false, local_state)) << "never while on";
  // Turned off from there: dropped.
  EXPECT_TRUE(DecideDiscard(off, false, local_state));
  // A discard that could not drop everything goes on, also once the setting
  // is back on, until it has.
  RecordStores(off, true, /*waits=*/true, local_state);
  EXPECT_TRUE(DecideDiscard(off, false, local_state));
  EXPECT_TRUE(DecideDiscard(on, false, local_state));
  // But not while a key made since cannot be read: its data would look like
  // the data the user dropped.
  EXPECT_FALSE(DecideDiscard(on, /*key_unreadable=*/true, local_state));
  RecordStores(on, true, /*waits=*/false, local_state);
  EXPECT_FALSE(DecideDiscard(on, false, local_state));
  EXPECT_FALSE(DecideDiscard(off, false, local_state));
  RecordStores(on, false, /*waits=*/true, local_state);
  RecordStores(off, true, /*waits=*/false, local_state);
  EXPECT_FALSE(StorageDataWaitsForKey());
  EXPECT_FALSE(DecideDiscard(off, false, local_state));

  // A run with the setting on that left nothing waiting clears the memory.
  RecordStores(on, false, /*waits=*/true, local_state);
  RecordStores(on, false, /*waits=*/false, local_state);
  EXPECT_FALSE(DecideDiscard(off, false, local_state));
}

// "Was on" outlives the key file, which a discard deletes: a session written
// while the setting was on may exist only encrypted.
TEST(GrowserStorageCryptoWasOnTest, OnceOnStaysOn) {
  TestingPrefServiceSimple local_state;
  local_state.registry()->RegisterBooleanPref(kGrowserEncryptStorageWasOn,
                                              false);
  EXPECT_FALSE(RecordWasOn(false, local_state));
  EXPECT_TRUE(RecordWasOn(true, local_state));
  EXPECT_TRUE(RecordWasOn(false, local_state));
}

// Where os_crypt keeps nothing secret, no key is made: the data stays plain.
TEST_F(GrowserStorageCryptoStartupTest, NoProtectionMakesNoKey) {
  const auto crypto = DecideStorageCrypto(
      true, key_file_, os_crypt_async::GetTestEncryptorWithoutKeysForTesting());
  EXPECT_FALSE(crypto.key);
  EXPECT_FALSE(base::PathExists(key_file_));
}

}  // namespace growser
