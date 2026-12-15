/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "components/os_crypt/common/keychain_password_mac.h"

#include "base/base64.h"
#include "base/command_line.h"
#include "base/rand_util.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_MAC)
#include "base/apple/bridging.h"
#include "base/apple/foundation_util.h"
#include "components/os_crypt/common/growser_keychain_migration.h"
#endif

namespace {

KeychainPassword::KeychainNameType& GetBraveServiceName();
KeychainPassword::KeychainNameType& GetBraveAccountName();

}  // namespace

#define BRAVE_GET_SERVICE_NAME return GetBraveServiceName();
#define BRAVE_GET_ACCOUNT_NAME return GetBraveAccountName();
#include <components/os_crypt/common/keychain_password_mac.mm>
#undef BRAVE_GET_SERVICE_NAME
#undef BRAVE_GET_ACCOUNT_NAME

namespace {

KeychainPassword::KeychainNameType& GetBraveServiceName() {
  base::CommandLine* command_line = base::CommandLine::ForCurrentProcess();
  if (command_line->HasSwitch("import-edge")) {
    static KeychainNameContainerType kEdgeServiceName(
        "Microsoft Edge Safe Storage");
    return *kEdgeServiceName;
  } else if (command_line->HasSwitch("import-yandex")) {
    static KeychainNameContainerType kYandexServiceName("Yandex Safe Storage");
    return *kYandexServiceName;
  } else if (command_line->HasSwitch("import-whale")) {
    static KeychainNameContainerType kWhaleServiceName("Whale Safe Storage");
    return *kWhaleServiceName;
  } else if (command_line->HasSwitch("import-chrome")) {
    static KeychainNameContainerType kChromeServiceName("Chrome Safe Storage");
    return *kChromeServiceName;
  } else if (command_line->HasSwitch("import-vivaldi")) {
    static KeychainNameContainerType kVivaldiServiceName(
        "Vivaldi Safe Storage");
    return *kVivaldiServiceName;
  } else if (command_line->HasSwitch("import-chromium") ||
             command_line->HasSwitch("import-brave")) {
    static KeychainNameContainerType kChromiumServiceName(
        "Chromium Safe Storage");
    return *kChromiumServiceName;
  } else if (command_line->HasSwitch("import-opera")) {
    static KeychainNameContainerType kOperaServiceName("Opera Safe Storage");
    return *kOperaServiceName;
  } else {
    static KeychainNameContainerType kGrowserDefaultServiceName(
        "Growser Safe Storage");
    return *kGrowserDefaultServiceName;
  }
}

KeychainPassword::KeychainNameType& GetBraveAccountName() {
  base::CommandLine* command_line = base::CommandLine::ForCurrentProcess();
  if (command_line->HasSwitch("import-edge")) {
    static KeychainNameContainerType kEdgeAccountName("Microsoft Edge");
    return *kEdgeAccountName;
  } else if (command_line->HasSwitch("import-yandex")) {
    static KeychainNameContainerType kYandexAccountName("Yandex");
    return *kYandexAccountName;
  } else if (command_line->HasSwitch("import-whale")) {
    static KeychainNameContainerType kWhaleAccountName("Whale");
    return *kWhaleAccountName;
  } else if (command_line->HasSwitch("import-chrome")) {
    static KeychainNameContainerType kChromeAccountName("Chrome");
    return *kChromeAccountName;
  } else if (command_line->HasSwitch("import-vivaldi")) {
    static KeychainNameContainerType kVivaldiAccountName("Vivaldi");
    return *kVivaldiAccountName;
  } else if (command_line->HasSwitch("import-chromium") ||
             command_line->HasSwitch("import-brave")) {
    static KeychainNameContainerType kChromiumAccountName("Chromium");
    return *kChromiumAccountName;
  } else if (command_line->HasSwitch("import-opera")) {
    static KeychainNameContainerType kOperaAccountName("Opera");
    return *kOperaAccountName;
  } else {
    static KeychainNameContainerType kGrowserDefaultAccountName("Growser");
    return *kGrowserDefaultAccountName;
  }
}

}  // namespace

