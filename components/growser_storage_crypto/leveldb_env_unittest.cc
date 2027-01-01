/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/leveldb_env.h"

#include <map>
#include <memory>
#include <optional>
#include <string>

#include "base/files/file.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/string_number_conversions.h"
#include "brave/components/growser_storage_crypto/ctr.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/leveldatabase/env_chromium.h"
#include "third_party/leveldatabase/src/include/leveldb/comparator.h"
#include "third_party/leveldatabase/src/include/leveldb/db.h"
#include "third_party/leveldatabase/src/include/leveldb/write_batch.h"

namespace growser_storage_crypto {

namespace {

constexpr uint64_t kHeaderSize = 40;
constexpr char kSecret[] = "secret-value-of-a-site";

using Contents = std::map<std::string, std::string>;

// Opens the database in `dir` through `env`, returns everything in it, or
// nothing when it does not open.
std::optional<Contents> ReadAll(leveldb::Env* env,
                                const base::FilePath& dir,
                                const leveldb::Comparator* comparator = nullptr) {
  leveldb_env::Options options;
  if (comparator) {
    options.comparator = comparator;
  }
  options.env = env;
  options.create_if_missing = false;
  options.paranoid_checks = true;
  std::unique_ptr<leveldb::DB> db;
  if (!leveldb_env::OpenDB(options, dir.AsUTF8Unsafe(), &db).ok()) {
    return std::nullopt;
  }
  Contents contents;
  std::unique_ptr<leveldb::Iterator> it(
      db->NewIterator(leveldb::ReadOptions()));
  for (it->SeekToFirst(); it->Valid(); it->Next()) {
    contents[it->key().ToString()] = it->value().ToString();
  }
  return contents;
}

// Writes `batches` batches of ten values each, synced one by one, and closes.
void Write(leveldb::Env* env,
           const base::FilePath& dir,
           int batches,
           const leveldb::Comparator* comparator = nullptr) {
  leveldb_env::Options options;
  if (comparator) {
    options.comparator = comparator;
  }
  options.env = env;
  options.create_if_missing = true;
  std::unique_ptr<leveldb::DB> db;
  ASSERT_TRUE(leveldb_env::OpenDB(options, dir.AsUTF8Unsafe(), &db).ok());
  leveldb::WriteOptions sync;
  sync.sync = true;
  for (int b = 0; b < batches; ++b) {
    leveldb::WriteBatch batch;
    for (int i = 0; i < 10; ++i) {
      const std::string n = base::NumberToString(b * 10 + i);
      batch.Put("key" + n, kSecret + n);
    }
    ASSERT_TRUE(db->Write(sync, &batch).ok());
  }
}

base::FilePath NewestLog(const base::FilePath& dir) {
  base::FilePath newest;
  base::FileEnumerator files(dir, false, base::FileEnumerator::FILES,
                             FILE_PATH_LITERAL("*.log"));
  for (base::FilePath f = files.Next(); !f.empty(); f = files.Next()) {
    if (newest.empty() || f.BaseName() > newest.BaseName()) {
      newest = f;
    }
  }
  return newest;
}

// Bytewise order under a name of its own, as IndexedDB's comparator has:
// leveldb refuses to open such a database with any other comparator.
class NamedComparator : public leveldb::Comparator {
 public:
  int Compare(const leveldb::Slice& a, const leveldb::Slice& b) const override {
    return leveldb::BytewiseComparator()->Compare(a, b);
  }
  const char* Name() const override { return "growser.test.comparator"; }
  void FindShortestSeparator(std::string*, const leveldb::Slice&) const override {}
  void FindShortSuccessor(std::string*) const override {}
};

// Fails every rename, as a file held open on Windows makes it.
class NoRenameEnv : public leveldb::EnvWrapper {
 public:
  NoRenameEnv() : EnvWrapper(leveldb::Env::Default()) {}
  leveldb::Status RenameFile(const std::string& from,
                             const std::string& to) override {
    return leveldb::Status::IOError(from, "rename refused");
  }
};

// Fails every delete, as a file a scanner holds or a permission makes it.
class NoRemoveEnv : public leveldb::EnvWrapper {
 public:
  NoRemoveEnv() : EnvWrapper(leveldb::Env::Default()) {}
  leveldb::Status RemoveFile(const std::string& name) override {
    return leveldb::Status::IOError(name, "delete refused");
  }
};

bool AnyFileContains(const base::FilePath& dir, std::string_view needle) {
  base::FileEnumerator files(dir, true, base::FileEnumerator::FILES);
  for (base::FilePath f = files.Next(); !f.empty(); f = files.Next()) {
    std::string bytes;
    if (base::ReadFileToString(f, &bytes) &&
        bytes.find(needle) != std::string::npos) {
      return true;
    }
  }
  return false;
}

}  // namespace

class GrowserLevelDBEnvTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    key_.fill(7);
    other_key_.fill(8);
    env_ = NewEncryptingEnv(leveldb::Env::Default(), key_);
  }

  base::FilePath Dir(std::string_view name) {
    return temp_.GetPath().AppendASCII(name);
  }

  leveldb::Env* plain() { return leveldb::Env::Default(); }

  base::ScopedTempDir temp_;
  DataKey key_;
  DataKey other_key_;
  std::unique_ptr<leveldb::Env> env_;
};

