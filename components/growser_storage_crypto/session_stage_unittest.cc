/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <optional>

#include "brave/components/growser_storage_crypto/config.h"
#include "components/sessions/core/command_storage_features.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser_storage_crypto {

using sessions::EncryptSessionStorageStage;
using sessions::GetEncryptSessionStorageStage;

class GrowserSessionStageTest : public testing::Test {
 protected:
  void TearDown() override { ResetStorageCryptoForTesting(); }

  static DataKey Key() {
    DataKey key;
    key.fill(5);
    return key;
  }
};

// Upstream's default stage writes a cleartext copy too. It stays until the
// setting is known, and while the setting is off and never was on.
TEST_F(GrowserSessionStageTest, UpstreamUntilTheSettingIsKnown) {
  EXPECT_EQ(EncryptSessionStorageStage::kWriteBothReadOnlyClear,
            GetEncryptSessionStorageStage());
  SetStorageCrypto(StorageCrypto());
  EXPECT_EQ(EncryptSessionStorageStage::kWriteBothReadOnlyClear,
            GetEncryptSessionStorageStage());
}

TEST_F(GrowserSessionStageTest, OnlyEncryptedWhileTheSettingIsOn) {
  SetStorageCrypto(StorageCrypto(/*encrypt=*/true, Key()));
  EXPECT_EQ(EncryptSessionStorageStage::kWriteEncryptedReadPreferEncrypted,
            GetEncryptSessionStorageStage());
  // Without our key the session is still not written in the clear.
  SetStorageCrypto(StorageCrypto(/*encrypt=*/true, std::nullopt));
  EXPECT_EQ(EncryptSessionStorageStage::kWriteEncryptedReadPreferEncrypted,
            GetEncryptSessionStorageStage());
}

// Turned off after it was on: the last session may exist only encrypted,
// also when our key is gone - os_crypt, not our key, protects that copy.
TEST_F(GrowserSessionStageTest, TurnedOffReadsTheEncryptedCopyFirst) {
  for (std::optional<DataKey> key : {std::optional<DataKey>(Key()),
                                     std::optional<DataKey>()}) {
    StorageCrypto was_on(/*encrypt=*/false, key);
    was_on.was_on = true;
    SetStorageCrypto(was_on);
    EXPECT_EQ(EncryptSessionStorageStage::kWriteBothReadPreferEncrypted,
              GetEncryptSessionStorageStage());
  }
}

}  // namespace growser_storage_crypto
