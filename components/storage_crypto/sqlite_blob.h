// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_STORAGE_CRYPTO_SQLITE_BLOB_H_
#define BRAVE_COMPONENTS_STORAGE_CRYPTO_SQLITE_BLOB_H_

#include <cstdint>
#include <string>
#include <string_view>

#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "brave/components/storage_crypto/storage_crypto.h"

namespace growser::storage_crypto {

// Each SQLite chunk is independently seekable. Keep the logical chunk size
// unchanged so existing offsets and metadata work for both storage formats.
inline constexpr int kBlobFrameBytes = 64 * 1024;
inline constexpr int kStoredBlobFrameBytes = kBlobFrameBytes + kOverhead;

inline int StoredBlobChunkSize(int64_t size) {
  if (!IsEnabled()) {
    return base::checked_cast<int>(size);
  }
  const int64_t frames = (size + kBlobFrameBytes - 1) / kBlobFrameBytes;
  return base::checked_cast<int>(size + frames * kOverhead);
}

inline std::string BlobFrameAAD(std::string_view scope,
                                int64_t id,
                                uint64_t length,
                                size_t chunk,
                                int frame) {
  return base::StrCat({"indexed-db/blob/sqlite/", scope, "/",
                       base::NumberToString(id), "/",
                       base::NumberToString(length), "/",
                       base::NumberToString(chunk), "/",
                       base::NumberToString(frame)});
}

}  // namespace growser::storage_crypto

#endif  // BRAVE_COMPONENTS_STORAGE_CRYPTO_SQLITE_BLOB_H_