TEST_F(GrowserLevelDBEnvTest, DataSurvivesAndIsNotOnDisk) {
  const base::FilePath dir = Dir("db");
  Write(env_.get(), dir, 3);
  const auto contents = ReadAll(env_.get(), dir);
  ASSERT_TRUE(contents);
  EXPECT_EQ(30u, contents->size());
  EXPECT_EQ(std::string(kSecret) + "17", contents->at("key17"));
  EXPECT_FALSE(AnyFileContains(dir, kSecret));
  EXPECT_FALSE(AnyFileContains(dir, "key17"));
  EXPECT_FALSE(base::PathExists(dir.AppendASCII("LOG")));

  // The control: the same writes in plaintext are readable on disk.
  Write(plain(), Dir("plain"), 3);
  EXPECT_TRUE(AnyFileContains(Dir("plain"), kSecret));
}

TEST_F(GrowserLevelDBEnvTest, StateNamesWhatIsOnDisk) {
  EXPECT_EQ(LevelDBState::kAbsent,
            GetLevelDBState(plain(), Dir("db").AsUTF8Unsafe(), &key_));
  Write(env_.get(), Dir("db"), 1);
  Write(plain(), Dir("plain"), 1);
  EXPECT_EQ(LevelDBState::kEncrypted,
            GetLevelDBState(plain(), Dir("db").AsUTF8Unsafe(), &key_));
  EXPECT_EQ(LevelDBState::kOtherKey,
            GetLevelDBState(plain(), Dir("db").AsUTF8Unsafe(), &other_key_));
  EXPECT_EQ(LevelDBState::kOtherKey,
            GetLevelDBState(plain(), Dir("db").AsUTF8Unsafe(), nullptr));
  EXPECT_EQ(LevelDBState::kPlain,
            GetLevelDBState(plain(), Dir("plain").AsUTF8Unsafe(), &key_));
}

// Plaintext is never accepted, nor data under another key.
TEST_F(GrowserLevelDBEnvTest, RefusesPlaintextAndOtherKeys) {
  Write(plain(), Dir("plain"), 1);
  EXPECT_FALSE(ReadAll(env_.get(), Dir("plain")));

  Write(env_.get(), Dir("db"), 1);
  const auto other = NewEncryptingEnv(plain(), other_key_);
  EXPECT_FALSE(ReadAll(other.get(), Dir("db")));
  EXPECT_FALSE(ReadAll(plain(), Dir("db")));
  EXPECT_TRUE(ReadAll(env_.get(), Dir("db")));
}

