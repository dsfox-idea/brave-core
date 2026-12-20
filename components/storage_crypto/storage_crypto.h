// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_STORAGE_CRYPTO_STORAGE_CRYPTO_H_
#define BRAVE_COMPONENTS_STORAGE_CRYPTO_STORAGE_CRYPTO_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"

namespace growser::storage_crypto {

inline constexpr size_t kOverhead = 36;

bool IsEnabled();
bool IsEncrypted(std::string_view data);
std::optional<std::string> Seal(std::string_view plaintext, std::string_view aad);
std::optional<std::string> Open(std::string_view ciphertext, std::string_view aad);

// Only the Local Storage key crosses the browser-to-storage service pipe.
// An empty result means retries were exhausted. Only permit cleanup and usage queries.
using KeyReadyCallback = base::OnceCallback<void(std::vector<uint8_t>)>;
using KeyLoader = base::RepeatingCallback<std::vector<uint8_t>()>;
void WaitForLocalStorageKey(KeyReadyCallback ready);
void WaitForLocalStorageKeyForTesting(KeyReadyCallback ready, KeyLoader loader);
bool HasLocalStorageKey();
void InstallLocalStorageKey(const std::vector<uint8_t>& key);
void WarmUp();

class ScopedTestKey {
 public:
  ScopedTestKey();
  ~ScopedTestKey();
  ScopedTestKey(const ScopedTestKey&) = delete;
  ScopedTestKey& operator=(const ScopedTestKey&) = delete;
};

}  // namespace growser::storage_crypto

#endif  // BRAVE_COMPONENTS_STORAGE_CRYPTO_STORAGE_CRYPTO_H_
