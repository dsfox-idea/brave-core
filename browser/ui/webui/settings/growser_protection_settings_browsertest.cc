/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#509: Settings > Privacy and security > Browser protection offers a
// restart whenever a start-up setting differs from what this run started with.

#include <string>

#include "base/strings/strcat.h"
#include "base/test/run_until.h"
#include "brave/browser/growser_launch_protection.h"
#include "brave/common/pref_names.h"
#include "brave/components/growser_ru_trust/ru_trust_updater.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"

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
  local_state->SetBoolean(kGrowserStrictLaunchProtection, !strict_at_startup);
  local_state->SetBoolean(growser_ru_trust::kRuTrustEnabledPref,
                          !ru_trust_at_startup);

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           GURL("chrome://settings/privacy")));
  ASSERT_TRUE(WaitForJs("!!page()"));
  EXPECT_TRUE(WaitForJs("shown('restart')"));
  EXPECT_TRUE(WaitForJs("shown('ruTrustRestart')"));

  local_state->SetBoolean(kGrowserStrictLaunchProtection, strict_at_startup);
  local_state->SetBoolean(growser_ru_trust::kRuTrustEnabledPref,
                          ru_trust_at_startup);
  EXPECT_TRUE(WaitForJs("!shown('restart')"));
  EXPECT_TRUE(WaitForJs("!shown('ruTrustRestart')"));
}
