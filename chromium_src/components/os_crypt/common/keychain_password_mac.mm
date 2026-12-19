/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "components/os_crypt/common/keychain_password_mac.h"

#include <Security/Security.h>

#include <optional>
#include <string>
#include <utility>

#include "base/apple/bridging.h"
#include "base/apple/foundation_util.h"
#include "base/apple/osstatus_logging.h"
#include "base/apple/scoped_cftyperef.h"
#include "base/base64.h"
#include "base/command_line.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "base/strings/sys_string_conversions.h"
#include "base/types/expected.h"
#include "build/build_config.h"
#include "components/os_crypt/common/growser_keychain_migration.h"
#include "components/os_crypt/common/growser_safe_storage.h"

namespace {

KeychainPassword::KeychainNameType& GetBraveServiceName();
KeychainPassword::KeychainNameType& GetBraveAccountName();

}  // namespace

namespace growser::os_crypt {

namespace {

// Raw Sec query helpers. KeychainV2 (used by the included base file) does not
// expose "add this exact value", which is what migrating the pre-rebrand key
// needs, so these go straight to the SecItem API.

CFMutableDictionaryRef BaseItemQuery(const std::string& service,
                                     const std::string& account) {
  CFMutableDictionaryRef query = CFDictionaryCreateMutable(
      kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  CFDictionaryAddValue(query, kSecClass, kSecClassGenericPassword);
  base::apple::ScopedCFTypeRef<CFStringRef> service_ref(
      base::SysUTF8ToCFStringRef(service));
  base::apple::ScopedCFTypeRef<CFStringRef> account_ref(
      base::SysUTF8ToCFStringRef(account));
  CFDictionaryAddValue(query, kSecAttrService, service_ref.get());
  CFDictionaryAddValue(query, kSecAttrAccount, account_ref.get());
  return query;
}

}  // namespace

bool HasKeychainItem(const std::string& service, const std::string& account) {
  base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> query(
      BaseItemQuery(service, account));
  CFDictionaryAddValue(query.get(), kSecMatchLimit, kSecMatchLimitOne);
  base::apple::ScopedCFTypeRef<CFTypeRef> result;
  OSStatus status = SecItemCopyMatching(query.get(), result.InitializeInto());
  return status == errSecSuccess;
}

std::optional<std::string> FindKeychainItemValue(
    const std::string& service, const std::string& account) {
  base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> query(
      BaseItemQuery(service, account));
  CFDictionaryAddValue(query.get(), kSecReturnData, kCFBooleanTrue);
  CFDictionaryAddValue(query.get(), kSecMatchLimit, kSecMatchLimitOne);
  // SecItemCopyMatching hands the value back as a CFTypeRef. CFCast is a
  // NON-retaining cast (base/apple/foundation_util.h): `result` stays the
  // owner, and wrapping the cast pointer in a ScopedCFTypeRef would
  // double-release it - the crash the first built binary took at startup.
  base::apple::ScopedCFTypeRef<CFTypeRef> result;
  OSStatus status = SecItemCopyMatching(query.get(), result.InitializeInto());
  if (status != errSecSuccess) {
    return std::nullopt;
  }
  CFDataRef data = base::apple::CFCast<CFDataRef>(result.get());
  if (!data) {
    return std::nullopt;
  }
  return std::string(
      reinterpret_cast<const char*>(CFDataGetBytePtr(data)),
      CFDataGetLength(data));
}

bool AddKeychainItemWithValue(const std::string& service,
                              const std::string& account,
                              const std::string& value) {
  base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> item(
      BaseItemQuery(service, account));
  base::apple::ScopedCFTypeRef<CFDataRef> value_ref(CFDataCreate(
      kCFAllocatorDefault,
      reinterpret_cast<const UInt8*>(value.data()), value.size()));
  CFDictionaryAddValue(item.get(), kSecValueData, value_ref.get());
  OSStatus status = SecItemAdd(item.get(), nullptr);
  if (status != errSecSuccess) {
    OSSTATUS_LOG(ERROR, status) << "growser keychain migration add failed";
  }
  return status == errSecSuccess;
}

namespace {
// growser#461, defined below.
bool ProtectedKeyMayExist();
}  // namespace

bool MigrateKeychainItemForTest(const std::string& legacy_service,
                                const std::string& legacy_account,
                                const std::string& service,
                                const std::string& account) {
  if (HasKeychainItem(service, account)) {
    return false;
  }
  auto legacy = FindKeychainItemValue(legacy_service, legacy_account);
  if (!legacy) {
    return false;
  }
  return AddKeychainItemWithValue(service, account, *legacy);
}

void MigrateLegacyBraveKeychainItem() {
  // C++11 magic statics: exactly once per process, lazily, thread-safe.
  static const bool migrated = [] {
    // The pre-rebrand item names. The migration read of the legacy item is
    // the ONE macOS access prompt a user may see (the item was created under
    // a Brave code signature); after it no Brave identity remains anywhere
    // in the keychain. Every failure simply leaves the base behavior in
    // place: it mints a fresh random key under the Growser name.
    // growser#461: once the key is in the protected keychain there is no
    // legacy Growser item to fill, and refilling it would bring back the
    // exposure that move closed.
    if (!ProtectedKeyMayExist()) {
      MigrateKeychainItemForTest("Brave Safe Storage", "Brave",
                                 "Growser Safe Storage", "Growser");
    }
    return true;
  }();
  (void)migrated;
}

// growser#461 -----------------------------------------------------------------

namespace {

constexpr char kGrowserService[] = "Growser Safe Storage";
constexpr char kGrowserAccount[] = "Growser";

// A generic-password item; `access_group` empty means the legacy keychain,
// otherwise the Data Protection Keychain under that group.
class SecItemKeychain : public SafeStorageKeychain {
 public:
  SecItemKeychain(std::string service,
                  std::string account,
                  std::string access_group)
      : service_(std::move(service)),
        account_(std::move(account)),
        access_group_(std::move(access_group)) {}

