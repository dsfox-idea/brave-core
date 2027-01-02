/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_CTR_H_
#define BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_CTR_H_

#include <array>
#include <cstdint>

#include "base/component_export.h"
#include "base/containers/span.h"
#include "brave/components/growser_storage_crypto/storage_key.h"

namespace growser_storage_crypto {

using Nonce = std::array<uint8_t, 16>;

COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
Nonce NewNonce();

// XORs `data` in place with the AES-256-CTR keystream of `key` and `nonce`,
// starting at byte `offset` of that stream. Applying it twice gives the input
// back, and any byte range can be done on its own: a file encrypted this way
// keeps its length, and a torn write leaves a torn tail of the same length.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
void CtrXor(const DataKey& key,
            const Nonce& nonce,
            uint64_t offset,
            base::span<uint8_t> data);

}  // namespace growser_storage_crypto

#endif  // BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_CTR_H_
