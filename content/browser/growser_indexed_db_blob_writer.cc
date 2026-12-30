/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/content/browser/growser_indexed_db_blob_writer.h"

#include <string>
#include <utility>
#include <vector>

#include "base/files/file.h"
#include "base/functional/bind.h"
#include "base/task/thread_pool.h"
#include "brave/components/growser_storage_crypto/indexed_db.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "mojo/public/cpp/system/wait.h"

namespace growser {

namespace {

using storage::mojom::WriteBlobToFileResult;

// Reads the whole pipe into `path`, encrypted, on a blocking sequence.
WriteBlobToFileResult DrainToFile(mojo::ScopedDataPipeConsumerHandle pipe,
                                  const base::FilePath& path,
                                  const std::string& header,
                                  const growser_storage_crypto::BlobCipher& cipher,
                                  bool flush_on_write,
                                  std::optional<base::Time> last_modified,
                                  uint64_t expected_size) {
  base::File file(path,
                  base::File::FLAG_CREATE_ALWAYS | base::File::FLAG_WRITE);
  if (!file.IsValid()) {
    return WriteBlobToFileResult::kIOError;
  }
  if (!file.WriteAtCurrentPosAndCheck(base::as_byte_span(header))) {
    return WriteBlobToFileResult::kIOError;
  }
  uint64_t written = 0;
  std::vector<uint8_t> chunk;
  while (true) {
    base::span<const uint8_t> buffer;
    MojoResult result = pipe->BeginReadData(MOJO_BEGIN_READ_DATA_FLAG_NONE,
                                            buffer);
    if (result == MOJO_RESULT_SHOULD_WAIT) {
      result = mojo::Wait(pipe.get(), MOJO_HANDLE_SIGNAL_READABLE);
      if (result == MOJO_RESULT_OK) {
        continue;
      }
    }
    if (result == MOJO_RESULT_FAILED_PRECONDITION) {
      break;  // The writer is done and the pipe is drained.
    }
    if (result != MOJO_RESULT_OK) {
      return WriteBlobToFileResult::kError;
    }
    chunk.assign(buffer.begin(), buffer.end());
    pipe->EndReadData(buffer.size());
    cipher.Apply(written, chunk);
    if (!file.WriteAtCurrentPosAndCheck(chunk)) {
      return WriteBlobToFileResult::kIOError;
    }
    written += chunk.size();
  }
  if (written != expected_size) {
    return WriteBlobToFileResult::kInvalidBlob;
  }
  if (flush_on_write && !file.Flush()) {
    return WriteBlobToFileResult::kIOError;
  }
  if (last_modified && !file.SetTimes(*last_modified, *last_modified)) {
    return WriteBlobToFileResult::kTimestampError;
  }
  return WriteBlobToFileResult::kSuccess;
}

}  // namespace

bool MaybeWriteEncryptedBlob(
    mojo::PendingRemote<blink::mojom::Blob>& blob,
    const base::FilePath& path,
    bool flush_on_write,
    std::optional<base::Time> last_modified,
    uint64_t expected_size,
    base::OnceCallback<void(WriteBlobToFileResult)> callback) {
  std::string header;
  const std::optional<growser_storage_crypto::BlobCipher> cipher =
      growser_storage_crypto::NewBlobFile(&header);
  if (!cipher) {
    return false;
  }
  mojo::ScopedDataPipeProducerHandle producer;
  mojo::ScopedDataPipeConsumerHandle consumer;
  if (mojo::CreateDataPipe(nullptr, producer, consumer) != MOJO_RESULT_OK) {
    std::move(callback).Run(WriteBlobToFileResult::kError);
    return true;
  }
  mojo::Remote<blink::mojom::Blob> remote(std::move(blob));
  remote->ReadAll(std::move(producer), mojo::NullRemote());
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::WithBaseSyncPrimitives(),
       base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(&DrainToFile, std::move(consumer), path, header, *cipher,
                     flush_on_write, last_modified, expected_size),
      base::BindOnce(
          [](mojo::Remote<blink::mojom::Blob>,
             base::OnceCallback<void(WriteBlobToFileResult)> callback,
             WriteBlobToFileResult result) {
            std::move(callback).Run(result);
          },
          std::move(remote), std::move(callback)));
  return true;
}

}  // namespace growser
