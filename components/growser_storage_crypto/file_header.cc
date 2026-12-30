/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/file_header.h"

#include <algorithm>

#include "base/strings/string_view_util.h"

namespace growser_storage_crypto {

std::string MakeHeader(const DataKey& key, const Nonce& nonce) {
  std::string header(kMagic);
  const KeyId id = GetKeyId(key);
  header.append(id.begin(), id.end());
  header.append(nonce.begin(), nonce.end());
  return header;
}

Header ParseHeader(base::span<const uint8_t> bytes,
                   const DataKey* key,
                   Nonce* nonce) {
  const size_t n = std::min(bytes.size(), kHeaderSize);
  if (std::ranges::all_of(bytes.first(n), [](uint8_t b) { return b == 0; })) {
    return Header::kEmpty;
  }
  // A torn header: the start of ours, cut before the nonce ends.
  if (key && bytes.size() < kHeaderSize) {
    const std::string expected = MakeHeader(*key, Nonce{});
    const size_t m = std::min(bytes.size(), kMagic.size() + sizeof(KeyId));
    if (base::as_byte_span(expected).first(m) == bytes.first(m)) {
      return Header::kEmpty;
    }
  }
  if (bytes.size() < kHeaderSize ||
      base::as_string_view(bytes.first(kMagic.size())) != kMagic) {
    return Header::kPlain;
  }
  if (!key || base::span(GetKeyId(*key)) !=
                  bytes.subspan(kMagic.size(), sizeof(KeyId))) {
    return Header::kOtherKey;
  }
  base::span(*nonce).copy_from(
      bytes.subspan(kMagic.size() + sizeof(KeyId), sizeof(Nonce)));
  return Header::kOurs;
}

}  // namespace growser_storage_crypto
