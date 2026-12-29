// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include <memory>
#include <string>

#include "base/values.h"
#include "brave/browser/extensions/growser_chrome_registry_key.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/extension_service_test_base.h"
#include "chrome/browser/extensions/external_provider_impl.h"
#include "extensions/browser/extension_registrar.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension_builder.h"
#include "extensions/common/feature_switch.h"
#include "extensions/common/mojom/manifest.mojom-shared.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>

#include <string_view>

#include "base/memory/ref_counted.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/run_until.h"
#include "base/test/test_reg_util_win.h"
#include "base/win/registry.h"
#include "chrome/browser/extensions/external_provider_manager.h"
#include "chrome/browser/extensions/external_registry_loader_win.h"
#include "components/sync/model/string_ordinal.h"
#include "extensions/browser/extension_prefs.h"
#endif

namespace extensions {

using mojom::ManifestLocation;

// brave-core#126: an extension another program puts where the browser looks
// for external extensions waits for the user's yes on every OS.
TEST(GrowserExternalExtensionsTest, UserIsAskedOnEveryOs) {
  EXPECT_TRUE(FeatureSwitch::prompt_for_external_extensions()->IsEnabled());
}

// growser#512, #519: Google Chrome's registry key is read on Windows only.
#if BUILDFLAG(IS_WIN)

namespace {

constexpr char kOurKeyExtension[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
constexpr char kChromeKeyExtension[] = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
constexpr char kThirdExtension[] = "cccccccccccccccccccccccccccccccc";

scoped_refptr<const Extension> MakeExtension(const std::string& id,
                                             ManifestLocation location) {
  return ExtensionBuilder("external")
      .SetID(id)
      .SetLocation(location)
      .SetVersion("1.0.0.0")
      .Build();
}

base::DictValue ChromeKeyEntry(const char* source_key) {
  return base::DictValue()
      .Set(source_key, "value")
      .Set(growser::kFromChromeRegistryKey, true);
}

}  // namespace

class GrowserChromeRegistryKeyTest : public ExtensionServiceTestBase {
 protected:
  void SetUp() override {
    ExtensionServiceTestBase::SetUp();
    InitializeEmptyExtensionService();
  }

  // What the registry provider does with a load before using it.
  void KeepForRegistry(base::DictValue& prefs) {
    growser::KeepInstalledFromChromeKey(
        prefs, profile(), ManifestLocation::kExternalRegistry,
        ManifestLocation::kExternalPrefDownload);
  }

