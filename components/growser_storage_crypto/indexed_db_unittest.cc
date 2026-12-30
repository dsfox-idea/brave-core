/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/indexed_db.h"

#include <memory>
#include <string>
#include <string_view>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "brave/components/growser_storage_crypto/file_header.h"
#include "brave/components/growser_storage_crypto/leveldb_env.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/leveldatabase/env_chromium.h"
#include "third_party/leveldatabase/src/include/leveldb/comparator.h"
#include "third_party/leveldatabase/src/include/leveldb/db.h"

namespace growser_storage_crypto {

namespace {

constexpr std::string_view kBlob = "blob bytes nobody may read on disk";

// Orders keys backwards; a database made with it refuses leveldb's default.
class ReverseComparator : public leveldb::Comparator {
 public:
  int Compare(const leveldb::Slice& a, const leveldb::Slice& b) const override {
    return b.compare(a);
  }
  const char* Name() const override { return "growser.test.reverse"; }
  void FindShortestSeparator(std::string*,
                             const leveldb::Slice&) const override {}
  void FindShortSuccessor(std::string*) const override {}
};

}  // namespace

class GrowserIndexedDbTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    db_ = temp_.GetPath().AppendASCII("site.indexeddb.leveldb");
    blobs_ = temp_.GetPath().AppendASCII("site.indexeddb.blob");
    blob_ = blobs_.AppendASCII("1").AppendASCII("00").AppendASCII("1");
    ASSERT_TRUE(base::CreateDirectory(blob_.DirName()));
    ASSERT_TRUE(base::WriteFile(blob_, kBlob));
    options_.comparator = &comparator_;
    key_.fill(6);
  }
  void TearDown() override { ResetStorageCryptoForTesting(); }

  // Opens the bucket's database as IndexedDB does after PrepareIndexedDB().
  std::string PutAndGet(const std::string& value) {
    leveldb_env::Options options = options_;
    options.create_if_missing = true;
    options.env = IndexedDBEnv(leveldb::Env::Default());
    std::unique_ptr<leveldb::DB> db;
    EXPECT_TRUE(leveldb_env::OpenDB(options, db_.AsUTF8Unsafe(), &db).ok());
    if (!db) {
      return "<not open>";
    }
    if (!value.empty()) {
      EXPECT_TRUE(db->Put(leveldb::WriteOptions(), "k", value).ok());
    }
    std::string got;
    db->Get(leveldb::ReadOptions(), "k", &got);
    return got;
  }

  // The blob as IndexedDB reads it.
  std::string ReadBlob() {
    base::File file(blob_, base::File::FLAG_OPEN | base::File::FLAG_READ);
    const std::optional<BlobRead> read = ReadBlobHeader(file);
    if (!read) {
      return "<refused>";
    }
    std::string bytes;
    EXPECT_TRUE(base::ReadFileToString(blob_, &bytes));
    std::string data = bytes.substr(read->data_offset);
    if (read->cipher) {
      read->cipher->Apply(0, base::as_writable_byte_span(data));
    }
    return data;
  }

  std::string BlobOnDisk() {
    std::string bytes;
    EXPECT_TRUE(base::ReadFileToString(blob_, &bytes));
    return bytes;
  }

  bool Prepare() { return PrepareIndexedDB(options_, db_, blobs_); }

  ReverseComparator comparator_;
  leveldb_env::Options options_;
  base::ScopedTempDir temp_;
  base::FilePath db_, blobs_, blob_;
  DataKey key_;
};

// The bucket, its own comparator and its blob files, there and back.
TEST_F(GrowserIndexedDbTest, BucketFollowsTheSetting) {
  ASSERT_TRUE(Prepare());
  EXPECT_EQ("v1", PutAndGet("v1"));

  SetStorageCrypto(StorageCrypto(true, key_));
  ASSERT_TRUE(Prepare());
  EXPECT_EQ(LevelDBState::kEncrypted,
            GetLevelDBState(leveldb::Env::Default(), db_.AsUTF8Unsafe(),
                            &key_));
  EXPECT_EQ("v1", PutAndGet(""));
  EXPECT_EQ(std::string::npos, BlobOnDisk().find("nobody"));
  EXPECT_EQ(kBlob, ReadBlob());

  SetStorageCrypto(StorageCrypto(false, key_));
  ASSERT_TRUE(Prepare());
  EXPECT_EQ("v1", PutAndGet(""));
  EXPECT_EQ(kBlob, BlobOnDisk());
}

