/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <optional>

#include "brave/components/growser_storage_crypto/config.h"

#define GetEncryptSessionStorageStage \
  GetEncryptSessionStorageStage_ChromiumImpl
#include <components/sessions/core/command_storage_features.cc>
#undef GetEncryptSessionStorageStage

namespace sessions {

// Upstream's default stage writes a cleartext copy of the session beside the
// encrypted one. While "Encrypt site data and history" is on, only the
// encrypted copy is written, and the cleartext one is deleted once the
// encrypted one has been read back (growser#502).
SESSIONS_EXPORT EncryptSessionStorageStage GetEncryptSessionStorageStage() {
  const EncryptSessionStorageStage upstream =
      GetEncryptSessionStorageStage_ChromiumImpl();
  const std::optional<growser_storage_crypto::StorageCrypto> crypto =
      growser_storage_crypto::GetStorageCrypto();
  if (!crypto) {
    return upstream;
  }
  if (crypto->encrypt) {
    return EncryptSessionStorageStage::kWriteEncryptedReadPreferEncrypted;
  }
  // If the setting was on once, the last session may exist only encrypted -
  // whether or not our key is readable now, since os_crypt protects that copy:
  // read it first, falling back to the cleartext one. Chromium's own next
  // stage; nothing is deleted in it.
  if (crypto->was_on &&
      (upstream == EncryptSessionStorageStage::kClearOnly ||
       upstream == EncryptSessionStorageStage::kWriteBothReadOnlyClear)) {
    return EncryptSessionStorageStage::kWriteBothReadPreferEncrypted;
  }
  return upstream;
}

}  // namespace sessions
