// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/storage_crypto/history_vfs.h"

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "brave/components/storage_crypto/storage_crypto.h"
#include "components/history/core/browser/history_database.h"
#include "sql/database.h"
#include "sql/statement.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/sqlite/sqlite3.h"

namespace growser::history_vfs {
namespace {

class HistoryVfsTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(dir_.CreateUniqueTempDir());
    path_ = dir_.GetPath().AppendASCII("History");
  }

  sql::Database Encrypted() {
    return sql::Database(sql::DatabaseOptions()
                             .set_vfs_name_discouraged(kName)
                             .set_mmap_enabled(false)
                             .set_wal_mode(false),
                         "History");
  }

  void Seed(sql::Database& db) {
    ASSERT_TRUE(db.Execute("CREATE TABLE urls(url TEXT, title TEXT)"));
    ASSERT_TRUE(
        db.Execute("INSERT INTO urls VALUES('https://private.example/secret', "
                   "'SecretTitle')"));
    ASSERT_TRUE(db.Execute("CREATE INDEX by_url ON urls(url)"));
  }

  void Check(sql::Database& db) {
    sql::Statement rows(db.GetUniqueStatement(
        "SELECT title FROM urls WHERE url LIKE '%private.example%'"));
    ASSERT_TRUE(rows.Step());
    EXPECT_EQ(rows.ColumnString(0), "SecretTitle");
    EXPECT_FALSE(rows.Step());
  }

  void CheckFile(const base::FilePath& path) {
    std::string bytes;
    ASSERT_TRUE(base::ReadFileToString(path, &bytes));
    EXPECT_TRUE(storage_crypto::IsEncrypted(bytes));
    EXPECT_EQ(bytes.find("private.example"), std::string::npos);
    EXPECT_EQ(bytes.find("SecretTitle"), std::string::npos);
    EXPECT_EQ(bytes.find("SQLite format 3"), std::string::npos);
  }

  base::ScopedTempDir dir_;
  base::FilePath path_;
};

TEST_F(HistoryVfsTest, ChromiumHistorySchemaMigration) {
  {
    history::HistoryDatabase original(0, 1);
    ASSERT_EQ(original.Init(path_), sql::INIT_OK);
    ASSERT_TRUE(original.GetDBForTesting().Execute(
        "INSERT INTO "
        "urls(url,title,visit_count,typed_count,last_visit_time,hidden)"
        " VALUES('https://private.example/secret','SecretTitle',1,1,1,0)"));
  }
  storage_crypto::ScopedTestKey key;
  {
    history::HistoryDatabase migrated(0, 1);
    ASSERT_EQ(migrated.Init(path_), sql::INIT_OK);
    Check(migrated.GetDBForTesting());
    ASSERT_TRUE(migrated.GetDBForTesting().Execute(
        "UPDATE urls SET visit_count=visit_count+1"));
  }
  CheckFile(path_);
  history::HistoryDatabase reopened(0, 1);
  ASSERT_EQ(reopened.Init(path_), sql::INIT_OK);
  Check(reopened.GetDBForTesting());
  sql::Statement count(reopened.GetDBForTesting().GetUniqueStatement(
      "SELECT visit_count FROM urls"));
  ASSERT_TRUE(count.Step());
  EXPECT_EQ(count.ColumnInt(0), 2);
}

TEST_F(HistoryVfsTest, LargeDatabaseMigrationAndDeletion) {
  storage_crypto::ScopedTestKey key;
  {
    sql::Database plain("History");
    ASSERT_TRUE(plain.Open(path_));
    Seed(plain);
    ASSERT_TRUE(plain.Execute(
        "WITH RECURSIVE n(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM n "
        "WHERE i<20000) INSERT INTO urls SELECT "
        "'https://private.example/secret/'||i,'SecretTitle'||i FROM n"));
  }
  ASSERT_TRUE(Prepare(path_));
  CheckFile(path_);
  {
    auto db = Encrypted();
    ASSERT_TRUE(db.Open(path_));
    sql::Statement count(db.GetUniqueStatement("SELECT count(*) FROM urls"));
    ASSERT_TRUE(count.Step());
    EXPECT_EQ(count.ColumnInt(0), 20001);
    count.Reset(true);
    ASSERT_TRUE(db.Execute("DELETE FROM urls WHERE title != 'SecretTitle'"));
    ASSERT_TRUE(db.Execute("VACUUM"));
  }
  auto db = Encrypted();
  ASSERT_TRUE(db.Open(path_));
  Check(db);
}

