// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/storage_crypto/storage_crypto.h"

#import <Foundation/Foundation.h>
#import <Security/Security.h>

#include <array>
#include <atomic>
#include <memory>

#include "base/apple/bridging.h"
#include "base/apple/foundation_util.h"
#include "base/apple/scoped_cftyperef.h"
#include "base/check_is_test.h"
#include "base/command_line.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "base/synchronization/lock.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "third_party/boringssl/src/include/openssl/aead.h"
#include "third_party/boringssl/src/include/openssl/mem.h"
#include "third_party/boringssl/src/include/openssl/rand.h"

namespace growser::storage_crypto {
namespace {

using base::apple::CFToNSPtrCast;
using base::apple::NSToCFPtrCast;

constexpr std::string_view kMagic = "GrAEAD01";
constexpr size_t kNonce = 12;
constexpr size_t kTag = 16;
constexpr size_t kKeySize = 32;
static_assert(kMagic.size() + kNonce + kTag == kOverhead);

std::atomic_bool g_test_keys_installed = false;

enum class Domain { kLocal, kIndexedDB, kExtensions, kHistory };

std::vector<uint8_t> LoadKey(Domain domain) {
  // Child processes receive only the key for their own storage service.
  if (base::internal::get_is_test_impl() ||
      base::CommandLine::ForCurrentProcess()->HasSwitch("type")) {
    return {};
  }
  base::apple::ScopedCFTypeRef<SecTaskRef> task(SecTaskCreateFromSelf(nullptr));
  if (!task) {
    return {};
  }
  base::apple::ScopedCFTypeRef<CFTypeRef> entitlement(
      SecTaskCopyValueForEntitlement(
          task.get(), CFSTR("com.apple.application-identifier"), nullptr));
  NSString* group =
      CFToNSPtrCast(base::apple::CFCast<CFStringRef>(entitlement.get()));
  if (!group.length) {
    return {};
  }
  NSString* account = nil;
  switch (domain) {
    case Domain::kLocal:
      account = @"Local Storage";
      break;
    case Domain::kIndexedDB:
      account = @"IndexedDB";
      break;
    case Domain::kHistory:
      account = @"History";
      break;
    case Domain::kExtensions:
      account = @"Extension Storage";
      break;
  }
  NSDictionary* query = @{
    CFToNSPtrCast(kSecClass) : CFToNSPtrCast(kSecClassGenericPassword),
    CFToNSPtrCast(kSecAttrService) : @"Growser Storage Encryption v1",
    CFToNSPtrCast(kSecAttrAccount) : account,
    CFToNSPtrCast(kSecAttrAccessGroup) : group,
    CFToNSPtrCast(kSecUseDataProtectionKeychain) : @YES,
    CFToNSPtrCast(kSecAttrSynchronizable) : @NO,
  };
  NSMutableDictionary* lookup = [query mutableCopy];
  lookup[CFToNSPtrCast(kSecReturnData)] = @YES;
  base::apple::ScopedCFTypeRef<CFTypeRef> result;
  OSStatus status =
      SecItemCopyMatching(NSToCFPtrCast(lookup), result.InitializeInto());
  if (status == errSecItemNotFound) {
    NSMutableDictionary* add = [query mutableCopy];
    add[CFToNSPtrCast(kSecAttrAccessible)] =
        CFToNSPtrCast(kSecAttrAccessibleWhenUnlockedThisDeviceOnly);
    NSMutableData* random = [NSMutableData dataWithLength:kKeySize];
    RAND_bytes(static_cast<uint8_t*>(random.mutableBytes), kKeySize);
    add[CFToNSPtrCast(kSecValueData)] = random;
    status = SecItemAdd(NSToCFPtrCast(add), nullptr);
    if (status != errSecSuccess && status != errSecDuplicateItem) {
      return {};
    }
    // Concurrent launches must both use the winning key.
    status = SecItemCopyMatching(NSToCFPtrCast(lookup), result.InitializeInto());
  }
  if (status != errSecSuccess) {
    return {};
  }
  CFDataRef data = base::apple::CFCast<CFDataRef>(result.get());
  if (!data || CFDataGetLength(data) != kKeySize) {
    return {};
  }
  std::vector<uint8_t> key(kKeySize);
  CFDataGetBytes(data, CFRangeMake(0, kKeySize), key.data());
  return key;
}

// BoringSSL permits concurrent seal/open calls on an initialized context.
struct Cipher {
  explicit Cipher(std::vector<uint8_t> bytes) : key(std::move(bytes)) {
    if (key.size() == kKeySize) {
      context.reset(EVP_AEAD_CTX_new(EVP_aead_aes_256_gcm(), key.data(),
                                     key.size(), kTag));
    }
  }
  ~Cipher() { OPENSSL_cleanse(key.data(), key.size()); }