TEST_F(GrowserIndexedDbTest, NoKeyKeepsTheBucketInMemory) {
  SetStorageCrypto(StorageCrypto(true, key_));
  ASSERT_TRUE(Prepare());
  EXPECT_EQ("v1", PutAndGet("v1"));
  const std::string blob = BlobOnDisk();

  SetStorageCrypto(StorageCrypto(true, std::nullopt));
  EXPECT_FALSE(Prepare());
  EXPECT_EQ(blob, BlobOnDisk());
  EXPECT_EQ("<refused>", ReadBlob());

  SetStorageCrypto(StorageCrypto(true, key_));
  ASSERT_TRUE(Prepare());
  EXPECT_EQ("v1", PutAndGet(""));
  EXPECT_EQ(kBlob, ReadBlob());
}

// Encryption off and the key gone: the bucket waits for its key, unless the
// setting was turned off in a run that had no key either (discard).
TEST_F(GrowserIndexedDbTest, OffWithoutTheKeyWaitsUnlessDiscarded) {
  SetStorageCrypto(StorageCrypto(true, key_));
  ASSERT_TRUE(Prepare());
  EXPECT_EQ("v1", PutAndGet("v1"));
  const std::string blob = BlobOnDisk();

  const StorageCrypto off(false, std::nullopt);
  SetStorageCrypto(off);
  EXPECT_FALSE(Prepare());
  EXPECT_EQ(blob, BlobOnDisk());

  EXPECT_TRUE(PrepareIndexedDBBucket(leveldb::Env::Default(), db_, blobs_, off,
                                     /*discard=*/true));
  EXPECT_FALSE(base::PathExists(blobs_));
  EXPECT_EQ("", PutAndGet(""));
}

// A blob that cannot be moved keeps the bucket waiting for the next try,
// rather than open with that blob still readable on disk.
TEST_F(GrowserIndexedDbTest, ABlobThatCannotMoveHoldsTheBucket) {
  const base::FilePath in_the_way =
      blob_.AddExtension(FILE_PATH_LITERAL(".growser-tmp"));
  ASSERT_TRUE(base::CreateDirectory(in_the_way));
  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_FALSE(Prepare());
  EXPECT_EQ(kBlob, BlobOnDisk());

  ASSERT_TRUE(base::DeleteFile(in_the_way));
  EXPECT_TRUE(Prepare());
  EXPECT_EQ(std::string::npos, BlobOnDisk().find("nobody"));
}

// A site may store bytes that begin like our header. They are its data:
// kept as they are without encryption, and encrypted like any other with it.
TEST_F(GrowserIndexedDbTest, ASiteBlobThatLooksLikeOursIsData) {
  // Our magic, then a key id and a nonce of the site's choosing.
  const std::string site_bytes =
      std::string(kMagic) + std::string(32, 'z') + std::string(kBlob);
  ASSERT_TRUE(base::WriteFile(blob_, site_bytes));

  SetStorageCrypto(StorageCrypto());
  EXPECT_TRUE(Prepare());
  EXPECT_EQ(site_bytes, BlobOnDisk());
  EXPECT_EQ(site_bytes, ReadBlob());

  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_TRUE(Prepare());
  EXPECT_EQ(std::string::npos, BlobOnDisk().find("nobody"));
  EXPECT_EQ(site_bytes, ReadBlob());
}

// A conversion a crash cut short leaves the old file and a temporary one.
TEST_F(GrowserIndexedDbTest, CutConversionIsCleanedUp) {
  const base::FilePath temp = blob_.AddExtension(FILE_PATH_LITERAL(
      ".growser-tmp"));
  ASSERT_TRUE(base::WriteFile(temp, "half"));
  SetStorageCrypto(StorageCrypto(true, key_));
  ASSERT_TRUE(Prepare());
  EXPECT_FALSE(base::PathExists(temp));
  EXPECT_EQ(kBlob, ReadBlob());
}

}  // namespace growser_storage_crypto
