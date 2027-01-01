/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/stores.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/strcat.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "brave/components/growser_storage_crypto/leveldb_env.h"
#include "brave/components/growser_storage_crypto/storage_key.h"
#include "sql/database.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/leveldatabase/env_chromium.h"
#include "third_party/leveldatabase/src/include/leveldb/comparator.h"
#include "third_party/leveldatabase/src/include/leveldb/db.h"

namespace growser_storage_crypto {

namespace {

constexpr char kSecret[] = "secret-of-a-site-nobody-opened";

// IndexedDB's databases carry a comparator of their own.
class NamedComparator : public leveldb::Comparator {
 public:
  int Compare(const leveldb::Slice& a, const leveldb::Slice& b) const override {
    return leveldb::BytewiseComparator()->Compare(a, b);
  }
  const char* Name() const override { return "idb_cmp1"; }
  void FindShortestSeparator(std::string*,
                             const leveldb::Slice&) const override {}
  void FindShortSuccessor(std::string*) const override {}
};

void WriteLevelDB(const base::FilePath& dir,
                  const leveldb::Comparator* comparator = nullptr) {
  ASSERT_TRUE(base::CreateDirectory(dir.DirName()));
  leveldb_env::Options options;
  if (comparator) {
    options.comparator = comparator;
  }
  options.create_if_missing = true;
  std::unique_ptr<leveldb::DB> db;
  ASSERT_TRUE(leveldb_env::OpenDB(options, dir.AsUTF8Unsafe(), &db).ok());
  ASSERT_TRUE(db->Put(leveldb::WriteOptions(), "k", kSecret).ok());
}

void WriteSqlite(const base::FilePath& path) {
  sql::Database db(sql::DatabaseOptions(), "Test");
  ASSERT_TRUE(db.Open(path));
  ASSERT_TRUE(db.Execute("CREATE TABLE t(v TEXT)"));
  ASSERT_TRUE(
      db.Execute(base::StrCat({"INSERT INTO t VALUES('", kSecret, "')"})));
}

bool Readable(const base::FilePath& path) {
  base::FileEnumerator files(path, true, base::FileEnumerator::FILES);
  std::vector<base::FilePath> all;
  if (base::DirectoryExists(path)) {
    for (base::FilePath f = files.Next(); !f.empty(); f = files.Next()) {
      all.push_back(f);
    }
  } else {
    all.push_back(path);
  }
  for (const base::FilePath& f : all) {
    std::string bytes;
    if (base::ReadFileToString(f, &bytes) &&
        bytes.find(kSecret) != std::string::npos) {
      return true;
    }
  }
  return false;
}

}  // namespace

class GrowserStoresTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    user_data_ = temp_.GetPath();
    profile_ = user_data_.AppendASCII("Default");
    ASSERT_TRUE(base::CreateDirectory(profile_));
    ASSERT_TRUE(base::WriteFile(profile_.AppendASCII("Preferences"), "{}"));
    key_.fill(4);

    covered_ = {
        P("Local Storage/leveldb"),
        P("Session Storage"),
        P("IndexedDB/https_a.example_0.indexeddb.leveldb"),
        P("IndexedDB/https_a.example_0.indexeddb.blob"),
        P("WebStorage/3/IndexedDB/indexeddb.leveldb"),
        P("WebStorage/3/IndexedDB/indexeddb.blob"),
        P("Storage/ext/abc/def/Local Storage/leveldb"),
        P("Local Extension Settings/abc"),
        P("Extension State"),
        P("History"),
        P("Favicons"),
    };
    WriteLevelDB(covered_[0]);
    WriteLevelDB(covered_[1]);
    WriteLevelDB(covered_[2], &comparator_);
    ASSERT_TRUE(base::CreateDirectory(covered_[3].AppendASCII("1")));
    ASSERT_TRUE(base::WriteFile(covered_[3].AppendASCII("1").AppendASCII("7"),
                                kSecret));
    WriteLevelDB(covered_[4], &comparator_);
    ASSERT_TRUE(base::CreateDirectory(covered_[5]));
    ASSERT_TRUE(base::WriteFile(covered_[5].AppendASCII("2"), kSecret));
    WriteLevelDB(covered_[6]);
    WriteLevelDB(covered_[7]);
    WriteLevelDB(covered_[8]);
    WriteSqlite(covered_[9]);
    WriteSqlite(covered_[10]);
    // A store storage encryption does not cover: never touched.
    uncovered_ = P("Sync Data/LevelDB");
    WriteLevelDB(uncovered_);
  }

  base::FilePath P(std::string_view relative) {
    return profile_.Append(base::FilePath::FromUTF8Unsafe(relative))
        .NormalizePathSeparators();
  }

  std::string Marker() {
    std::string form;
    base::ReadFileToString(profile_.Append(kFormFileName), &form);
    return form;
  }

  NamedComparator comparator_;
  base::ScopedTempDir temp_;
  base::FilePath user_data_, profile_, uncovered_;
  std::vector<base::FilePath> covered_;
  DataKey key_;
};