  std::vector<uint8_t> key;
  bssl::UniquePtr<EVP_AEAD_CTX> context;
};

struct Slot {
  base::Lock lock;
  std::shared_ptr<Cipher> cipher GUARDED_BY(lock);
  base::TimeTicks retry_after GUARDED_BY(lock);
};

Slot& GetSlot(Domain domain) {
  static base::NoDestructor<std::array<Slot, 4>> slots;
  return (*slots)[static_cast<size_t>(domain)];
}

std::shared_ptr<Cipher> GetCipher(Domain domain) {
  Slot& slot = GetSlot(domain);
  base::AutoLock lock(slot.lock);
  if (!slot.cipher || (!slot.cipher->context &&
                        base::TimeTicks::Now() >= slot.retry_after)) {
    slot.cipher = std::make_shared<Cipher>(LoadKey(domain));
    if (!slot.cipher->context) {
      slot.retry_after = base::TimeTicks::Now() + base::Seconds(5);
    }
  }
  return slot.cipher;
}

Domain DomainFor(std::string_view aad) {
  if (aad.starts_with("history:v1:")) {
    return Domain::kHistory;
  }
  if (aad.starts_with("local-storage")) {
    return Domain::kLocal;
  }
  return aad.starts_with("extension-local") ? Domain::kExtensions
                                            : Domain::kIndexedDB;
}

const uint8_t* Bytes(std::string_view value) {
  return reinterpret_cast<const uint8_t*>(value.data());
}

}  // namespace

bool IsEnabled() {
  return !base::internal::get_is_test_impl() || g_test_keys_installed.load();
}

bool IsEncrypted(std::string_view data) {
  return data.starts_with(kMagic);
}

std::optional<std::string> Seal(std::string_view plaintext,
                                std::string_view aad) {
  auto cipher = GetCipher(DomainFor(aad));
  if (!cipher->context || aad.empty() ||
      plaintext.size() > std::string().max_size() - kOverhead) {
    return std::nullopt;
  }
  std::string result(plaintext.size() + kOverhead, '\0');
  result.replace(0, kMagic.size(), kMagic);
  auto nonce = base::as_writable_byte_span(result).subspan<kMagic.size(), kNonce>();
  RAND_bytes(nonce.data(), nonce.size());
  auto body = base::as_writable_byte_span(result).subspan(kMagic.size() + kNonce);
  size_t written = 0;
  if (!EVP_AEAD_CTX_seal(cipher->context.get(), body.data(), &written,
                         body.size(), nonce.data(), nonce.size(),
                         Bytes(plaintext), plaintext.size(), Bytes(aad),
                         aad.size()) || written != body.size()) {
    return std::nullopt;
  }
  return result;
}

std::optional<std::string> Open(std::string_view ciphertext,
                                std::string_view aad) {
  if (!IsEncrypted(ciphertext) || ciphertext.size() < kOverhead || aad.empty()) {
    return std::nullopt;
  }
  auto cipher = GetCipher(DomainFor(aad));
  if (!cipher->context) {
    return std::nullopt;
  }
  const auto nonce = ciphertext.substr(kMagic.size(), kNonce);
  const auto body = ciphertext.substr(kMagic.size() + kNonce);
  std::string result(ciphertext.size() - kOverhead, '\0');
  size_t written = 0;
  if (!EVP_AEAD_CTX_open(cipher->context.get(),
                         reinterpret_cast<uint8_t*>(result.data()), &written,
                         result.size(), Bytes(nonce), nonce.size(), Bytes(body),
                         body.size(), Bytes(aad), aad.size()) ||
      written != result.size()) {
    return std::nullopt;
  }
  return result;
}

namespace {

void RequestLocalKey(KeyReadyCallback ready, KeyLoader loader, int retries_left) {
  if (ready.IsCancelled()) {
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
      base::BindOnce(loader),
      base::BindOnce(
          [](KeyReadyCallback ready, KeyLoader retry, int retries_left,
             std::vector<uint8_t> key) {
            if (ready.IsCancelled()) {
              return;
            }
            if (key.size() == kKeySize) {
              std::move(ready).Run(std::move(key));
              return;
            }
            if (!retries_left) {
              // Allow metadata operations without granting access to values.
              std::move(ready).Run({});
              return;
            }
            if (retries_left == 2) {
              LOG(ERROR) << "Waiting for the Local Storage encryption key";
            }
            base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
                FROM_HERE, base::BindOnce(&RequestLocalKey, std::move(ready),
                                          std::move(retry), retries_left - 1),
                base::Seconds(5));
          },
          std::move(ready), loader, retries_left));
}

}  // namespace