// The torn-write test. A crash leaves the newest log cut at any byte; cut at
// every byte of its last two batches, the encrypted database must open to
// exactly what the plaintext one cut at the same place opens to.
TEST_F(GrowserLevelDBEnvTest, TornLogBehavesAsPlaintext) {
  Write(env_.get(), Dir("db"), 4);
  Write(plain(), Dir("plain"), 4);
  const base::FilePath enc_log = NewestLog(Dir("db"));
  const base::FilePath plain_log = NewestLog(Dir("plain"));
  ASSERT_FALSE(enc_log.empty());
  ASSERT_EQ(enc_log.BaseName(), plain_log.BaseName());
  const int64_t size = base::GetFileSize(plain_log).value();
  ASSERT_EQ(size + static_cast<int64_t>(kHeaderSize),
            base::GetFileSize(enc_log).value());

  // Every byte of the last batch; the cuts inside the header follow.
  int checked = 0;
  for (int64_t cut = size; cut >= size * 3 / 4; --cut) {
    for (const bool encrypted : {false, true}) {
      const base::FilePath dir =
          Dir(encrypted ? "cut-enc" : "cut-plain");
      ASSERT_TRUE(base::DeletePathRecursively(dir));
      ASSERT_TRUE(
          base::CopyDirectory(encrypted ? Dir("db") : Dir("plain"), dir, true));
      base::File log(dir.Append(plain_log.BaseName()),
                     base::File::FLAG_OPEN | base::File::FLAG_WRITE);
      ASSERT_TRUE(log.SetLength(cut + (encrypted ? kHeaderSize : 0)));
    }
    const auto want = ReadAll(plain(), Dir("cut-plain"));
    const auto got = ReadAll(env_.get(), Dir("cut-enc"));
    ASSERT_EQ(want.has_value(), got.has_value()) << "cut at " << cut;
    if (want) {
      ASSERT_EQ(*want, *got) << "cut at " << cut;
    }
    ++checked;
  }
  EXPECT_GT(checked, 100);

  for (int64_t cut = 0; cut < static_cast<int64_t>(kHeaderSize); ++cut) {
    const base::FilePath dir = Dir("cut-header");
    ASSERT_TRUE(base::DeletePathRecursively(dir));
    ASSERT_TRUE(base::CopyDirectory(Dir("db"), dir, true));
    base::File log(dir.Append(plain_log.BaseName()),
                   base::File::FLAG_OPEN | base::File::FLAG_WRITE);
    ASSERT_TRUE(log.SetLength(cut));
    log.Close();
    EXPECT_TRUE(ReadAll(env_.get(), dir)) << "header cut at " << cut;
  }
}

namespace {

// Every file under `dir`, by relative path.
std::map<std::string, std::string> Snapshot(const base::FilePath& dir) {
  std::map<std::string, std::string> files;
  base::FileEnumerator it(dir, true, base::FileEnumerator::FILES);
  for (base::FilePath f = it.Next(); !f.empty(); f = it.Next()) {
    base::FilePath relative;
    dir.AppendRelativePath(f, &relative);
    std::string bytes;
    base::ReadFileToString(f, &bytes);
    files[relative.AsUTF8Unsafe()] = bytes;
  }
  return files;
}

}  // namespace

TEST_F(GrowserLevelDBEnvTest, MigratesBothWays) {
  const base::FilePath dir = Dir("db");
  Write(plain(), dir, 3);
  const auto original = ReadAll(plain(), dir);
  ASSERT_TRUE(original);

  EXPECT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, true, /*discard=*/false));
  EXPECT_EQ(LevelDBState::kEncrypted,
            GetLevelDBState(plain(), dir.AsUTF8Unsafe(), &key_));
  EXPECT_FALSE(AnyFileContains(dir, kSecret));
  EXPECT_EQ(original, ReadAll(env_.get(), dir));
  // Opening again changes nothing.
  EXPECT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, true, /*discard=*/false));

  EXPECT_EQ(LevelDBOpen::kPlain,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, false, /*discard=*/false));
  EXPECT_EQ(LevelDBState::kPlain,
            GetLevelDBState(plain(), dir.AsUTF8Unsafe(), &key_));
  EXPECT_EQ(original, ReadAll(plain(), dir));
  EXPECT_FALSE(base::PathExists(Dir("db.growser-old")));
  EXPECT_FALSE(base::PathExists(Dir("db.growser-new")));
}

TEST_F(GrowserLevelDBEnvTest, NewDatabaseTakesTheWantedForm) {
  EXPECT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), Dir("a").AsUTF8Unsafe(), &key_, true, /*discard=*/false));
  EXPECT_EQ(LevelDBOpen::kPlain,
            PrepareLevelDB(plain(), Dir("b").AsUTF8Unsafe(), &key_, false, /*discard=*/false));
  EXPECT_EQ(LevelDBOpen::kInMemory,
            PrepareLevelDB(plain(), Dir("c").AsUTF8Unsafe(), nullptr, true, /*discard=*/false));
}

