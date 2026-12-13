// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/path_service.h"
#include "base/values.h"
#include "brave/components/webharvester/webharvester.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/common/chrome_constants.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/test_launcher.h"

namespace {

bool HasConsent(BrowserWindowInterface* browser) {
  return browser->GetProfile()->GetPrefs()->GetBoolean(webharvester::kConsentPref);
}

// brave-core#124: the consent to run webharvester is a tracked pref, so only
// the browser can give it. Windows and macOS enforce tracked prefs; Linux
// does not.
using GrowserWebharvesterConsentTrackedTest = InProcessBrowserTest;

IN_PROC_BROWSER_TEST_F(GrowserWebharvesterConsentTrackedTest,
                       PRE_UsersOwnConsentSurvivesRestart) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(webharvester::kConsentPref,
                                               true);
}

IN_PROC_BROWSER_TEST_F(GrowserWebharvesterConsentTrackedTest,
                       UsersOwnConsentSurvivesRestart) {
  EXPECT_TRUE(HasConsent(browser()));
}

// Between the two starts another program writes the consent into the
// profile's Preferences file.
class GrowserWebharvesterForgedConsentTest : public InProcessBrowserTest {
 protected:
  bool SetUpUserDataDirectory() override {
    if (content::IsPreTest()) {
      return true;
    }
    base::FilePath user_data_dir;
    CHECK(base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir));
    const base::FilePath preferences =
        user_data_dir.AppendASCII(chrome::kInitialProfile)
            .Append(chrome::kPreferencesFilename);
    std::string json;
    if (!base::ReadFileToString(preferences, &json)) {
      return false;
    }
    std::optional<base::DictValue> dict =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    if (!dict) {
      return false;
    }
    dict->SetByDottedPath(webharvester::kConsentPref, true);
    std::optional<std::string> forged = base::WriteJson(*dict);
    return forged && base::WriteFile(preferences, *forged);
  }
};

IN_PROC_BROWSER_TEST_F(GrowserWebharvesterForgedConsentTest,
                       PRE_ConsentWrittenByAnotherProgramDoesNotCount) {
  EXPECT_FALSE(HasConsent(browser()));
}

IN_PROC_BROWSER_TEST_F(GrowserWebharvesterForgedConsentTest,
                       ConsentWrittenByAnotherProgramDoesNotCount) {
  EXPECT_FALSE(HasConsent(browser()));
}

}  // namespace
