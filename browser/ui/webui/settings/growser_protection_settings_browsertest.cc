/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#509: Settings > Privacy and security > Browser protection offers a
// restart whenever a start-up setting differs from what this run started with.

#include <string>
#include <tuple>

#include "base/files/file_util.h"
#include "base/json/string_escape.h"
#include "base/path_service.h"
#include "base/strings/strcat.h"
#include "base/test/run_until.h"
#include "brave/browser/growser_launch_protection.h"
#include "brave/browser/growser_storage_crypto_startup.h"
#include "brave/common/pref_names.h"
#include "brave/components/growser_ru_trust/ru_trust_updater.h"
#include "brave/components/growser_storage_crypto/storage_key.h"
#include "brave/grit/brave_generated_resources.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "ui/base/l10n/l10n_util.h"

namespace {

// Finds the first element matching `selector` anywhere in the page, through
// every shadow root.
constexpr char kDeepQuery[] = R"(
  function deepQuery(selector, root = document) {
    const found = root.querySelector(selector);
    if (found) return found;
    for (const el of root.querySelectorAll('*')) {
      if (el.shadowRoot) {
        const inner = deepQuery(selector, el.shadowRoot);
        if (inner) return inner;
      }
    }
    return null;
  }
  function page() { return deepQuery('settings-growser-protection-subpage'); }
  function shown(id) {
    const p = page();
    return !!(p && p.shadowRoot && p.shadowRoot.querySelector('#' + id));
  }
)";

}  // namespace

class GrowserProtectionSettingsBrowserTest : public InProcessBrowserTest {
 protected:
  bool Js(const std::string& expression) {
    return content::EvalJs(
               browser()->tab_strip_model()->GetActiveWebContents(),
               base::StrCat({kDeepQuery, expression}))
        .ExtractBool();
  }

  [[nodiscard]] bool WaitForJs(const std::string& expression) {
    return base::test::RunUntil([&] { return Js(expression); });
  }
};

// Both switches flipped before the page opens - in another tab, or before a
// reload: the restart is offered without touching them, and taken back when
// they return to what the browser runs with.
IN_PROC_BROWSER_TEST_F(GrowserProtectionSettingsBrowserTest,
                       RestartFollowsTheSettingNotTheClick) {
  PrefService* local_state = g_browser_process->local_state();
  const bool strict_at_startup = growser::StrictLaunchProtectionAtStartup();
  const bool ru_trust_at_startup =
      growser_ru_trust::RuTrustUpdater::EnabledAtStartup();
  const bool encrypt_at_startup = growser::EncryptStorageAtStartup();
  local_state->SetBoolean(kGrowserStrictLaunchProtection, !strict_at_startup);
  local_state->SetBoolean(growser_ru_trust::kRuTrustEnabledPref,
                          !ru_trust_at_startup);
  local_state->SetBoolean(kGrowserEncryptStorage, !encrypt_at_startup);

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           GURL("chrome://settings/privacy")));
  ASSERT_TRUE(WaitForJs("!!page()"));
  EXPECT_TRUE(WaitForJs("shown('restart')"));
  EXPECT_TRUE(WaitForJs("shown('ruTrustRestart')"));
  EXPECT_TRUE(WaitForJs("shown('encryptStorageRestart')"));

  local_state->SetBoolean(kGrowserStrictLaunchProtection, strict_at_startup);
  local_state->SetBoolean(growser_ru_trust::kRuTrustEnabledPref,
                          ru_trust_at_startup);
  local_state->SetBoolean(kGrowserEncryptStorage, encrypt_at_startup);
  EXPECT_TRUE(WaitForJs("!shown('restart')"));
  EXPECT_TRUE(WaitForJs("!shown('ruTrustRestart')"));
  EXPECT_TRUE(WaitForJs("!shown('encryptStorageRestart')"));
}

// growser#502: where os_crypt protects the key (Windows, macOS, and Linux
// with a keyring) the row can be turned on, and says what it does. Linux
// browser tests run with --password-store=basic, no keyring: there the row
// is unavailable and says why.
IN_PROC_BROWSER_TEST_F(GrowserProtectionSettingsBrowserTest,
                       EncryptStorageRowIsUsable) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           GURL("chrome://settings/privacy")));
  ASSERT_TRUE(WaitForJs("shown('encryptStorage')"));
  constexpr char kRow[] =
      "page().shadowRoot.querySelector('#encryptStorage')";
#if BUILDFLAG(IS_LINUX)
  constexpr bool kProtected = false;
  constexpr int kSubLabel = IDS_SETTINGS_GROWSER_ENCRYPT_STORAGE_UNAVAILABLE;