  base::expected<std::string, OSStatus> Find() override {
    base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> query = Query();
    CFDictionaryAddValue(query.get(), kSecReturnData, kCFBooleanTrue);
    CFDictionaryAddValue(query.get(), kSecMatchLimit, kSecMatchLimitOne);
    base::apple::ScopedCFTypeRef<CFTypeRef> result;
    OSStatus status = SecItemCopyMatching(query.get(), result.InitializeInto());
    if (status != errSecSuccess) {
      return base::unexpected(status);
    }
    CFDataRef data = base::apple::CFCast<CFDataRef>(result.get());
    if (!data) {
      return base::unexpected(errSecDecode);
    }
    return std::string(reinterpret_cast<const char*>(CFDataGetBytePtr(data)),
                       CFDataGetLength(data));
  }

  OSStatus Add(const std::string& value) override {
    base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> item = Query();
    base::apple::ScopedCFTypeRef<CFDataRef> data(CFDataCreate(
        kCFAllocatorDefault, reinterpret_cast<const UInt8*>(value.data()),
        value.size()));
    CFDictionaryAddValue(item.get(), kSecValueData, data.get());
    if (!access_group_.empty()) {
      // Readable after the first unlock, as the login keychain item was: a
      // browser started while the screen is locked still finds its key.
      CFDictionaryAddValue(item.get(), kSecAttrAccessible,
                           kSecAttrAccessibleAfterFirstUnlock);
    }
    return SecItemAdd(item.get(), nullptr);
  }

  OSStatus Delete() override { return SecItemDelete(Query().get()); }

 private:
  base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> Query() const {
    base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> query(
        BaseItemQuery(service_, account_));
    if (!access_group_.empty()) {
      CFDictionaryAddValue(query.get(), kSecUseDataProtectionKeychain,
                           kCFBooleanTrue);
      base::apple::ScopedCFTypeRef<CFStringRef> group(
          base::SysUTF8ToCFStringRef(access_group_));
      CFDictionaryAddValue(query.get(), kSecAttrAccessGroup, group.get());
    }
    return query;
  }

