/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/test/test_future.h"
#include "chrome/browser/browser_process.h"
#include "chrome/common/chrome_paths_internal.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/os_crypt/async/browser/key_provider.h"
#include "components/os_crypt/async/browser/keychain_key_provider.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"

// growser#527: a user data directory other than the default one gets its own
// key (Chromium's kKeychainKeyProviderUserDataDirProtection), so a linked or
// copied main profile cannot be read by a browser started on another
// directory with debugging switches. The default directory keeps "v10", the
// main keychain key; any other directory encrypts with "v11", a key derived
// with a salt. This checks the choice where the browser makes it, so a
// Chromium update or an edit of ours cannot turn it off unnoticed.

namespace {

class GrowserMacKeySeparationTest : public InProcessBrowserTest,
                                    public testing::WithParamInterface<bool> {
 protected:
  bool OnDefaultDirectory() const { return GetParam(); }

  void SetUpInProcessBrowserTestFixture() override {
    // nullopt leaves the real answer: the test's temporary directory is not
    // the default one.
    chrome::SetUsingDefaultUserDataDirectoryForTesting(
        OnDefaultDirectory() ? std::optional<bool>(true) : std::nullopt);
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
  }

  void TearDownInProcessBrowserTestFixture() override {
    InProcessBrowserTest::TearDownInProcessBrowserTestFixture();
    chrome::SetUsingDefaultUserDataDirectoryForTesting(std::nullopt);
  }
};

IN_PROC_BROWSER_TEST_P(GrowserMacKeySeparationTest,
                       OnlyTheDefaultDirectoryUsesTheMainKey) {
  base::test::TestFuture<scoped_refptr<os_crypt_async::Encryptor>> encryptor;
  g_browser_process->os_crypt_async()->GetInstance(encryptor.GetCallback());

  std::string ciphertext;
  ASSERT_TRUE(encryptor.Get()->EncryptString("growser#527", &ciphertext));
  EXPECT_EQ(OnDefaultDirectory() ? "v10" : "v11", ciphertext.substr(0, 3));

  // What the main profile holds: data under the main key, from the same
  // (mock) keychain. Only the default directory may decrypt it; elsewhere
  // the main key must be unavailable, not merely unused for encryption.
  std::vector<std::pair<os_crypt_async::OSCryptAsync::Precedence,
                        std::unique_ptr<os_crypt_async::KeyProvider>>>
      main_key;
  main_key.emplace_back(
      10u, std::make_unique<os_crypt_async::KeychainKeyProvider>());
  os_crypt_async::OSCryptAsync main_profile(std::move(main_key));
  base::test::TestFuture<scoped_refptr<os_crypt_async::Encryptor>>
      main_encryptor;
  main_profile.GetInstance(main_encryptor.GetCallback());
  std::string main_data;
  ASSERT_TRUE(main_encryptor.Get()->EncryptString("main profile", &main_data));
  ASSERT_EQ("v10", main_data.substr(0, 3));

  std::string plaintext;
  os_crypt_async::Encryptor::DecryptFlags flags;
  if (OnDefaultDirectory()) {
    EXPECT_TRUE(encryptor.Get()->DecryptString(main_data, &plaintext, &flags));
    EXPECT_EQ("main profile", plaintext);
  } else {
    EXPECT_FALSE(
        encryptor.Get()->DecryptString(main_data, &plaintext, &flags));
    EXPECT_TRUE(flags.temporarily_unavailable);
  }
}

INSTANTIATE_TEST_SUITE_P(,
                         GrowserMacKeySeparationTest,
                         testing::Bool(),
                         [](const testing::TestParamInfo<bool>& info) {
                           return info.param ? "DefaultDirectory"
                                             : "OtherDirectory";
                         });

}  // namespace
