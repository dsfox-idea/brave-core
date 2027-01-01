/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/stores.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/files/file.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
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

// chrome: on an update, copies of some profile files are kept for a downgrade
// in Snapshots/<version>/<profile>/, byte for byte. Sessions/ holds the
// cleartext session files.
constexpr char kSnapshots[] = "Snapshots";
constexpr char kSessions[] = "Sessions";
constexpr std::string_view kPlainSqlite = "SQLite format 3";
// Copied beside each database, when they exist.
constexpr const char* kSqliteSiblings[] = {"-journal", "-wal", "-shm"};
// sessions: where Chromium writes its encrypted copy of the open tabs.
constexpr char kEncryptedSessions[] = "Sessions_Encrypted";

// Beside the store at `dir`: deletes what a discard left of it - encrypted
// under a key the user dropped, and no one may reopen the store to take it -
// and notes any copy of it still there.
void SeeLeftovers(const base::FilePath& dir, CoveredStores& stores) {
  const base::FilePath dropped = dir.AddExtensionASCII(kDroppedSuffix);
  base::DeletePathRecursively(dropped);
  stores.leftovers |=
      base::PathExists(dropped) ||
      base::PathExists(dir.AddExtensionASCII(kMovedAsideSuffix)) ||
      base::PathExists(dir.AddExtensionASCII(kNewCopySuffix));
}

// The subdirectories of `dir`, less a move's unfinished copies and a
// discard's leftovers, which are deleted; any of them there is noted.
std::vector<base::FilePath> Subdirectories(const base::FilePath& dir,
                                           CoveredStores* stores = nullptr) {
  std::vector<base::FilePath> dirs;
  base::FileEnumerator children(dir, /*recursive=*/false,
                                base::FileEnumerator::DIRECTORIES);
  for (base::FilePath child = children.Next(); !child.empty();
       child = children.Next()) {
    const std::string name = child.BaseName().AsUTF8Unsafe();
    const bool dropped = base::EndsWith(name, kDroppedSuffix);
    const bool copy = dropped || base::EndsWith(name, kNewCopySuffix) ||
                      base::EndsWith(name, kMovedAsideSuffix);
    if (stores && copy) {
      stores->leftovers |= !dropped || !base::DeletePathRecursively(child);
    }
    if (!dropped && !base::EndsWith(name, kNewCopySuffix)) {
      dirs.push_back(child);
    }
  }
  return dirs;
}

