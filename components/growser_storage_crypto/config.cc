/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/config.h"

#include "base/containers/span.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "brave/components/growser_storage_crypto/leveldb_env.h"
#include "third_party/leveldatabase/leveldb_chrome.h"
#include "third_party/leveldatabase/src/include/leveldb/env.h"
#include "third_party/leveldatabase/src/include/leveldb/options.h"

namespace growser_storage_crypto {

namespace {

base::Lock& GetLock() {
  static base::NoDestructor<base::Lock> lock;
  return *lock;
}

std::optional<StorageCrypto>& GetSlot() {
  static base::NoDestructor<std::optional<StorageCrypto>> slot;
  return *slot;
}

}  // namespace

StorageCrypto::StorageCrypto() = default;
StorageCrypto::StorageCrypto(bool encrypt, std::optional<DataKey> key)
    : encrypt(encrypt), key(std::move(key)) {}
StorageCrypto::StorageCrypto(const StorageCrypto&) = default;
StorageCrypto& StorageCrypto::operator=(const StorageCrypto&) = default;
StorageCrypto::~StorageCrypto() = default;

void SetStorageCrypto(const StorageCrypto& crypto) {
  base::AutoLock lock(GetLock());
  GetSlot() = crypto;
}

std::optional<StorageCrypto> GetStorageCrypto() {
  base::AutoLock lock(GetLock());
  return GetSlot();
}

void ResetStorageCryptoForTesting() {
  base::AutoLock lock(GetLock());
  GetSlot().reset();
}

std::optional<std::vector<uint8_t>> KeyBytes(const StorageCrypto& crypto) {
  if (!crypto.key) {
    return std::nullopt;
  }
  return std::vector<uint8_t>(crypto.key->begin(), crypto.key->end());
}

StorageCrypto FromMojo(bool encrypt,
                       const std::optional<std::vector<uint8_t>>& key) {
  StorageCrypto crypto(encrypt, std::nullopt);
  if (key && key->size() == sizeof(DataKey)) {
    crypto.key.emplace();
    base::span(*crypto.key).copy_from(*key);
  }
  return crypto;
}

void ConfigureLevelDB(const std::string& dir,
                      leveldb::Options& options,
                      std::unique_ptr<leveldb::Env>& owned) {
  if (owned) {
    return;  // Readied before; `options.env` is `owned` already.
  }
  leveldb::Env* base = options.env ? options.env : leveldb::Env::Default();
  auto in_memory = [&] {
    owned = leveldb_chrome::NewMemEnv("growser-storage-crypto", base);
    options.env = owned.get();
  };

  const std::optional<StorageCrypto> crypto = GetStorageCrypto();
  if (!crypto) {
    // Unset (a test, a tool): plaintext opens, encrypted data is left alone -
    // only the browser's own setting may drop it.
    const LevelDBState state = GetLevelDBState(base, dir, nullptr);
    if (state == LevelDBState::kOtherKey ||
        state == LevelDBState::kUnreadable) {
      in_memory();
    }
    return;
  }

  const DataKey* key = crypto->key ? &*crypto->key : nullptr;
  // Data is dropped only at start-up, by PrepareStores().
  switch (PrepareLevelDB(base, dir, key, crypto->encrypt, /*discard=*/false)) {
    case LevelDBOpen::kPlain:
      return;
    case LevelDBOpen::kEncrypted:
      owned = NewEncryptingEnv(base, *key);
      options.env = owned.get();
      return;
    case LevelDBOpen::kInMemory:
      in_memory();
      return;
  }
}

}  // namespace growser_storage_crypto
