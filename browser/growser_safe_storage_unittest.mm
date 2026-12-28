/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#461: the Safe Storage key moves into the Data Protection Keychain.
// Both keychains are in-memory fakes; the real ones are never touched.

#include "components/os_crypt/common/growser_safe_storage.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/string_number_conversions.h"
#include "base/test/scoped_command_line.h"
#include "base/types/expected.h"
#include "components/os_crypt/common/keychain_password_mac.h"
#include "crypto/apple/fake_keychain_v2.h"
#include "crypto/sha2.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser::os_crypt {
namespace {

class FakeKeychain : public SafeStorageKeychain {
 public:
  base::expected<std::string, OSStatus> Find() override {
    ++finds;
    if (find_error != errSecSuccess) {
      return base::unexpected(find_error);
    }
    if (!value) {
      return base::unexpected(errSecItemNotFound);
    }
    return corrupt_reads ? *value + "x" : *value;
  }
  OSStatus Add(const std::string& new_value) override {
    ++adds;
    if (add_error != errSecSuccess) {
      return add_error;
    }
    if (value) {
      return errSecDuplicateItem;
    }
    value = new_value;
    return errSecSuccess;
  }
  OSStatus Delete() override {
    ++deletes;
    if (!value) {
      return errSecItemNotFound;
    }
    value.reset();
    return errSecSuccess;
  }

  std::optional<std::string> value;
  OSStatus find_error = errSecSuccess;
  OSStatus add_error = errSecSuccess;
  bool corrupt_reads = false;
  int finds = 0;
  int adds = 0;
  int deletes = 0;
};

class GrowserSafeStorageTest : public testing::Test {
 protected:
  std::optional<std::string> GetPassword() {
    return SafeStorage(legacy_, protected_).GetPassword();
  }

  FakeKeychain legacy_;
  FakeKeychain protected_;
};

TEST_F(GrowserSafeStorageTest, ProtectedKeyIsUsedAsIs) {
  protected_.value = "key";
  EXPECT_EQ("key", GetPassword());
  EXPECT_EQ(0, protected_.adds);
  EXPECT_EQ(0, legacy_.adds);
}

TEST_F(GrowserSafeStorageTest, LegacyKeyMovesAndLeavesNoCopy) {
  legacy_.value = "key";
  EXPECT_EQ("key", GetPassword());
  EXPECT_EQ("key", protected_.value);
  EXPECT_FALSE(legacy_.value);
}

TEST_F(GrowserSafeStorageTest, FailedAddKeepsTheLegacyKey) {
  legacy_.value = "key";
  protected_.add_error = errSecMissingEntitlement;
  EXPECT_EQ("key", GetPassword());
  EXPECT_EQ("key", legacy_.value);
  EXPECT_FALSE(protected_.value);
}

TEST_F(GrowserSafeStorageTest, KeyThatDoesNotReadBackIsUndone) {
  legacy_.value = "key";
  protected_.corrupt_reads = true;
  EXPECT_EQ("key", GetPassword());
  EXPECT_EQ("key", legacy_.value);
  EXPECT_FALSE(protected_.value);
}

TEST_F(GrowserSafeStorageTest, LeftoverLegacyCopyIsDeleted) {
  protected_.value = "key";
  legacy_.value = "key";
  EXPECT_EQ("key", GetPassword());
  EXPECT_FALSE(legacy_.value);
}

TEST_F(GrowserSafeStorageTest, NewKeyGoesOnlyToTheProtectedKeychain) {
  std::optional<std::string> key = GetPassword();
  ASSERT_TRUE(key);
  EXPECT_FALSE(key->empty());
  EXPECT_EQ(key, protected_.value);
  EXPECT_EQ(0, legacy_.adds);
}

// The protected item may exist and be unreadable for now (a locked keychain):
// a new key would orphan every cookie and password, so the answer is an error
// and nothing is written.
TEST_F(GrowserSafeStorageTest, UnreadableProtectedKeychainMintsNothing) {
  protected_.find_error = errSecInteractionNotAllowed;
  legacy_.value = "key";
  EXPECT_EQ(std::string(), GetPassword());
  EXPECT_EQ(0, protected_.adds);
  EXPECT_EQ(0, legacy_.deletes);
  EXPECT_EQ("key", legacy_.value);
}

TEST_F(GrowserSafeStorageTest, FailedCreateHandsOverToTheLegacyPath) {
  protected_.add_error = errSecMissingEntitlement;
  EXPECT_EQ(std::nullopt, GetPassword());
  EXPECT_EQ(0, legacy_.adds);
}

// growser#510: an older Growser on the same account (a downgrade, a second
// copy) made its own legacy key; its data needs it.
TEST_F(GrowserSafeStorageTest, DifferentLegacyKeyIsKept) {
  protected_.value = "key";
  legacy_.value = "older key";
  EXPECT_EQ("key", GetPassword());
  EXPECT_EQ("older key", legacy_.value);
}

constexpr char kGroup[] = "TEAMID.org.growser.Browser.safe-storage";

// KeychainPassword with the keychain the browser would hand it: the real one
// in a release, a FakeKeychainV2 under --use-mock-keychain.
class GrowserKeychainPasswordTest : public testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(dir_.CreateUniqueTempDir()); }
  void TearDown() override { SetSafeStorageKeyMarker(base::FilePath()); }

  base::FilePath Marker() const { return dir_.GetPath().AppendASCII("marker"); }
  std::string Recorded() const {
    std::string contents;
    EXPECT_TRUE(base::ReadFileToString(Marker(), &contents));
    return contents;
  }
  static std::string Fingerprint(const std::string& key) {
    return base::HexEncode(crypto::SHA256HashString(key));
  }

  base::ScopedTempDir dir_;
};