void AddLevelDB(const base::FilePath& dir, CoveredStores& stores) {
  SeeLeftovers(dir, stores);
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
  for (const base::FilePath& dir :
       Subdirectories(root.AppendASCII(kIndexedDB), &stores)) {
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
    SeeLeftovers(dir.AppendASCII(kBucketLevelDB), stores);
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
  // Not settled while a copy is left: the next start's walk takes it.
  return ok && !FindCoveredStores(profile).leftovers;
}

// Whether a store of `profile` is encrypted under a key this run does not
// have - and not merely unreadable, which no key would help.
bool WaitsForKey(const base::FilePath& profile, const StorageCrypto& crypto) {
  leveldb::Env* env = leveldb::Env::Default();
  const DataKey* key = crypto.key ? &*crypto.key : nullptr;
  const CoveredStores stores = FindCoveredStores(profile);
  auto other_key = [&](const base::FilePath& dir) {
    return GetLevelDBState(env, dir.AsUTF8Unsafe(), key) ==
           LevelDBState::kOtherKey;
  };
  return std::ranges::any_of(stores.leveldb, other_key) ||
         std::ranges::any_of(stores.indexed_db,
                             [&](const auto& db) { return other_key(db.first); }) ||
         std::ranges::any_of(stores.sqlite, [&](const base::FilePath& db) {
           return SqliteDatabaseHasOtherKey(db, crypto.key);
         });
}

bool IsPlainSqlite(const base::FilePath& path) {
  base::File file(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
  std::array<uint8_t, kPlainSqlite.size()> head = {};
  return file.IsValid() && file.Read(0, head) == head.size() &&
         base::as_string_view(head) == kPlainSqlite;
}

// The time of the newest file in `dir`; null when it has none.
base::Time Newest(const base::FilePath& dir) {
  base::Time newest;
  base::FileEnumerator files(dir, /*recursive=*/false,
                             base::FileEnumerator::FILES);
  for (base::FilePath file = files.Next(); !file.empty(); file = files.Next()) {
    newest = std::max(newest, files.GetInfo().GetLastModifiedTime());
  }
  return newest;
}

// Chromium deletes the cleartext copy of the open tabs once it has read the
// encrypted one back, which for a profile not opened again is never. Only a
// copy the encrypted one is as new as goes: the other may be all there is.
void DeleteCleartextSessions(const base::FilePath& profile) {
  const base::Time encrypted = Newest(profile.AppendASCII(kEncryptedSessions));
  if (!encrypted.is_null() &&
      encrypted >= Newest(profile.AppendASCII(kSessions))) {
    base::DeletePathRecursively(profile.AppendASCII(kSessions));
  }
}

// The copies made before the setting was on are the data it hides.
void DeletePlainSnapshots(const base::FilePath& user_data_dir) {
  for (const base::FilePath& version :
       Subdirectories(user_data_dir.AppendASCII(kSnapshots))) {
    for (const base::FilePath& profile : Subdirectories(version)) {
      for (const char* name : kSqlite) {
        const base::FilePath db = profile.AppendASCII(name);
        if (IsPlainSqlite(db)) {
          // The database last: it is what says the rest are plaintext.
          for (const char* sibling : kSqliteSiblings) {
            base::DeleteFile(profile.AppendASCII(base::StrCat({name, sibling})));
          }
          base::DeleteFile(db);
        }
      }
      base::DeletePathRecursively(profile.AppendASCII(kSessions));
    }
  }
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
         Subdirectories(profile_dir.AppendASCII(name), &stores)) {
      // A store a crash set aside is listed under its own name, once.
      std::string base_name = dir.BaseName().AsUTF8Unsafe();
      if (base::EndsWith(base_name, kMovedAsideSuffix)) {
        base_name.resize(base_name.size() - kMovedAsideSuffix.size());
        if (base::DirectoryExists(dir.DirName().AppendASCII(base_name))) {
          continue;
        }
      }
      stores.leveldb.push_back(dir.DirName().AppendASCII(base_name));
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

bool PrepareStores(const base::FilePath& user_data_dir,
                   const StorageCrypto& crypto,
                   bool discard) {
  // Without the key nothing can move; every encrypted store waits in memory.
  const bool can_move = !crypto.encrypt || crypto.key;
  if (crypto.encrypt && can_move) {
    DeletePlainSnapshots(user_data_dir);
  }
  bool waits = false;
  for (const base::FilePath& profile : Subdirectories(user_data_dir)) {
    if (!base::PathExists(profile.AppendASCII("Preferences"))) {
      continue;
    }
    if (!can_move) {
      // Nothing moves, but a store a crash set aside is put back before its
      // owner, which deletes what lies beside it, opens.
      PrepareProfile(profile, crypto, /*discard=*/false);
      waits = waits || WaitsForKey(profile, crypto);
      continue;
    }
    if (crypto.encrypt) {
      DeleteCleartextSessions(profile);
    }
    const std::string form = FormOf(crypto);
    const base::FilePath marker = profile.Append(kFormFileName);
    std::string done;
    if (base::ReadFileToString(marker, &done) && done == form) {
      continue;
    }
    if (PrepareProfile(profile, crypto, discard)) {
      base::WriteFile(marker, form);
    } else {
      base::DeleteFile(marker);
      waits = waits || WaitsForKey(profile, crypto);
    }
  }
  if (discard && !crypto.key) {
    // The user dropped its data; what could not be deleted now goes on the
    // next start. A key file nobody can read would keep a new key from being
    // made when the setting is turned on again.
    base::DeleteFile(user_data_dir.Append(kKeyFileName));
  }
  return waits;
}

}  // namespace growser_storage_crypto
