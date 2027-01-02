/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/sqlite_vfs.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/compiler_specific.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/no_destructor.h"
#include "base/numerics/byte_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "sql/database.h"
#include "sql/recovery.h"
#include "sql/statement.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/sqlite/sqlite3.h"

namespace growser_storage_crypto {

namespace {

constexpr char kSecret[] = "secret-site.example";
constexpr std::string_view kOurMagic = "GrSqlDb1";
constexpr std::string_view kPlainMagic = "SQLite format 3";

// --- A VFS that crashes: after a set number of writes, truncates and
// deletes, the next one is torn in half and nothing reaches the disk after
// it, as if the machine stopped there. ---

struct Fault {
  int events_left = -1;  // -1: never.
  bool tripped = false;
};
Fault g_fault;

// Paths the fault VFS opened, in order.
std::vector<std::string>& Opened() {
  static base::NoDestructor<std::vector<std::string>> opened;
  return *opened;
}

// Whether the operation may reach the disk; trips the fault when due.
bool Proceed() {
  if (g_fault.tripped) {
    return false;
  }
  if (g_fault.events_left == 0) {
    g_fault.tripped = true;
    return false;
  }
  if (g_fault.events_left > 0) {
    --g_fault.events_left;
  }
  return true;
}

struct FaultFile {
  const sqlite3_io_methods* methods;
  sqlite3_file* base;
};

sqlite3_file* BaseFile(sqlite3_file* file) {
  return reinterpret_cast<FaultFile*>(file)->base;
}

int FaultClose(sqlite3_file* file) {
  sqlite3_file* base = BaseFile(file);
  const int rc = base->pMethods->xClose(base);
  sqlite3_free(base);
  return rc;
}
int FaultRead(sqlite3_file* file, void* buf, int amt, sqlite3_int64 offset) {
  return BaseFile(file)->pMethods->xRead(BaseFile(file), buf, amt, offset);
}
int FaultWrite(sqlite3_file* file,
               const void* buf,
               int amt,
               sqlite3_int64 offset) {
  if (g_fault.events_left == 0 && !g_fault.tripped) {
    Proceed();
    BaseFile(file)->pMethods->xWrite(BaseFile(file), buf, amt / 2, offset);
    return SQLITE_IOERR_WRITE;
  }
  if (!Proceed()) {
    return SQLITE_IOERR_WRITE;
  }
  return BaseFile(file)->pMethods->xWrite(BaseFile(file), buf, amt, offset);
}
int FaultTruncate(sqlite3_file* file, sqlite3_int64 size) {
  if (!Proceed()) {
    return SQLITE_IOERR_TRUNCATE;
  }
  return BaseFile(file)->pMethods->xTruncate(BaseFile(file), size);
}
int FaultSync(sqlite3_file* file, int flags) {
  if (g_fault.tripped) {
    return SQLITE_IOERR_FSYNC;
  }
  return BaseFile(file)->pMethods->xSync(BaseFile(file), flags);
}
int FaultFileSize(sqlite3_file* file, sqlite3_int64* size) {
  return BaseFile(file)->pMethods->xFileSize(BaseFile(file), size);
}
int FaultLock(sqlite3_file* file, int level) {
  return BaseFile(file)->pMethods->xLock(BaseFile(file), level);
}
int FaultUnlock(sqlite3_file* file, int level) {
  return BaseFile(file)->pMethods->xUnlock(BaseFile(file), level);
}
int FaultCheckReservedLock(sqlite3_file* file, int* result) {
  return BaseFile(file)->pMethods->xCheckReservedLock(BaseFile(file), result);
}
int FaultFileControl(sqlite3_file* file, int op, void* arg) {
  return BaseFile(file)->pMethods->xFileControl(BaseFile(file), op, arg);
}
int FaultSectorSize(sqlite3_file* file) {
  return BaseFile(file)->pMethods->xSectorSize(BaseFile(file));
}
int FaultDeviceCharacteristics(sqlite3_file* file) {
  return BaseFile(file)->pMethods->xDeviceCharacteristics(BaseFile(file));
}

const sqlite3_io_methods kFaultMethods = {
    1,
    FaultClose,
    FaultRead,
    FaultWrite,
    FaultTruncate,
    FaultSync,
    FaultFileSize,
    FaultLock,
    FaultUnlock,
    FaultCheckReservedLock,
    FaultFileControl,
    FaultSectorSize,
    FaultDeviceCharacteristics,
};

sqlite3_vfs* DefaultVfs(sqlite3_vfs* vfs) {
  return static_cast<sqlite3_vfs*>(vfs->pAppData);
}

int FaultOpen(sqlite3_vfs* vfs,
              sqlite3_filename name,
              sqlite3_file* file,
              int flags,
              int* out_flags) {
  auto* fault_file = reinterpret_cast<FaultFile*>(file);
  fault_file->methods = nullptr;
  if (name) {
    Opened().emplace_back(name);
  }
  sqlite3_vfs* base = DefaultVfs(vfs);
  auto* base_file = static_cast<sqlite3_file*>(sqlite3_malloc(base->szOsFile));
  base_file->pMethods = nullptr;
  const int rc = base->xOpen(base, name, base_file, flags, out_flags);
  if (rc != SQLITE_OK) {
    if (base_file->pMethods) {
      base_file->pMethods->xClose(base_file);
    }
    sqlite3_free(base_file);
    return rc;
  }
  fault_file->base = base_file;
  fault_file->methods = &kFaultMethods;
  return SQLITE_OK;
}
int FaultDelete(sqlite3_vfs* vfs, const char* name, int sync_dir) {
  if (!Proceed()) {
    return SQLITE_IOERR_DELETE;
  }
  return DefaultVfs(vfs)->xDelete(DefaultVfs(vfs), name, sync_dir);
}
int FaultAccess(sqlite3_vfs* vfs, const char* name, int flags, int* result) {
  return DefaultVfs(vfs)->xAccess(DefaultVfs(vfs), name, flags, result);
}
int FaultFullPathname(sqlite3_vfs* vfs, const char* name, int n, char* out) {
  return DefaultVfs(vfs)->xFullPathname(DefaultVfs(vfs), name, n, out);
}
int FaultRandomness(sqlite3_vfs* vfs, int n, char* out) {
  return DefaultVfs(vfs)->xRandomness(DefaultVfs(vfs), n, out);
}
int FaultSleep(sqlite3_vfs* vfs, int microseconds) {
  return DefaultVfs(vfs)->xSleep(DefaultVfs(vfs), microseconds);
}
int FaultCurrentTime(sqlite3_vfs* vfs, double* now) {
  return DefaultVfs(vfs)->xCurrentTime(DefaultVfs(vfs), now);
}
int FaultGetLastError(sqlite3_vfs* vfs, int n, char* out) {
  return DefaultVfs(vfs)->xGetLastError(DefaultVfs(vfs), n, out);
}
int FaultCurrentTimeInt64(sqlite3_vfs* vfs, sqlite3_int64* now) {
  return DefaultVfs(vfs)->xCurrentTimeInt64(DefaultVfs(vfs), now);
}

constexpr char kOverFault[] = "growser-storage-crypto-over-fault";

void RegisterFaultVfs() {
  static sqlite3_vfs* const fault = [] {
    SqliteVfsName();  // SQLite initialized.
    auto* vfs = new sqlite3_vfs{};
    sqlite3_vfs* base = sqlite3_vfs_find(nullptr);
    vfs->iVersion = 2;
    vfs->szOsFile = sizeof(FaultFile);
    vfs->mxPathname = base->mxPathname;
    vfs->zName = "growser-fault";
    vfs->pAppData = base;
    vfs->xOpen = FaultOpen;
    vfs->xDelete = FaultDelete;
    vfs->xAccess = FaultAccess;
    vfs->xFullPathname = FaultFullPathname;
    vfs->xRandomness = FaultRandomness;
    vfs->xSleep = FaultSleep;
    vfs->xCurrentTime = FaultCurrentTime;
    vfs->xGetLastError = FaultGetLastError;
    vfs->xCurrentTimeInt64 = FaultCurrentTimeInt64;
    sqlite3_vfs_register(vfs, 0);
    return vfs;
  }();
  RegisterSqliteVfsForTesting(kOverFault, fault);
}

// --- Raw SQLite, as Chromium sets it up: exclusive lock, truncated
// journal. ---

sqlite3* OpenRaw(const base::FilePath& path, const char* vfs, int page_size) {
  sqlite3* db = nullptr;
  sqlite3_open_v2(path.AsUTF8Unsafe().c_str(), &db,
                  SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, vfs);
  const std::string setup = base::StrCat(
      {"PRAGMA page_size=", base::NumberToString(page_size),
       "; PRAGMA locking_mode=EXCLUSIVE; PRAGMA journal_mode=TRUNCATE;"});
  sqlite3_exec(db, setup.c_str(), nullptr, nullptr, nullptr);
  return db;
}

int Exec(sqlite3* db, const std::string& sql) {
  return sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}

std::string Text(sqlite3* db, const char* sql) {
  sqlite3_stmt* stmt = nullptr;
  std::string result = "<error>";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK &&
      sqlite3_step(stmt) == SQLITE_ROW) {
    const unsigned char* text = sqlite3_column_text(stmt, 0);
    result = text ? reinterpret_cast<const char*>(text) : "";
  }
  sqlite3_finalize(stmt);
  return result;
}

std::string Contents(sqlite3* db) {
  return Text(db,
              "SELECT group_concat(id || ':' || url || ':' || title, '|') "
              "FROM (SELECT * FROM urls ORDER BY id)");
}

// A transaction that rewrites pages, splits them, grows and shrinks the
// file.
void Seed(sqlite3* db) {
  Exec(db,
       "CREATE TABLE urls(id INTEGER PRIMARY KEY, url TEXT, title TEXT);"
       "CREATE INDEX urls_url ON urls(url);");
  Exec(db, "BEGIN");
  for (int i = 0; i < 120; ++i) {
    Exec(db, base::StrCat({"INSERT INTO urls(url, title) VALUES('https://",
                           kSecret, "/", base::NumberToString(i),
                           "', 'title ", base::NumberToString(i), "')"}));
  }
  Exec(db, "COMMIT");
}

// Two transactions: a crash in the second must keep the first.
void Change(sqlite3* db) {
  Exec(db,
       "UPDATE urls SET title = title || ' and a much longer title than "
       "before, to move rows across pages' WHERE id % 2 = 0");
  Exec(db, "BEGIN");
  for (int i = 0; i < 150; ++i) {
    Exec(db, base::StrCat({"INSERT INTO urls(url, title) VALUES('https://",
                           "more.example/", base::NumberToString(i),
                           "', 'new')"}));
  }
  Exec(db, "DELETE FROM urls WHERE id % 7 = 0");
  Exec(db, "COMMIT");
}

std::string FileBytes(const base::FilePath& path) {
  std::string bytes;
  base::ReadFileToString(path, &bytes);
  return bytes;
}

}  // namespace

class GrowserSqliteVfsTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_.CreateUniqueTempDir());
    path_ = temp_.GetPath().AppendASCII("History");
    key_.fill(7);
    SetStorageCrypto(StorageCrypto(true, key_));
  }
  void TearDown() override { ResetStorageCryptoForTesting(); }

  // Writes a secret through sql::Database, as Chromium's databases do.
  void WriteSecret() {
    sql::Database db(
        sql::DatabaseOptions().set_vfs_name_discouraged(SqliteVfsName()),
        "Test");
    ASSERT_TRUE(db.Open(path_));
    ASSERT_TRUE(db.Execute("CREATE TABLE t(v TEXT)"));
    ASSERT_TRUE(db.Execute(
        base::StrCat({"INSERT INTO t VALUES('https://", kSecret, "/')"})));
  }

  // The secret as the database reads, "" if missing.
  std::string ReadSecret() {
    sql::Database db(
        sql::DatabaseOptions().set_vfs_name_discouraged(SqliteVfsName()),
        "Test");
    if (!db.Open(path_) || !db.DoesTableExist("t")) {
      return "";
    }
    sql::Statement s(db.GetUniqueStatement("SELECT v FROM t"));
    return s.Step() ? s.ColumnString(0) : "";
  }

  std::string Bytes() { return FileBytes(path_); }
  base::FilePath Journal() {
    return base::FilePath(path_.value() + FILE_PATH_LITERAL("-journal"));
  }

  base::ScopedTempDir temp_;
  base::FilePath path_;
  DataKey key_;
};