// Every covered store moves at start-up, the ones nothing opens included;
// nothing else is touched.
TEST_F(GrowserStoresTest, EveryCoveredStoreMovesAtStartUp) {
  for (const auto& path : covered_) {
    ASSERT_TRUE(Readable(path)) << path;
  }
  const CoveredStores found = FindCoveredStores(profile_);
  EXPECT_EQ(5u, found.leveldb.size());
  EXPECT_EQ(2u, found.indexed_db.size());
  EXPECT_EQ(2u, found.sqlite.size());

  EXPECT_FALSE(
      PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false));
  for (const auto& path : covered_) {
    EXPECT_FALSE(Readable(path)) << path;
  }
  EXPECT_TRUE(Readable(uncovered_));
  EXPECT_TRUE(Marker().starts_with("encrypted "));

  EXPECT_FALSE(
      PrepareStores(user_data_, StorageCrypto(false, key_), /*discard=*/false));
  for (const auto& path : covered_) {
    EXPECT_TRUE(Readable(path)) << path;
  }
  EXPECT_EQ("plain", Marker());
}

// A profile already in the form is not walked again.
TEST_F(GrowserStoresTest, AMarkedProfileIsSkipped) {
  PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false);
  const base::FilePath late = P("Local Extension Settings/late");
  WriteLevelDB(late);
  PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false);
  EXPECT_TRUE(Readable(late));

  ASSERT_TRUE(base::DeleteFile(profile_.Append(kFormFileName)));
  PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false);
  EXPECT_FALSE(Readable(late));
}

// Without its key, encrypted data stays where it is and the profile is not
// marked done - until discard, which deletes it.
TEST_F(GrowserStoresTest, KeyGoneWaitsUntilDiscarded) {
  PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false);
  const StorageCrypto off(false, std::nullopt);
  const base::FilePath key_file = user_data_.Append(kKeyFileName);
  ASSERT_TRUE(base::WriteFile(key_file, "a key this run cannot read"));

  // What the settings row warns about.
  EXPECT_TRUE(PrepareStores(user_data_, off, /*discard=*/false));
  for (const auto& path : covered_) {
    EXPECT_TRUE(base::PathExists(path)) << path;
  }
  EXPECT_EQ("", Marker());
  EXPECT_TRUE(base::PathExists(key_file));

  EXPECT_FALSE(PrepareStores(user_data_, off, /*discard=*/true));
  EXPECT_FALSE(base::PathExists(covered_[0].AppendASCII("CURRENT")));
  EXPECT_FALSE(base::PathExists(covered_[3]));
  EXPECT_FALSE(base::PathExists(covered_[9]));
  EXPECT_TRUE(Readable(uncovered_));
  EXPECT_EQ("plain", Marker());
  // The key goes with its data, so turning the setting on makes a new one.
  EXPECT_FALSE(base::PathExists(key_file));
}

