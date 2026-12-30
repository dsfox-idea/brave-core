/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_LEVELDB_ENV_H_
#define BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_LEVELDB_ENV_H_

#include <memory>

#include "base/component_export.h"
#include "brave/components/growser_storage_crypto/storage_key.h"
#include "third_party/leveldatabase/src/include/leveldb/comparator.h"
#include "third_party/leveldatabase/src/include/leveldb/env.h"

namespace growser_storage_crypto {

// An Env over `base` that encrypts every file it writes with `key`
// (AES-256-CTR, a fresh nonce per file in a header) and reads only files it
// wrote with the same key: a plaintext file, or one under another key, is
// corruption. Lengths and offsets are kept, so leveldb's own checksums judge a
// torn tail exactly as they do without encryption. The info LOG is not kept.
// `base` must outlive the returned Env.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
std::unique_ptr<leveldb::Env> NewEncryptingEnv(leveldb::Env* base,
                                               const DataKey& key);

// How the database in `dir` is stored on disk. `key` is null when there is
// none; an encrypted database then reads as kOtherKey.
enum class LevelDBState { kAbsent, kPlain, kEncrypted, kOtherKey, kUnreadable };
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
LevelDBState GetLevelDBState(leveldb::Env* base,
                             const std::string& dir,
                             const DataKey* key);

// How to open a database once PrepareLevelDB() is done with it.
enum class LevelDBOpen {
  kPlain,      // Through the plain Env.
  kEncrypted,  // Through NewEncryptingEnv() with the key.
  kInMemory,   // The data on disk cannot be used now: keep this session in
               // memory and leave the disk alone.
};

// Brings the database in `dir` to the wanted form before it is opened: copies
// a plaintext database into an encrypted one or back, through a sibling
// directory, so a crash at any point leaves the old database whole. Finishes
// or undoes a copy a crash interrupted. Encrypted data that cannot be read
// waits for its key - unless encryption is off, which drops it. `comparator`
// is the database's own, when it is not leveldb's default.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
LevelDBOpen PrepareLevelDB(leveldb::Env* base,
                           const std::string& dir,
                           const DataKey* key,
                           bool want_encrypted,
                           const leveldb::Comparator* comparator = nullptr);

}  // namespace growser_storage_crypto

#endif  // BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_LEVELDB_ENV_H_
