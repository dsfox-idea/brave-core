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

 private:
  std::optional<std::string> Migrate(const std::string& legacy_value);
  std::optional<std::string> Create();
  bool StoreVerified(const std::string& value);

  const raw_ref<SafeStorageKeychain> legacy_;
  const raw_ref<SafeStorageKeychain> protected_;
};

// The keychain-access-groups entry of this executable that ends in
// ".safe-storage", or "" for a build signed without one (developer builds).
std::string SafeStorageAccessGroup();

// The key for Growser's own item names, from the protected keychain; nullopt
// for any other name (the importer reads other browsers' items) and for a
// build without the access group.
std::optional<std::string> GetSafeStoragePassword(const std::string& service,
                                                  const std::string& account);

}  // namespace growser::os_crypt

#endif  // COMPONENTS_OS_CRYPT_COMMON_GROWSER_SAFE_STORAGE_H_