TEST_F(GrowserSqliteVfsTest, EncryptedOnDiskAndReadBack) {
  WriteSecret();
  EXPECT_TRUE(Bytes().starts_with(kOurMagic));
  EXPECT_EQ(std::string::npos, Bytes().find(kSecret));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
}

TEST_F(GrowserSqliteVfsTest, JournalIsEncrypted) {
  sqlite3* db = OpenRaw(path_, SqliteVfsName(), 4096);
  Seed(db);
  // Old pages, secret included, go to the journal while this is open.
  ASSERT_EQ(SQLITE_OK, Exec(db, "BEGIN; UPDATE urls SET url = 'gone';"));
  const std::string journal = FileBytes(Journal());
  EXPECT_GT(journal.size(), 4096u);
  EXPECT_EQ(std::string::npos, journal.find(kSecret));
  ASSERT_EQ(SQLITE_OK, Exec(db, "ROLLBACK"));
  EXPECT_NE(std::string::npos, Contents(db).find(kSecret));
  sqlite3_close_v2(db);
}

TEST_F(GrowserSqliteVfsTest, FollowsTheSettingBothWays) {
  SetStorageCrypto(StorageCrypto(false, key_));
  WriteSecret();
  EXPECT_TRUE(Bytes().starts_with(kPlainMagic));
  EXPECT_NE(std::string::npos, Bytes().find(kSecret));

  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
  EXPECT_TRUE(Bytes().starts_with(kOurMagic));
  EXPECT_EQ(std::string::npos, Bytes().find(kSecret));
  EXPECT_FALSE(base::PathExists(path_.AddExtensionASCII("growser-new")));

  SetStorageCrypto(StorageCrypto(false, key_));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
  EXPECT_TRUE(Bytes().starts_with(kPlainMagic));
}

