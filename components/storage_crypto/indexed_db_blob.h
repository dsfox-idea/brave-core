// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_STORAGE_CRYPTO_INDEXED_DB_BLOB_H_
#define BRAVE_COMPONENTS_STORAGE_CRYPTO_INDEXED_DB_BLOB_H_

#include <cstdint>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "brave/components/storage_crypto/storage_crypto.h"

namespace growser::storage_crypto::idb_blob {

// LevelDB blobs may be moved to SQLite directories and renamed. Authenticate
// each independently seekable block with a stable random ID and logical size.
inline constexpr size_t kBlockSize = 64 * 1024;
inline constexpr size_t kIdSize = 16;
inline constexpr std::string_view kMagic = "GIDBblob1";
inline constexpr size_t kHeaderSize = kMagic.size() + kIdSize;
inline constexpr size_t kEncodedBlockSize = kBlockSize + kOverhead;

inline std::string BlockContext(std::string_view header,
                                uint64_t size,
                                uint64_t block) {
  return base::StrCat({"indexed-db/blob/", header, "/", base::NumberToString(size),
                       "/", base::NumberToString(block)});
}

}  // namespace growser::storage_crypto::idb_blob

#endif  // BRAVE_COMPONENTS_STORAGE_CRYPTO_INDEXED_DB_BLOB_H_