// A crash between the two renames of a move leaves a bucket's database set
// aside. The walk finds it and puts it back before IndexedDB, which deletes
// whatever it finds beside a bucket's database, opens the bucket.
TEST_F(GrowserStoresTest, ABucketSetAsideByACrashIsFound) {
  const base::FilePath bucket = covered_[4];
  const base::FilePath aside = bucket.AddExtensionASCII(kMovedAsideSuffix);
  const base::FilePath legacy = covered_[2];
  const base::FilePath legacy_aside =
      legacy.AddExtensionASCII(kMovedAsideSuffix);
  const base::FilePath value_store = covered_[7];
  const base::FilePath value_store_aside =
      value_store.AddExtensionASCII(kMovedAsideSuffix);
  ASSERT_TRUE(base::Move(bucket, aside));
  ASSERT_TRUE(base::Move(legacy, legacy_aside));
  ASSERT_TRUE(base::Move(value_store, value_store_aside));
  // Stores at a fixed path: a list of their own, and one at the top.
  for (size_t i : {1u, 8u}) {
    ASSERT_TRUE(base::Move(covered_[i],
                           covered_[i].AddExtensionASCII(kMovedAsideSuffix)));
  }

  const CoveredStores found = FindCoveredStores(profile_);
  EXPECT_EQ(2u, found.indexed_db.size());
  EXPECT_EQ(1, std::ranges::count(found.leveldb, value_store));
  EXPECT_FALSE(std::ranges::contains(found.leveldb, value_store_aside));
  EXPECT_TRUE(std::ranges::contains(found.leveldb, covered_[1]));
  EXPECT_TRUE(std::ranges::contains(found.leveldb, covered_[8]));

  EXPECT_FALSE(
      PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false));
  EXPECT_NE("", Marker()) << "settled once everything is back";
  for (size_t i : {1u, 8u}) {
    EXPECT_FALSE(
        base::PathExists(covered_[i].AddExtensionASCII(kMovedAsideSuffix)));
    EXPECT_FALSE(Readable(covered_[i]));
  }
  EXPECT_FALSE(base::PathExists(aside));
  EXPECT_FALSE(base::PathExists(legacy_aside));
  EXPECT_FALSE(base::PathExists(value_store_aside));
  EXPECT_TRUE(base::PathExists(value_store.AppendASCII("CURRENT")));
  EXPECT_FALSE(Readable(value_store));
  EXPECT_TRUE(base::PathExists(bucket.AppendASCII("CURRENT")));
  EXPECT_FALSE(Readable(bucket));
  EXPECT_FALSE(Readable(legacy));
}

// What a discard left beside a database no one reopens - and a move's
// unfinished copy - is never taken for a store; the leftovers go.
TEST_F(GrowserStoresTest, LeftoversOfADiscardAreDeletedNotListed) {
  std::vector<base::FilePath> dropped;
  for (size_t i : {0u, 1u, 2u, 4u, 7u, 8u}) {
    const base::FilePath drop = covered_[i].AddExtensionASCII(kDroppedSuffix);
    WriteLevelDB(drop);
    dropped.push_back(drop);
  }
  const base::FilePath unfinished =
      covered_[7].AddExtensionASCII(kNewCopySuffix);
  WriteLevelDB(unfinished);

  const CoveredStores found = FindCoveredStores(profile_);
  for (const base::FilePath& drop : dropped) {
    SCOPED_TRACE(drop.AsUTF8Unsafe());
    EXPECT_FALSE(base::PathExists(drop));
    EXPECT_FALSE(std::ranges::contains(found.leveldb, drop));
  }
  EXPECT_FALSE(std::ranges::contains(found.leveldb, unfinished));
  EXPECT_TRUE(found.leftovers) << "the unfinished copy is still there";
  ASSERT_TRUE(base::DeletePathRecursively(unfinished));
  EXPECT_FALSE(FindCoveredStores(profile_).leftovers);
  EXPECT_EQ(2u, found.indexed_db.size());
}

// A move's new copy whose store went - its owner deleted it - with no old
// copy to go with, is deleted; with the old copy, it is what a crash left.
TEST_F(GrowserStoresTest, ANewCopyWithoutItsStoreGoes) {
  for (size_t i : {7u, 8u}) {
    const base::FilePath copy = covered_[i].AddExtensionASCII(kNewCopySuffix);
    WriteLevelDB(copy);
    ASSERT_TRUE(base::DeletePathRecursively(covered_[i]));
    EXPECT_FALSE(FindCoveredStores(profile_).leftovers);
    EXPECT_FALSE(base::PathExists(copy));
  }
  const base::FilePath copy = covered_[0].AddExtensionASCII(kNewCopySuffix);
  WriteLevelDB(copy);
  ASSERT_TRUE(base::Move(covered_[0],
                         covered_[0].AddExtensionASCII(kMovedAsideSuffix)));
  EXPECT_TRUE(FindCoveredStores(profile_).leftovers);
  EXPECT_TRUE(base::PathExists(copy));
}