// Without the key the database lives in memory: nothing written reaches the
// disk, and the data there comes back with the key.
TEST_F(GrowserSqliteVfsTest, NoKeyKeepsTheDiskUntouched) {
  WriteSecret();
  const std::string before = Bytes();
  const std::string journal_before = FileBytes(Journal());

  SetStorageCrypto(StorageCrypto(true, std::nullopt));
  {
    sqlite3* db = OpenRaw(path_, SqliteVfsName(), 4096);
    EXPECT_EQ("0", Text(db, "SELECT count(*) FROM sqlite_master"));
    Seed(db);
    EXPECT_NE(std::string::npos, Contents(db).find(kSecret));
    sqlite3_close_v2(db);
  }
  EXPECT_EQ(before, Bytes());
  EXPECT_EQ(journal_before, FileBytes(Journal()));

  DataKey other;
  other.fill(9);
  SetStorageCrypto(StorageCrypto(true, other));
  EXPECT_EQ("", ReadSecret());
  EXPECT_EQ(before, Bytes());

  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
}

// Encryption off and the key gone: the database waits for its key, unless
// the setting was turned off in a run that had no key either (discard).
TEST_F(GrowserSqliteVfsTest, OffWithoutTheKeyWaitsUnlessDiscarded) {
  WriteSecret();
  const std::string before = Bytes();
  const StorageCrypto off(false, std::nullopt);
  SetStorageCrypto(off);
  EXPECT_EQ("", ReadSecret());
  EXPECT_EQ(before, Bytes());
  EXPECT_FALSE(PrepareSqliteDatabase(path_, off, /*discard=*/false));
  EXPECT_EQ(before, Bytes());

  EXPECT_TRUE(PrepareSqliteDatabase(path_, off, /*discard=*/true));
  EXPECT_FALSE(base::PathExists(path_));
}

