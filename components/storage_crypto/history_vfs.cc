// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/storage_crypto/history_vfs.h"

#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/files/file.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/strings/string_number_conversions.h"
#include "brave/components/storage_crypto/storage_crypto.h"
#include "components/sqlite_encrypted_vfs/sqlite_encrypted_vfs.h"
#include "third_party/sqlite/sqlite3.h"

namespace growser::history_vfs {
namespace {

using Wrapper = sqlite_encrypted_vfs::SqliteEncryptedVfs;
using Offset = sqlite3_int64;
// The last block is variable length, so file size needs no separate mutable
// header. Both the database and its rollback journal support partial I/O.
constexpr Offset kBlock = 4096;
constexpr Offset kRecord = kBlock + storage_crypto::kOverhead;

struct File : sqlite3_file {
  RAW_PTR_EXCLUSION sqlite3_file* inner;
  std::string context;
};

File& Get(sqlite3_file* f) {
  return *static_cast<File*>(f);
}

int Size(sqlite3_file* f, Offset* size) {
  auto* inner = Get(f).inner;
  Offset physical = 0;
  int rc = inner->pMethods->xFileSize(inner, &physical);
  if (rc != SQLITE_OK) {
    return rc;
  }
  const Offset tail = physical % kRecord;
  if (physical < 0 ||
      (tail && tail <= static_cast<Offset>(storage_crypto::kOverhead))) {
    return SQLITE_IOERR_FSTAT;
  }
  *size = physical / kRecord * kBlock +
          (tail ? tail - static_cast<Offset>(storage_crypto::kOverhead) : 0);
  return SQLITE_OK;
}

std::optional<std::string> ReadBlock(File& file, Offset block, Offset length) {
  const Offset bytes = std::min(kBlock, length - block * kBlock);
  if (bytes <= 0) {
    return std::string();
  }
  std::string record(bytes + storage_crypto::kOverhead, '\0');
  if (file.inner->pMethods->xRead(file.inner, record.data(),
                                  static_cast<int>(record.size()),
                                  block * kRecord) != SQLITE_OK) {
    return std::nullopt;
  }
  return storage_crypto::Open(record,
                              file.context + base::NumberToString(block));
}

int WriteBlock(File& file, Offset block, std::string_view data) {
  auto record =
      storage_crypto::Seal(data, file.context + base::NumberToString(block));
  if (!record) {
    return SQLITE_IOERR_WRITE;
  }
  return file.inner->pMethods->xWrite(file.inner, record->data(),
                                      static_cast<int>(record->size()),
                                      block * kRecord);
}

int Read(sqlite3_file* f, void* buffer, int count, Offset offset) {
  // SAFETY: SQLite supplies exactly count writable bytes to xRead.
  auto out = UNSAFE_BUFFERS(
      base::span(static_cast<char*>(buffer), static_cast<size_t>(count)));
  Offset size = 0;
  if (offset < 0 || Size(f, &size) != SQLITE_OK) {
    return SQLITE_IOERR_READ;
  }
  while (!out.empty() && offset < size) {
    auto data = ReadBlock(Get(f), offset / kBlock, size);
    if (!data) {
      return SQLITE_IOERR_READ;
    }
    auto part = base::span(*data).subspan(static_cast<size_t>(offset % kBlock));
    const size_t n = std::min(out.size(), part.size());
    out.take_first(n).copy_from(part.first(n));
    offset += n;
  }
  if (!out.empty()) {
    std::ranges::fill(out, 0);
    return SQLITE_IOERR_SHORT_READ;
  }
  return SQLITE_OK;
}

int Write(sqlite3_file* f, const void* buffer, int count, Offset offset) {
  if (offset < 0 ||
      offset > std::numeric_limits<Offset>::max() / kRecord * kBlock - count) {
    return SQLITE_FULL;
  }
  // SAFETY: SQLite supplies exactly count readable bytes to xWrite.
  auto input = UNSAFE_BUFFERS(
      base::span(static_cast<const char*>(buffer), static_cast<size_t>(count)));
  Offset size = 0;
  if (Size(f, &size) != SQLITE_OK) {
    return SQLITE_IOERR_WRITE;
  }
  // Journal records can skip padding. Materialize holes as encrypted zeros.
  while (!input.empty()) {
    const Offset block = std::min(size, offset) / kBlock;
    const auto start =
        static_cast<size_t>(std::min(kBlock, offset - block * kBlock));
    const size_t n =
        std::min(input.size(), static_cast<size_t>(kBlock) - start);
    if (n == kBlock) {
      // The normal SQLite page write needs neither a read nor a plaintext copy.
      int rc = WriteBlock(Get(f), block, std::string_view(input.data(), n));
      if (rc != SQLITE_OK) {
        return rc;
      }
      input = input.subspan(n);
      offset += n;
      size = std::max(size, offset);
      continue;
    }
    auto data = ReadBlock(Get(f), block, size);
    if (!data) {
      return SQLITE_IOERR_WRITE;
    }
    data->resize(std::max(data->size(), start + n), '\0');
    base::span(*data).subspan(start, n).copy_from(input.take_first(n));
    int rc = WriteBlock(Get(f), block, *data);
    if (rc != SQLITE_OK) {
      return rc;
    }
    size = std::max(size, block * kBlock + static_cast<Offset>(data->size()));
    offset += n;
  }
  return SQLITE_OK;
}

int Truncate(sqlite3_file* f, Offset size) {
  Offset old = 0;
  if (size < 0 || (size && Size(f, &old) != SQLITE_OK)) {
    return SQLITE_IOERR_TRUNCATE;
  }
  if (size > old) {
    const char zero = 0;
    return Write(f, &zero, 1, size - 1);
  }
  Offset physical = size / kBlock * kRecord;
  if (size % kBlock) {
    auto data = ReadBlock(Get(f), size / kBlock, old);
    if (!data) {
      return SQLITE_IOERR_TRUNCATE;
    }
    data->resize(size % kBlock);
    int rc = WriteBlock(Get(f), size / kBlock, *data);
    if (rc != SQLITE_OK) {
      return rc;
    }
    physical += data->size() + storage_crypto::kOverhead;
  }
  auto* inner = Get(f).inner;
  return inner->pMethods->xTruncate(inner, physical);
}

int Close(sqlite3_file* f) {
  auto* inner = Get(f).inner;
  const int rc = inner->pMethods->xClose(inner);
  sqlite3_free(inner);
  Get(f).~File();
  return rc;
}

int Control(sqlite3_file* f, int op, void* arg) {
  // The OS VFS must never preallocate, truncate or map physical bytes using
  // logical SQLite offsets.
  if (op == SQLITE_FCNTL_SIZE_HINT || op == SQLITE_FCNTL_CHUNK_SIZE ||
      op == SQLITE_FCNTL_MMAP_SIZE || op == SQLITE_FCNTL_SIZE_LIMIT) {
    return SQLITE_NOTFOUND;
  }
  auto* inner = Get(f).inner;
  return inner->pMethods->xFileControl(inner, op, arg);
}

// v1 deliberately has neither shared-memory WAL nor direct mmap callbacks.
constexpr sqlite3_io_methods kMethods = {
    1,
    Close,
    Read,
    Write,
    Truncate,
    [](sqlite3_file* f, int flags) {
      auto* inner = Get(f).inner;
      return inner->pMethods->xSync(inner, flags);
    },
    Size,
    [](sqlite3_file* f, int level) {
      auto* inner = Get(f).inner;
      return inner->pMethods->xLock(inner, level);
    },
    [](sqlite3_file* f, int level) {
      auto* inner = Get(f).inner;
      return inner->pMethods->xUnlock(inner, level);
    },
    [](sqlite3_file* f, int* result) {
      auto* inner = Get(f).inner;
      return inner->pMethods->xCheckReservedLock(inner, result);
    },
    Control,
    [](sqlite3_file*) { return static_cast<int>(kBlock); },
    [](sqlite3_file*) { return 0; },
};

int OpenFile(sqlite3_vfs*,
             const char* name,
             sqlite3_file* out,
             int flags,
             int* used) {
  auto* parent = sqlite3_vfs_find(Wrapper::kSqliteVfsName);
  if (!parent || (flags & SQLITE_OPEN_WAL)) {
    return SQLITE_CANTOPEN;
  }
  auto* inner = static_cast<sqlite3_file*>(sqlite3_malloc(parent->szOsFile));
  if (!inner) {
    return SQLITE_NOMEM;
  }
  int rc = parent->xOpen(parent, name, inner, flags, used);
  if (rc != SQLITE_OK) {
    sqlite3_free(inner);
    return rc;
  }
  auto* file = new (out) File();
  file->inner = inner;
  file->context = "history:v1:";
  if (name) {
    file->context += base::FilePath(name).DirName().BaseName().value();
  }
  file->context += flags & SQLITE_OPEN_MAIN_DB ? ":db:" : ":journal:";
  file->pMethods = &kMethods;
  return SQLITE_OK;
}

bool Register() {
  static const bool registered = [] {
    Wrapper::Register();
    auto* parent = sqlite3_vfs_find(Wrapper::kSqliteVfsName);
    if (!parent) {
      return false;
    }
    // Keep Chromium's forwarding methods and pAppData. Only History opts in.
    static sqlite3_vfs vfs = *parent;
    vfs.zName = kName;
    vfs.pNext = nullptr;
    vfs.szOsFile = sizeof(File);
    vfs.xOpen = OpenFile;
    return sqlite3_vfs_register(&vfs, 0) == SQLITE_OK;
  }();
  return registered;
}

using Database = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
Database OpenDatabase(const base::FilePath& path, const char* vfs) {
  sqlite3* db = nullptr;
  // macOS paths such as /var/folders traverse a symlink. Resolve only the
  // parent so SQLite still refuses a symlink in the database filename.
  auto directory = base::MakeAbsoluteFilePath(path.DirName());
  if (directory.empty()) {
    return Database(nullptr, sqlite3_close);
  }
  const auto canonical = directory.Append(path.BaseName());
  int rc = sqlite3_open_v2(canonical.value().c_str(), &db,
                           SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOFOLLOW, vfs);
  Database result(db, sqlite3_close);
  if (rc != SQLITE_OK ||
      sqlite3_db_config(db, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr) !=
          SQLITE_OK ||
      sqlite3_db_config(db, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr) !=
          SQLITE_OK) {
    result.reset();
  }
  return result;
}

bool Verify(sqlite3* db) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, "PRAGMA quick_check", -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return false;
  }
  const bool ok =
      sqlite3_step(stmt) == SQLITE_ROW && sqlite3_column_bytes(stmt, 0) == 2 &&
      std::string_view(
          reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0)), 2) ==
          "ok" &&
      sqlite3_step(stmt) == SQLITE_DONE;
  return sqlite3_finalize(stmt) == SQLITE_OK && ok;
}