void WaitForLocalStorageKey(KeyReadyCallback ready) {
  RequestLocalKey(std::move(ready), base::BindRepeating([] {
                    return GetCipher(Domain::kLocal)->key;
                  }), 2);
}

void WaitForLocalStorageKeyForTesting(KeyReadyCallback ready, KeyLoader loader) {
  CHECK_IS_TEST();
  RequestLocalKey(std::move(ready), std::move(loader), 2);
}

bool HasLocalStorageKey() {
  Slot& slot = GetSlot(Domain::kLocal);
  base::AutoLock lock(slot.lock);
  return slot.cipher && slot.cipher->context;
}

void InstallLocalStorageKey(const std::vector<uint8_t>& key) {
  Slot& slot = GetSlot(Domain::kLocal);
  base::AutoLock lock(slot.lock);
  if ((!slot.cipher || !slot.cipher->context) && key.size() == kKeySize) {
    slot.cipher = std::make_shared<Cipher>(key);
  }
}

void WarmUp() {
  if (!IsEnabled()) {
    return;
  }
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
      base::BindOnce([] {
        GetCipher(Domain::kLocal);
        GetCipher(Domain::kIndexedDB);
        GetCipher(Domain::kExtensions);
        GetCipher(Domain::kHistory);
      }));
}

ScopedTestKey::ScopedTestKey() {
  CHECK_IS_TEST();
  CHECK(!g_test_keys_installed.exchange(true));
  for (auto domain : {Domain::kLocal, Domain::kIndexedDB, Domain::kExtensions,
                      Domain::kHistory}) {
    Slot& slot = GetSlot(domain);
    base::AutoLock lock(slot.lock);
    std::vector<uint8_t> key(kKeySize);
    RAND_bytes(key.data(), key.size());
    slot.cipher = std::make_shared<Cipher>(std::move(key));
  }
}

ScopedTestKey::~ScopedTestKey() {
  g_test_keys_installed.store(false);
  for (auto domain : {Domain::kLocal, Domain::kIndexedDB, Domain::kExtensions,
                      Domain::kHistory}) {
    Slot& slot = GetSlot(domain);
    base::AutoLock lock(slot.lock);
    slot.cipher.reset();
  }
}

}  // namespace growser::storage_crypto