// A move that fails keeps the session in memory: nothing written while the
// setting is on reaches the disk readable, and the next open tries again.
TEST_F(GrowserSqliteVfsTest, AFailedMoveKeepsTheSessionInMemory) {
  SetStorageCrypto(StorageCrypto(false, key_));
  WriteSecret();
  const std::string before = Bytes();
  // The temporary copy cannot be made.
  const base::FilePath in_the_way = path_.AddExtensionASCII("growser-new");
  ASSERT_TRUE(base::CreateDirectory(in_the_way.AppendASCII("x")));

  SetStorageCrypto(StorageCrypto(true, key_));
  {
    sqlite3* db = OpenRaw(path_, SqliteVfsName(), 4096);
    Seed(db);
    sqlite3_close_v2(db);
  }
  EXPECT_EQ(before, Bytes());

  ASSERT_TRUE(base::DeletePathRecursively(in_the_way));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
  EXPECT_TRUE(Bytes().starts_with(kOurMagic));
}

// A journal waiting to be rolled back belongs to the file as it is: the
// move waits for the next open.
TEST_F(GrowserSqliteVfsTest, AHotJournalPutsTheMoveOff) {
  SetStorageCrypto(StorageCrypto(false, key_));
  WriteSecret();
  // A journal header as SQLite writes one, no pages after it.
  std::string journal(512, '\0');
  constexpr uint8_t kMagic[] = {0xd9, 0xd5, 0x05, 0xf9,
                                0x20, 0xa1, 0x63, 0xd7};
  auto header = base::as_writable_byte_span(journal);
  header.first<8>().copy_from(kMagic);
  header.subspan<16, 4>().copy_from(
      base::U32ToBigEndian(static_cast<uint32_t>(Bytes().size() / 4096)));
  header.subspan<20, 4>().copy_from(base::U32ToBigEndian(512));
  header.subspan<24, 4>().copy_from(base::U32ToBigEndian(4096));
  ASSERT_TRUE(base::WriteFile(Journal(), journal));

  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
  EXPECT_TRUE(Bytes().starts_with(kPlainMagic));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
  EXPECT_TRUE(Bytes().starts_with(kOurMagic));
}

// SQLite leaves a journal with no valid header where it is, for good: it
// holds nothing to roll back, and must not hold the move off. This one is
// what PERSIST mode leaves: the header zeroed.
TEST_F(GrowserSqliteVfsTest, ADeadJournalDoesNotHoldTheMoveOff) {
  SetStorageCrypto(StorageCrypto(false, key_));
  WriteSecret();
  ASSERT_TRUE(base::WriteFile(Journal(), std::string(512, '\0')));

  SetStorageCrypto(StorageCrypto(true, key_));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
  EXPECT_TRUE(Bytes().starts_with(kOurMagic));
}

