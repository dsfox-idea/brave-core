/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/storage_key.h"

#include <string>
#include <vector>

#include "base/containers/span.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/strings/string_view_util.h"
#include "build/build_config.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "crypto/hmac.h"
#include "crypto/random.h"

namespace growser_storage_crypto {

namespace {

// File layout: magic, version, id of the key, the key wrapped by os_crypt.
constexpr std::string_view kMagic = "GRSK";
constexpr uint8_t kVersion = 1;
constexpr size_t kHeaderSize = kMagic.size() + 1 + sizeof(KeyId);

bool WriteKeyFile(const base::FilePath& file,
                  const DataKey& key,
                  base::span<const uint8_t> wrapped) {
  std::string contents(kMagic);
  contents.push_back(static_cast<char>(kVersion));
  const KeyId id = GetKeyId(key);
  contents.append(id.begin(), id.end());
  contents.append(wrapped.begin(), wrapped.end());
  return base::ImportantFileWriter::WriteFileAtomically(file, contents);
}

}  // namespace

KeyId GetKeyId(const DataKey& key) {
  const auto mac = crypto::hmac::SignSha256(
      key, base::as_byte_span(std::string_view("growser storage key id")));
  KeyId id;
  base::span(id).copy_from(base::span(mac).first<sizeof(KeyId)>());
  return id;
}

std::optional<DataKey> LoadKey(const base::FilePath& file,
                               const os_crypt_async::Encryptor& encryptor,
                               bool create) {
  std::string contents;
  if (!base::ReadFileToString(file, &contents)) {
    if (!create || base::PathExists(file)) {
      return std::nullopt;
    }
    DataKey key;
    crypto::RandBytes(key);
    const std::optional<std::vector<uint8_t>> wrapped =
        encryptor.EncryptString(std::string(key.begin(), key.end()));
    if (!wrapped || !WriteKeyFile(file, key, *wrapped)) {
      return std::nullopt;
    }
    return key;
  }

  const auto bytes = base::as_byte_span(contents);
  if (bytes.size() <= kHeaderSize ||
      !std::string_view(contents).starts_with(kMagic) ||
      bytes[kMagic.size()] != kVersion) {
    return std::nullopt;
  }
  os_crypt_async::Encryptor::DecryptFlags flags;
  const std::optional<std::string> unwrapped =
      encryptor.DecryptData(bytes.subspan(kHeaderSize), &flags);
  DataKey key;
  if (!unwrapped || unwrapped->size() != key.size()) {
    return std::nullopt;
  }
  base::span(key).copy_from(base::as_byte_span(*unwrapped));
  // os_crypt on macOS and Linux is unauthenticated CBC: a wrong OS key can
  // still unwrap to 32 bytes. The id tells.
  if (base::span(GetKeyId(key)) !=
      bytes.subspan(kMagic.size() + 1, sizeof(KeyId))) {
    return std::nullopt;
  }
  if (flags.should_reencrypt) {
    if (const auto rewrapped = encryptor.EncryptString(*unwrapped)) {
      WriteKeyFile(file, key, *rewrapped);
    }
  }
  return key;
}

bool IsFixedKeyCiphertext(base::span<const uint8_t> ciphertext) {
  return std::string_view(base::as_string_view(ciphertext)).starts_with("v10");
}

bool ProtectsAtRest(const os_crypt_async::Encryptor& encryptor) {
  if (!encryptor.IsEncryptionAvailable()) {
    return false;
  }
#if BUILDFLAG(IS_LINUX)
  const auto probe = encryptor.EncryptString("growser");
  return probe && !IsFixedKeyCiphertext(*probe);
#else
  return true;
#endif
}

}  // namespace growser_storage_crypto