bool Migrate(const base::FilePath& path) {
  auto source = OpenDatabase(path, nullptr);
  // Recover any hot journal, checkpoint WAL, then keep an exclusive lock
  // through replacement. Set journal mode before exclusive locking, otherwise
  // the WAL checkpoint can leave a nonempty plaintext rollback journal.
  if (!source ||
      sqlite3_exec(
          source.get(),
          "PRAGMA journal_mode=TRUNCATE; PRAGMA locking_mode=EXCLUSIVE;"
          "BEGIN EXCLUSIVE; COMMIT;",
          nullptr, nullptr, nullptr) != SQLITE_OK) {
    return false;
  }
  for (const auto* suffix : {"-wal", "-journal"}) {
    if (base::GetFileSize(base::FilePath(path.value() + suffix)).value_or(0) !=
        0) {
      return false;
    }
  }
  base::FilePath temporary;
  if (!base::CreateTemporaryFileInDir(path.DirName(), &temporary)) {
    return false;
  }
  base::ScopedClosureRunner cleanup(base::BindOnce(
      [](base::FilePath temp) {
        base::DeleteFile(temp);
        base::DeleteFile(base::FilePath(temp.value() + "-journal"));
      },
      temporary));
  auto target = OpenDatabase(temporary, kName);
  if (!target) {
    return false;
  }
  sqlite3_backup* backup =
      sqlite3_backup_init(target.get(), "main", source.get(), "main");
  if (!backup) {
    return false;
  }
  int rc = sqlite3_backup_step(backup, -1);
  if (sqlite3_backup_finish(backup) != SQLITE_OK || rc != SQLITE_DONE) {
    return false;
  }
  target.reset();
  auto check = OpenDatabase(temporary, kName);
  if (!check || !Verify(check.get())) {
    return false;
  }
  check.reset();
  return base::ReplaceFile(temporary, path, nullptr);
}

}  // namespace

bool Enabled() {
  return storage_crypto::IsEnabled();
}

bool Prepare(const base::FilePath& path) {
  if (base::IsLink(path) || !Register() ||
      !storage_crypto::Seal("", "history:v1:probe")) {
    return false;
  }
  if (!base::PathExists(path)) {
    return true;
  }
  std::array<char, 16> header{};
  {
    base::File file(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
    if (!file.IsValid()) {
      return false;
    }
    if (file.GetLength() == 0) {
      return true;
    }
    if (!file.ReadAndCheck(0, base::as_writable_byte_span(header))) {
      return false;
    }
  }
  const std::string_view prefix(header.data(), header.size());
  if (storage_crypto::IsEncrypted(prefix)) {
    return true;
  }
  return prefix == std::string_view("SQLite format 3\0", 16) && Migrate(path);
}

}  // namespace growser::history_vfs
