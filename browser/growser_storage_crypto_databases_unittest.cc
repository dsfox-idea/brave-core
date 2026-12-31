/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// History and the databases beside it go through the encrypting VFS
// (growser#502): each opens its file the way Chromium does, and the file
// on disk must be ours.

#include <memory>
#include <string>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/test/scoped_feature_list.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "chrome/browser/predictors/predictor_database.h"
#include "chrome/test/base/testing_profile.h"
#include "components/favicon/core/favicon_database.h"
#include "components/history/core/browser/features.h"
#include "components/history/core/browser/top_sites_database.h"
#include "components/history/core/browser/url_row.h"
#include "components/history/core/test/test_history_database.h"
#include "components/omnibox/browser/shortcuts_database.h"
#include "content/public/test/browser_task_environment.h"
#include "content/public/test/test_utils.h"
#include "sql/init_status.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace growser_storage_crypto {

namespace {

constexpr char kOurMagic[] = "GrSqlDb1";

}  // namespace

class GrowserStorageCryptoDatabasesTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    DataKey key;
    key.fill(7);
    SetStorageCrypto(StorageCrypto(true, key));
  }
  void TearDown() override { ResetStorageCryptoForTesting(); }

  base::FilePath Path(const char* name) const {
    return temp_.GetPath().AppendASCII(name);
  }

  // The file's first bytes: our header when the database went through us.
  static std::string Head(const base::FilePath& path) {
    std::string bytes;
    base::ReadFileToString(path, &bytes);
    return bytes.substr(0, sizeof(kOurMagic) - 1);
  }

  content::BrowserTaskEnvironment task_environment_;
  base::ScopedTempDir temp_;
};

TEST_F(GrowserStorageCryptoDatabasesTest, History) {
  const base::FilePath path = Path("History");
  {
    history::TestHistoryDatabase db;
    ASSERT_EQ(sql::INIT_OK, db.Init(path));
  }
  EXPECT_EQ(kOurMagic, Head(path));
}

// A journal's keystream is used once: History commits through a TRUNCATE
// journal, which starts afresh with a new nonce, even when its WAL
// experiment is on. A refused WAL would leave SQLite's default journal, which
// under exclusive locking keeps its bytes and rewrites the same offsets.
TEST_F(GrowserStorageCryptoDatabasesTest, HistoryJournalStartsAfreshEachCommit) {
  base::test::ScopedFeatureList wal(history::kHistoryDatabaseWriteAheadLogging);
  history::TestHistoryDatabase db;
  ASSERT_EQ(sql::INIT_OK, db.Init(Path("History")));
  ASSERT_TRUE(db.AddURL(history::URLRow(GURL("https://a.test/"))));
  // The nonce prefix at most: no page image is left behind.
  EXPECT_LE(base::GetFileSize(Path("History-journal")).value_or(0), 32);
}

TEST_F(GrowserStorageCryptoDatabasesTest, Favicons) {
  const base::FilePath path = Path("Favicons");
  {
    favicon::FaviconDatabase db;
    ASSERT_EQ(sql::INIT_OK, db.Init(path));
  }
  EXPECT_EQ(kOurMagic, Head(path));
}

TEST_F(GrowserStorageCryptoDatabasesTest, TopSites) {
  const base::FilePath path = Path("Top Sites");
  {
    history::TopSitesDatabase db;
    ASSERT_TRUE(db.Init(path));
  }
  EXPECT_EQ(kOurMagic, Head(path));
}

TEST_F(GrowserStorageCryptoDatabasesTest, Shortcuts) {
  const base::FilePath path = Path("Shortcuts");
  {
    auto db = base::MakeRefCounted<ShortcutsDatabase>(path);
    ASSERT_TRUE(db->Init());
  }
  EXPECT_EQ(kOurMagic, Head(path));
}

TEST_F(GrowserStorageCryptoDatabasesTest, NetworkActionPredictor) {
  TestingProfile::Builder builder;
  builder.SetPath(temp_.GetPath());
  std::unique_ptr<TestingProfile> profile = builder.Build();
  {
    auto db = std::make_unique<predictors::PredictorDatabase>(
        profile.get(), base::SequencedTaskRunner::GetCurrentDefault());
    content::RunAllTasksUntilIdle();
    db.reset();
    content::RunAllTasksUntilIdle();
  }
  EXPECT_EQ(kOurMagic, Head(Path("Network Action Predictor")));
}

// The VFS has no WAL: a WAL switch is answered with a rollback journal, so
// History keeps working, but with WAL's lighter syncing. When upstream turns
// WAL on for History, this fails at the merge and the VFS needs a WAL.
TEST(GrowserStorageCryptoWalTest, HistoryStaysOnARollbackJournal) {
  EXPECT_EQ(base::FEATURE_DISABLED_BY_DEFAULT,
            history::kHistoryDatabaseWriteAheadLogging.GetDefaultState());
}

}  // namespace growser_storage_crypto
