/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "components/os_crypt/common/keychain_password_mac.h"

#include <Security/Security.h>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/apple/bridging.h"
#include "base/apple/foundation_util.h"
#include "base/apple/scoped_cftyperef.h"
#include "base/base64.h"
#include "base/command_line.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/logging.h"
#include "base/memory/raw_ref.h"
#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/sys_string_conversions.h"
#include "base/types/expected.h"
#include "build/build_config.h"
#include "components/os_crypt/common/growser_safe_storage.h"
#include "crypto/apple/keychain_v2.h"
#include "crypto/sha2.h"

namespace {

KeychainPassword::KeychainNameType& GetBraveServiceName();
KeychainPassword::KeychainNameType& GetBraveAccountName();

}  // namespace

namespace growser::os_crypt {

namespace {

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

// growser#461 -----------------------------------------------------------------

namespace {

constexpr char kGrowserService[] = "Growser Safe Storage";
constexpr char kGrowserAccount[] = "Growser";

// A generic-password item in the keychain KeychainPassword was given (growser#506:
// a fake under --use-mock-keychain, never the real one behind its back).
// `access_group` empty means the legacy keychain, otherwise the Data Protection
// Keychain under that group.
class KeychainItem : public SafeStorageKeychain {
 public:
  KeychainItem(crypto::apple::KeychainV2& keychain,
               std::string service,
               std::string account,
               std::string access_group)
      : keychain_(keychain),
        service_(std::move(service)),
        account_(std::move(account)),
        access_group_(std::move(access_group)) {}

  base::expected<std::string, OSStatus> Find() override {
    if (access_group_.empty()) {
      // Upstream's own lookup of the legacy item.
      base::expected<std::vector<uint8_t>, OSStatus> found =
          keychain_->FindGenericPassword(service_, account_);
      if (!found.has_value()) {
        return base::unexpected(found.error());
      }
      return std::string(found->begin(), found->end());
    }
    base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> query = Query();
    CFDictionaryAddValue(query.get(), kSecReturnData, kCFBooleanTrue);
    CFDictionaryAddValue(query.get(), kSecReturnAttributes, kCFBooleanTrue);
    CFDictionaryAddValue(query.get(), kSecMatchLimit, kSecMatchLimitOne);
    base::apple::ScopedCFTypeRef<CFTypeRef> result;
    OSStatus status =
        keychain_->ItemCopyMatching(query.get(), result.InitializeInto());
    if (status != errSecSuccess) {
      return base::unexpected(status);
    }
    CFDataRef data = base::apple::GetValueFromDictionary<CFDataRef>(
        base::apple::CFCast<CFDictionaryRef>(result.get()), kSecValueData);
    if (!data) {
      return base::unexpected(errSecDecode);
    }
    return std::string(reinterpret_cast<const char*>(CFDataGetBytePtr(data)),
                       CFDataGetLength(data));
  }

  OSStatus Add(const std::string& value) override {
    if (access_group_.empty()) {
      // As upstream's AddRandomPasswordToKeychain makes it.
      return keychain_->AddGenericPassword(service_, account_,
                                           base::as_byte_span(value));
    }
    base::apple::ScopedCFTypeRef<CFMutableDictionaryRef> item = Query();
    base::apple::ScopedCFTypeRef<CFDataRef> data(CFDataCreate(
        kCFAllocatorDefault, reinterpret_cast<const UInt8*>(value.data()),
        value.size()));
    CFDictionaryAddValue(item.get(), kSecValueData, data.get());
    // Readable after the first unlock, as the login keychain item was: a
    // browser started while the screen is locked still finds its key.
    CFDictionaryAddValue(item.get(), kSecAttrAccessible,
                         kSecAttrAccessibleAfterFirstUnlock);
    return keychain_->ItemAdd(item.get(), nullptr);
  }

  OSStatus Delete() override { return keychain_->ItemDelete(Query().get()); }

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