// The importer reads other browsers' items from the legacy keychain; only
// Growser's own name ever reaches the protected one.
TEST_F(GrowserKeychainPasswordTest, OtherNamesStayOnTheLegacyPath) {
  crypto::apple::FakeKeychainV2 keychain(kGroup);
  EXPECT_EQ(std::nullopt, GetSafeStoragePassword(
                              keychain, "Chrome Safe Storage", "Chrome"));
  EXPECT_EQ(std::nullopt, GetSafeStoragePassword(
                              keychain, "Growser Safe Storage", "Chrome"));
  EXPECT_TRUE(keychain.items().empty());
}

// growser#506: the group comes from the keychain KeychainPassword was given,
// so a provisioned build's hook works on that keychain and on no other.
TEST_F(GrowserKeychainPasswordTest, HookUsesTheKeychainItWasGiven) {
  crypto::apple::FakeKeychainV2 keychain(kGroup);
  keychain.set_find_generic_result(errSecItemNotFound);
  std::string key = KeychainPassword(keychain).GetPassword();
  EXPECT_FALSE(key.empty());
  ASSERT_EQ(1u, keychain.items().size());
  EXPECT_FALSE(keychain.called_add_generic());
}

// growser#506: --use-mock-keychain hands a keychain without our group; the
// hook steps aside and upstream answers from the fake.
TEST_F(GrowserKeychainPasswordTest, MockKeychainStaysOnTheUpstreamPath) {
  crypto::apple::FakeKeychainV2 keychain("test-access-group");
  EXPECT_EQ("mock_password", KeychainPassword(keychain).GetPassword());
  EXPECT_TRUE(keychain.items().empty());
}

// growser#510: the marker records which key the data is encrypted with.
TEST_F(GrowserKeychainPasswordTest, FoundKeyLeavesTheMarker) {
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain(kGroup);
  keychain.set_find_generic_result(errSecItemNotFound);
  std::string key = KeychainPassword(keychain).GetPassword();
  ASSERT_FALSE(key.empty());
  EXPECT_EQ(Fingerprint(key), Recorded());
}

// growser#510: a provisioned build that finds no key anywhere has lost it for
// good (a new Mac, another team); the data cannot be read either way, so it
// makes a new key rather than leave the browser without one.
TEST_F(GrowserKeychainPasswordTest, MarkerDoesNotStopAProvisionedBuild) {
  ASSERT_TRUE(base::WriteFile(Marker(), Fingerprint("lost key")));
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain(kGroup);
  keychain.set_find_generic_result(errSecItemNotFound);
  std::string key = KeychainPassword(keychain).GetPassword();
  ASSERT_FALSE(key.empty());
  EXPECT_EQ(1u, keychain.items().size());
  EXPECT_EQ(Fingerprint(key), Recorded());
}

// growser#510: a build without the group (ad-hoc, unprovisioned) cannot see
// the protected key; with the marker it makes no legacy key over the
// profile's data...
TEST_F(GrowserKeychainPasswordTest, MarkerForbidsANewLegacyKey) {
  ASSERT_TRUE(base::WriteFile(Marker(), Fingerprint("protected key")));
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain("test-access-group");
  keychain.set_find_generic_result(errSecItemNotFound);
  EXPECT_EQ(std::string(), KeychainPassword(keychain).GetPassword());
  EXPECT_FALSE(keychain.called_add_generic());
}

