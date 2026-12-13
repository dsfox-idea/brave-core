// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "chrome/browser/browser_process.h"
#include "chrome/common/chrome_constants.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/policy/core/common/policy_pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"

namespace {

// brave-core#129: chrome://policy/test, or anything that can write Local
// State, saves policies for the next start. Our build has no local test
// provider to apply them to, and the start used to crash on it, every time.
class GrowserLocalTestPoliciesTest : public InProcessBrowserTest {
 protected:
  bool SetUpUserDataDirectory() override {
    base::FilePath user_data_dir;
    CHECK(base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir));
    return base::WriteFile(user_data_dir.Append(chrome::kLocalStateFilename),
                           R"({"local_test_policies_for_next_startup": "[]"})");
  }
};

IN_PROC_BROWSER_TEST_F(GrowserLocalTestPoliciesTest,
                       SavedPoliciesAreDroppedAtStart) {
  EXPECT_TRUE(
      g_browser_process->local_state()
          ->GetString(policy::policy_prefs::kLocalTestPoliciesForNextStartup)
          .empty());
}

}  // namespace
