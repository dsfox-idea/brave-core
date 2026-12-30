/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_INDEXED_DB_H_
#define BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_INDEXED_DB_H_

#include <cstdint>
#include <optional>
#include <string>

#include "base/component_export.h"
#include "base/containers/span.h"
#include "base/files/file.h"
#include "base/files/file_path.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "brave/components/growser_storage_crypto/ctr.h"
#include "brave/components/growser_storage_crypto/storage_key.h"

namespace leveldb {
class Env;
struct Options;
}  // namespace leveldb

namespace growser_storage_crypto {

// IndexedDB keeps a bucket as a leveldb database plus one file per blob.

// Brings the bucket to this process's StorageCrypto before it opens: the
// database in `leveldb_dir` (opened with `options`) as PrepareLevelDB() does,
// then every blob file in `blob_dir`, one by one through a temporary file.
// False: the bucket cannot be used now and opens in memory this session.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
bool PrepareIndexedDB(const leveldb::Options& options,
                      const base::FilePath& leveldb_dir,
                      const base::FilePath& blob_dir);

// The same for a bucket in `leveldb_dir` and `blob_dir`, read through `base`,
// to `crypto`. `discard`: data whose key is gone is deleted (see
// PrepareLevelDB()).
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
bool PrepareIndexedDBBucket(leveldb::Env* base,
                            const base::FilePath& leveldb_dir,
                            const base::FilePath& blob_dir,
                            const StorageCrypto& crypto,
                            bool discard);

// The Env a database PrepareIndexedDB() readied opens through: `base`, or one
// encrypting Env over it for the whole process. Never freed.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
leveldb::Env* IndexedDBEnv(leveldb::Env* base);

// XORs a blob file's data with its keystream.
struct COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO) BlobCipher {
  void Apply(uint64_t offset, base::span<uint8_t> data) const;

  DataKey key;
  Nonce nonce;
};

// A new blob file: `header` goes first, then the data through the returned
// cipher. Nothing when this process writes blobs in plaintext.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
std::optional<BlobCipher> NewBlobFile(std::string* header);

// How to read an open blob file, judged by its first bytes: its data starts
// at `data_offset` and decrypts through `cipher` when there is one.
struct COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO) BlobRead {
  BlobRead();
  BlobRead(const BlobRead&);
  BlobRead& operator=(const BlobRead&);
  ~BlobRead();

  uint64_t data_offset = 0;
  std::optional<BlobCipher> cipher;
};

// Nothing when the file is encrypted with a key this process does not have.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
std::optional<BlobRead> ReadBlobHeader(base::File& file);

}  // namespace growser_storage_crypto

#endif  // BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_INDEXED_DB_H_