// No key: nothing on disk is touched, whichever form it is in.
TEST_F(GrowserLevelDBEnvTest, WithoutTheKeyTheDiskWaits) {
  Write(env_.get(), Dir("enc"), 2);
  Write(plain(), Dir("plain"), 2);
  const auto enc = Snapshot(Dir("enc"));
  const auto plain_files = Snapshot(Dir("plain"));

  EXPECT_EQ(LevelDBOpen::kInMemory,
            PrepareLevelDB(plain(), Dir("enc").AsUTF8Unsafe(), nullptr, true, /*discard=*/false));
  EXPECT_EQ(LevelDBOpen::kInMemory,
            PrepareLevelDB(plain(), Dir("enc").AsUTF8Unsafe(), &other_key_,
                           true, /*discard=*/false));
  EXPECT_EQ(LevelDBOpen::kInMemory,
            PrepareLevelDB(plain(), Dir("plain").AsUTF8Unsafe(), nullptr,
                           true, /*discard=*/false));
  EXPECT_EQ(enc, Snapshot(Dir("enc")));
  EXPECT_EQ(plain_files, Snapshot(Dir("plain")));
}

// Encryption off and the key gone: the data waits for its key, unless the
// setting was turned off in a run that had no key either (discard).
TEST_F(GrowserLevelDBEnvTest, OffWithoutTheKeyWaitsUnlessDiscarded) {
  Write(env_.get(), Dir("enc"), 2);
  const auto enc = Snapshot(Dir("enc"));
  EXPECT_EQ(LevelDBOpen::kInMemory,
            PrepareLevelDB(plain(), Dir("enc").AsUTF8Unsafe(), &other_key_,
                           false, /*discard=*/false));
  EXPECT_EQ(LevelDBOpen::kInMemory,
            PrepareLevelDB(plain(), Dir("enc").AsUTF8Unsafe(), nullptr, false,
                           /*discard=*/false));
  EXPECT_EQ(enc, Snapshot(Dir("enc")));

  EXPECT_EQ(LevelDBOpen::kPlain,
            PrepareLevelDB(plain(), Dir("enc").AsUTF8Unsafe(), nullptr, false,
                           /*discard=*/true));
  EXPECT_FALSE(base::PathExists(Dir("enc").AppendASCII("CURRENT")));
}

// A discarded database that left its place but could not be deleted is not
// done: the profile stays unsettled, so the next walk deletes the leftover.
TEST_F(GrowserLevelDBEnvTest, ADiscardThatCouldNotDeleteIsNotDone) {
  Write(env_.get(), Dir("enc"), 2);
  NoRemoveEnv no_remove;
  EXPECT_EQ(LevelDBOpen::kInMemory,
            PrepareLevelDB(&no_remove, Dir("enc").AsUTF8Unsafe(), nullptr,
                           false, /*discard=*/true));
  EXPECT_FALSE(base::PathExists(Dir("enc")));
  EXPECT_TRUE(base::PathExists(Dir("enc").AddExtensionASCII(kDroppedSuffix)));
  EXPECT_EQ(LevelDBOpen::kPlain,
            PrepareLevelDB(plain(), Dir("enc").AsUTF8Unsafe(), nullptr, false,
                           /*discard=*/true));
  EXPECT_FALSE(base::PathExists(Dir("enc").AddExtensionASCII(kDroppedSuffix)));
}

// The files are carried over, not the records: a database under a
// comparator of its own (IndexedDB's) moves without anyone knowing it.
TEST_F(GrowserLevelDBEnvTest, MovesADatabaseWithItsOwnComparator) {
  const NamedComparator comparator;
  const base::FilePath dir = Dir("db");
  Write(plain(), dir, 3, &comparator);
  const auto original = ReadAll(plain(), dir, &comparator);
  ASSERT_TRUE(original);

  EXPECT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, true,
                           /*discard=*/false));
  EXPECT_FALSE(AnyFileContains(dir, kSecret));
  EXPECT_EQ(original, ReadAll(env_.get(), dir, &comparator));

  EXPECT_EQ(LevelDBOpen::kPlain,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, false,
                           /*discard=*/false));
  EXPECT_EQ(original, ReadAll(plain(), dir, &comparator));
}

// A crash between the renames, and the rename that would finish it fails:
// both copies stay for the next try, and nothing new is made in their place.
TEST_F(GrowserLevelDBEnvTest, AFailedRecoveryKeepsBothCopies) {
  Write(plain(), Dir("db.growser-old"), 2);
  NoRenameEnv env;
  EXPECT_EQ(LevelDBOpen::kInMemory,
            PrepareLevelDB(&env, Dir("db").AsUTF8Unsafe(), &key_, false,
                           /*discard=*/false));
  EXPECT_FALSE(base::PathExists(Dir("db")));
  EXPECT_TRUE(base::PathExists(Dir("db.growser-old").AppendASCII("CURRENT")));
}

