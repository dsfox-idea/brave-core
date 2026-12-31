/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_CONFIG_H_
#define BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_CONFIG_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/component_export.h"
#include "brave/components/growser_storage_crypto/storage_key.h"

namespace leveldb {
class Env;
struct Options;
}  // namespace leveldb

namespace growser_storage_crypto {

// How this process stores site data and history on disk. The browser sets it
// before the first profile loads; the storage service gets it over mojo
// before any database is bound.
struct COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO) StorageCrypto {
  StorageCrypto();
  StorageCrypto(bool encrypt, std::optional<DataKey> key);
  StorageCrypto(const StorageCrypto&);
  StorageCrypto& operator=(const StorageCrypto&);
  ~StorageCrypto();

  bool encrypt = false;
  // Absent when encryption is off and was never on, or when the key cannot
  // be had now.
  std::optional<DataKey> key;
  // The setting is or was on at some start.
  bool was_on = false;
  // A key file exists, but this run could not read it.
  bool key_unreadable = false;
};

COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
void SetStorageCrypto(const StorageCrypto& crypto);

// Nothing until SetStorageCrypto() runs in this process.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
std::optional<StorageCrypto> GetStorageCrypto();

COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
void ResetStorageCryptoForTesting();

// The key as mojo carries it.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
std::optional<std::vector<uint8_t>> KeyBytes(const StorageCrypto& crypto);
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
StorageCrypto FromMojo(bool encrypt,
                       const std::optional<std::vector<uint8_t>>& key);

// Readies the leveldb database at `dir`, which is about to open with
// `options`, under this process's StorageCrypto: migrates it, then points
// `options.env` at an encrypting Env, or at a memory Env when the data on
// disk cannot be used now. `owned` keeps that Env alive. Before
// SetStorageCrypto() only encrypted data is kept from opening. A second call
// with the same `owned` does nothing.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
void ConfigureLevelDB(const std::string& dir,
                      leveldb::Options& options,
                      std::unique_ptr<leveldb::Env>& owned);

}  // namespace growser_storage_crypto

#endif  // BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_CONFIG_H_
