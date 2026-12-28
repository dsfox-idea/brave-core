// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include <memory>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/run_loop.h"
#include "base/test/bind.h"
#include "base/test/scoped_feature_list.h"
#include "base/test/task_environment.h"
#include "base/test/test_future.h"
#include "base/values.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/browser/test_utils.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/testing_pref_service.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "services/preferences/public/cpp/tracked/pref_names.h"
#include "services/preferences/public/mojom/preferences.mojom.h"
#include "services/preferences/tracked/dictionary_hash_store_contents.h"
#include "services/preferences/tracked/features.h"
#include "services/preferences/tracked/pref_hash_filter.h"
#include "services/preferences/tracked/pref_hash_store_impl.h"
#include "services/preferences/tracked/pref_hash_store_transaction.h"
#include "testing/gtest/include/gtest/gtest.h"

// growser#511: a preference that becomes tracked in an update keeps the value
// the previous version left, as upstream intends, with the legacy MAC
// fallback disallowed (brave-core#125).
namespace {

using prefs::mojom::TrackedPreferenceMetadata;

// Tracked by the previous version too.
constexpr char kOld[] = "growser_old";
// Tracked from this version on (as the File System Access grants from
// Chromium 159, the webharvester consent from 159.26.1220).
constexpr char kNew[] = "growser_new";

class GrowserPrefHashUpgradeTest : public testing::Test {
 protected:
  void SetUp() override {
    features_.InitWithFeatures({tracked::kEncryptedPrefHashing,
                                tracked::kDisallowLegacyPrefMacFallback},
                               {});
    os_crypt_ = os_crypt_async::GetTestOSCryptAsyncForTesting();
    base::test::TestFuture<scoped_refptr<os_crypt_async::Encryptor>> future;
    os_crypt_->GetInstance(future.GetCallback());
    encryptor_ = future.Take();

    prefs_.registry()->RegisterStringPref(kOld, "");
    prefs_.registry()->RegisterStringPref(kNew, "");
    prefs_.registry()->RegisterStringPref(user_prefs::kScheduleToFlushToDisk,
                                          "");
    prefs_.registry()->RegisterStringPref(user_prefs::kPreferenceResetTime,
                                          "");
    prefs_.registry()->RegisterListPref(user_prefs::kTrackedPreferencesReset);
  }

  // Signs `path` in `contents` the way a save does: the legacy MAC, plus the
  // encrypted hash when `encrypted`.
  void Sign(base::DictValue& contents, const char* path, bool encrypted) {
    PrefHashStoreImpl store(std::string(), /*use_super_hmac=*/true,
                            /*use_super_encrypted_hash=*/true);
    DictionaryHashStoreContents hashes(contents);
    std::unique_ptr<PrefHashStoreTransaction> transaction =
        store.BeginTransaction(&hashes, encrypted ? encryptor_ : nullptr);
    const base::Value* value = contents.Find(path);
    transaction->StoreHmac(path, value);
    transaction->StoreEncryptedHash(path, value);
  }

  // Secure Preferences as the previous version saved them: `kOld` tracked and
  // signed, `kNew` not tracked.
  base::DictValue SavedByThePreviousVersion() {
    base::DictValue contents;
    contents.Set(kOld, "old");
    Sign(contents, kOld, /*encrypted=*/true);
    return contents;
  }

  // Starts this version on `contents` and waits for the pass that holds the
  // encryptor. The pref service gets `kNew` from what the synchronous pass
  // hands on, as the browser's does.
  void Load(base::DictValue contents) {
    std::vector<prefs::mojom::TrackedPreferenceMetadataPtr> tracked;
    tracked.push_back(TrackedPreferenceMetadata::New(
        0, kOld, TrackedPreferenceMetadata::EnforcementLevel::ENFORCE_ON_LOAD,
        TrackedPreferenceMetadata::PrefTrackingStrategy::ATOMIC,
        TrackedPreferenceMetadata::ValueType::IMPERSONAL));
    tracked.push_back(TrackedPreferenceMetadata::New(
        1, kNew, TrackedPreferenceMetadata::EnforcementLevel::ENFORCE_ON_LOAD,
        TrackedPreferenceMetadata::PrefTrackingStrategy::ATOMIC,
        TrackedPreferenceMetadata::ValueType::IMPERSONAL));
    PrefHashFilter filter(
        std::make_unique<PrefHashStoreImpl>(std::string(), true, true),
        PrefHashFilter::StoreContentsPair(), tracked,
        mojo::PendingRemote<prefs::mojom::ResetOnLoadObserver>(), nullptr,
        /*reporting_ids_count=*/2, os_crypt_.get());
    filter.SetPrefService(&prefs_);

    base::RunLoop deferred;
    filter.SetOnDeferredRevalidationCompleteForTesting(deferred.QuitClosure());
    filter.FilterOnLoad(
        base::BindLambdaForTesting([&](base::DictValue loaded, bool) {
          if (const std::string* value = loaded.FindString(kNew)) {
            prefs_.SetString(kNew, *value);
          }
        }),
        std::move(contents));
    deferred.Run();
    filter.SetPrefService(nullptr);
  }

  base::test::TaskEnvironment task_environment_;
  base::test::ScopedFeatureList features_;
  std::unique_ptr<os_crypt_async::OSCryptAsync> os_crypt_;
  scoped_refptr<os_crypt_async::Encryptor> encryptor_;
  TestingPrefServiceSimple prefs_;
};

// The synchronous pass has no encryptor and seeds a legacy MAC for the new
// value; the deferred pass used to read that MAC as the profile's own and
// reset the value.
TEST_F(GrowserPrefHashUpgradeTest, ValueOfANewlyTrackedPrefIsKept) {
  base::DictValue contents = SavedByThePreviousVersion();
  contents.Set(kNew, "granted");
  Load(std::move(contents));
  EXPECT_EQ("granted", prefs_.GetString(kNew));
  EXPECT_TRUE(prefs_.GetList(user_prefs::kTrackedPreferencesReset).empty());
}

// A legacy MAC anyone can compute is still no authority for a value.
TEST_F(GrowserPrefHashUpgradeTest, ValueWithOnlyALegacyMacIsReset) {
  base::DictValue contents = SavedByThePreviousVersion();
  contents.Set(kNew, "forged");
  Sign(contents, kNew, /*encrypted=*/false);
  Load(std::move(contents));
  EXPECT_EQ("", prefs_.GetString(kNew));
}

// Once tracked, a pref has an encrypted hash even while unset, so a value
// written beside it later does not pass as new.
TEST_F(GrowserPrefHashUpgradeTest, ValuePlantedForATrackedPrefIsReset) {
  base::DictValue contents = SavedByThePreviousVersion();
  Sign(contents, kNew, /*encrypted=*/true);
  contents.Set(kNew, "planted");
  Load(std::move(contents));
  EXPECT_EQ("", prefs_.GetString(kNew));
}

// The deferred pass writes its reset list back to the pref service; a reset
// of the synchronous pass stays on it.
TEST_F(GrowserPrefHashUpgradeTest, ResetsOfBothPassesAreRecorded) {
  base::DictValue contents = SavedByThePreviousVersion();
  contents.Set(kOld, "tampered");
  contents.Set(kNew, "forged");
  Sign(contents, kNew, /*encrypted=*/false);
  Load(std::move(contents));
  const base::ListValue& reset =
      prefs_.GetList(user_prefs::kTrackedPreferencesReset);
  EXPECT_TRUE(reset.contains(kOld));
  EXPECT_TRUE(reset.contains(kNew));
}

}  // namespace
