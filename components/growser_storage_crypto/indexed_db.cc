/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/indexed_db.h"

#include <array>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/synchronization/lock.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "brave/components/growser_storage_crypto/file_header.h"
#include "brave/components/growser_storage_crypto/leveldb_env.h"
#include "third_party/leveldatabase/src/include/leveldb/env.h"
#include "third_party/leveldatabase/src/include/leveldb/options.h"

namespace growser_storage_crypto {

namespace {

constexpr base::FilePath::CharType kTempSuffix[] =
    FILE_PATH_LITERAL(".growser-tmp");
constexpr size_t kChunk = 1024 * 1024;

std::optional<DataKey> ProcessKeyIfEncrypting() {
  const std::optional<StorageCrypto> crypto = GetStorageCrypto();
  if (!crypto || !crypto->encrypt) {
    return std::nullopt;
  }
  return crypto->key;
}

// Nothing when the file cannot be read: an error is no evidence of the form.
std::optional<Header> ReadHeader(base::File& file,
                                 const DataKey* key,
                                 Nonce* nonce) {
  std::array<uint8_t, kHeaderSize> bytes;
  const std::optional<size_t> n = file.Read(0, bytes);
  if (!n) {
    return std::nullopt;
  }
  return ParseHeader(base::span(bytes).first(*n), key, nonce);
}

// Rewrites `path` from one form to the other through a temporary file, so a
// crash leaves the old file whole. `from` decrypts (null: plaintext), `to`
// encrypts (null: plaintext).
bool Convert(const base::FilePath& path,
             const DataKey& key,
             const std::optional<Nonce>& from,
             const std::optional<Nonce>& to) {
  base::File in(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
  base::File::Info info;
  if (!in.IsValid() || !in.GetInfo(&info)) {
    return false;
  }
  const base::FilePath temp = path.AddExtension(kTempSuffix);
  base::File out(temp, base::File::FLAG_CREATE_ALWAYS | base::File::FLAG_WRITE);
  if (!out.IsValid()) {
    return false;
  }
  if (to && !out.WriteAtCurrentPosAndCheck(
                base::as_byte_span(MakeHeader(key, *to)))) {
    return false;
  }
  const uint64_t start = from ? kHeaderSize : 0;
  std::vector<uint8_t> buffer(kChunk);
  for (uint64_t offset = 0;; offset += buffer.size()) {
    buffer.resize(kChunk);
    const std::optional<size_t> n = in.Read(start + offset, buffer);
    if (!n) {
      return false;
    }
    if (*n == 0) {
      break;
    }
    buffer.resize(*n);
    if (from) {
      CtrXor(key, *from, offset, buffer);
    }
    if (to) {
      CtrXor(key, *to, offset, buffer);
    }
    if (!out.WriteAtCurrentPosAndCheck(buffer)) {
      return false;
    }
  }
  if (!out.Flush() || !out.SetTimes(info.last_accessed, info.last_modified)) {
    return false;
  }
  out.Close();
  in.Close();
  return base::ReplaceFile(temp, path, nullptr);
}

// Brings every blob file in `dir` to the form of its database. False when
// one of them could not be: the bucket then waits for the next try.
bool PrepareBlobs(const base::FilePath& dir,
                  const DataKey* key,
                  bool want_encrypted) {
  if (!base::DirectoryExists(dir)) {
    return true;
  }
  // Listed first: conversions add and rename files in these directories.
  std::vector<base::FilePath> paths;
  base::FileEnumerator files(
      dir, /*recursive=*/true, base::FileEnumerator::FILES,
      base::FilePath::StringType(),
      base::FileEnumerator::FolderSearchPolicy::MATCH_ONLY,
      base::FileEnumerator::ErrorPolicy::STOP_ENUMERATION);
  for (base::FilePath path = files.Next(); !path.empty(); path = files.Next()) {
    paths.push_back(path);
  }
  if (files.GetError() != base::File::FILE_OK) {
    return false;
  }
  bool ok = true;
  for (const base::FilePath& path : paths) {
    if (path.FinalExtension() == kTempSuffix) {
      // A conversion a crash cut short; while it stays, nothing is settled.
      ok &= base::DeleteFile(path);
      continue;
    }
    base::File file(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
    Nonce nonce;
    const std::optional<Header> header =
        file.IsValid() ? ReadHeader(file, key, &nonce) : std::nullopt;
    file.Close();
    if (!header) {
      ok = false;
      continue;
    }
    switch (*header) {
      case Header::kEmpty:
      case Header::kPlain:
      // Our magic under a key that is not this one is a site's own bytes: a
      // blob of ours under another key sits beside a database under that key,
      // which never gets this far.
      case Header::kOtherKey:
        if (want_encrypted) {
          ok &= Convert(path, *key, std::nullopt, NewNonce());
        }
        break;
      case Header::kOurs:
        if (!want_encrypted) {
          ok &= Convert(path, *key, nonce, std::nullopt);
        }
        break;
    }
  }
  return ok;
}

}  // namespace

bool PrepareIndexedDBBucket(leveldb::Env* base,
                            const base::FilePath& leveldb_dir,
                            const base::FilePath& blob_dir,
                            const StorageCrypto& crypto,
                            bool discard) {
  const DataKey* key = crypto.key ? &*crypto.key : nullptr;
  const std::string dir = leveldb_dir.AsUTF8Unsafe();
  if (PrepareLevelDB(base, dir, key, crypto.encrypt, discard) ==
      LevelDBOpen::kInMemory) {
    return false;
  }
  // Read after PrepareLevelDB(), which first puts back a database a crash set
  // aside.
  if (discard && GetLevelDBState(base, dir, key) == LevelDBState::kAbsent) {
    // The database was discarded; its blobs go with it.
    return base::DeletePathRecursively(blob_dir);
  }
  // The database now has the wanted form. Blob files follow it; each says its
  // own form, so a crash in between leaves every one of them readable.
  return PrepareBlobs(blob_dir, key, crypto.encrypt);
}

bool PrepareIndexedDB(const leveldb::Options& options,
                      const base::FilePath& leveldb_dir,
                      const base::FilePath& blob_dir) {
  leveldb::Env* base = options.env ? options.env : leveldb::Env::Default();
  const std::optional<StorageCrypto> crypto = GetStorageCrypto();
  if (!crypto) {
    // Unset (a test, a tool): as ConfigureLevelDB().
    const LevelDBState state =
        GetLevelDBState(base, leveldb_dir.AsUTF8Unsafe(), nullptr);
    return state != LevelDBState::kOtherKey &&
           state != LevelDBState::kUnreadable;
  }
  // Data is dropped only at start-up, by PrepareStores().
  return PrepareIndexedDBBucket(base, leveldb_dir, blob_dir, *crypto,
                                /*discard=*/false);
}

leveldb::Env* IndexedDBEnv(leveldb::Env* base) {
  const std::optional<DataKey> key = ProcessKeyIfEncrypting();
  if (!key) {
    return base;
  }
  static base::NoDestructor<base::Lock> lock;
  static base::NoDestructor<
      std::map<std::pair<leveldb::Env*, KeyId>, std::unique_ptr<leveldb::Env>>>
      envs;
  base::AutoLock hold(*lock);
  std::unique_ptr<leveldb::Env>& env = (*envs)[{base, GetKeyId(*key)}];
  if (!env) {
    env = NewEncryptingEnv(base, *key);
  }
  return env.get();
}

void BlobCipher::Apply(uint64_t offset, base::span<uint8_t> data) const {
  CtrXor(key, nonce, offset, data);
}

std::optional<BlobCipher> NewBlobFile(std::string* header) {
  const std::optional<DataKey> key = ProcessKeyIfEncrypting();
  if (!key) {
    header->clear();
    return std::nullopt;
  }
  BlobCipher cipher{*key, NewNonce()};
  *header = MakeHeader(cipher.key, cipher.nonce);
  return cipher;
}

BlobRead::BlobRead() = default;
BlobRead::BlobRead(const BlobRead&) = default;
BlobRead& BlobRead::operator=(const BlobRead&) = default;
BlobRead::~BlobRead() = default;

std::optional<BlobRead> ReadBlobHeader(base::File& file) {
  const std::optional<StorageCrypto> crypto = GetStorageCrypto();
  const DataKey* key = crypto && crypto->key ? &*crypto->key : nullptr;
  Nonce nonce;
  BlobRead read;
  const std::optional<Header> header = ReadHeader(file, key, &nonce);
  if (!header) {
    return std::nullopt;
  }
  switch (*header) {
    case Header::kEmpty:
    case Header::kPlain:
      return read;
    case Header::kOurs:
      read.data_offset = kHeaderSize;
      read.cipher = BlobCipher{*key, nonce};
      return read;
    case Header::kOtherKey:
      // Without encryption, a site's own bytes, as PrepareBlobs() leaves
      // them. With it, PrepareBlobs() has wrapped every such file under this
      // key, so what still carries another is not one to hand out.
      if (crypto && crypto->encrypt) {
        return std::nullopt;
      }
      return read;
  }
  NOTREACHED();
}

}  // namespace growser_storage_crypto