// A repaired database keeps what RepairDB() gave up on in lost/. The move
// leaves it behind with the old copy rather than fail on it every start.
TEST_F(GrowserLevelDBEnvTest, ARepairedDatabaseMoves) {
  const base::FilePath dir = Dir("db");
  Write(plain(), dir, 2);
  const auto original = ReadAll(plain(), dir);
  ASSERT_TRUE(base::CreateDirectory(dir.AppendASCII("lost")));
  ASSERT_TRUE(base::WriteFile(dir.AppendASCII("lost").AppendASCII("000001.log"),
                              kSecret));

  EXPECT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, true,
                           /*discard=*/false));
  EXPECT_EQ(original, ReadAll(env_.get(), dir));
  EXPECT_FALSE(AnyFileContains(dir, kSecret));
  EXPECT_FALSE(base::PathExists(Dir("db.growser-old")));
}

// A crash at each point of the swap leaves one whole database.
TEST_F(GrowserLevelDBEnvTest, InterruptedSwapRecovers) {
  Write(plain(), Dir("plain"), 2);
  const auto original = ReadAll(plain(), Dir("plain"));
  ASSERT_TRUE(base::CopyDirectory(Dir("plain"), Dir("enc"), true));
  ASSERT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), Dir("enc").AsUTF8Unsafe(), &key_, true, /*discard=*/false));

  const base::FilePath dir = Dir("db");
  const base::FilePath old_dir = Dir("db.growser-old");
  const base::FilePath new_dir = Dir("db.growser-new");
  auto reset = [&] {
    for (const auto& d : {dir, old_dir, new_dir}) {
      ASSERT_TRUE(base::DeletePathRecursively(d));
    }
  };

  // Crash during the copy: the partial copy goes, the copy starts again.
  reset();
  ASSERT_TRUE(base::CopyDirectory(Dir("plain"), dir, true));
  ASSERT_TRUE(base::CreateDirectory(new_dir));
  ASSERT_TRUE(base::WriteFile(new_dir.AppendASCII("CURRENT"), "partial"));
  EXPECT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, true, /*discard=*/false));
  EXPECT_EQ(original, ReadAll(env_.get(), dir));

  // Crash between the renames: the finished copy takes the place.
  reset();
  ASSERT_TRUE(base::CopyDirectory(Dir("plain"), old_dir, true));
  ASSERT_TRUE(base::CopyDirectory(Dir("enc"), new_dir, true));
  EXPECT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, true, /*discard=*/false));
  EXPECT_EQ(original, ReadAll(env_.get(), dir));
  EXPECT_FALSE(base::PathExists(old_dir));

  // Crash after the first rename with nothing copied: the old one returns.
  reset();
  ASSERT_TRUE(base::CopyDirectory(Dir("plain"), old_dir, true));
  EXPECT_EQ(LevelDBOpen::kPlain,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, false, /*discard=*/false));
  EXPECT_EQ(original, ReadAll(plain(), dir));

  // Crash before the old copy was removed.
  reset();
  ASSERT_TRUE(base::CopyDirectory(Dir("enc"), dir, true));
  ASSERT_TRUE(base::CopyDirectory(Dir("plain"), old_dir, true));
  EXPECT_EQ(LevelDBOpen::kEncrypted,
            PrepareLevelDB(plain(), dir.AsUTF8Unsafe(), &key_, true, /*discard=*/false));
  EXPECT_FALSE(base::PathExists(old_dir));
  EXPECT_EQ(original, ReadAll(env_.get(), dir));
}

TEST(GrowserCtrTest, AnyRangeMatchesTheWhole) {
  DataKey key;
  key.fill(3);
  Nonce nonce;
  nonce.fill(0xff);  // Every block index carries across all bytes.
  std::vector<uint8_t> whole(100, 0);
  CtrXor(key, nonce, 0, whole);
  for (const size_t start : {1u, 15u, 16u, 17u, 50u, 99u}) {
    std::vector<uint8_t> part(whole.size() - start, 0);
    CtrXor(key, nonce, start, part);
    EXPECT_EQ(base::span(whole).subspan(start), base::span(part))
        << "start " << start;
  }
  std::vector<uint8_t> back = whole;
  CtrXor(key, nonce, 0, back);
  EXPECT_EQ(std::vector<uint8_t>(100, 0), back);
}

}  // namespace growser_storage_crypto