TEST_F(HistoryVfsTest, BusySourceIsNotReplaced) {
  storage_crypto::ScopedTestKey key;
  sql::Database plain("History");
  ASSERT_TRUE(plain.Open(path_));
  Seed(plain);
  ASSERT_TRUE(plain.Execute("BEGIN EXCLUSIVE"));
  EXPECT_FALSE(Prepare(path_));
  ASSERT_TRUE(plain.Execute("ROLLBACK"));
  Check(plain);
}

TEST_F(HistoryVfsTest, MigrationAndRollback) {
  storage_crypto::ScopedTestKey key;
  {
    sql::Database plain("History");
    ASSERT_TRUE(plain.Open(path_));
    Seed(plain);
  }
  ASSERT_TRUE(Prepare(path_));
  CheckFile(path_);
  {
    auto db = Encrypted();
    ASSERT_TRUE(db.Open(path_));
    Check(db);
    ASSERT_TRUE(db.Execute("BEGIN; DELETE FROM urls"));
    CheckFile(sql::Database::JournalPath(path_));
    ASSERT_TRUE(db.Execute("ROLLBACK"));
    Check(db);
    ASSERT_TRUE(db.Execute("VACUUM"));
  }
  ASSERT_TRUE(Prepare(path_));
  auto db = Encrypted();
  ASSERT_TRUE(db.Open(path_));
  Check(db);
}

TEST_F(HistoryVfsTest, MissingKeyAndUnknownFormatPreserveOriginal) {
  ASSERT_TRUE(base::WriteFile(path_, "untouched history"));
  EXPECT_FALSE(Prepare(path_));
  storage_crypto::ScopedTestKey key;
  EXPECT_FALSE(Prepare(path_));
  std::string bytes;
  ASSERT_TRUE(base::ReadFileToString(path_, &bytes));
  EXPECT_EQ(bytes, "untouched history");
}

TEST_F(HistoryVfsTest, MigrateCommittedWalAfterUncleanShutdown) {
  storage_crypto::ScopedTestKey key;
  const auto live = dir_.GetPath().AppendASCII("source");
  const auto wal = [](const base::FilePath& path) {
    return base::FilePath(path.value() + "-wal");
  };
  {
    sql::Database db(sql::DatabaseOptions().set_wal_mode(true), "History");
    ASSERT_TRUE(db.Open(live));
    Seed(db);
    ASSERT_TRUE(base::CopyFile(live, path_));
    ASSERT_TRUE(base::CopyFile(wal(live), wal(path_)));
  }
  ASSERT_TRUE(Prepare(path_));
  CheckFile(path_);
  EXPECT_FALSE(base::PathExists(wal(path_)));
  auto db = Encrypted();
  ASSERT_TRUE(db.Open(path_));
  Check(db);
}

TEST_F(HistoryVfsTest, RecoverHotJournal) {
  storage_crypto::ScopedTestKey key;
  ASSERT_TRUE(Prepare(path_));
  const auto recovered = dir_.GetPath().AppendASCII("recovery");
  {
    auto db = Encrypted();
    ASSERT_TRUE(db.Open(path_));
    Seed(db);
    ASSERT_TRUE(db.Execute("PRAGMA cache_size=4"));
    ASSERT_TRUE(db.Execute("BEGIN; DELETE FROM urls"));
    ASSERT_TRUE(db.Execute(
        "WITH RECURSIVE n(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM n "
        "WHERE i<100) INSERT INTO urls SELECT 'temp',zeroblob(4096) FROM n"));
    ASSERT_TRUE(base::CopyFile(path_, recovered));
    ASSERT_TRUE(base::CopyFile(sql::Database::JournalPath(path_),
                               sql::Database::JournalPath(recovered)));
    ASSERT_TRUE(db.Execute("ROLLBACK"));
  }
  ASSERT_TRUE(Prepare(recovered));
  auto db = Encrypted();
  ASSERT_TRUE(db.Open(recovered));
  Check(db);
  sql::Statement count(db.GetUniqueStatement("SELECT count(*) FROM urls"));
  ASSERT_TRUE(count.Step());
  EXPECT_EQ(count.ColumnInt(0), 1);
}