  const std::string service_;
  const std::string account_;
  const std::string access_group_;
};

const std::string& AccessGroup() {
  static const base::NoDestructor<std::string> group(SafeStorageAccessGroup());
  return *group;
}

// True unless the protected keychain says for certain it has no key: an
// unreadable item may still be there.
bool ProtectedKeyMayExist() {
  if (AccessGroup().empty()) {
    return false;
  }
  SecItemKeychain keychain(kGrowserService, kGrowserAccount, AccessGroup());
  base::expected<std::string, OSStatus> key = keychain.Find();
  return key.has_value() || key.error() != errSecItemNotFound;
}

}  // namespace

SafeStorage::SafeStorage(SafeStorageKeychain& legacy,
                         SafeStorageKeychain& protected_keychain)
    : legacy_(legacy), protected_(protected_keychain) {}

SafeStorage::~SafeStorage() = default;

std::optional<std::string> SafeStorage::GetPassword() {
  base::expected<std::string, OSStatus> key = protected_->Find();
  if (key.has_value()) {
    // A legacy copy left by an earlier start whose delete failed.
    legacy_->Delete();
    return *key;
  }
  if (key.error() != errSecItemNotFound) {
    // The item may exist and be unreadable for now; a new key here would
    // orphan every cookie and password encrypted with it.
    LOG(ERROR) << "growser#461: protected keychain read failed: "
               << key.error();
    return std::string();
  }
  base::expected<std::string, OSStatus> legacy = legacy_->Find();
  if (legacy.has_value()) {
    return Migrate(*legacy);
  }
  if (legacy.error() != errSecItemNotFound) {
    LOG(ERROR) << "growser#461: legacy keychain read failed: "
               << legacy.error();
    return std::nullopt;
  }
  return Create();
}

std::optional<std::string> SafeStorage::Migrate(
    const std::string& legacy_value) {
  if (!StoreVerified(legacy_value)) {
    // The legacy item stays the key; the next start tries again.
    return legacy_value;
  }
  OSStatus status = legacy_->Delete();
  if (status != errSecSuccess) {
    LOG(WARNING) << "growser#461: legacy item not deleted: " << status;
  }
  return legacy_value;
}

std::optional<std::string> SafeStorage::Create() {
  // The recipe of upstream's AddRandomPasswordToKeychain: 128 random bits.
  std::string key = base::Base64Encode(base::RandBytesAsVector(128 / 8));
  if (!StoreVerified(key)) {
    return std::nullopt;
  }
  return key;
}

bool SafeStorage::StoreVerified(const std::string& value) {
  OSStatus status = protected_->Add(value);
  if (status != errSecSuccess) {
    LOG(WARNING) << "growser#461: protected keychain add failed: " << status;
    return false;
  }
  base::expected<std::string, OSStatus> stored = protected_->Find();
  if (stored.has_value() && *stored == value) {
    return true;
  }
  LOG(WARNING) << "growser#461: protected keychain item did not read back";
  protected_->Delete();
  return false;
}

std::string SafeStorageAccessGroup() {
#if BUILDFLAG(IS_IOS)
  // growser#476: SecTask is macOS-only, and iOS has no legacy keychain to
  // move the key out of, so iOS keeps the upstream path.
  return std::string();
#else
  constexpr char kAccessGroupSuffix[] = ".safe-storage";
  base::apple::ScopedCFTypeRef<SecTaskRef> task(SecTaskCreateFromSelf(nullptr));
  if (!task) {
    return std::string();
  }
  base::apple::ScopedCFTypeRef<CFTypeRef> groups(SecTaskCopyValueForEntitlement(
      task.get(), CFSTR("keychain-access-groups"), nullptr));
  NSArray* list = base::apple::CFToNSPtrCast(
      base::apple::CFCast<CFArrayRef>(groups.get()));
  for (id group in list) {
    NSString* name = base::apple::ObjCCast<NSString>(group);
    if ([name hasSuffix:@(kAccessGroupSuffix)]) {
      return base::SysNSStringToUTF8(name);
    }
  }
  return std::string();
#endif  // BUILDFLAG(IS_IOS)
}

std::optional<std::string> GetSafeStoragePassword(const std::string& service,
                                                  const std::string& account) {
  if (service != kGrowserService || account != kGrowserAccount) {
    return std::nullopt;
  }
  if (AccessGroup().empty()) {
    return std::nullopt;
  }
  SecItemKeychain legacy(service, account, std::string());
  SecItemKeychain protected_keychain(service, account, AccessGroup());
  return SafeStorage(legacy, protected_keychain).GetPassword();
}

}  // namespace growser::os_crypt

#define BRAVE_GET_SERVICE_NAME return GetBraveServiceName();
#define BRAVE_GET_ACCOUNT_NAME return GetBraveAccountName();
// growser#461: Growser's own key comes from the Data Protection Keychain.
#define GROWSER_GET_PASSWORD                         \
  if (std::optional<std::string> growser_key =       \
          growser::os_crypt::GetSafeStoragePassword( \
              std::string(GetServiceName()),         \
              std::string(GetAccountName()))) {      \
    return *growser_key;                             \
  }
#include <components/os_crypt/common/keychain_password_mac.mm>
#undef BRAVE_GET_SERVICE_NAME
#undef BRAVE_GET_ACCOUNT_NAME
#undef GROWSER_GET_PASSWORD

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
    // growser: our own keychain item, created by our code signature, so the
    // first access never has to ask the user to let a Brave-signed item go.
    // The pre-rebrand item migrates into this name once (see
    // MigrateLegacyBraveKeychainItem), keeping every value encrypted with
    // the old key readable.
    growser::os_crypt::MigrateLegacyBraveKeychainItem();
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
