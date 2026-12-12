/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// brave-core#115: "Update the browser" in Settings > System, end to end -
// local state, the Sparkle glue (a fake updater underneath), the About page
// and the settings row.

#include <string>

#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/test/run_until.h"
#import "brave/browser/mac/fake_sparkle.h"
#import "brave/browser/mac/sparkle_glue.h"
#include "brave/common/pref_names.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/upgrade_detector/build_state.h"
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
  function row() { return deepQuery('growser-updates-row'); }
  function inRow(id) {
    const r = row();
    return r && r.shadowRoot ? r.shadowRoot.getElementById(id) : null;
  }
)";

}  // namespace

class GrowserUpdatesBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    glue_ = [[SparkleGlue alloc] init];
    updater_ = [[FakeSUUpdater alloc] init];
    updater_.driver = [[FakeSUUpdateDriver alloc] init];
    [glue_ setUpdaterForTesting:updater_];
    [SparkleGlue setSharedSparkleGlueForTesting:glue_];
  }

  void TearDownOnMainThread() override {
    [SparkleGlue setSharedSparkleGlueForTesting:nil];
    InProcessBrowserTest::TearDownOnMainThread();
  }

  PrefService* local_state() { return g_browser_process->local_state(); }

  content::WebContents* contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  bool Js(const std::string& expression) {
    return content::EvalJs(contents(), base::StrCat({kDeepQuery, expression}))
        .ExtractBool();
  }

  [[nodiscard]] bool WaitForJs(const std::string& expression) {
    return base::test::RunUntil([&] { return Js(expression); });
  }

  SparkleGlue* __strong glue_;
  FakeSUUpdater* __strong updater_;
};

IN_PROC_BROWSER_TEST_F(GrowserUpdatesBrowserTest, OnByDefault) {
  EXPECT_TRUE(local_state()->GetBoolean(kGrowserUpdatesEnabled));
}

// The setting reaches Sparkle without a restart, both ways.
IN_PROC_BROWSER_TEST_F(GrowserUpdatesBrowserTest, SettingReachesSparkle) {
  local_state()->SetBoolean(kGrowserUpdatesEnabled, false);
  EXPECT_FALSE([glue_ automaticUpdatesEnabled]);
  EXPECT_FALSE(updater_.automaticallyChecks);

  local_state()->SetBoolean(kGrowserUpdatesEnabled, true);
  EXPECT_TRUE([glue_ automaticUpdatesEnabled]);
  EXPECT_EQ(1, updater_.checkCount);
}

// Opening About checks for updates - unless updates are off.
IN_PROC_BROWSER_TEST_F(GrowserUpdatesBrowserTest, AboutPageChecksOnlyWhileOn) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("chrome://settings/help")));
  ASSERT_TRUE(base::test::RunUntil([&] { return updater_.checkCount == 1; }));

  local_state()->SetBoolean(kGrowserUpdatesEnabled, false);
  const int checks = updater_.checkCount;
  // A fresh About page with the earlier check over - a check still running
  // would be shown rather than repeated, which proves nothing.
  SimulateSparkleDidNotFindUpdate(glue_, updater_);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return [glue_ recentStatus] == kAutoupdateCurrent; }));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("chrome://settings/help")));
  ASSERT_TRUE(content::WaitForLoadStop(contents()));
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(checks, updater_.checkCount);
}

IN_PROC_BROWSER_TEST_F(GrowserUpdatesBrowserTest, SystemRowAsksBeforeTurningOff) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("chrome://settings/system")));
  ASSERT_TRUE(WaitForJs("!!inRow('toggle')"));
  EXPECT_TRUE(Js("inRow('toggle').checked"));
  EXPECT_TRUE(Js("!inRow('offStatus')"));

  // Unchecking asks; Cancel keeps updates on.
  ASSERT_TRUE(Js("inRow('toggle').click(); true"));
  ASSERT_TRUE(WaitForJs("!!inRow('confirm') && inRow('confirm').open"));
  ASSERT_TRUE(Js("inRow('cancel').click(); true"));
  ASSERT_TRUE(WaitForJs("!inRow('confirm') && inRow('toggle').checked"));
  EXPECT_TRUE(local_state()->GetBoolean(kGrowserUpdatesEnabled));
  EXPECT_TRUE([glue_ automaticUpdatesEnabled]);

  // Confirming turns them off, and the row turns red.
  ASSERT_TRUE(Js("inRow('toggle').click(); true"));
  ASSERT_TRUE(WaitForJs("!!inRow('turnOff')"));
  ASSERT_TRUE(Js("inRow('turnOff').click(); true"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return !local_state()->GetBoolean(kGrowserUpdatesEnabled); }));
  EXPECT_FALSE([glue_ automaticUpdatesEnabled]);
  ASSERT_TRUE(WaitForJs("!!inRow('offStatus')"));
  EXPECT_TRUE(Js("inRow('toggle').classList.contains('off')"));

  // "Check now" runs exactly one check and leaves updates off. The button
  // sits inside the toggle row, so a click that reaches the row would also
  // turn updates back on - and run a second check.
  const int checks = updater_.checkCount;
  ASSERT_TRUE(Js("inRow('checkNow').click(); true"));
  ASSERT_TRUE(
      base::test::RunUntil([&] { return updater_.checkCount == checks + 1; }));
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(checks + 1, updater_.checkCount);
  EXPECT_FALSE(local_state()->GetBoolean(kGrowserUpdatesEnabled));
  EXPECT_TRUE(WaitForJs("!!inRow('checkStatus')"));

  // Turning updates back on needs no confirmation, and the red goes.
  ASSERT_TRUE(Js("inRow('toggle').click(); true"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return local_state()->GetBoolean(kGrowserUpdatesEnabled); }));
  ASSERT_TRUE(WaitForJs("!inRow('offStatus')"));
  EXPECT_TRUE(Js("!inRow('toggle').classList.contains('off')"));

  // Off again: the last spell's check result is not shown.
  ASSERT_TRUE(Js("inRow('toggle').click(); true"));
  ASSERT_TRUE(WaitForJs("!!inRow('turnOff')"));
  ASSERT_TRUE(Js("inRow('turnOff').click(); true"));
  ASSERT_TRUE(WaitForJs("!!inRow('offStatus')"));
  EXPECT_TRUE(Js("!inRow('checkStatus')"));
}

// The app menu's "relaunch to update" goes with the dropped update, not at
// the upgrade detector's next poll two hours later.
IN_PROC_BROWSER_TEST_F(GrowserUpdatesBrowserTest,
                       TurningOffClearsThePendingUpgrade) {
  SimulateSparkleUpdateWillBeInstalledOnQuit(glue_, updater_);
  BuildState* build_state = g_browser_process->GetBuildState();
  build_state->SetUpdate(BuildState::UpdateType::kNormalUpdate,
                         base::Version("999.0.0.0"), std::nullopt);

  local_state()->SetBoolean(kGrowserUpdatesEnabled, false);
  EXPECT_EQ(1, updater_.driver.abortCount);
  EXPECT_EQ(BuildState::UpdateType::kNone, build_state->update_type());
}
