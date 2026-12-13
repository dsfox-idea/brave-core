/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#459: the new tab block in Settings > Get started.

#include <string>

#include "base/base_paths.h"
#include "base/files/file_path.h"
#include "base/path_service.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/test/run_until.h"
#include "brave/browser/new_tab/new_tab_shows_options.h"
#include "brave/browser/ntp_background/ntp_background_prefs.h"
#include "brave/components/constants/pref_names.h"
#include "brave/components/ntp_background_images/common/pref_names.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "ui/shell_dialogs/fake_select_file_dialog.h"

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
  function block() { return deepQuery('settings-brave-new-tab-page'); }
  function inBlock(id) {
    const b = block();
    return b && b.shadowRoot ? b.shadowRoot.querySelector('#' + id) : null;
  }
  function toggleShown() { return !!inBlock('showBackgroundImage'); }
)";

}  // namespace

class GrowserNewTabSettingsBrowserTest : public InProcessBrowserTest {
 protected:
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

  void SetShows(brave::NewTabPageShowsOptions option) {
    browser()->GetProfile()->GetPrefs()->SetInteger(kNewTabPageShowsOptions,
                                                 static_cast<int>(option));
  }
};

// "Show background images" means something only on the dashboard; a blank
// page or a homepage has no background to switch.
IN_PROC_BROWSER_TEST_F(GrowserNewTabSettingsBrowserTest,
                       BackgroundToggleOnlyWithTheDashboard) {
  SetShows(brave::NewTabPageShowsOptions::kDashboard);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("chrome://settings/getStarted")));
  ASSERT_TRUE(WaitForJs("!!block()"));
  EXPECT_TRUE(WaitForJs("toggleShown()"));

  SetShows(brave::NewTabPageShowsOptions::kBlankpage);
  EXPECT_TRUE(WaitForJs("!toggleShown()"));

  SetShows(brave::NewTabPageShowsOptions::kHomepage);
  // The default homepage is the new tab page, which is the dashboard.
  ASSERT_TRUE(brave::ShouldNewTabShowDashboard(browser()->GetProfile()));
  EXPECT_TRUE(WaitForJs("toggleShown()"));

  SetShows(brave::NewTabPageShowsOptions::kDashboard);
  EXPECT_TRUE(WaitForJs("toggleShown()"));
}

// The user's own image: uploaded under the toggle, it becomes the background;
// "Use standard image" puts the shipped ones back. The row exists only while
// the background is on.
IN_PROC_BROWSER_TEST_F(GrowserNewTabSettingsBrowserTest, OwnImage) {
  PrefService* prefs = browser()->GetProfile()->GetPrefs();
  SetShows(brave::NewTabPageShowsOptions::kDashboard);
  prefs->SetBoolean(
      ntp_background_images::prefs::kNewTabPageShowBackgroundImage, true);
  ui::FakeSelectFileDialog::Factory* dialogs =
      ui::FakeSelectFileDialog::RegisterFactory();

  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("chrome://settings/getStarted")));
  ASSERT_TRUE(WaitForJs("!!inBlock('uploadImage')"));
  EXPECT_TRUE(Js("!inBlock('resetImage')"));

  base::RunLoop opened;
  dialogs->SetOpenCallback(opened.QuitClosure());
  ASSERT_TRUE(Js("inBlock('uploadImage').click(); true"));
  opened.Run();
  base::FilePath image =
      base::PathService::CheckedGet(base::DIR_SRC_TEST_DATA_ROOT)
          .AppendASCII("brave/test/data/ntp_background/background.jpg");
  ASSERT_TRUE(dialogs->GetLastDialog()->CallFileSelected(image, "jpg"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return NTPBackgroundPrefs(prefs).IsCustomImageType(); }));
  EXPECT_EQ(1u, NTPBackgroundPrefs(prefs).GetCustomImageList().size());
  EXPECT_TRUE(WaitForJs("!!inBlock('resetImage')"));

  ASSERT_TRUE(Js("inBlock('resetImage').click(); true"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return NTPBackgroundPrefs(prefs).IsBraveType(); }));
  EXPECT_TRUE(WaitForJs("!inBlock('resetImage')"));

  prefs->SetBoolean(
      ntp_background_images::prefs::kNewTabPageShowBackgroundImage, false);
  EXPECT_TRUE(WaitForJs("!inBlock('ownImage')"));
}

// The switch in Settings turns the background off: it was bound to a `prefs`
// object this page never receives, so clicking it changed nothing.
IN_PROC_BROWSER_TEST_F(GrowserNewTabSettingsBrowserTest,
                       ToggleTurnsTheBackgroundOff) {
  PrefService* prefs = browser()->GetProfile()->GetPrefs();
  SetShows(brave::NewTabPageShowsOptions::kDashboard);
  prefs->SetBoolean(
      ntp_background_images::prefs::kNewTabPageShowBackgroundImage, true);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("chrome://settings/getStarted")));
  ASSERT_TRUE(WaitForJs("toggleShown()"));
  EXPECT_TRUE(WaitForJs("inBlock('showBackgroundImage').checked"));

  ASSERT_TRUE(Js("inBlock('showBackgroundImage').click(); true"));
  EXPECT_TRUE(base::test::RunUntil([&] {
    return !prefs->GetBoolean(
        ntp_background_images::prefs::kNewTabPageShowBackgroundImage);
  }));
}

// A direct link to the new tab settings used to render an empty page.
IN_PROC_BROWSER_TEST_F(GrowserNewTabSettingsBrowserTest,
                       NewTabPathShowsTheBlock) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           GURL("chrome://settings/newTab")));
  EXPECT_TRUE(WaitForJs(
      "!!block() && block().getBoundingClientRect().height > 0"));
}
