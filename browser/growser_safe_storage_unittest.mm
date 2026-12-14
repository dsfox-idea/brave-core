/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#461: the Safe Storage key moves into the Data Protection Keychain.
// Both keychains are in-memory fakes; the real ones are never touched.

#include "components/os_crypt/common/growser_safe_storage.h"

#include <optional>
#include <string>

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

// The importer reads other browsers' items from the legacy keychain; only
// Growser's own name ever reaches the protected one.
TEST(GrowserSafeStoragePasswordTest, OtherNamesStayOnTheLegacyPath) {
  EXPECT_EQ(std::nullopt,
            GetSafeStoragePassword("Chrome Safe Storage", "Chrome"));
  EXPECT_EQ(std::nullopt,
            GetSafeStoragePassword("Growser Safe Storage", "Chrome"));
}

// A unit test binary is signed without the group, so even Growser's own name
// stays on the legacy path, as in every developer build.
TEST(GrowserSafeStoragePasswordTest, NoAccessGroupMeansLegacyPath) {
  ASSERT_EQ(std::string(), SafeStorageAccessGroup());
  EXPECT_EQ(std::nullopt,
            GetSafeStoragePassword("Growser Safe Storage", "Growser"));
}

}  // namespace
}  // namespace growser::os_crypt