  const raw_ref<crypto::apple::KeychainV2> keychain_;
  const std::string service_;
  const std::string account_;
  const std::string access_group_;
};

base::FilePath& KeyMarker() {
  static base::NoDestructor<base::FilePath> marker;
  return *marker;
}

// The recipe of upstream's AddRandomPasswordToKeychain: 128 random bits.
std::string NewKey() {
  return base::Base64Encode(base::RandBytesAsVector(128 / 8));
}

// What the marker records: which key this directory's data is encrypted
// with, without the key.
std::string Fingerprint(const std::string& key) {
  return base::HexEncode(crypto::SHA256HashString(key));
}

// growser#510: the legacy item of a build without the access group. With a
// recorded key, only that key is accepted and none is made: a different one
// belongs to another run on this account, and would leave the data
// undecryptable - and macOS deletes passwords that no longer decrypt.
std::string LegacyKey(SafeStorageKeychain& legacy,
                      const std::optional<std::string>& recorded) {
  base::expected<std::string, OSStatus> found = legacy.Find();
  if (found.has_value()) {
    if (recorded && *recorded != Fingerprint(*found)) {
      LOG(ERROR) << "growser#510: the legacy key is not this profile's";
      return std::string();
    }
    return *found;
  }
  if (found.error() != errSecItemNotFound) {
    LOG(ERROR) << "growser#510: legacy keychain read failed: " << found.error();
    return std::string();
  }
  if (recorded) {
    LOG(ERROR) << "growser#510: the key of this profile is missing; no new "
                  "key replaces it";
    return std::string();
  }
  std::string key = NewKey();
  OSStatus status = legacy.Add(key);
  if (status != errSecSuccess) {
    LOG(ERROR) << "growser#510: legacy keychain add failed: " << status;
    return std::string();
  }
  return key;
}

}  // namespace

SafeStorage::SafeStorage(SafeStorageKeychain& legacy,
                         SafeStorageKeychain& protected_keychain)
    : legacy_(legacy), protected_(protected_keychain) {}

SafeStorage::~SafeStorage() = default;

std::optional<std::string> SafeStorage::GetPassword() {
  base::expected<std::string, OSStatus> key = protected_->Find();
  if (key.has_value()) {
    // A legacy copy left by an earlier start whose delete failed goes. A
    // different legacy key belongs to an older Growser run on this account
    // (a downgrade, a second copy): its data needs it, so it stays
    // (growser#510).
    base::expected<std::string, OSStatus> legacy = legacy_->Find();
    if (legacy.has_value() && *legacy == *key) {
      legacy_left_ = legacy_->Delete() != errSecSuccess;
    } else if (legacy.has_value()) {
      LOG(WARNING) << "growser#510: a different legacy key is kept";
    }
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
    legacy_left_ = true;
  }
  return legacy_value;
}

std::optional<std::string> SafeStorage::Create() {
  std::string key = NewKey();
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

std::string SafeStorageAccessGroup(crypto::apple::KeychainV2& keychain) {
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
  base::apple::ScopedCFTypeRef<CFTypeRef> groups =
      keychain.TaskCopyValueForEntitlement(
          task.get(), CFSTR("keychain-access-groups"), nullptr);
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

void SetSafeStorageKeyMarker(const base::FilePath& marker) {
  KeyMarker() = marker;
}

std::optional<std::string> GetSafeStoragePassword(
    crypto::apple::KeychainV2& keychain,
    const std::string& service,
    const std::string& account) {
  if (service != kGrowserService || account != kGrowserAccount) {
    return std::nullopt;
  }
  // os_crypt::switches::kUseMockKeychain; a mock key says nothing about the
  // data in the directory, so the marker is neither read nor written.
  if (base::CommandLine::ForCurrentProcess()->HasSwitch("use-mock-keychain")) {
    return std::nullopt;
  }
  const std::string group = SafeStorageAccessGroup(keychain);
  const base::FilePath& marker = KeyMarker();
  if (group.empty() && marker.empty()) {
    // No access group and no user data directory to answer for (a test
    // keychain, another process, iOS): upstream's legacy path.
    return std::nullopt;
  }
  std::optional<std::string> recorded;
  if (!marker.empty() && base::PathExists(marker)) {
    std::string contents;
    if (!base::ReadFileToString(marker, &contents)) {
      // A record that cannot be read is not a missing one.
      LOG(ERROR) << "growser#510: key marker unreadable";
      return std::string();
    }
    // A marker that is not a fingerprint (cut short by a crash) records
    // nothing; trusting it would refuse every key for good.
    if (contents.size() == 2 * crypto::kSHA256Length &&
        std::ranges::all_of(contents, base::IsHexDigit<char>)) {
      recorded = std::move(contents);
    }
  }
  KeychainItem legacy(keychain, service, account, std::string());
  std::optional<std::string> key;
  // Not recorded while a legacy copy waits for its delete: the next start
  // must take the full path again to retry it.
  bool legacy_left = false;
  if (!group.empty()) {
    KeychainItem protected_keychain(keychain, service, account, group);
    if (recorded) {
      // The usual start: the recorded key. The legacy item is left alone; a
      // kept one of another signature would prompt on every read.
      base::expected<std::string, OSStatus> found = protected_keychain.Find();
      if (found.has_value() && Fingerprint(*found) == *recorded) {
        return *found;
      }
    }
    SafeStorage safe_storage(legacy, protected_keychain);
    key = safe_storage.GetPassword();
    legacy_left = safe_storage.legacy_left();
  }
  if (!key) {
    key = LegacyKey(legacy, recorded);
  }
  if (!key->empty() && !marker.empty() && !legacy_left &&
      recorded != Fingerprint(*key) &&
      !base::ImportantFileWriter::WriteFileAtomically(marker,
                                                      Fingerprint(*key))) {
    LOG(WARNING) << "growser#510: key marker not written";
  }
  return key;
}

}  // namespace growser::os_crypt

#define BRAVE_GET_SERVICE_NAME return GetBraveServiceName();
#define BRAVE_GET_ACCOUNT_NAME return GetBraveAccountName();
// growser#461: Growser's own key comes from the Data Protection Keychain.
#define GROWSER_GET_PASSWORD                                        \
  if (std::optional<std::string> growser_key =                      \
          growser::os_crypt::GetSafeStoragePassword(                \
              *keychain_, std::string(GetServiceName()),            \
              std::string(GetAccountName()))) {                     \
    return *growser_key;                                            \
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
    // Growser's own item, created by our code signature. Brave's is never
    // read (growser#475): macOS would ask for the login password.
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
