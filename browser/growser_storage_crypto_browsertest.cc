/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#502 end to end: with "Encrypt site data and history" on, what a
// site stores and the history of visiting it survive restarts and never
// reach the disk readable; turned off, they come back in the clear.
//
// The files are read before the browser starts (History is locked while it
// runs). The last start reads them in the clear: the proof that the reading
// sees these values when they are there.

#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_enumerator.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "base/strings/string_util.h"
#include "brave/common/pref_names.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_constants.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

// A fixed port: the site's storage belongs to its origin, port included.
constexpr uint16_t kPort = 39502;

constexpr std::string_view kSecrets[] = {
    "growser-secret-local-storage",
    "growser-secret-indexeddb",
    "growser-secret-blob",
    "growser-secret-history",
};

// The profile's files that storage encryption covers.
constexpr const char* kCovered[] = {
    "History",   "Favicons",      "Top Sites",       "Shortcuts",
    "Network Action Predictor",   "Local Storage",   "IndexedDB",
};

constexpr char kWrite[] = R"(
  (async () => {
    localStorage.setItem('k', 'growser-secret-local-storage');
    const db = await new Promise((resolve, reject) => {
      const open = indexedDB.open('growser', 1);
      open.onupgradeneeded = () => open.result.createObjectStore('s');
      open.onsuccess = () => resolve(open.result);
      open.onerror = () => reject(open.error);
    });
    await new Promise((resolve, reject) => {
      const tx = db.transaction('s', 'readwrite');
      tx.objectStore('s').put('growser-secret-indexeddb', 'value');
      tx.objectStore('s').put(new Blob(['growser-secret-blob']), 'blob');
      tx.oncomplete = resolve;
      tx.onerror = () => reject(tx.error);
    });
    db.close();
    return true;
  })()
)";

constexpr char kRead[] = R"(
  (async () => {
    const db = await new Promise((resolve, reject) => {
      const open = indexedDB.open('growser', 1);
      open.onsuccess = () => resolve(open.result);
      open.onerror = () => reject(open.error);
    });
    const get = key => new Promise((resolve, reject) => {
      const request = db.transaction('s').objectStore('s').get(key);
      request.onsuccess = () => resolve(request.result);
      request.onerror = () => reject(request.error);
    });
    const value = await get('value');
    const blob = await get('blob');
    const text = blob ? await blob.text() : 'no blob';
    db.close();
    return [localStorage.getItem('k'), value, text].join(' ');
  })()
)";

constexpr char kReadBack[] =
    "growser-secret-local-storage growser-secret-indexeddb "
    "growser-secret-blob";

}  // namespace

class GrowserStorageCryptoBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUp() override {
    ASSERT_TRUE(embedded_test_server()->InitializeAndListen(kPort));
    InProcessBrowserTest::SetUp();
  }

  void SetUpLocalStatePrefService(PrefService* local_state) override {
    InProcessBrowserTest::SetUpLocalStatePrefService(local_state);
    const std::string_view name =
        testing::UnitTest::GetInstance()->current_test_info()->name();
    // On for PRE_PRE_PRE_ and PRE_PRE_, off for PRE_ and the last.
    local_state->SetBoolean(kGrowserEncryptStorage,
                            base::StartsWith(name, "PRE_PRE_"));
  }

  // Reads the covered files before the browser opens them.
  bool SetUpUserDataDirectory() override {
    base::FilePath user_data;
    if (!base::PathService::Get(chrome::DIR_USER_DATA, &user_data)) {
      return false;
    }
    const base::FilePath profile =
        user_data.AppendASCII(chrome::kInitialProfile);
    for (const char* name : kCovered) {
      const base::FilePath path = profile.AppendASCII(name);
      if (base::DirectoryExists(path)) {
        base::FileEnumerator files(path, true, base::FileEnumerator::FILES);
        for (base::FilePath file = files.Next(); !file.empty();
             file = files.Next()) {
          Read(file);
        }
      } else if (base::PathExists(path)) {
        Read(path);
      }
    }
    std::string history;
    base::ReadFileToString(profile.AppendASCII("History"), &history);
    history_head_ = history.substr(0, 8);
    return true;
  }

  void Read(const base::FilePath& file) {
    std::string bytes;
    if (base::ReadFileToString(file, &bytes)) {
      ++files_read_;
      bytes_ += bytes;
    }
  }

  // The secrets found in what SetUpUserDataDirectory() read.
  std::vector<std::string_view> Found() const {
    std::vector<std::string_view> found;
    for (std::string_view secret : kSecrets) {
      if (bytes_.find(secret) != std::string::npos) {
        found.push_back(secret);
      }
    }
    return found;
  }

  GURL Page() {
    embedded_test_server()->StartAcceptingConnections();
    return embedded_test_server()->GetURL("/title1.html?growser-secret-history");
  }

  bool HistoryHasThePage() {
    ui_test_utils::HistoryEnumerator history(browser()->GetProfile());
    for (const GURL& url : history.urls()) {
      if (url.query() == "growser-secret-history") {
        return true;
      }
    }
    return false;
  }

  content::WebContents* Tab() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  std::string bytes_;
  int files_read_ = 0;
  std::string history_head_;
};

// The setting on: a page stores its data and is visited.
IN_PROC_BROWSER_TEST_F(GrowserStorageCryptoBrowserTest, PRE_PRE_PRE_Survives) {
  const auto crypto = growser_storage_crypto::GetStorageCrypto();
  ASSERT_TRUE(crypto && crypto->encrypt && crypto->key)
      << "no protected key here; the test needs one";
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), Page()));
  EXPECT_EQ(true, content::EvalJs(Tab(), kWrite));
}

// Still on: nothing of it on disk, all of it back in the browser.
IN_PROC_BROWSER_TEST_F(GrowserStorageCryptoBrowserTest, PRE_PRE_Survives) {
  EXPECT_GT(files_read_, 5);
  EXPECT_EQ("GrSqlDb1", history_head_);
  EXPECT_TRUE(Found().empty()) << "readable on disk: " << Found().front();

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), Page()));
  EXPECT_EQ(kReadBack, content::EvalJs(Tab(), kRead));
  EXPECT_TRUE(HistoryHasThePage());
}

// Turned off: the data moves back and is all there.
IN_PROC_BROWSER_TEST_F(GrowserStorageCryptoBrowserTest, PRE_Survives) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), Page()));
  EXPECT_EQ(kReadBack, content::EvalJs(Tab(), kRead));
  EXPECT_TRUE(HistoryHasThePage());
}

// And on disk in the clear, as without encryption.
IN_PROC_BROWSER_TEST_F(GrowserStorageCryptoBrowserTest, Survives) {
  EXPECT_EQ("SQLite f", history_head_);
  EXPECT_EQ(std::size(kSecrets), Found().size());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), Page()));
  EXPECT_EQ(kReadBack, content::EvalJs(Tab(), kRead));
}