// The copies Chromium keeps for a downgrade: the plaintext ones go while the
// setting is on, the encrypted ones stay.
TEST_F(GrowserStoresTest, PlainSnapshotsGoWhileTheSettingIsOn) {
  ASSERT_FALSE(
      PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false));
  const base::FilePath snapshot =
      user_data_.AppendASCII("Snapshots").AppendASCII("150.0.1.2").AppendASCII(
          "Default");
  const base::FilePath plain = snapshot.AppendASCII("History");
  const base::FilePath encrypted = snapshot.AppendASCII("Favicons");
  const base::FilePath sessions = snapshot.AppendASCII("Sessions");
  // Copied beside it, and as readable.
  const base::FilePath journal = snapshot.AppendASCII("History-journal");
  ASSERT_TRUE(base::CreateDirectory(sessions));
  WriteSqlite(plain);
  ASSERT_TRUE(base::WriteFile(journal, kSecret));
  ASSERT_TRUE(base::CopyFile(covered_[10], encrypted));
  ASSERT_TRUE(base::WriteFile(sessions.AppendASCII("Session_1"), kSecret));

  PrepareStores(user_data_, StorageCrypto(false, key_), /*discard=*/false);
  EXPECT_TRUE(Readable(plain));
  EXPECT_TRUE(Readable(journal));
  EXPECT_TRUE(Readable(sessions));

  PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false);
  EXPECT_FALSE(base::PathExists(plain));
  EXPECT_FALSE(base::PathExists(journal));
  EXPECT_FALSE(base::PathExists(sessions));
  EXPECT_TRUE(base::PathExists(encrypted));
}

// Chromium deletes the cleartext copy of the open tabs only in a profile it
// opens; the walk does it for every profile that has the encrypted copy.
TEST_F(GrowserStoresTest, CleartextSessionsGoWhereTheEncryptedCopyIs) {
  const base::FilePath clear = P("Sessions/Session_1");
  ASSERT_TRUE(base::CreateDirectory(clear.DirName()));
  ASSERT_TRUE(base::WriteFile(clear, kSecret));
  ASSERT_FALSE(
      PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false));
  EXPECT_TRUE(base::PathExists(clear)) << "the only copy of the tabs";

  const base::FilePath encrypted = P("Sessions_Encrypted/Session_1");
  ASSERT_TRUE(base::CreateDirectory(encrypted.DirName()));
  ASSERT_TRUE(base::WriteFile(encrypted, "sealed"));
  const base::Time now = base::Time::Now();
  ASSERT_TRUE(base::TouchFile(clear, now, now));
  ASSERT_TRUE(base::TouchFile(encrypted, now, now - base::Hours(1)));
  PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false);
  EXPECT_TRUE(base::PathExists(clear)) << "newer than the encrypted copy";

  ASSERT_TRUE(base::TouchFile(encrypted, now, now));
  PrepareStores(user_data_, StorageCrypto(false, key_), /*discard=*/false);
  EXPECT_TRUE(base::PathExists(clear)) << "the setting is off";
  PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false);
  EXPECT_FALSE(base::PathExists(clear));
  EXPECT_TRUE(base::PathExists(encrypted));
}

// Without the key nothing moves, but a bucket a crash set aside is still put
// back, before IndexedDB deletes whatever lies beside its database.
TEST_F(GrowserStoresTest, ASetAsideBucketComesBackWithoutTheKey) {
  ASSERT_FALSE(
      PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false));
  const base::FilePath bucket = covered_[4];
  const base::FilePath aside = bucket.AddExtensionASCII(kMovedAsideSuffix);
  ASSERT_TRUE(base::Move(bucket, aside));
  EXPECT_TRUE(PrepareStores(user_data_, StorageCrypto(true, std::nullopt),
                            /*discard=*/false));
  EXPECT_FALSE(base::PathExists(aside));
  EXPECT_TRUE(base::PathExists(bucket.AppendASCII("CURRENT")));
}