// sql::Recovery copies what it can save into a file beside the database.
// That copy goes through the database's own VFS, so it is encrypted too.
TEST_F(GrowserSqliteVfsTest, RecoveryGoesThroughTheVfs) {
  RegisterFaultVfs();
  Opened().clear();
  {
    sql::Database db(
        sql::DatabaseOptions().set_vfs_name_discouraged(kOverFault), "Test");
    ASSERT_TRUE(db.Open(path_));
    ASSERT_TRUE(db.Execute("CREATE TABLE t(v TEXT)"));
    ASSERT_TRUE(db.Execute(
        base::StrCat({"INSERT INTO t VALUES('", kSecret, "')"})));
    EXPECT_EQ(sql::SqliteResultCode::kOk,
              sql::Recovery::RecoverDatabase(
                  &db, sql::Recovery::Strategy::kRecoverOrRaze));
  }
  EXPECT_TRUE(std::ranges::contains(Opened(),
                             path_.AddExtensionASCII("recovery").AsUTF8Unsafe()))
      << "opened through the VFS: " << Opened().size() << " files";
  EXPECT_TRUE(Bytes().starts_with(kOurMagic));
  EXPECT_NE(std::string::npos, ReadSecret().find(kSecret));
}

TEST_F(GrowserSqliteVfsTest, WalIsRefused) {
  sqlite3* db = OpenRaw(path_, SqliteVfsName(), 4096);
  Seed(db);
  EXPECT_NE(SQLITE_OK, Exec(db, "PRAGMA journal_mode=WAL"));
  EXPECT_NE("wal", Text(db, "PRAGMA journal_mode"));
  EXPECT_NE(std::string::npos, Contents(db).find(kSecret));
  sqlite3_close_v2(db);
  EXPECT_FALSE(base::PathExists(
      base::FilePath(path_.value() + FILE_PATH_LITERAL("-wal"))));
}

// The machine stops at every write of a transaction in turn, that write
// torn in half. Every time the database reopens whole, holding the state
// before the transaction or the one after it.
class GrowserSqliteVfsFaultTest : public GrowserSqliteVfsTest,
                                  public testing::WithParamInterface<int> {};

TEST_P(GrowserSqliteVfsFaultTest, ATornWriteRollsBack) {
  RegisterFaultVfs();
  const int page_size = GetParam();

  std::string before, between, after;
  {
    sqlite3* db = OpenRaw(path_, SqliteVfsName(), page_size);
    Seed(db);
    before = Contents(db);
    Change(db);
    after = Contents(db);
    sqlite3_close_v2(db);
  }
  {
    // The state after the first transaction alone.
    base::DeleteFile(path_);
    base::DeleteFile(Journal());
    sqlite3* db = OpenRaw(path_, SqliteVfsName(), page_size);
    Seed(db);
    Exec(db,
         "UPDATE urls SET title = title || ' and a much longer title than "
         "before, to move rows across pages' WHERE id % 2 = 0");
    between = Contents(db);
    sqlite3_close_v2(db);
  }
  ASSERT_NE(before, between);
  ASSERT_NE(between, after);

  int crashes = 0, saw_before = 0, saw_between = 0;
  for (int k = 0;; ++k) {
    base::DeleteFile(path_);
    base::DeleteFile(Journal());
    {
      sqlite3* db = OpenRaw(path_, SqliteVfsName(), page_size);
      Seed(db);
      sqlite3_close_v2(db);
    }
    g_fault = {k, false};
    {
      sqlite3* db = OpenRaw(path_, kOverFault, page_size);
      Change(db);
      sqlite3_close_v2(db);
    }
    const bool crashed = g_fault.tripped;
    g_fault = {};
    if (!crashed) {
      break;
    }
    ++crashes;
    sqlite3* db = OpenRaw(path_, SqliteVfsName(), page_size);
    EXPECT_EQ("ok", Text(db, "PRAGMA integrity_check")) << "k=" << k;
    const std::string now = Contents(db);
    saw_before += now == before;
    saw_between += now == between;
    EXPECT_TRUE(now == before || now == between || now == after)
        << "k=" << k;
    sqlite3_close_v2(db);
  }
  // It measured: crashes fell on both sides of the first commit.
  EXPECT_GT(crashes, 10);
  EXPECT_GT(saw_before, 0);
  EXPECT_GT(saw_between, 0);
}

INSTANTIATE_TEST_SUITE_P(All,
                         GrowserSqliteVfsFaultTest,
                         testing::Values(2048, 4096));

}  // namespace growser_storage_crypto
