/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_CONTENT_BROWSER_GROWSER_INDEXED_DB_BLOB_WRITER_H_
#define BRAVE_CONTENT_BROWSER_GROWSER_INDEXED_DB_BLOB_WRITER_H_

#include <cstdint>
#include <optional>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/time/time.h"
#include "components/services/storage/public/mojom/blob_storage_context.mojom.h"
#include "content/common/content_export.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "third_party/blink/public/mojom/blob/blob.mojom.h"

namespace growser {

// Growser-502: an IndexedDB blob written encrypted, where upstream calls
// BlobStorageContext::WriteBlobToFile(). True when this process encrypts
// blobs and the write was taken; false leaves the blob to upstream. Exported
// for its unit test, a separate binary in component builds.
CONTENT_EXPORT bool MaybeWriteEncryptedBlob(
    mojo::PendingRemote<blink::mojom::Blob>& blob,
    const base::FilePath& path,
    bool flush_on_write,
    std::optional<base::Time> last_modified,
    uint64_t expected_size,
    base::OnceCallback<void(storage::mojom::WriteBlobToFileResult)> callback);

}  // namespace growser

#endif  // BRAVE_CONTENT_BROWSER_GROWSER_INDEXED_DB_BLOB_WRITER_H_