// A discard drops the blobs of a bucket a crash set aside, with its database.
TEST_F(GrowserStoresTest, ADiscardedSetAsideBucketTakesItsBlobs) {
  ASSERT_FALSE(
      PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false));
  const base::FilePath bucket = covered_[4];
  ASSERT_TRUE(base::Move(bucket, bucket.AddExtensionASCII(kMovedAsideSuffix)));
  EXPECT_FALSE(PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                             /*discard=*/true));
  EXPECT_FALSE(base::PathExists(bucket.AppendASCII("CURRENT")));
  EXPECT_FALSE(base::PathExists(covered_[5]));
}

#if BUILDFLAG(IS_WIN)
// A discard that leaves data behind - here a file Windows will not delete
// while it is open - still drops the unreadable key file, so turning the
// setting on again makes a new key; the next discard takes the rest.
TEST_F(GrowserStoresTest, ADiscardThatLeavesDataStillDropsTheKey) {
  ASSERT_FALSE(
      PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false));
  const base::FilePath key_file = user_data_.Append(kKeyFileName);
  ASSERT_TRUE(base::WriteFile(key_file, "a key this run cannot read"));
  base::File held(covered_[9], base::File::FLAG_OPEN | base::File::FLAG_READ);
  ASSERT_TRUE(held.IsValid());
  EXPECT_TRUE(PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                            /*discard=*/true));
  EXPECT_FALSE(base::PathExists(key_file));
  held.Close();
  EXPECT_FALSE(PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                             /*discard=*/true));
  EXPECT_FALSE(base::PathExists(covered_[9]));
}

// A leveldb store with a file something holds open is not dropped by half:
// it waits whole, and the next discard takes it.
TEST_F(GrowserStoresTest, AStoreWithAHeldFileStillWaits) {
  for (const base::FilePath::CharType* pattern :
       {FILE_PATH_LITERAL("CURRENT"), FILE_PATH_LITERAL("MANIFEST-*"),
        FILE_PATH_LITERAL("*.log")}) {
    SCOPED_TRACE(base::FilePath(pattern).AsUTF8Unsafe());
    if (!base::PathExists(covered_[0])) {
      WriteLevelDB(covered_[0]);
    }
    ASSERT_FALSE(PrepareStores(user_data_, StorageCrypto(true, key_),
                               /*discard=*/false));
    base::FileEnumerator files(covered_[0], /*recursive=*/false,
                               base::FileEnumerator::FILES, pattern);
    const base::FilePath path = files.Next();
    ASSERT_FALSE(path.empty());
    base::File held(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
    ASSERT_TRUE(held.IsValid());
    EXPECT_TRUE(PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                              /*discard=*/true));
    EXPECT_TRUE(base::PathExists(covered_[0].AppendASCII("CURRENT")));
    EXPECT_EQ("", Marker());
    held.Close();
    EXPECT_FALSE(PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                               /*discard=*/true));
    EXPECT_FALSE(base::PathExists(covered_[0]));
    EXPECT_FALSE(
        base::PathExists(covered_[0].AddExtensionASCII("growser-drop")));
    EXPECT_EQ("plain", Marker());
  }
}

// A database's half-made copy that would not delete keeps the profile
// unsettled until a start deletes it - also once the database itself is gone.
TEST_F(GrowserStoresTest, ADatabaseCopyThatWouldNotDeleteKeepsItUnsettled) {
  for (bool database_gone : {false, true}) {
    SCOPED_TRACE(database_gone ? "database gone" : "database there");
    const base::FilePath copy = covered_[9].AddExtensionASCII(kNewCopySuffix);
    ASSERT_TRUE(base::WriteFile(copy, kSecret));
    if (database_gone) {
      ASSERT_TRUE(base::DeleteFile(covered_[9]));
    }
    base::File held(copy, base::File::FLAG_OPEN | base::File::FLAG_READ);
    ASSERT_TRUE(held.IsValid());
    PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                  /*discard=*/false);
    EXPECT_EQ("", Marker());
    held.Close();
    PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                  /*discard=*/false);
    EXPECT_FALSE(base::PathExists(copy));
    EXPECT_EQ("plain", Marker());
    ASSERT_TRUE(base::DeleteFile(profile_.Append(kFormFileName)));
  }
}