  static base::DictValue UpdateUrlEntry() {
    return base::DictValue().Set(ExternalProviderImpl::kExternalUpdateUrl,
                                 "https://update.test/");
  }
};

// growser#512: an entry from Google Chrome's key stays only for an extension
// installed where that entry would install it; Growser's own entries pass.
TEST_F(GrowserChromeRegistryKeyTest, KeepsOnlyWhatTheChromeKeyInstalled) {
  registrar()->AddExtension(
      MakeExtension(kOurKeyExtension, ManifestLocation::kExternalRegistry));
  registrar()->AddExtension(MakeExtension(
      kChromeKeyExtension, ManifestLocation::kExternalPrefDownload));
  // Installed from a crx path, but listed now with an update URL: the entry
  // would not claim it.
  registrar()->AddExtension(
      MakeExtension(kThirdExtension, ManifestLocation::kExternalRegistry));

  base::DictValue prefs;
  prefs.Set(kOurKeyExtension,
            ChromeKeyEntry(ExternalProviderImpl::kExternalCrx));
  prefs.Set(kChromeKeyExtension,
            ChromeKeyEntry(ExternalProviderImpl::kExternalUpdateUrl));
  prefs.Set(kThirdExtension,
            ChromeKeyEntry(ExternalProviderImpl::kExternalUpdateUrl));
  prefs.Set("dddddddddddddddddddddddddddddddd",
            ChromeKeyEntry(ExternalProviderImpl::kExternalCrx));
  prefs.Set("eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee",
            base::DictValue().Set(ExternalProviderImpl::kExternalCrx, "x"));

  growser::KeepInstalledFromChromeKey(prefs, profile(),
                                      ManifestLocation::kExternalRegistry,
                                      ManifestLocation::kExternalPrefDownload);

  EXPECT_EQ(prefs.size(), 3u);
  ASSERT_TRUE(prefs.FindDict(kOurKeyExtension));
  ASSERT_TRUE(prefs.FindDict(kChromeKeyExtension));
  EXPECT_TRUE(prefs.FindDict("eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee"));
  EXPECT_FALSE(prefs.FindDict(kOurKeyExtension)
                   ->contains(growser::kFromChromeRegistryKey));
  EXPECT_FALSE(prefs.FindDict(kChromeKeyExtension)
                   ->contains(growser::kFromChromeRegistryKey));
}

// growser#519: an extension installed since the registry provider records
// which key installed what came from Growser's key, even while Google
// Chrome's key lists it too; when its Growser entry goes, the Google entry
// does not keep it.
TEST_F(GrowserChromeRegistryKeyTest, ChromeKeyClaimsNothingOurKeyInstalled) {
  base::DictValue nothing_yet;
  KeepForRegistry(nothing_yet);

  registrar()->AddExtension(MakeExtension(
      kOurKeyExtension, ManifestLocation::kExternalPrefDownload));
  base::DictValue in_both;
  in_both.Set(kOurKeyExtension,
              UpdateUrlEntry().Set(growser::kAlsoInChromeRegistryKey, true));
  KeepForRegistry(in_both);
  ASSERT_TRUE(in_both.FindDict(kOurKeyExtension));
  EXPECT_FALSE(in_both.FindDict(kOurKeyExtension)
                   ->contains(growser::kAlsoInChromeRegistryKey));

  base::DictValue chrome_only;
  chrome_only.Set(kOurKeyExtension,
                  ChromeKeyEntry(ExternalProviderImpl::kExternalUpdateUrl));
  KeepForRegistry(chrome_only);
  EXPECT_FALSE(chrome_only.FindDict(kOurKeyExtension));
}

// growser#519: one installed before that, which Google Chrome's key lists
// too, may have come from that key; it stays on it.
TEST_F(GrowserChromeRegistryKeyTest, InstalledBeforeStaysOnTheChromeKey) {
  registrar()->AddExtension(MakeExtension(
      kChromeKeyExtension, ManifestLocation::kExternalPrefDownload));
  base::DictValue in_both;
  in_both.Set(kChromeKeyExtension,
              UpdateUrlEntry().Set(growser::kAlsoInChromeRegistryKey, true));
  KeepForRegistry(in_both);

  base::DictValue chrome_only;
  chrome_only.Set(kChromeKeyExtension,
                  ChromeKeyEntry(ExternalProviderImpl::kExternalUpdateUrl));
  KeepForRegistry(chrome_only);
  EXPECT_TRUE(chrome_only.FindDict(kChromeKeyExtension));
}

// The same when Growser's entry for it would install it elsewhere: a crx
// path in Growser's key, an update URL in Google Chrome's.
TEST_F(GrowserChromeRegistryKeyTest, InstalledBeforeStaysWhateverOurEntrySays) {
  registrar()->AddExtension(MakeExtension(
      kChromeKeyExtension, ManifestLocation::kExternalPrefDownload));
  base::DictValue in_both;
  in_both.Set(kChromeKeyExtension,
              base::DictValue()
                  .Set(ExternalProviderImpl::kExternalCrx, "x.crx")
                  .Set(growser::kAlsoInChromeRegistryKey, true));
  KeepForRegistry(in_both);

  base::DictValue chrome_only;
  chrome_only.Set(kChromeKeyExtension,
                  ChromeKeyEntry(ExternalProviderImpl::kExternalUpdateUrl));
  KeepForRegistry(chrome_only);
  EXPECT_TRUE(chrome_only.FindDict(kChromeKeyExtension));
}

// Other providers' entries are not the registry provider's to record.
TEST_F(GrowserChromeRegistryKeyTest, OtherProvidersAreLeftAlone) {
  registrar()->AddExtension(MakeExtension(
      kOurKeyExtension, ManifestLocation::kExternalPrefDownload));
  base::DictValue prefs;
  prefs.Set(kOurKeyExtension, UpdateUrlEntry());

  growser::KeepInstalledFromChromeKey(prefs, profile(),
                                      ManifestLocation::kExternalPref,
                                      ManifestLocation::kExternalPrefDownload);

  bool recorded = false;
  EXPECT_FALSE(ExtensionPrefs::Get(profile())->ReadPrefAsBoolean(
      kOurKeyExtension, growser::kInstalledFromChromeKeyPref, &recorded));
  EXPECT_FALSE(profile()->GetPrefs()->GetBoolean(
      growser::kChromeKeyProvenanceRecordedPref));
}

namespace {

constexpr wchar_t kGrowserKey[] = L"Software\\Growser\\Extensions";
constexpr wchar_t kChromeKey[] = L"Software\\Google\\Chrome\\Extensions";

class RegistryReader : public ExternalRegistryLoader {
 public:
  using ExternalRegistryLoader::LoadPrefsOnBlockingThread;