// ...and takes no legacy key that another run on the account left: the data
// is encrypted with the recorded one, and macOS deletes passwords that no
// longer decrypt.
TEST_F(GrowserKeychainPasswordTest, MarkerRefusesAnotherLegacyKey) {
  ASSERT_TRUE(base::WriteFile(Marker(), Fingerprint("protected key")));
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain("test-access-group");
  EXPECT_EQ(std::string(), KeychainPassword(keychain).GetPassword());
}

TEST_F(GrowserKeychainPasswordTest, RecordedLegacyKeyIsUsed) {
  ASSERT_TRUE(base::WriteFile(Marker(), Fingerprint("mock_password")));
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain("test-access-group");
  EXPECT_EQ("mock_password", KeychainPassword(keychain).GetPassword());
}

// The first key of a build without the group is recorded too, so a later
// replacement cannot pass for it.
TEST_F(GrowserKeychainPasswordTest, FirstLegacyKeyLeavesTheMarker) {
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain("test-access-group");
  keychain.set_find_generic_result(errSecItemNotFound);
  std::string key = KeychainPassword(keychain).GetPassword();
  ASSERT_FALSE(key.empty());
  EXPECT_TRUE(keychain.called_add_generic());
  EXPECT_EQ(Fingerprint(key), Recorded());
}

// --use-mock-keychain on a real profile: the mock key says nothing about the
// directory's data, so the marker is neither trusted nor rewritten.
TEST_F(GrowserKeychainPasswordTest, MockKeychainSwitchLeavesTheMarkerAlone) {
  base::test::ScopedCommandLine command_line;
  command_line.GetProcessCommandLine()->AppendSwitch("use-mock-keychain");
  ASSERT_TRUE(base::WriteFile(Marker(), Fingerprint("profile key")));
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain("test-access-group");
  EXPECT_EQ("mock_password", KeychainPassword(keychain).GetPassword());
  EXPECT_EQ(Fingerprint("profile key"), Recorded());
}

// A marker cut short by a crash records nothing; trusting it would refuse
// every key for good.
TEST_F(GrowserKeychainPasswordTest, DamagedMarkerRecordsNothing) {
  ASSERT_TRUE(base::WriteFile(Marker(), ""));
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain("test-access-group");
  EXPECT_EQ("mock_password", KeychainPassword(keychain).GetPassword());
  EXPECT_EQ(Fingerprint("mock_password"), Recorded());
}

class CountingKeychain : public crypto::apple::FakeKeychainV2 {
 public:
  using FakeKeychainV2::FakeKeychainV2;
  base::expected<std::vector<uint8_t>, OSStatus> FindGenericPassword(
      std::string_view service_name,
      std::string_view account_name) override {
    ++legacy_reads;
    return FakeKeychainV2::FindGenericPassword(service_name, account_name);
  }
  int legacy_reads = 0;
};

// A legacy item made by another signature prompts on every read, so a start
// that finds the recorded key does not read it.
TEST_F(GrowserKeychainPasswordTest, RecordedKeyLeavesTheLegacyItemAlone) {
  SetSafeStorageKeyMarker(Marker());
  CountingKeychain keychain(kGroup);
  keychain.set_find_generic_result(errSecItemNotFound);
  std::string key = KeychainPassword(keychain).GetPassword();
  ASSERT_FALSE(key.empty());
  keychain.legacy_reads = 0;
  EXPECT_EQ(key, KeychainPassword(keychain).GetPassword());
  EXPECT_EQ(0, keychain.legacy_reads);
}

// A legacy copy whose delete failed is retried on the next start, so the key
// is not recorded until it is gone. (The fake refuses legacy deletes.)
TEST_F(GrowserKeychainPasswordTest, FailedLegacyDeleteIsRetried) {
  SetSafeStorageKeyMarker(Marker());
  CountingKeychain keychain(kGroup);
  EXPECT_EQ("mock_password", KeychainPassword(keychain).GetPassword());
  EXPECT_FALSE(base::PathExists(Marker()));
  keychain.legacy_reads = 0;
  EXPECT_EQ("mock_password", KeychainPassword(keychain).GetPassword());
  EXPECT_EQ(1, keychain.legacy_reads);
}

// A record that cannot be read is not a missing one.
TEST_F(GrowserKeychainPasswordTest, UnreadableMarkerGivesNoKey) {
  ASSERT_TRUE(base::CreateDirectory(Marker()));
  SetSafeStorageKeyMarker(Marker());
  crypto::apple::FakeKeychainV2 keychain("test-access-group");
  EXPECT_EQ(std::string(), KeychainPassword(keychain).GetPassword());
}

}  // namespace
}  // namespace growser::os_crypt