#if BUILDFLAG(IS_MAC)
namespace growser::os_crypt {
namespace {

using base::apple::CFToNSPtrCast;
using base::apple::NSToCFPtrCast;

OSStatus ReadItem(KeychainV2& keychain,
                  NSDictionary* query,
                  NSDictionary** item) {
  NSMutableDictionary* lookup = [query mutableCopy];
  lookup[CFToNSPtrCast(kSecReturnData)] = @YES;
  lookup[CFToNSPtrCast(kSecReturnAttributes)] = @YES;
  lookup[CFToNSPtrCast(kSecMatchLimit)] = CFToNSPtrCast(kSecMatchLimitOne);
  base::apple::ScopedCFTypeRef<CFTypeRef> result;
  OSStatus status = keychain.ItemCopyMatching(NSToCFPtrCast(lookup),
                                              result.InitializeInto());
  if (status != errSecSuccess) {
    return status;
  }
  *item = CFToNSPtrCast(base::apple::CFCast<CFDictionaryRef>(result.get()));
  NSData* data = (*item)[CFToNSPtrCast(kSecValueData)];
  return [data isKindOfClass:NSData.class] && data.length ? errSecSuccess
                                                          : errSecDecode;
}

}  // namespace

std::string GetProtectedPassword(KeychainV2& keychain) {
  base::apple::ScopedCFTypeRef<SecTaskRef> task(SecTaskCreateFromSelf(nullptr));
  if (!task) {
    return {};
  }
  auto entitlement = keychain.TaskCopyValueForEntitlement(
      task.get(), CFSTR("com.apple.application-identifier"), nullptr);
  NSString* group =
      CFToNSPtrCast(base::apple::CFCast<CFStringRef>(entitlement.get()));
  if (!group.length) {
    OSSTATUS_LOG(ERROR, errSecMissingEntitlement) << "Missing Safe Storage app ID";
    return {};
  }

  // Specify the signed application identifier explicitly. The first group in
  // the app's entitlement array belongs to the WebAuthn authenticator.
  NSDictionary* query = @{
    CFToNSPtrCast(kSecClass) : CFToNSPtrCast(kSecClassGenericPassword),
    CFToNSPtrCast(kSecAttrService) : @"Growser Safe Storage",
    CFToNSPtrCast(kSecAttrAccount) : @"Growser",
    CFToNSPtrCast(kSecUseDataProtectionKeychain) : @YES,
    CFToNSPtrCast(kSecAttrSynchronizable) : @NO,
    CFToNSPtrCast(kSecAttrAccessGroup) : group,
  };
  NSDictionary* item = nil;
  OSStatus status = ReadItem(keychain, query, &item);
  if (status == errSecItemNotFound) {
    NSDictionary* legacy_query = @{
      CFToNSPtrCast(kSecClass) : CFToNSPtrCast(kSecClassGenericPassword),
      CFToNSPtrCast(kSecAttrService) : @"Growser Safe Storage",
      CFToNSPtrCast(kSecAttrAccount) : @"Growser",
      CFToNSPtrCast(kSecUseDataProtectionKeychain) : @NO,
      CFToNSPtrCast(kSecReturnPersistentRef) : @YES,
    };
    NSDictionary* legacy = nil;
    status = ReadItem(keychain, legacy_query, &legacy);
    NSMutableDictionary* add = [query mutableCopy];
    add[CFToNSPtrCast(kSecAttrAccessible)] =
        CFToNSPtrCast(kSecAttrAccessibleWhenUnlockedThisDeviceOnly);
    if (status == errSecSuccess) {
      NSData* ref = legacy[CFToNSPtrCast(kSecValuePersistentRef)];
      if (![ref isKindOfClass:NSData.class] || !ref.length) {
        return {};
      }
      // Retain the exact source reference until cleanup completes. This also
      // lets a launch interrupted after SecItemAdd resume safely.
      add[CFToNSPtrCast(kSecAttrGeneric)] = ref;
      add[CFToNSPtrCast(kSecValueData)] = legacy[CFToNSPtrCast(kSecValueData)];
    } else if (status == errSecItemNotFound) {
      const auto random = base::Base64Encode(base::RandBytesAsVector(16));
      add[CFToNSPtrCast(kSecValueData)] =
          [NSData dataWithBytes:random.data() length:random.size()];
    } else {
      OSSTATUS_LOG(ERROR, status) << "Legacy Safe Storage lookup failed";
      return {};
    }
    status = keychain.ItemAdd(NSToCFPtrCast(add), nullptr);
    if (status != errSecSuccess && status != errSecDuplicateItem) {
      OSSTATUS_LOG(ERROR, status) << "Protected Safe Storage creation failed";
      return {};
    }
    const bool created = status == errSecSuccess;
    status = ReadItem(keychain, query, &item);
    if (status != errSecSuccess ||
        (created && ![item[CFToNSPtrCast(kSecValueData)]
                         isEqual:add[CFToNSPtrCast(kSecValueData)]])) {
      return {};
    }
  } else if (status != errSecSuccess) {
    OSSTATUS_LOG(ERROR, status) << "Protected Safe Storage lookup failed";
    return {};
  }

  NSData* secret = item[CFToNSPtrCast(kSecValueData)];
  NSData* ref = item[CFToNSPtrCast(kSecAttrGeneric)];
  // Once verified, the protected secret is authoritative. A denied cleanup
  // must not lock the profile out. Retain the marker to retry on next launch.
  if ([ref isKindOfClass:NSData.class] && ref.length) {
    NSDictionary* source = @{
      CFToNSPtrCast(kSecValuePersistentRef) : ref,
      CFToNSPtrCast(kSecUseDataProtectionKeychain) : @NO,
    };
    NSDictionary* previous = nil;
    status = ReadItem(keychain, source, &previous);
    if (status == errSecSuccess &&
        [secret isEqual:previous[CFToNSPtrCast(kSecValueData)]]) {
      status = keychain.ItemDelete(NSToCFPtrCast(source));
    }
    // A replacement with a different value belongs to another writer.
    // Forget its reference without deleting it.
    if (status == errSecSuccess || status == errSecItemNotFound) {
      NSDictionary* clear = @{CFToNSPtrCast(kSecAttrGeneric) : [NSData data]};
      status = keychain.ItemUpdate(NSToCFPtrCast(query), NSToCFPtrCast(clear));
    }
    if (status != errSecSuccess) {
      OSSTATUS_LOG(WARNING, status) << "Safe Storage cleanup pending";
    }
  }
  return std::string(static_cast<const char*>(secret.bytes), secret.length);
}

}  // namespace growser::os_crypt
#endif  // BUILDFLAG(IS_MAC)