TEST_F(HistoryVfsTest, TamperingFailsWithoutErasingDatabase) {
  storage_crypto::ScopedTestKey key;
  ASSERT_TRUE(Prepare(path_));
  {
    auto db = Encrypted();
    ASSERT_TRUE(db.Open(path_));
    Seed(db);
  }
  std::string damaged;
  ASSERT_TRUE(base::ReadFileToString(path_, &damaged));
  ASSERT_GT(damaged.size(), 100u);
  damaged[99] ^= 1;
  ASSERT_TRUE(base::WriteFile(path_, damaged));
  sqlite3* db = nullptr;
  int rc =
      sqlite3_open_v2(path_.value().c_str(), &db, SQLITE_OPEN_READWRITE, kName);
  if (rc == SQLITE_OK) {
    rc = sqlite3_exec(db, "SELECT * FROM urls", nullptr, nullptr, nullptr);
  }
  EXPECT_EQ(rc, SQLITE_IOERR);
  sqlite3_close(db);
  std::string after;
  ASSERT_TRUE(base::ReadFileToString(path_, &after));
  EXPECT_EQ(damaged, after);
}

TEST_F(HistoryVfsTest, HistoryFailureLeavesOtherStoresUsable) {
  storage_crypto::ScopedTestKey key;
  const auto other = dir_.GetPath().AppendASCII("Other");
  sql::Database unrelated("History");
  ASSERT_TRUE(unrelated.Open(other));
  Seed(unrelated);
  auto setting = storage_crypto::Seal("value", "extension-local:test");
  ASSERT_TRUE(setting);
  for (bool truncate : {false, true}) {
    const auto path = dir_.GetPath().AppendASCII(truncate ? "Short" : "Torn");
    {
      history::HistoryDatabase original(0, 1);
      ASSERT_EQ(original.Init(path), sql::INIT_OK);
    }
    std::string bytes;
    ASSERT_TRUE(base::ReadFileToString(path, &bytes));
    constexpr size_t kRecordBytes = 4096 + storage_crypto::kOverhead;
    ASSERT_GT(bytes.size(), kRecordBytes);
    if (truncate) {
      bytes.resize(bytes.size() - kRecordBytes);
    } else {
      bytes[250] ^= 1;
    }
    ASSERT_TRUE(base::WriteFile(path, bytes));
    history::HistoryDatabase damaged(0, 1);
    damaged.set_error_callback(base::BindRepeating([](int, sql::Statement*) {}));
    EXPECT_EQ(damaged.Init(path), sql::INIT_FAILURE);
    damaged.reset_error_callback();
    Check(unrelated);
    EXPECT_EQ(storage_crypto::Open(*setting, "extension-local:test"), "value");
    EXPECT_FALSE(storage_crypto::Open(*setting, "history:v1:probe"));
  }
}

TEST_F(HistoryVfsTest, NewDatabaseAndWrongKey) {
  {
    storage_crypto::ScopedTestKey key;
    ASSERT_TRUE(Prepare(path_));
    auto db = Encrypted();
    ASSERT_TRUE(db.Open(path_));
    Seed(db);
  }
  CheckFile(path_);
  std::string before;
  ASSERT_TRUE(base::ReadFileToString(path_, &before));
  storage_crypto::ScopedTestKey replacement;
  sqlite3* db = nullptr;
  int rc =
      sqlite3_open_v2(path_.value().c_str(), &db, SQLITE_OPEN_READWRITE, kName);
  if (rc == SQLITE_OK) {
    rc = sqlite3_exec(db, "SELECT * FROM urls", nullptr, nullptr, nullptr);
  }
  EXPECT_EQ(rc, SQLITE_IOERR);
  sqlite3_close(db);
  std::string after;
  ASSERT_TRUE(base::ReadFileToString(path_, &after));
  EXPECT_EQ(before, after);
}

}  // namespace
}  // namespace growser::history_vfs