 private:
  ~RegistryReader() override = default;
};

void AddUpdateUrlEntry(const std::wstring& extensions_key,
                       std::string_view id,
                       const wchar_t* update_url) {
  base::win::RegKey key;
  ASSERT_EQ(ERROR_SUCCESS,
            key.Create(HKEY_CURRENT_USER,
                       (extensions_key + L"\\" + base::ASCIIToWide(id)).c_str(),
                       KEY_WRITE));
  ASSERT_EQ(ERROR_SUCCESS, key.WriteValue(L"update_url", update_url));
}

}  // namespace

// Growser reads its own key; Google Chrome's key only adds what Growser's
// lacks, tagged for the provider to filter.
TEST(GrowserExternalExtensionsTest, RegistryKeyIsOurs) {
  registry_util::RegistryOverrideManager registry;
  ASSERT_NO_FATAL_FAILURE(registry.OverrideRegistry(HKEY_LOCAL_MACHINE));
  ASSERT_NO_FATAL_FAILURE(registry.OverrideRegistry(HKEY_CURRENT_USER));
  AddUpdateUrlEntry(kGrowserKey, kOurKeyExtension, L"https://ours.test/");
  AddUpdateUrlEntry(kChromeKey, kOurKeyExtension, L"https://chrome.test/");
  AddUpdateUrlEntry(kChromeKey, kChromeKeyExtension, L"https://chrome.test/");

  auto reader = base::MakeRefCounted<RegistryReader>();
  const base::DictValue prefs = reader->LoadPrefsOnBlockingThread();

  const base::DictValue* ours = prefs.FindDict(kOurKeyExtension);
  ASSERT_TRUE(ours);
  EXPECT_EQ(*ours->FindString(ExternalProviderImpl::kExternalUpdateUrl),
            "https://ours.test/");
  EXPECT_FALSE(ours->contains(growser::kFromChromeRegistryKey));
  EXPECT_EQ(ours->FindBool(growser::kAlsoInChromeRegistryKey), true);

  const base::DictValue* chrome = prefs.FindDict(kChromeKeyExtension);
  ASSERT_TRUE(chrome);
  EXPECT_EQ(chrome->FindBool(growser::kFromChromeRegistryKey), true);
}

// The whole start-up path: the registry provider, then the check that
// uninstalls external extensions no provider lists.
class GrowserChromeRegistryKeyOrphanTest : public GrowserChromeRegistryKeyTest {
 protected:
  void SetUp() override {
    GrowserChromeRegistryKeyTest::SetUp();
    ASSERT_NO_FATAL_FAILURE(registry_.OverrideRegistry(HKEY_LOCAL_MACHINE));
    ASSERT_NO_FATAL_FAILURE(registry_.OverrideRegistry(HKEY_CURRENT_USER));
  }

