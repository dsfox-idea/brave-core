/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/files/scoped_temp_dir.h"
#include "base/memory/scoped_refptr.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/test/bind.h"
#include "base/test/task_environment.h"
#include "base/time/time.h"
#include "crypto/sha2.h"
#include "net/cookies/canonical_cookie.h"
#include "net/extras/sqlite/cookie_crypto_delegate.h"
#include "net/extras/sqlite/sqlite_persistent_cookie_store.h"
#include "net/log/net_log_with_source.h"
#include "sql/database.h"
#include "sql/statement.h"
#include "sql/test/test_helpers.h"
#include "testing/gtest/include/gtest/gtest.h"

// growser#451: cookies written while encryption was off must not stay
// plaintext on disk once the store opens with a crypto delegate.

namespace net {
namespace {

// Reversible and visibly different from the input; the store only needs a
// ciphertext it can decrypt again.
class FlipCryptor : public CookieCryptoDelegate {
 public:
  void Init(base::OnceClosure callback) override { std::move(callback).Run(); }
  bool EncryptString(const std::string& plaintext,
                     std::string* ciphertext) override {
    *ciphertext = Flip(plaintext);
    return true;
  }
  bool DecryptString(const std::string& ciphertext,
                     std::string* plaintext) override {
    *plaintext = Flip(ciphertext);
    return true;
  }
  static std::string Flip(std::string text) {
    for (char& byte : text) {
      byte ^= 0x5a;
    }
    return text;
  }
};

struct Row {
  std::string domain;
  std::string value;
  std::string encrypted_value;
};

class GrowserCookiePlaintextEncryptionTest : public testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(temp_dir_.CreateUniqueTempDir()); }

  base::FilePath db_path() const {
    return temp_dir_.GetPath().AppendASCII("Cookies");
  }

  void Open(bool with_crypto) {
    store_ = base::MakeRefCounted<SQLitePersistentCookieStore>(
        db_path(), base::SingleThreadTaskRunner::GetCurrentDefault(),
        base::ThreadPool::CreateSequencedTaskRunner({base::MayBlock()}),
        /*restore_old_session_cookies=*/false,
        with_crypto ? std::make_unique<FlipCryptor>() : nullptr,
        /*enable_exclusive_access=*/false);
  }

  std::vector<std::unique_ptr<CanonicalCookie>> Load() {
    base::RunLoop run_loop;
    std::vector<std::unique_ptr<CanonicalCookie>> cookies;
    store_->Load(base::BindLambdaForTesting(
                     [&](std::vector<std::unique_ptr<CanonicalCookie>> loaded) {
                       cookies = std::move(loaded);
                       run_loop.Quit();
                     }),
                 NetLogWithSource());
    run_loop.Run();
    return cookies;
  }

  void Add(const std::string& name,
           const std::string& value,
           const std::string& domain) {
    const base::Time now = base::Time::Now();
    store_->AddCookie(*CanonicalCookie::CreateUnsafeCookieForTesting(
        name, value, domain, "/", now, now + base::Days(30), now, now,
        /*secure=*/true, /*httponly=*/false, CookieSameSite::NO_RESTRICTION,
        COOKIE_PRIORITY_DEFAULT, CookieSourceType::kOther));
  }

  void Close() {
    base::RunLoop run_loop;
    store_->Flush(run_loop.QuitClosure());
    run_loop.Run();
    store_ = nullptr;
    task_environment_.RunUntilIdle();
  }

  std::vector<Row> Rows() const {
    sql::Database db(sql::test::kTestTag);
    EXPECT_TRUE(db.Open(db_path()));
    sql::Statement statement(db.GetUniqueStatement(
        "SELECT host_key, value, encrypted_value FROM cookies ORDER BY name"));
    std::vector<Row> rows;
    while (statement.Step()) {
      rows.push_back({statement.ColumnString(0), statement.ColumnString(1),
                      statement.ColumnString(2)});
    }
    return rows;
  }

  // Plaintext rows on disk, as an older Growser with encryption off left them.
  void WritePlaintextProfile() {
    Open(/*with_crypto=*/false);
    Load();
    Add("a", "session-secret", "login.example");
    Add("b", "another-secret", "shop.example");
    Close();
    const std::vector<Row> rows = Rows();
    ASSERT_EQ(2u, rows.size());
    for (const Row& row : rows) {
      ASSERT_FALSE(row.value.empty());
      ASSERT_TRUE(row.encrypted_value.empty());
    }
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir temp_dir_;
  scoped_refptr<SQLitePersistentCookieStore> store_;
};

TEST_F(GrowserCookiePlaintextEncryptionTest, PlaintextRowsEncryptedOnOpen) {
  WritePlaintextProfile();

  Open(/*with_crypto=*/true);
  EXPECT_EQ(2u, Load().size());
  Close();

  const std::vector<Row> rows = Rows();
  ASSERT_EQ(2u, rows.size());
  const std::array<std::string, 2> expected = {"session-secret",
                                               "another-secret"};
  for (size_t index = 0; index < rows.size(); ++index) {
    EXPECT_TRUE(rows[index].value.empty()) << rows[index].domain;
    // The layout the store reads back: SHA-256 of the domain, then the value.
    EXPECT_EQ(base::StrCat({crypto::SHA256HashString(rows[index].domain),
                            expected[index]}),
              FlipCryptor::Flip(rows[index].encrypted_value));
  }
}

// The second open finds nothing to encrypt and reads what the first wrote.
TEST_F(GrowserCookiePlaintextEncryptionTest, EncryptedRowsReadBackOnReopen) {
  WritePlaintextProfile();
  Open(/*with_crypto=*/true);
  Load();
  Close();
  const std::vector<Row> first = Rows();

  Open(/*with_crypto=*/true);
  std::vector<std::unique_ptr<CanonicalCookie>> cookies = Load();
  Close();

  ASSERT_EQ(2u, cookies.size());
  for (const auto& cookie : cookies) {
    EXPECT_TRUE(cookie->Value() == "session-secret" ||
                cookie->Value() == "another-secret")
        << cookie->Value();
  }
  const std::vector<Row> second = Rows();
  ASSERT_EQ(first.size(), second.size());
  for (size_t index = 0; index < first.size(); ++index) {
    EXPECT_EQ(first[index].encrypted_value, second[index].encrypted_value);
  }
}

}  // namespace
}  // namespace net
