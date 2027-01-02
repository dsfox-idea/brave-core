/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/ctr.h"

#include <vector>

#include "crypto/aes_ctr.h"
#include "crypto/random.h"

namespace growser_storage_crypto {

namespace {
constexpr size_t kBlock = 16;
}  // namespace

Nonce NewNonce() {
  Nonce nonce;
  crypto::RandBytes(nonce);
  return nonce;
}

void CtrXor(const DataKey& key,
            const Nonce& nonce,
            uint64_t offset,
            base::span<uint8_t> data) {
  if (data.empty()) {
    return;
  }
  // The counter is the nonce read as a 128-bit big-endian number, plus the
  // index of the block `offset` falls in.
  Nonce counter = nonce;
  uint64_t add = offset / kBlock;
  for (size_t i = kBlock; i-- > 0 && add;) {
    const uint64_t sum = counter[i] + (add & 0xff);
    counter[i] = static_cast<uint8_t>(sum);
    add = (add >> 8) + (sum >> 8);
  }
  const size_t skip = offset % kBlock;
  std::vector<uint8_t> in(skip + data.size());
  base::span(in).subspan(skip).copy_from(data);
  std::vector<uint8_t> out(in.size());
  crypto::aes_ctr::Encrypt(key, counter, in, out);
  data.copy_from(base::span(out).subspan(skip));
}

}  // namespace growser_storage_crypto
