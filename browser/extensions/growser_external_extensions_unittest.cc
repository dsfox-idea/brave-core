// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "build/build_config.h"
#include "extensions/common/feature_switch.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>

#include <string>
#include <string_view>

#include "base/memory/ref_counted.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/test_reg_util_win.h"
#include "base/values.h"
#include "base/win/registry.h"
#include "chrome/browser/extensions/external_registry_loader_win.h"
#endif

namespace extensions {

// brave-core#126: an extension another program puts where the browser looks
// for external extensions waits for the user's yes on every OS.
TEST(GrowserExternalExtensionsTest, UserIsAskedOnEveryOs) {
  EXPECT_TRUE(FeatureSwitch::prompt_for_external_extensions()->IsEnabled());
}

#if BUILDFLAG(IS_WIN)

namespace {

constexpr char kOurKeyExtension[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
constexpr char kChromeKeyExtension[] = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";

class RegistryReader : public ExternalRegistryLoader {
 public:
  using ExternalRegistryLoader::LoadPrefsOnBlockingThread;

 private:
  ~RegistryReader() override = default;
};

void AddExternalExtension(const std::wstring& extensions_key,
                          std::string_view id) {
  base::win::RegKey key;
  ASSERT_EQ(ERROR_SUCCESS,
            key.Create(HKEY_CURRENT_USER,
                       (extensions_key + L"\\" + base::ASCIIToWide(id)).c_str(),
                       KEY_WRITE));
  ASSERT_EQ(ERROR_SUCCESS,
            key.WriteValue(L"update_url", L"https://example.com/update"));
}

}  // namespace

// Growser reads its own key, never the one programs fill in for Google
// Chrome.
TEST(GrowserExternalExtensionsTest, RegistryKeyIsOurs) {
  registry_util::RegistryOverrideManager registry;
  ASSERT_NO_FATAL_FAILURE(registry.OverrideRegistry(HKEY_LOCAL_MACHINE));
  ASSERT_NO_FATAL_FAILURE(registry.OverrideRegistry(HKEY_CURRENT_USER));
  AddExternalExtension(L"Software\\Growser\\Extensions", kOurKeyExtension);
  AddExternalExtension(L"Software\\Google\\Chrome\\Extensions",
                       kChromeKeyExtension);

  auto reader = base::MakeRefCounted<RegistryReader>();
  const base::DictValue prefs = reader->LoadPrefsOnBlockingThread();
  EXPECT_TRUE(prefs.contains(kOurKeyExtension));
  EXPECT_FALSE(prefs.contains(kChromeKeyExtension));
}

#endif  // BUILDFLAG(IS_WIN)

}  // namespace extensions
