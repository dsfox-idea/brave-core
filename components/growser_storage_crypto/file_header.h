/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_FILE_HEADER_H_
#define BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_FILE_HEADER_H_

#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "brave/components/growser_storage_crypto/ctr.h"
#include "brave/components/growser_storage_crypto/storage_key.h"

namespace growser_storage_crypto {

// Every file we encrypt starts with: magic, id of the key, nonce. The rest is
// the plaintext XORed with CtrXor(key, nonce, 0).
inline constexpr std::string_view kMagic = "GrLvlDb1";
inline constexpr size_t kHeaderSize =
    kMagic.size() + sizeof(KeyId) + sizeof(Nonce);

std::string MakeHeader(const DataKey& key, const Nonce& nonce);

enum class Header { kEmpty, kOurs, kPlain, kOtherKey };

// Judges the first bytes of a file. A header that never reached the disk
// (nothing, or zeros from a crash) is an empty file, as it is for leveldb.
// On kOurs, `nonce` is the file's.
Header ParseHeader(base::span<const uint8_t> bytes,
                   const DataKey* key,
                   Nonce* nonce);

}  // namespace growser_storage_crypto

#endif  // BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_FILE_HEADER_H_
