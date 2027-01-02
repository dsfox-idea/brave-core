/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <limits>
#include <string>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/run_loop.h"
#include "base/test/bind.h"
#include "base/test/task_environment.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "brave/content/browser/growser_indexed_db_blob_writer.h"
#include "content/browser/indexed_db/file_stream_reader_to_data_pipe.h"
#include "mojo/public/cpp/system/data_pipe_utils.h"
#include "storage/browser/test/fake_blob.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser {

namespace {

using growser_storage_crypto::DataKey;
using growser_storage_crypto::StorageCrypto;
using storage::mojom::WriteBlobToFileResult;

constexpr char kBody[] = "a secret blob body that must not be on disk";

}  // namespace

class GrowserIndexedDbBlobTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    path_ = temp_.GetPath().AppendASCII("1");
    key_.fill(3);
  }
  void TearDown() override {
    growser_storage_crypto::ResetStorageCryptoForTesting();
  }

  // Writes kBody the way IndexedDB does; false when the write was left to
  // upstream.
  bool Write() {
    storage::FakeBlob blob("uuid");
    blob.set_body(kBody);
    mojo::PendingRemote<blink::mojom::Blob> remote = blob.Clone();
    base::RunLoop loop;
    WriteBlobToFileResult result = WriteBlobToFileResult::kError;
    if (!MaybeWriteEncryptedBlob(
            remote, path_, /*flush_on_write=*/true, std::nullopt,
            sizeof(kBody) - 1,
            base::BindLambdaForTesting([&](WriteBlobToFileResult r) {
              result = r;
              loop.Quit();
            }))) {
      return false;
    }
    loop.Run();
    EXPECT_EQ(WriteBlobToFileResult::kSuccess, result);
    return true;
  }

  // Reads the file the way IndexedDB serves a blob to a page.
  std::string Read(uint64_t offset,
                   uint64_t length,
                   net::Error* error = nullptr) {
    mojo::ScopedDataPipeProducerHandle producer;
    mojo::ScopedDataPipeConsumerHandle consumer;
    EXPECT_EQ(MOJO_RESULT_OK,
              mojo::CreateDataPipe(nullptr, producer, consumer));
    content::indexed_db::FileStreamReaderToDataPipe reader(
        path_, offset, length, std::move(producer));
    base::RunLoop loop;
    net::Error result = net::ERR_UNEXPECTED;
    reader.Start(base::BindLambdaForTesting([&](net::Error r, uint64_t) {
      result = r;
      loop.Quit();
    }));
    loop.Run();
    if (error) {
      *error = result;
    }
    std::string out;
    mojo::BlockingCopyToString(std::move(consumer), &out);
    return out;
  }

  std::string OnDisk() {
    std::string bytes;
    EXPECT_TRUE(base::ReadFileToString(path_, &bytes));
    return bytes;
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir temp_;
  base::FilePath path_;
  DataKey key_;
};

TEST_F(GrowserIndexedDbBlobTest, EncryptedOnDiskAndReadBack) {
  growser_storage_crypto::SetStorageCrypto(StorageCrypto(true, key_));
  ASSERT_TRUE(Write());
  EXPECT_EQ(std::string::npos, OnDisk().find("secret"));
  EXPECT_EQ(kBody, Read(0, std::numeric_limits<uint64_t>::max()));
  EXPECT_EQ(std::string(kBody).substr(9, 4), Read(9, 4));
}

TEST_F(GrowserIndexedDbBlobTest, OffLeavesTheWriteToUpstream) {
  growser_storage_crypto::SetStorageCrypto(StorageCrypto(false, key_));
  EXPECT_FALSE(Write());
  ASSERT_TRUE(base::WriteFile(path_, kBody));
  EXPECT_EQ(std::string(kBody).substr(2, 6), Read(2, 6));
}

TEST_F(GrowserIndexedDbBlobTest, AnotherKeyIsRefused) {
  growser_storage_crypto::SetStorageCrypto(StorageCrypto(true, key_));
  ASSERT_TRUE(Write());
  DataKey other;
  other.fill(4);
  growser_storage_crypto::SetStorageCrypto(StorageCrypto(true, other));
  net::Error error = net::OK;
  EXPECT_EQ("", Read(0, 10, &error));
  EXPECT_EQ(net::ERR_ACCESS_DENIED, error);
}

}  // namespace growser
