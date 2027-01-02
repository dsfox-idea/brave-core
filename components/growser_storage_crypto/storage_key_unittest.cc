/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/storage_key.h"

#include <string>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "components/os_crypt/async/browser/test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser_storage_crypto {

class GrowserStorageKeyTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(dir_.CreateUniqueTempDir());
    file_ = dir_.GetPath().Append(kKeyFileName);
  }

  std::string ReadFile() {
    std::string contents;
    EXPECT_TRUE(base::ReadFileToString(file_, &contents));
    return contents;
  }

  base::ScopedTempDir dir_;
  base::FilePath file_;
  scoped_refptr<os_crypt_async::TestEncryptor> os_key_ =
      os_crypt_async::GetTestEncryptorForTesting();
};

TEST_F(GrowserStorageKeyTest, CreatedKeyReloads) {
  const auto created = LoadKey(file_, *os_key_, /*create=*/true);
  ASSERT_TRUE(created);
  const std::string on_disk = ReadFile();
  EXPECT_EQ(std::string::npos,
            on_disk.find(std::string(created->begin(), created->end())));

  const auto loaded = LoadKey(file_, *os_key_, /*create=*/false);
  ASSERT_TRUE(loaded);
  EXPECT_EQ(*created, *loaded);
  EXPECT_EQ(on_disk, ReadFile());
}

TEST_F(GrowserStorageKeyTest, NoFileAndNoCreateGivesNoKey) {
  EXPECT_FALSE(LoadKey(file_, *os_key_, /*create=*/false));
  EXPECT_FALSE(base::PathExists(file_));
}

// The OS key is lost or unavailable: no key, and the file is left alone so the
// data waits for the key instead of being replaced.
TEST_F(GrowserStorageKeyTest, AnotherOsKeyLeavesTheFileAlone) {
  ASSERT_TRUE(LoadKey(file_, *os_key_, /*create=*/true));
  const std::string before = ReadFile();

  const auto other = os_crypt_async::GetTestEncryptorForTesting();
  EXPECT_FALSE(LoadKey(file_, *other, /*create=*/true));
  const auto none = os_crypt_async::GetTestEncryptorWithoutKeysForTesting();
  EXPECT_FALSE(LoadKey(file_, *none, /*create=*/true));
  EXPECT_EQ(before, ReadFile());
}

// An unauthenticated OS cipher can unwrap a wrong key to 32 bytes; the id in
// the file catches it.
TEST_F(GrowserStorageKeyTest, WrongUnwrapIsRefused) {
  ASSERT_TRUE(LoadKey(file_, *os_key_, /*create=*/true));
  std::string contents = ReadFile();
  const auto wrapped = os_key_->EncryptString(std::string(32, 'x'));
  ASSERT_TRUE(wrapped);
  contents.resize(21);  // Magic, version, key id.
  contents.append(wrapped->begin(), wrapped->end());
  ASSERT_TRUE(base::WriteFile(file_, contents));

  EXPECT_FALSE(LoadKey(file_, *os_key_, /*create=*/true));
  EXPECT_EQ(contents, ReadFile());
}

TEST_F(GrowserStorageKeyTest, DamagedFileGivesNoKey) {
  ASSERT_TRUE(base::WriteFile(file_, "GRSK"));
  EXPECT_FALSE(LoadKey(file_, *os_key_, /*create=*/true));
  EXPECT_EQ("GRSK", ReadFile());
}

TEST_F(GrowserStorageKeyTest, KeyIdNamesTheKey) {
  DataKey a{};
  DataKey b{};
  b[0] = 1;
  EXPECT_EQ(GetKeyId(a), GetKeyId(a));
  EXPECT_NE(GetKeyId(a), GetKeyId(b));
}

TEST(GrowserStorageKeyProtectionTest, FixedLinuxKeyIsNoProtection) {
  EXPECT_TRUE(IsFixedKeyCiphertext(base::as_byte_span(std::string("v10abc"))));
  EXPECT_FALSE(
      IsFixedKeyCiphertext(base::as_byte_span(std::string("v11abc"))));
  EXPECT_FALSE(IsFixedKeyCiphertext({}));
  EXPECT_TRUE(ProtectsAtRest(*os_crypt_async::GetTestEncryptorForTesting()));
  EXPECT_FALSE(ProtectsAtRest(
      *os_crypt_async::GetTestEncryptorWithoutKeysForTesting()));
}

}  // namespace growser_storage_crypto