  void Install(const std::string& id) {
    scoped_refptr<const Extension> extension =
        MakeExtension(id, ManifestLocation::kExternalPrefDownload);
    ExtensionPrefs::Get(profile())->OnExtensionInstalled(
        extension.get(), {}, syncer::StringOrdinal(), std::string());
    registrar()->AddExtension(extension);
  }

  // Runs the registry provider the way the browser starts it, and returns
  // it for questions.
  const ExternalProviderImpl* RunExternalProviders() {
    auto provider = std::make_unique<ExternalProviderImpl>(
        ExternalProviderManager::Get(profile()),
        base::MakeRefCounted<ExternalRegistryLoader>(), profile(),
        ManifestLocation::kExternalRegistry,
        ManifestLocation::kExternalPrefDownload, Extension::NO_FLAGS);
    provider->set_allow_updates(true);
    const ExternalProviderImpl* result = provider.get();
    ExternalProviderManager::Get(profile())->AddProviderForTesting(
        std::move(provider));
    ExternalProviderManager::Get(profile())->CheckForExternalUpdates();
    task_environment()->RunUntilIdle();
    return result;
  }

 private:
  registry_util::RegistryOverrideManager registry_;
};

// An extension accepted from Google Chrome's key before brave-core#126 stays.
TEST_F(GrowserChromeRegistryKeyOrphanTest, InstalledFromTheChromeKeyStays) {
  Install(kChromeKeyExtension);
  AddUpdateUrlEntry(kChromeKey, kChromeKeyExtension, L"https://chrome.test/");

  const ExternalProviderImpl* provider = RunExternalProviders();

  EXPECT_TRUE(provider->HasExtension(kChromeKeyExtension));
  EXPECT_TRUE(registry()->GetInstalledExtension(kChromeKeyExtension));
}

// Google Chrome's key installs nothing new.
TEST_F(GrowserChromeRegistryKeyOrphanTest, ChromeKeyInstallsNothingNew) {
  AddUpdateUrlEntry(kChromeKey, kChromeKeyExtension, L"https://chrome.test/");
  AddUpdateUrlEntry(kGrowserKey, kOurKeyExtension, L"https://ours.test/");

  const ExternalProviderImpl* provider = RunExternalProviders();

  EXPECT_FALSE(provider->HasExtension(kChromeKeyExtension));
  EXPECT_TRUE(provider->HasExtension(kOurKeyExtension));
}

// When its program removes the entry, the extension goes with it.
TEST_F(GrowserChromeRegistryKeyOrphanTest, LeavesWithItsEntry) {
  Install(kChromeKeyExtension);

  RunExternalProviders();

  EXPECT_FALSE(registry()->GetInstalledExtension(kChromeKeyExtension));
}

// growser#518: and while the browser runs, not only at the next start -
// Google Chrome's key is watched like Growser's.
TEST_F(GrowserChromeRegistryKeyOrphanTest, LeavesWhileTheBrowserRuns) {
  Install(kChromeKeyExtension);
  AddUpdateUrlEntry(kChromeKey, kChromeKeyExtension, L"https://chrome.test/");
  RunExternalProviders();
  ASSERT_TRUE(registry()->GetInstalledExtension(kChromeKeyExtension));

  base::win::RegKey key(HKEY_CURRENT_USER, kChromeKey, KEY_ALL_ACCESS);
  ASSERT_EQ(ERROR_SUCCESS,
            key.DeleteKey(base::ASCIIToWide(kChromeKeyExtension).c_str()));

  EXPECT_TRUE(base::test::RunUntil([&] {
    return !registry()->GetInstalledExtension(kChromeKeyExtension);
  }));
}

#endif  // BUILDFLAG(IS_WIN)

}  // namespace extensions
