/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/stores.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "brave/components/growser_storage_crypto/indexed_db.h"
#include "brave/components/growser_storage_crypto/leveldb_env.h"
#include "brave/components/growser_storage_crypto/sqlite_vfs.h"
#include "brave/components/growser_storage_crypto/storage_key.h"
#include "third_party/leveldatabase/src/include/leveldb/env.h"

namespace growser_storage_crypto {

namespace {

// Names as Chromium spells them where it opens these stores.

// content: DOM Storage, per storage partition.
constexpr char kLocalStorage[] = "Local Storage";
constexpr char kLocalStorageLevelDB[] = "leveldb";
constexpr char kSessionStorage[] = "Session Storage";
// content: IndexedDB, per storage partition. First-party buckets sit in
// IndexedDB/<origin>.indexeddb.leveldb beside <origin>.indexeddb.blob, the
// others in WebStorage/<bucket id>/IndexedDB/indexeddb.{leveldb,blob}.
constexpr char kIndexedDB[] = "IndexedDB";
constexpr char kWebStorage[] = "WebStorage";
constexpr std::string_view kLevelDBSuffix = ".leveldb";
constexpr char kBlobSuffix[] = ".blob";
constexpr char kBucketLevelDB[] = "indexeddb.leveldb";
constexpr char kBucketBlob[] = "indexeddb.blob";
// content: storage partitions other than the default, Storage/ext/<id>/<name>.
constexpr char kStorage[] = "Storage";
constexpr char kExtensions[] = "ext";

// extensions: value stores, one database each.
constexpr const char* kValueStores[] = {
    "Extension State",
    "Extension Rules",
    "Extension Scripts",
};
// extensions and chrome: value stores, one database per extension or origin.
constexpr const char* kValueStoreDirs[] = {
    "Local Extension Settings", "Sync Extension Settings",
    "Local App Settings",       "Sync App Settings",
    "Managed Extension Settings", "Managed Configuration",
};
// History and the databases beside it that hold addresses.
constexpr const char* kSqlite[] = {
    "History",   "Favicons", "Top Sites",
    "Shortcuts", "Network Action Predictor",
};

std::vector<base::FilePath> Subdirectories(const base::FilePath& dir) {
  std::vector<base::FilePath> dirs;
  base::FileEnumerator children(dir, /*recursive=*/false,
                                base::FileEnumerator::DIRECTORIES);
  for (base::FilePath child = children.Next(); !child.empty();
       child = children.Next()) {
    dirs.push_back(child);
  }
  return dirs;
}

void AddLevelDB(const base::FilePath& dir, CoveredStores& stores) {
  if (base::DirectoryExists(dir)) {
    stores.leveldb.push_back(dir);
  }
}

// A database as the move left it: in place, or set aside by a move a crash
// cut short (PrepareLevelDB() puts it back). IndexedDB deletes what else it
// finds beside a bucket's database before it opens it, so the move's copy
// has to be found here, before anything opens.
bool LevelDBExists(const base::FilePath& dir) {
  return base::DirectoryExists(dir) ||
         base::DirectoryExists(dir.AddExtensionASCII(kMovedAsideSuffix));
}

// What one storage partition holds.
void AddPartition(const base::FilePath& root, CoveredStores& stores) {
  AddLevelDB(root.AppendASCII(kLocalStorage).AppendASCII(kLocalStorageLevelDB),
             stores);
  AddLevelDB(root.AppendASCII(kSessionStorage), stores);
  for (const base::FilePath& dir : Subdirectories(root.AppendASCII(kIndexedDB))) {
    std::string name = dir.BaseName().AsUTF8Unsafe();
    if (base::EndsWith(name, kMovedAsideSuffix)) {
      name.resize(name.size() - kMovedAsideSuffix.size());
      if (base::DirectoryExists(dir.DirName().AppendASCII(name))) {
        continue;  // Listed under its own name.
      }
    }
    if (base::EndsWith(name, kLevelDBSuffix)) {
      stores.indexed_db.emplace_back(
          dir.DirName().AppendASCII(name),
          dir.DirName().AppendASCII(
              name.substr(0, name.size() - kLevelDBSuffix.size()) +
              kBlobSuffix));
    }
  }
  for (const base::FilePath& bucket :
       Subdirectories(root.AppendASCII(kWebStorage))) {
    const base::FilePath dir = bucket.AppendASCII(kIndexedDB);
    if (LevelDBExists(dir.AppendASCII(kBucketLevelDB))) {
      stores.indexed_db.emplace_back(dir.AppendASCII(kBucketLevelDB),
                                     dir.AppendASCII(kBucketBlob));
    }
  }
}

std::string FormOf(const StorageCrypto& crypto) {
  if (!crypto.encrypt) {
    return "plain";
  }
  return "encrypted " + base::HexEncode(GetKeyId(*crypto.key));
}

bool PrepareProfile(const base::FilePath& profile,
                    const StorageCrypto& crypto,
                    bool discard) {
  leveldb::Env* env = leveldb::Env::Default();
  const DataKey* key = crypto.key ? &*crypto.key : nullptr;
  const CoveredStores stores = FindCoveredStores(profile);
  bool ok = true;
  for (const base::FilePath& dir : stores.leveldb) {
    ok &= PrepareLevelDB(env, dir.AsUTF8Unsafe(), key, crypto.encrypt,
                         discard) != LevelDBOpen::kInMemory;
  }
  for (const auto& [db, blobs] : stores.indexed_db) {
    ok &= PrepareIndexedDBBucket(env, db, blobs, crypto, discard);
  }
  for (const base::FilePath& db : stores.sqlite) {
    ok &= PrepareSqliteDatabase(db, crypto, discard);
  }
  return ok;
}

}  // namespace

CoveredStores::CoveredStores() = default;
CoveredStores::CoveredStores(const CoveredStores&) = default;
CoveredStores& CoveredStores::operator=(const CoveredStores&) = default;
CoveredStores::~CoveredStores() = default;

CoveredStores FindCoveredStores(const base::FilePath& profile_dir) {
  CoveredStores stores;
  AddPartition(profile_dir, stores);
  for (const base::FilePath& owner : Subdirectories(
           profile_dir.AppendASCII(kStorage).AppendASCII(kExtensions))) {
    for (const base::FilePath& partition : Subdirectories(owner)) {
      AddPartition(partition, stores);
    }
  }
  for (const char* name : kValueStores) {
    AddLevelDB(profile_dir.AppendASCII(name), stores);
  }
  for (const char* name : kValueStoreDirs) {
    for (const base::FilePath& dir :
         Subdirectories(profile_dir.AppendASCII(name))) {
      stores.leveldb.push_back(dir);
    }
  }
  for (const char* name : kSqlite) {
    const base::FilePath path = profile_dir.AppendASCII(name);
    if (base::PathExists(path)) {
      stores.sqlite.push_back(path);
    }
  }
  return stores;
}

void ConfigureValueStore(const base::FilePath& dir,
                         leveldb::Options& options,
                         std::unique_ptr<leveldb::Env>& owned) {
  const std::string name = dir.BaseName().AsUTF8Unsafe();
  const std::string parent = dir.DirName().BaseName().AsUTF8Unsafe();
  if (std::ranges::contains(kValueStores, name) ||
      std::ranges::contains(kValueStoreDirs, parent)) {
    ConfigureLevelDB(dir.AsUTF8Unsafe(), options, owned);
  }
}

void PrepareStores(const base::FilePath& user_data_dir,
                   const StorageCrypto& crypto,
                   bool discard) {
  if (crypto.encrypt && !crypto.key) {
    return;  // Nothing can move; every encrypted store waits in memory.
  }
  const std::string form = FormOf(crypto);
  for (const base::FilePath& profile : Subdirectories(user_data_dir)) {
    if (!base::PathExists(profile.AppendASCII("Preferences"))) {
      continue;
    }
    const base::FilePath marker = profile.Append(kFormFileName);
    std::string done;
    if (base::ReadFileToString(marker, &done) && done == form) {
      continue;
    }
    if (PrepareProfile(profile, crypto, discard)) {
      base::WriteFile(marker, form);
    } else {
      base::DeleteFile(marker);
    }
  }
  if (discard) {
    // Its data is gone. A key file nobody can read would keep a new key from
    // being made when the setting is turned on again.
    base::DeleteFile(user_data_dir.Append(kKeyFileName));
  }
}

}  // namespace growser_storage_crypto
