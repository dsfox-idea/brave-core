/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_STORAGE_KEY_H_
#define BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_STORAGE_KEY_H_

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "base/component_export.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"

namespace os_crypt_async {
class Encryptor;
}  // namespace os_crypt_async

namespace growser_storage_crypto {

// The key that encrypts site data and history (growser#502). One per user
// data directory; it never leaves memory unwrapped.
using DataKey = std::array<uint8_t, 32>;

// Names a key without revealing it. Stores record the id of the key they were
// encrypted with, so a different key is never used to read them.
using KeyId = std::array<uint8_t, 16>;

inline constexpr base::FilePath::CharType kKeyFileName[] =
    FILE_PATH_LITERAL("Growser Storage Key");

COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
KeyId GetKeyId(const DataKey& key);

// Reads the data key from `file`, unwrapping it with the OS key behind
// `encryptor`. When there is no file and `create` is true, makes a new key and
// writes it. Returns nothing when the key cannot be had: the OS key is
// unavailable or lost, or the file is damaged. The file is never replaced in
// that case - the data it protects waits for the key to come back.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
std::optional<DataKey> LoadKey(const base::FilePath& file,
                               const os_crypt_async::Encryptor& encryptor,
                               bool create);

// Whether `encryptor` keeps data secret from someone who copies the profile.
// Linux without a keyring encrypts with a fixed, public key ("v10").
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
bool ProtectsAtRest(const os_crypt_async::Encryptor& encryptor);

// The check behind ProtectsAtRest() on Linux, on one ciphertext.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
bool IsFixedKeyCiphertext(base::span<const uint8_t> ciphertext);

}  // namespace growser_storage_crypto

#endif  // BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_STORAGE_KEY_H_
