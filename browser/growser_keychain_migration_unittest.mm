// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "components/os_crypt/common/growser_keychain_migration.h"

#include "base/apple/bridging.h"
#include "crypto/apple/keychain_v2.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser::os_crypt {
namespace {

using base::apple::CFToNSPtrCast;

// Never call Security.framework for test keys, including the deletion path.
class TestStore final : public crypto::apple::KeychainV2 {
 public:
  ~TestStore() override = default;

  base::apple::ScopedCFTypeRef<CFTypeRef> TaskCopyValueForEntitlement(
      SecTaskRef, CFStringRef name, CFErrorRef*) override {
    EXPECT_TRUE(CFEqual(name, CFSTR("com.apple.application-identifier")));
    if (!entitled) {
      return base::apple::ScopedCFTypeRef<CFTypeRef>();
    }
    return base::apple::ScopedCFTypeRef<CFTypeRef>(
        CFSTR("TEAM.org.growser.Browser"), base::scoped_policy::RETAIN);
  }

  OSStatus ItemCopyMatching(CFDictionaryRef query, CFTypeRef* result) override {
    NSDictionary* dict = CFToNSPtrCast(query);
    if ([dict[CFToNSPtrCast(kSecUseDataProtectionKeychain)] boolValue]) {
      EXPECT_TRUE([dict[CFToNSPtrCast(kSecAttrAccessGroup)]
          isEqual:@"TEAM.org.growser.Browser"]);
      if (read_error) {
        return read_error;
      }
      if (!item) {
        return errSecItemNotFound;
      }
      *result = CFBridgingRetain(item);
    } else {
      ++legacy_reads;
      if (legacy_error) {
        return legacy_error;
      }
      if (!legacy) {
        return errSecItemNotFound;
      }
      *result = CFBridgingRetain(@{
        CFToNSPtrCast(kSecValueData) : legacy,
        CFToNSPtrCast(kSecValuePersistentRef) : reference,
      });
    }
    return errSecSuccess;
  }

  OSStatus ItemAdd(CFDictionaryRef attributes, CFTypeRef*) override {
    NSDictionary* dict = CFToNSPtrCast(attributes);
    EXPECT_TRUE([dict[CFToNSPtrCast(kSecUseDataProtectionKeychain)] boolValue]);
    EXPECT_TRUE([dict[CFToNSPtrCast(kSecAttrAccessible)]
        isEqual:CFToNSPtrCast(kSecAttrAccessibleWhenUnlockedThisDeviceOnly)]);
    EXPECT_FALSE([dict[CFToNSPtrCast(kSecAttrSynchronizable)] boolValue]);
    if (concurrent_create) {
      item = [@{CFToNSPtrCast(kSecValueData) : concurrent_create} mutableCopy];
      return errSecDuplicateItem;
    }
    item = [dict mutableCopy];
    read_error = verification_error;
    return errSecSuccess;
  }

  OSStatus ItemDelete(CFDictionaryRef query) override {
    EXPECT_TRUE([CFToNSPtrCast(query)[CFToNSPtrCast(kSecValuePersistentRef)]
        isEqual:reference]);
    if (delete_error) {
      return delete_error;
    }
    legacy = nil;
    return errSecSuccess;
  }

  OSStatus ItemUpdate(CFDictionaryRef query, CFDictionaryRef attrs) override {
    EXPECT_TRUE([CFToNSPtrCast(query)[CFToNSPtrCast(kSecUseDataProtectionKeychain)]
        boolValue]);
    [item addEntriesFromDictionary:CFToNSPtrCast(attrs)];
    return errSecSuccess;
  }

  NSMutableDictionary* item = nil;
  NSData* concurrent_create = nil;
  NSData* legacy = [@"synthetic" dataUsingEncoding:NSUTF8StringEncoding];
  NSData* reference = [@"ref" dataUsingEncoding:NSUTF8StringEncoding];
  OSStatus read_error = 0;
  OSStatus verification_error = 0;
  OSStatus legacy_error = 0;
  OSStatus delete_error = 0;
  bool entitled = true;
  int legacy_reads = 0;
};

TEST(GrowserKeychainMigrationTest, MigratesAndStopsReadingLoginKeychain) {
  TestStore store;
  EXPECT_EQ("synthetic", GetProtectedPassword(store));
  EXPECT_FALSE(store.legacy);
  const int reads = store.legacy_reads;
  EXPECT_EQ("synthetic", GetProtectedPassword(store));
  EXPECT_EQ(reads, store.legacy_reads);
}

TEST(GrowserKeychainMigrationTest, FreshInstallUsesOnlyProtectedStorage) {
  TestStore store;
  store.legacy = nil;
  const auto first = GetProtectedPassword(store);
  EXPECT_EQ(24u, first.size());
  EXPECT_EQ(first, GetProtectedPassword(store));
  EXPECT_FALSE(store.legacy);
}

TEST(GrowserKeychainMigrationTest, NoFallbackOnAccessFailure) {
  TestStore store;
  store.entitled = false;
  EXPECT_TRUE(GetProtectedPassword(store).empty());
  store.entitled = true;
  store.read_error = errSecMissingEntitlement;
  EXPECT_TRUE(GetProtectedPassword(store).empty());
  EXPECT_EQ(0, store.legacy_reads);
  store.read_error = 0;
  store.legacy_error = errSecAuthFailed;
  EXPECT_TRUE(GetProtectedPassword(store).empty());
  EXPECT_FALSE(store.item);
}

TEST(GrowserKeychainMigrationTest, RetryAfterVerificationAndDeletionFailure) {
  TestStore store;
  store.verification_error = errSecInteractionNotAllowed;
  EXPECT_TRUE(GetProtectedPassword(store).empty());
  EXPECT_TRUE(store.legacy);
  store.read_error = 0;
  store.delete_error = errSecAuthFailed;
  EXPECT_EQ("synthetic", GetProtectedPassword(store));
  EXPECT_TRUE(store.legacy);
  store.delete_error = 0;
  EXPECT_EQ("synthetic", GetProtectedPassword(store));
  EXPECT_FALSE(store.legacy);
}

TEST(GrowserKeychainMigrationTest, ConcurrentCreationUsesWinningKey) {
  TestStore store;
  store.legacy = nil;
  store.concurrent_create = [@"winner" dataUsingEncoding:NSUTF8StringEncoding];
  EXPECT_EQ("winner", GetProtectedPassword(store));
}

TEST(GrowserKeychainMigrationTest, ChangedSourceIsNeverDeleted) {
  TestStore store;
  store.delete_error = errSecAuthFailed;
  EXPECT_EQ("synthetic", GetProtectedPassword(store));
  store.delete_error = 0;
  store.legacy = [@"different" dataUsingEncoding:NSUTF8StringEncoding];
  EXPECT_EQ("synthetic", GetProtectedPassword(store));
  EXPECT_TRUE(store.legacy);
}

}  // namespace
}  // namespace growser::os_crypt
