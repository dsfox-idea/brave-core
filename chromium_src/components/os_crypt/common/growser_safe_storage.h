/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef COMPONENTS_OS_CRYPT_COMMON_GROWSER_SAFE_STORAGE_H_
#define COMPONENTS_OS_CRYPT_COMMON_GROWSER_SAFE_STORAGE_H_

#include <Security/Security.h>

#include <optional>
#include <string>

#include "base/memory/raw_ref.h"
#include "base/types/expected.h"

namespace base {
class FilePath;
}

namespace crypto::apple {
class KeychainV2;
}

// growser#461: the Safe Storage key lives in the Data Protection Keychain,
// under an access group only Growser's signature holds. A legacy keychain item
// is guarded by an ACL that a password prompt ("Always Allow") extends to any
// program; an access group cannot be granted that way.
namespace growser::os_crypt {

// One keychain item the key can live in.
class SafeStorageKeychain {
 public:
  virtual ~SafeStorageKeychain() = default;

  // The value, or the OSStatus; errSecItemNotFound means there is none.
  virtual base::expected<std::string, OSStatus> Find() = 0;
  virtual OSStatus Add(const std::string& value) = 0;
  virtual OSStatus Delete() = 0;
};

// Where the key comes from, moving it out of the legacy keychain first.
class SafeStorage {
 public:
  SafeStorage(SafeStorageKeychain& legacy,
              SafeStorageKeychain& protected_keychain);
  SafeStorage(const SafeStorage&) = delete;
  SafeStorage& operator=(const SafeStorage&) = delete;
  ~SafeStorage();

  // The key from the protected keychain. An empty string is an error the
  // caller must not paper over with a new key (the protected item may exist
  // and be unreadable for now). nullopt hands over to the legacy path.
  std::optional<std::string> GetPassword();

  // growser#510: a legacy copy of the key is still there after GetPassword();
  // a later start deletes it.
  bool legacy_left() const { return legacy_left_; }

 private:
  std::optional<std::string> Migrate(const std::string& legacy_value);
  std::optional<std::string> Create();
  bool StoreVerified(const std::string& value);

  const raw_ref<SafeStorageKeychain> legacy_;
  const raw_ref<SafeStorageKeychain> protected_;
  bool legacy_left_ = false;
};

// The keychain-access-groups entry of the executable `keychain` answers for
// that ends in ".safe-storage", or "" for a build signed without one
// (developer builds) and for a test keychain (growser#506).
std::string SafeStorageAccessGroup(crypto::apple::KeychainV2& keychain);

// growser#510: a file in the user data directory that records the SHA-256 of
// the key its data is encrypted with. With it, a build without the access
// group (ad-hoc, unprovisioned) accepts only that key and never makes a new
// one: the key may be in the protected keychain it cannot see, and macOS
// deletes passwords that no longer decrypt. A provisioned build still makes a
// new key - there the key is gone for good (a new Mac, another team). Set by
// the browser process before the key is asked for.
void SetSafeStorageKeyMarker(const base::FilePath& marker);

// The key for Growser's own item names from `keychain`, which is the one
// KeychainPassword was given (a fake under --use-mock-keychain). nullopt for
// any other name (the importer reads other browsers' items), and with neither
// an access group nor a marker (upstream's legacy path); "" when the key
// is missing, unreadable or not this profile's, and must not be replaced.
std::optional<std::string> GetSafeStoragePassword(
    crypto::apple::KeychainV2& keychain,
    const std::string& service,
    const std::string& account);

}  // namespace growser::os_crypt

#endif  // COMPONENTS_OS_CRYPT_COMMON_GROWSER_SAFE_STORAGE_H_