#else
  constexpr bool kProtected = true;
  constexpr int kSubLabel = IDS_SETTINGS_GROWSER_ENCRYPT_STORAGE_DESC;
#endif
  EXPECT_TRUE(
      WaitForJs(base::StrCat({kProtected ? "!" : "", kRow, ".disabled"})));
  EXPECT_EQ(l10n_util::GetStringUTF8(kSubLabel),
            content::EvalJs(
                browser()->tab_strip_model()->GetActiveWebContents(),
                base::StrCat({kDeepQuery, kRow, ".subLabel"})));
}

// growser#502: encryption on, and its key unreadable this run.
class GrowserProtectionSettingsNoKeyBrowserTest
    : public GrowserProtectionSettingsBrowserTest {
 protected:
  void SetUpLocalStatePrefService(PrefService* local_state) override {
    GrowserProtectionSettingsBrowserTest::SetUpLocalStatePrefService(
        local_state);
    local_state->SetBoolean(kGrowserEncryptStorage, true);
  }

  bool SetUpUserDataDirectory() override {
    base::FilePath user_data;
    return base::PathService::Get(chrome::DIR_USER_DATA, &user_data) &&
           base::WriteFile(
               user_data.Append(growser_storage_crypto::kKeyFileName),
               "not a key");
  }
};

// The row says what turning it off costs, and can be turned off.
IN_PROC_BROWSER_TEST_F(GrowserProtectionSettingsNoKeyBrowserTest,
                       EncryptStorageRowWarnsWithoutTheKey) {
  ASSERT_TRUE(growser::StorageKeyMissing());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           GURL("chrome://settings/privacy")));
  ASSERT_TRUE(WaitForJs("shown('encryptStorage')"));
  constexpr char kRow[] =
      "page().shadowRoot.querySelector('#encryptStorage')";
  EXPECT_TRUE(WaitForJs(base::StrCat({"!", kRow, ".disabled"})));
  EXPECT_TRUE(WaitForJs(base::StrCat(
      {kRow, ".subLabel === ",
       base::GetQuotedJSONString(l10n_util::GetStringUTF8(
           IDS_SETTINGS_GROWSER_ENCRYPT_STORAGE_KEY_MISSING))})));
}

// growser#502: encryption off, and History still encrypted under a key this
// run cannot read.
class GrowserProtectionSettingsWaitingBrowserTest
    : public GrowserProtectionSettingsNoKeyBrowserTest {
 protected:
  void SetUpLocalStatePrefService(PrefService* local_state) override {
    GrowserProtectionSettingsBrowserTest::SetUpLocalStatePrefService(
        local_state);
  }

  bool SetUpUserDataDirectory() override {
    base::FilePath user_data;
    if (!GrowserProtectionSettingsNoKeyBrowserTest::SetUpUserDataDirectory() ||
        !base::PathService::Get(chrome::DIR_USER_DATA, &user_data)) {
      return false;
    }
    const base::FilePath profile = user_data.AppendASCII("Default");
    // The SQLite VFS's file magic, then bytes no key here matches.
    return base::CreateDirectory(profile) &&
           base::WriteFile(profile.AppendASCII("Preferences"), "{}") &&
           base::WriteFile(profile.AppendASCII("History"),
                           base::StrCat({"GrSqlDb1", std::string(4096, 'x')}));
  }
};

// The row says how to delete what waits, and can be turned on to do it.
IN_PROC_BROWSER_TEST_F(GrowserProtectionSettingsWaitingBrowserTest,
                       EncryptStorageRowSaysWhatWaits) {
  ASSERT_FALSE(growser::StorageKeyMissing());
  ASSERT_TRUE(growser::StorageDataWaitsForKey());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           GURL("chrome://settings/privacy")));
  ASSERT_TRUE(WaitForJs("shown('encryptStorage')"));
  constexpr char kRow[] =
      "page().shadowRoot.querySelector('#encryptStorage')";
  EXPECT_TRUE(WaitForJs(base::StrCat({"!", kRow, ".disabled"})));
  const std::string waiting =
      l10n_util::GetStringUTF8(IDS_SETTINGS_GROWSER_ENCRYPT_STORAGE_WAITING);
  std::ignore = WaitForJs(base::StrCat(
      {kRow, ".subLabel === ", base::GetQuotedJSONString(waiting)}));
  EXPECT_EQ(waiting,
            content::EvalJs(
                browser()->tab_strip_model()->GetActiveWebContents(),
                base::StrCat({kDeepQuery, kRow, ".subLabel"})));
}