// A copy that would not delete - a discard's, or the old one a move left -
// keeps the profile unsettled until a start deletes it.
TEST_F(GrowserStoresTest, ACopyThatWouldNotDeleteKeepsTheProfileUnsettled) {
  for (const base::FilePath& copy :
       {covered_[7].AddExtensionASCII(kDroppedSuffix),
        covered_[0].AddExtensionASCII(kMovedAsideSuffix)}) {
    SCOPED_TRACE(copy.AsUTF8Unsafe());
    WriteLevelDB(copy);
    base::File held(copy.AppendASCII("CURRENT"),
                    base::File::FLAG_OPEN | base::File::FLAG_READ);
    ASSERT_TRUE(held.IsValid());
    EXPECT_FALSE(PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                               /*discard=*/false));
    EXPECT_EQ("", Marker());
    held.Close();
    EXPECT_FALSE(PrepareStores(user_data_, StorageCrypto(false, std::nullopt),
                               /*discard=*/false));
    EXPECT_FALSE(base::PathExists(copy));
    EXPECT_EQ("plain", Marker());
    ASSERT_TRUE(base::DeleteFile(profile_.Append(kFormFileName)));
  }
}
#endif  // BUILDFLAG(IS_WIN)

// Data under a key that is gone with its file, after a new key was made:
// turning the setting off drops it, and the new key stays.
TEST_F(GrowserStoresTest, DataUnderALostKeyGoesBesideANewOne) {
  ASSERT_FALSE(
      PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false));
  DataKey other;
  other.fill(9);
  const base::FilePath key_file = user_data_.Append(kKeyFileName);
  ASSERT_TRUE(base::WriteFile(key_file, "the new key"));

  EXPECT_TRUE(
      PrepareStores(user_data_, StorageCrypto(true, other), /*discard=*/false));
  EXPECT_TRUE(base::PathExists(covered_[9]));
  EXPECT_FALSE(
      PrepareStores(user_data_, StorageCrypto(false, other), /*discard=*/true));
  EXPECT_FALSE(base::PathExists(covered_[0].AppendASCII("CURRENT")));
  EXPECT_FALSE(base::PathExists(covered_[9]));
  EXPECT_EQ("plain", Marker());
  EXPECT_TRUE(base::PathExists(key_file));
}

// A store no key would help - its CURRENT cannot be read - is not data
// waiting for a key, whatever the setting.
TEST_F(GrowserStoresTest, AnUnreadableStoreDoesNotWaitForAKey) {
  const base::FilePath broken = P("Local Extension Settings/broken");
  ASSERT_TRUE(base::CreateDirectory(broken.AppendASCII("CURRENT")));
  EXPECT_FALSE(
      PrepareStores(user_data_, StorageCrypto(false, std::nullopt), false));
  EXPECT_EQ("", Marker()) << "the move did not finish";
  EXPECT_FALSE(PrepareStores(user_data_, StorageCrypto(true, key_), false));
  EXPECT_FALSE(PrepareStores(user_data_, StorageCrypto(false, key_), false));

  // With the other stores encrypted under a key this run lacks, data waits.
  EXPECT_FALSE(PrepareStores(user_data_, StorageCrypto(true, key_), false));
  DataKey other;
  other.fill(9);
  EXPECT_TRUE(PrepareStores(user_data_, StorageCrypto(false, other), false));
  EXPECT_TRUE(
      PrepareStores(user_data_, StorageCrypto(true, std::nullopt), false));
}

// A directory without Preferences is no profile.
TEST_F(GrowserStoresTest, OnlyProfilesAreWalked) {
  ASSERT_TRUE(base::DeleteFile(profile_.AppendASCII("Preferences")));
  PrepareStores(user_data_, StorageCrypto(true, key_), /*discard=*/false);
  EXPECT_TRUE(Readable(covered_[0]));
  EXPECT_EQ("", Marker());
}

}  // namespace growser_storage_crypto
