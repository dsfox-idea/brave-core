// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef COMPONENTS_OS_CRYPT_COMMON_GROWSER_KEYCHAIN_MIGRATION_H_
#define COMPONENTS_OS_CRYPT_COMMON_GROWSER_KEYCHAIN_MIGRATION_H_

#include <string>

namespace crypto::apple {
class KeychainV2;
}

namespace growser::os_crypt {

// Empty on failure, which OSCrypt treats as a temporarily unavailable key.
std::string GetProtectedPassword(crypto::apple::KeychainV2& keychain);

}  // namespace growser::os_crypt

#endif  // COMPONENTS_OS_CRYPT_COMMON_GROWSER_KEYCHAIN_MIGRATION_H_
