/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/sqlite_vfs.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/debug/leak_annotations.h"
#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/numerics/byte_conversions.h"
#include "base/synchronization/lock.h"
#include "brave/components/growser_storage_crypto/config.h"
#include "brave/components/growser_storage_crypto/ctr.h"
#include "brave/components/growser_storage_crypto/storage_key.h"
#include "crypto/aead.h"
#include "crypto/hmac.h"
#include "crypto/random.h"
#include "sql/initialization.h"
#include "third_party/sqlite/sqlite3.h"

namespace growser_storage_crypto {

namespace {

constexpr char kVfsName[] = "growser-storage-crypto";

// An encrypted database file is this header - magic, key id, page size
// (little endian), four zero bytes - then one record per page:
// nonce | AES-256-GCM(page) | tag, with the page index as associated data.
// SQLite writes the main database in whole pages, so a page is never
// re-encrypted in part; a torn record is a torn page, which the rollback
// journal restores before anything reads it.
constexpr std::string_view kDbMagic = "GrSqlDb1";
constexpr size_t kDbHeaderSize = 32;
constexpr size_t kGcmNonceSize = 12;
constexpr size_t kRecordOverhead = kGcmNonceSize + 16;

// Every other file (the rollback journal) is this prefix - magic, nonce,
// eight zero bytes - then its bytes in AES-256-CTR at their own offsets, so
// lengths and offsets stay SQLite's and its journal checksums still find a
// torn tail. Emptying the file drops the prefix: the next contents get a
// new nonce.
constexpr std::string_view kStreamMagic = "GrSqlJn1";
constexpr size_t kStreamPrefixSize = 32;

constexpr std::string_view kPlainMagic("SQLite format 3\0", 16);

enum class Mode { kPlain, kEncrypted, kMemory };

struct MemoryFile {
  std::vector<uint8_t> bytes;
};

struct State {
  base::Lock lock;
  // The mode each main database was opened in, by path.
  std::map<std::string, Mode> modes;
  // Files of databases kept in memory, by path. They live until deleted.
  std::map<std::string, std::shared_ptr<MemoryFile>> memory;
};

State& GetState() {
  static base::NoDestructor<State> state;
  return *state;
}

sqlite3_vfs* BaseOf(sqlite3_vfs* vfs) {
  return static_cast<sqlite3_vfs*>(vfs->pAppData);
}

DataKey Derive(const DataKey& key, std::string_view purpose) {
  DataKey derived;
  base::span(derived).copy_from(
      crypto::hmac::SignSha256(key, base::as_byte_span(purpose)));
  return derived;
}

bool IsPowerOfTwoIn(uint64_t value, uint64_t low, uint64_t high) {
  return value >= low && value <= high && (value & (value - 1)) == 0;
}

bool IsPageSize(size_t size) {
  return IsPowerOfTwoIn(size, 512, 65536);
}

DataKey JournalKey(const DataKey& key) {
  return Derive(key, "growser sqlite journal");
}

// The database a journal belongs to.
std::string DatabaseOf(std::string_view file) {
  for (std::string_view suffix : {"-journal", "-wal"}) {
    if (file.ends_with(suffix)) {
      file.remove_suffix(suffix.size());
      break;
    }
  }
  return std::string(file);
}

bool IsInMemory(std::string_view file) {
  State& state = GetState();
  base::AutoLock lock(state.lock);
  auto it = state.modes.find(DatabaseOf(file));
  return it != state.modes.end() && it->second == Mode::kMemory;
}

// SQLite asks the main file about every PRAGMA before it runs it. Our files
// have no WAL, so a switch to it fails here, and the database does not open
// (sql::Database refuses it). Answering it with another mode would leave the
// connection in DELETE mode, which under exclusive locking keeps the journal
// and rewrites its offsets under one keystream; a failure makes a database
// that asks for WAL fail its test at the merge.
bool RefusedWalSwitch(int op, void* arg) {
  if (op != SQLITE_FCNTL_PRAGMA) {
    return false;
  }
  // SAFETY: for SQLITE_FCNTL_PRAGMA SQLite passes char*[3]: the error or
  // result slot, the pragma's name and its value (or null).
  base::span<char*> args =
      UNSAFE_BUFFERS(base::span(static_cast<char**>(arg), 3u));
  if (!args[1] || !args[2] || sqlite3_stricmp(args[1], "journal_mode") ||
      sqlite3_stricmp(args[2], "wal")) {
    return false;
  }
  args[0] = sqlite3_mprintf("%s", "the encrypting VFS has no WAL");
  return true;
}

// --- Pages -----------------------------------------------------------------

std::array<uint8_t, kDbHeaderSize> DbHeader(const KeyId& key_id,
                                            size_t page_size) {
  std::array<uint8_t, kDbHeaderSize> header = {};
  auto [magic, rest] = base::span(header).split_at<kDbMagic.size()>();
  magic.copy_from(base::as_byte_span(kDbMagic));
  auto [id, size] = rest.split_at<sizeof(KeyId)>();
  id.copy_from(key_id);
  size.first<4>().copy_from(
      base::U32ToLittleEndian(static_cast<uint32_t>(page_size)));
  return header;
}

// The page size a header declares, or 0.
size_t HeaderPageSize(base::span<const uint8_t, kDbHeaderSize> header) {
  const size_t size = base::U32FromLittleEndian(
      header.subspan<kDbMagic.size() + sizeof(KeyId), 4>());
  return IsPageSize(size) ? size : 0;
}

// Seals and opens page records; shared by the VFS and the migration.
class PageCipher {
 public:
  explicit PageCipher(const DataKey& key)
      : key_(Derive(key, "growser sqlite pages")),
        aead_(crypto::Aead::AES_256_GCM, key_) {}

  std::vector<uint8_t> Seal(uint64_t index,
                            base::span<const uint8_t> page) const {
    std::vector<uint8_t> record(kGcmNonceSize);
    crypto::RandBytes(record);
    const std::vector<uint8_t> sealed =
        aead_.Seal(page, record, base::U64ToLittleEndian(index));
    record.insert(record.end(), sealed.begin(), sealed.end());
    return record;
  }

  std::optional<std::vector<uint8_t>> Open(
      uint64_t index,
      base::span<const uint8_t> record) const {
    auto [nonce, sealed] = record.split_at(kGcmNonceSize);
    return aead_.Open(sealed, nonce, base::U64ToLittleEndian(index));
  }

 private:
  const DataKey key_;
  const crypto::Aead aead_;
};

// --- Files -----------------------------------------------------------------

class File {
 public:
  virtual ~File() = default;
  virtual int Close() = 0;
  virtual int Read(base::span<uint8_t> out, int64_t offset) = 0;
  virtual int Write(base::span<const uint8_t> data, int64_t offset) = 0;
  virtual int Truncate(int64_t size) = 0;
  virtual int Sync(int flags) = 0;
  virtual int FileSize(int64_t* size) = 0;
  virtual int Lock(int level) = 0;
  virtual int Unlock(int level) = 0;
  virtual int CheckReservedLock(int* result) = 0;
  virtual int FileControl(int op, void* arg) = 0;
  virtual int SectorSize() = 0;
  virtual int DeviceCharacteristics() = 0;
};

// A file of the VFS below, passed through.
class BaseFile : public File {
 public:
  explicit BaseFile(sqlite3_file* base) : base_(base) {}

  int Close() override {
    const int rc = base_->pMethods->xClose(base_);
    sqlite3_free(base_);
    base_ = nullptr;
    return rc;
  }
  int Read(base::span<uint8_t> out, int64_t offset) override {
    return base_->pMethods->xRead(base_, out.data(),
                                  static_cast<int>(out.size()), offset);
  }
  int Write(base::span<const uint8_t> data, int64_t offset) override {
    return base_->pMethods->xWrite(base_, data.data(),
                                   static_cast<int>(data.size()), offset);
  }
  int Truncate(int64_t size) override {
    return base_->pMethods->xTruncate(base_, size);
  }
  int Sync(int flags) override { return base_->pMethods->xSync(base_, flags); }
  int FileSize(int64_t* size) override {
    sqlite3_int64 value = 0;
    const int rc = base_->pMethods->xFileSize(base_, &value);
    *size = value;
    return rc;
  }
  int Lock(int level) override { return base_->pMethods->xLock(base_, level); }
  int Unlock(int level) override {
    return base_->pMethods->xUnlock(base_, level);
  }
  int CheckReservedLock(int* result) override {
    return base_->pMethods->xCheckReservedLock(base_, result);
  }
  int FileControl(int op, void* arg) override {
    return base_->pMethods->xFileControl(base_, op, arg);
  }
  int SectorSize() override { return base_->pMethods->xSectorSize(base_); }
  int DeviceCharacteristics() override {
    return base_->pMethods->xDeviceCharacteristics(base_);
  }

 protected:
  int64_t PhysicalSize() {
    int64_t size = 0;
    return BaseFile::FileSize(&size) == SQLITE_OK ? size : -1;
  }

  // Our files change size and layout: a size hint or chunk size in SQLite's
  // terms would extend the file below past our records.
  int EncryptedFileControl(int op, void* arg) {
    if (op == SQLITE_FCNTL_SIZE_HINT || op == SQLITE_FCNTL_CHUNK_SIZE) {
      return SQLITE_OK;
    }
    return BaseFile::FileControl(op, arg);
  }
  int EncryptedDeviceCharacteristics() {
    return BaseFile::DeviceCharacteristics() &
           (SQLITE_IOCAP_POWERSAFE_OVERWRITE |
            SQLITE_IOCAP_UNDELETABLE_WHEN_OPEN);
  }

  RAW_PTR_EXCLUSION sqlite3_file* base_;
};

// The main database: one sealed record per page.
class PageFile : public BaseFile {
 public:
  PageFile(sqlite3_file* base, const DataKey& key)
      : BaseFile(base), key_id_(GetKeyId(key)), cipher_(key) {
    std::array<uint8_t, kDbHeaderSize> header;
    if (PhysicalSize() >= static_cast<int64_t>(kDbHeaderSize) &&
        BaseFile::Read(header, 0) == SQLITE_OK) {
      page_size_ = HeaderPageSize(header);
    }
  }

  int Read(base::span<uint8_t> out, int64_t offset) override {
    if (!page_size_) {
      std::ranges::fill(out, 0);
      return SQLITE_IOERR_SHORT_READ;
    }
    std::vector<uint8_t> record(RecordSize());
    size_t done = 0;
    while (done < out.size()) {
      const uint64_t position = offset + done;
      const uint64_t index = position / page_size_;
      const size_t within = position % page_size_;
      const size_t n = std::min(page_size_ - within, out.size() - done);
      base::span<uint8_t> dest = out.subspan(done, n);
      const int64_t at = RecordOffset(index);
      const int rc = BaseFile::Read(record, at);
      if (rc == SQLITE_IOERR_SHORT_READ && PhysicalSize() <= at) {
        std::ranges::fill(out.subspan(done), 0);
        return SQLITE_IOERR_SHORT_READ;
      }
      if (rc != SQLITE_OK && rc != SQLITE_IOERR_SHORT_READ) {
        return rc;
      }
      // A torn or forged record reads as zeros, which SQLite reports as
      // corruption and Chromium's recovery skips.
      std::optional<std::vector<uint8_t>> page =
          rc == SQLITE_OK ? cipher_.Open(index, record) : std::nullopt;
      if (page && page->size() == page_size_) {
        dest.copy_from(base::span(*page).subspan(within, n));
      } else {
        std::ranges::fill(dest, 0);
      }
      done += n;
    }
    return SQLITE_OK;
  }

  int Write(base::span<const uint8_t> data, int64_t offset) override {
    if (!page_size_) {
      if (!IsPageSize(data.size()) || offset % data.size()) {
        return SQLITE_IOERR_WRITE;
      }
      const int rc = BaseFile::Write(DbHeader(key_id_, data.size()), 0);
      if (rc != SQLITE_OK) {
        return rc;
      }
      page_size_ = data.size();
    }
    if (offset % page_size_ || data.size() % page_size_) {
      return SQLITE_IOERR_WRITE;
    }
    const uint64_t first = offset / page_size_;
    const size_t count = data.size() / page_size_;
    std::vector<uint8_t> records(count * RecordSize());
    for (size_t i = 0; i < count; ++i) {
      base::span(records)
          .subspan(i * RecordSize(), RecordSize())
          .copy_from(cipher_.Seal(first + i,
                                  data.subspan(i * page_size_, page_size_)));
    }
    return BaseFile::Write(records, RecordOffset(first));
  }

  int Truncate(int64_t size) override {
    if (size == 0 || !page_size_) {
      page_size_ = 0;
      return BaseFile::Truncate(0);
    }
    if (size % page_size_) {
      return SQLITE_IOERR_TRUNCATE;
    }
    return BaseFile::Truncate(RecordOffset(size / page_size_));
  }

  int FileSize(int64_t* size) override {
    const int64_t physical = PhysicalSize();
    if (physical < 0) {
      return SQLITE_IOERR_FSTAT;
    }
    // Whole records only: a torn one at the end is written over by the next
    // append.
    *size = 0;
    if (page_size_ && physical > static_cast<int64_t>(kDbHeaderSize)) {
      *size = (physical - kDbHeaderSize) / RecordSize() * page_size_;
    }
    return SQLITE_OK;
  }

  int FileControl(int op, void* arg) override {
    if (RefusedWalSwitch(op, arg)) {
      return SQLITE_ERROR;
    }
    return EncryptedFileControl(op, arg);
  }
  int DeviceCharacteristics() override {
    return EncryptedDeviceCharacteristics();
  }

 private:
  size_t RecordSize() const { return page_size_ + kRecordOverhead; }
  int64_t RecordOffset(uint64_t index) const {
    return kDbHeaderSize + index * RecordSize();
  }

  const KeyId key_id_;
  const PageCipher cipher_;
  size_t page_size_ = 0;
};

// A journal: CTR at SQLite's own offsets, after a prefix with the nonce.
class StreamFile : public BaseFile {
 public:
  StreamFile(sqlite3_file* base, const DataKey& key)
      : BaseFile(base), key_(JournalKey(key)) {
    std::array<uint8_t, kStreamPrefixSize> prefix;
    if (PhysicalSize() >= static_cast<int64_t>(kStreamPrefixSize) &&
        BaseFile::Read(prefix, 0) == SQLITE_OK &&
        base::span(prefix).first<kStreamMagic.size()>() ==
            base::as_byte_span(kStreamMagic)) {
      nonce_.emplace();
      base::span(*nonce_).copy_from(
          base::span(prefix).subspan<kStreamMagic.size(), sizeof(Nonce)>());
    }
  }

  int Read(base::span<uint8_t> out, int64_t offset) override {
    int64_t size = 0;
    FileSize(&size);
    if (!nonce_ || offset >= size) {
      std::ranges::fill(out, 0);
      return SQLITE_IOERR_SHORT_READ;
    }
    const int rc = BaseFile::Read(out, offset + kStreamPrefixSize);
    if (rc != SQLITE_OK && rc != SQLITE_IOERR_SHORT_READ) {
      return rc;
    }
    const size_t valid =
        std::min(out.size(), static_cast<size_t>(size - offset));
    CtrXor(key_, *nonce_, offset, out.first(valid));
    return rc;
  }

  int Write(base::span<const uint8_t> data, int64_t offset) override {
    if (!nonce_) {
      nonce_ = NewNonce();
      std::array<uint8_t, kStreamPrefixSize> prefix = {};
      auto [magic, rest] = base::span(prefix).split_at<kStreamMagic.size()>();
      magic.copy_from(base::as_byte_span(kStreamMagic));
      rest.first<sizeof(Nonce)>().copy_from(*nonce_);
      int rc = BaseFile::Truncate(0);
      if (rc == SQLITE_OK) {
        rc = BaseFile::Write(prefix, 0);
      }
      if (rc != SQLITE_OK) {
        nonce_.reset();
        return rc;
      }
    }
    std::vector<uint8_t> sealed(data.begin(), data.end());
    CtrXor(key_, *nonce_, offset, sealed);
    return BaseFile::Write(sealed, offset + kStreamPrefixSize);
  }

  int Truncate(int64_t size) override {
    if (size == 0) {
      nonce_.reset();
      return BaseFile::Truncate(0);
    }
    return BaseFile::Truncate(size + kStreamPrefixSize);
  }

  int FileSize(int64_t* size) override {
    const int64_t physical = PhysicalSize();
    if (physical < 0) {
      return SQLITE_IOERR_FSTAT;
    }
    *size = nonce_ ? std::max<int64_t>(0, physical - kStreamPrefixSize) : 0;
    return SQLITE_OK;
  }

  int FileControl(int op, void* arg) override {
    return EncryptedFileControl(op, arg);
  }
  int DeviceCharacteristics() override {
    return EncryptedDeviceCharacteristics();
  }

 private:
  const DataKey key_;
  std::optional<Nonce> nonce_;
};

// A file of a database kept in memory for want of its key.
class MemFile : public File {
 public:
  explicit MemFile(std::shared_ptr<MemoryFile> file) : file_(std::move(file)) {}

  int Close() override { return SQLITE_OK; }
  int Read(base::span<uint8_t> out, int64_t offset) override {
    base::AutoLock lock(GetState().lock);
    const std::vector<uint8_t>& bytes = file_->bytes;
    const size_t start = std::min<uint64_t>(offset, bytes.size());
    const size_t n = std::min(out.size(), bytes.size() - start);
    out.first(n).copy_from(base::span(bytes).subspan(start, n));
    std::ranges::fill(out.subspan(n), 0);
    return n == out.size() ? SQLITE_OK : SQLITE_IOERR_SHORT_READ;
  }
  int Write(base::span<const uint8_t> data, int64_t offset) override {
    base::AutoLock lock(GetState().lock);
    std::vector<uint8_t>& bytes = file_->bytes;
    bytes.resize(std::max<size_t>(bytes.size(), offset + data.size()));
    base::span(bytes)
        .subspan(static_cast<size_t>(offset), data.size())
        .copy_from(data);
    return SQLITE_OK;
  }
  int Truncate(int64_t size) override {
    base::AutoLock lock(GetState().lock);
    file_->bytes.resize(size);
    return SQLITE_OK;
  }
  int Sync(int) override { return SQLITE_OK; }
  int FileSize(int64_t* size) override {
    base::AutoLock lock(GetState().lock);
    *size = file_->bytes.size();
    return SQLITE_OK;
  }
  int Lock(int) override { return SQLITE_OK; }
  int Unlock(int) override { return SQLITE_OK; }
  int CheckReservedLock(int* result) override {
    *result = 0;
    return SQLITE_OK;
  }
  int FileControl(int op, void* arg) override {
    return RefusedWalSwitch(op, arg) ? SQLITE_ERROR : SQLITE_NOTFOUND;
  }
  int SectorSize() override { return 4096; }
  int DeviceCharacteristics() override { return 0; }

 private:
  std::shared_ptr<MemoryFile> file_;
};

// --- Moving a database between forms ---------------------------------------

enum class Form { kEmpty, kPlain, kOurs, kOtherKey, kUnknown };

// What the file at `path` holds. `torn` is set for a file cut short while
// being created, which holds no data.
Form Classify(const base::FilePath& path,
              const std::optional<DataKey>& key,
              bool* torn) {
  base::File file(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
  if (!file.IsValid()) {
    return file.error_details() == base::File::FILE_ERROR_NOT_FOUND
               ? Form::kEmpty
               : Form::kUnknown;
  }
  std::array<uint8_t, kDbHeaderSize> header = {};
  const std::optional<size_t> read = file.Read(0, header);
  if (!read) {
    return Form::kUnknown;
  }
  base::span<const uint8_t> got = base::span(header).first(*read);
  if (got.empty()) {
    return Form::kEmpty;
  }
  auto starts_as = [&](std::string_view magic) {
    const size_t n = std::min(got.size(), magic.size());
    return got.first(n) == base::as_byte_span(magic).first(n);
  };
  if (starts_as(kDbMagic)) {
    if (got.size() < kDbHeaderSize) {
      *torn = true;
      return Form::kEmpty;
    }
    return key && got.subspan<kDbMagic.size(), sizeof(KeyId)>() ==
                      base::span(GetKeyId(*key))
               ? Form::kOurs
               : Form::kOtherKey;
  }
  if (starts_as(kPlainMagic)) {
    if (file.GetLength() < 512) {
      *torn = true;
      return Form::kEmpty;
    }
    return Form::kPlain;
  }
  return Form::kUnknown;
}

// Rewrites `path` page by page through a sibling file and swaps it in.
// `convert` turns page `index` of the old file into its new bytes, or fails.
template <typename Convert>
bool Rewrite(const base::FilePath& path,
             base::span<const uint8_t> header,
             int64_t old_header,
             int64_t old_unit,
             Convert convert) {
  const base::FilePath temp = path.AddExtensionASCII("growser-new");
  {
    base::File in(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
    base::File out(temp,
                   base::File::FLAG_CREATE_ALWAYS | base::File::FLAG_WRITE);
    if (!in.IsValid() || !out.IsValid()) {
      return false;
    }
    const int64_t length = in.GetLength();
    if (length < old_header || (length - old_header) % old_unit) {
      return false;
    }
    bool ok = header.empty() || out.WriteAtCurrentPosAndCheck(header);
    std::vector<uint8_t> unit(old_unit);
    for (int64_t index = 0; ok && old_header + index * old_unit < length;
         ++index) {
      ok = in.ReadAndCheck(old_header + index * old_unit, unit);
      std::optional<std::vector<uint8_t>> converted;
      if (ok) {
        converted = convert(index, unit);
      }
      ok = converted && out.WriteAtCurrentPosAndCheck(*converted);
    }
    if (!ok || !out.Flush()) {
      out.Close();
      base::DeleteFile(temp);
      return false;
    }
  }
  if (!base::ReplaceFile(temp, path, nullptr)) {
    base::DeleteFile(temp);
    return false;
  }
  return true;
}

// The page size a plain SQLite file declares, or 0.
size_t PlainPageSize(const base::FilePath& path) {
  base::File file(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
  std::array<uint8_t, 18> head;
  if (!file.IsValid() || !file.ReadAndCheck(0, head)) {
    return 0;
  }
  const uint16_t value = base::U16FromBigEndian(base::span(head).last<2>());
  const size_t size = value == 1 ? 65536 : value;
  return IsPageSize(size) ? size : 0;
}

bool Encrypt(const base::FilePath& path, const DataKey& key) {
  const size_t page_size = PlainPageSize(path);
  if (!page_size) {
    return false;
  }
  const PageCipher cipher(key);
  return Rewrite(
      path, DbHeader(GetKeyId(key), page_size), 0, page_size,
      [&](int64_t index, base::span<const uint8_t> page) {
        if (index > 0) {
          return std::optional(cipher.Seal(index, page));
        }
        // File format versions 2 (WAL) become 1 (rollback journal): our
        // files have no WAL, and Prepare() saw this one empty.
        std::vector<uint8_t> first(page.begin(), page.end());
        first[18] = std::min<uint8_t>(first[18], 1);
        first[19] = std::min<uint8_t>(first[19], 1);
        return std::optional(cipher.Seal(index, first));
      });
}

bool Decrypt(const base::FilePath& path, const DataKey& key) {
  base::File file(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
  std::array<uint8_t, kDbHeaderSize> header;
  if (!file.IsValid() || !file.ReadAndCheck(0, header)) {
    return false;
  }
  file.Close();
  const size_t page_size = HeaderPageSize(header);
  if (!page_size) {
    return false;
  }
  const PageCipher cipher(key);
  return Rewrite(path, {}, kDbHeaderSize, page_size + kRecordOverhead,
                 [&](int64_t index, base::span<const uint8_t> record) {
                   auto page = cipher.Open(index, record);
                   return page && page->size() == page_size ? page
                                                            : std::nullopt;
                 });
}

base::FilePath JournalOf(const base::FilePath& path) {
  return base::FilePath(path.value() + FILE_PATH_LITERAL("-journal"));
}

// Whether SQLite would roll the journal of `size` bytes back: what its
// readJournalHdr() asks of the first header. A journal failing this is left
// in place by SQLite and holds nothing to roll back.
bool LooksHot(base::span<const uint8_t, 28> header, int64_t size) {
  static constexpr uint8_t kJournalMagic[] = {0xd9, 0xd5, 0x05, 0xf9,
                                              0x20, 0xa1, 0x63, 0xd7};
  const uint32_t sector = base::U32FromBigEndian(header.subspan<20, 4>());
  const uint32_t page = base::U32FromBigEndian(header.subspan<24, 4>());
  return header.first<8>() == base::span(kJournalMagic) &&
         IsPowerOfTwoIn(sector, 32, 65536) && (!page || IsPageSize(page)) &&
         size >= sector;
}

// Whether a journal next to the database at `path`, in `form`, waits to be
// rolled back, or (plain) its WAL holds frames.
bool JournalWaiting(const base::FilePath& path,
                    Form form,
                    const std::optional<DataKey>& key) {
  base::File journal(JournalOf(path),
                     base::File::FLAG_OPEN | base::File::FLAG_READ);
  if (journal.IsValid()) {
    std::array<uint8_t, kStreamPrefixSize + 28> head = {};
    const std::optional<size_t> read = journal.Read(0, head);
    if (!read) {
      return true;
    }
    const int64_t length = journal.GetLength();
    if (form != Form::kOurs) {
      if (*read >= 28 && LooksHot(base::span(head).first<28>(), length)) {
        return true;
      }
    } else if (key && *read == head.size() &&
               base::span(head).first<kStreamMagic.size()>() ==
                   base::as_byte_span(kStreamMagic)) {
      Nonce nonce;
      base::span(nonce).copy_from(
          base::span(head).subspan<kStreamMagic.size(), sizeof(Nonce)>());
      auto header = base::span(head).subspan<kStreamPrefixSize, 28>();
      CtrXor(JournalKey(*key), nonce, 0, header);
      return LooksHot(header, length - kStreamPrefixSize);
    }
  }
  if (form == Form::kOurs) {
    return false;
  }
  const std::optional<int64_t> wal = base::GetFileSize(
      base::FilePath(path.value() + FILE_PATH_LITERAL("-wal")));
  return wal && *wal > 0;
}

// Brings the database at `path` to the form storage encryption wants and
// says how to open it. `discard`: see PrepareLevelDB().
Mode Prepare(const std::string& name,
             const std::optional<StorageCrypto>& crypto,
             bool discard) {
  const base::FilePath path = base::FilePath::FromUTF8Unsafe(name);
  base::DeleteFile(path.AddExtensionASCII("growser-new"));
  const std::optional<DataKey> key = crypto ? crypto->key : std::nullopt;
  bool torn = false;
  const Form form = Classify(path, key, &torn);
  // A journal waiting to be rolled back belongs to the file as it is.
  const bool settled = !JournalWaiting(path, form, key);

  Mode mode = Mode::kPlain;
  if (!crypto) {
    mode = form == Form::kOurs || form == Form::kOtherKey ? Mode::kMemory
                                                          : Mode::kPlain;
  } else if (crypto->encrypt) {
    if (!key || form == Form::kOtherKey) {
      mode = Mode::kMemory;
    } else if (form == Form::kPlain) {
      // A waiting journal is SQLite's to roll back on the plain file, and
      // the move waits for the next open. A move that fails waits in memory:
      // nothing of this session reaches the disk readable.
      mode = !settled                ? Mode::kPlain
             : Encrypt(path, *key) ? Mode::kEncrypted
                                   : Mode::kMemory;
    } else if (form == Form::kUnknown) {
      mode = Mode::kPlain;  // Left to SQLite, as without us.
    } else {
      mode = Mode::kEncrypted;
    }
  } else if (form == Form::kOurs) {
    mode = settled && Decrypt(path, *key) ? Mode::kPlain : Mode::kEncrypted;
  } else if (form == Form::kOtherKey) {
    if (discard) {
      // Turned off after a run that left it waiting: no key here reads it.
      base::DeleteFile(path);
      base::DeleteFile(JournalOf(path));
    } else {
      mode = Mode::kMemory;  // Waits for its key.
    }
  }
  if (torn && mode != Mode::kMemory) {
    base::File(path, base::File::FLAG_OPEN | base::File::FLAG_WRITE)
        .SetLength(0);
  }
  return mode;
}

// --- The VFS ---------------------------------------------------------------

struct VfsFile {
  RAW_PTR_EXCLUSION const sqlite3_io_methods* methods;
  RAW_PTR_EXCLUSION File* impl;
};

File* Impl(sqlite3_file* file) {
  return reinterpret_cast<VfsFile*>(file)->impl;
}

int XClose(sqlite3_file* file) {
  VfsFile* vfs_file = reinterpret_cast<VfsFile*>(file);
  const int rc = vfs_file->impl->Close();
  delete vfs_file->impl;
  *vfs_file = {};
  return rc;
}
int XRead(sqlite3_file* file, void* buf, int amt, sqlite3_int64 offset) {
  // SAFETY: SQLite hands `amt` writable bytes at `buf`.
  return Impl(file)->Read(
      UNSAFE_BUFFERS(base::span(static_cast<uint8_t*>(buf),
                                static_cast<size_t>(amt))),
      offset);
}
int XWrite(sqlite3_file* file,
           const void* buf,
           int amt,
           sqlite3_int64 offset) {
  // SAFETY: SQLite hands `amt` readable bytes at `buf`.
  return Impl(file)->Write(
      UNSAFE_BUFFERS(base::span(static_cast<const uint8_t*>(buf),
                                static_cast<size_t>(amt))),
      offset);
}
int XTruncate(sqlite3_file* file, sqlite3_int64 size) {
  return Impl(file)->Truncate(size);
}
int XSync(sqlite3_file* file, int flags) {
  return Impl(file)->Sync(flags);
}
int XFileSize(sqlite3_file* file, sqlite3_int64* size) {
  int64_t value = 0;
  const int rc = Impl(file)->FileSize(&value);
  *size = value;
  return rc;
}
int XLock(sqlite3_file* file, int level) {
  return Impl(file)->Lock(level);
}
int XUnlock(sqlite3_file* file, int level) {
  return Impl(file)->Unlock(level);
}
int XCheckReservedLock(sqlite3_file* file, int* result) {
  return Impl(file)->CheckReservedLock(result);
}
int XFileControl(sqlite3_file* file, int op, void* arg) {
  return Impl(file)->FileControl(op, arg);
}
int XSectorSize(sqlite3_file* file) {
  return Impl(file)->SectorSize();
}
int XDeviceCharacteristics(sqlite3_file* file) {
  return Impl(file)->DeviceCharacteristics();
}

// Version 1: no shared memory (so no WAL) and no memory mapping, which would
// hand SQLite the bytes on disk.
const sqlite3_io_methods kIoMethods = {
    1,
    XClose,
    XRead,
    XWrite,
    XTruncate,
    XSync,
    XFileSize,
    XLock,
    XUnlock,
    XCheckReservedLock,
    XFileControl,
    XSectorSize,
    XDeviceCharacteristics,
};

std::shared_ptr<MemoryFile> MemoryFileFor(const char* name) {
  if (!name) {
    return std::make_shared<MemoryFile>();
  }
  State& state = GetState();
  base::AutoLock lock(state.lock);
  auto& file = state.memory[name];
  if (!file) {
    file = std::make_shared<MemoryFile>();
  }
  return file;
}

int XOpen(sqlite3_vfs* vfs,
          sqlite3_filename name,
          sqlite3_file* file,
          int flags,
          int* out_flags) {
  VfsFile* vfs_file = new (file) VfsFile{};
  const std::optional<StorageCrypto> crypto = GetStorageCrypto();
  Mode mode = !crypto || !crypto->encrypt ? Mode::kPlain
              : crypto->key               ? Mode::kEncrypted
                                          : Mode::kMemory;
  if (name && (flags & SQLITE_OPEN_MAIN_DB)) {
    // Data is dropped only at start-up, by PrepareStores().
    mode = Prepare(name, crypto, /*discard=*/false);
    State& state = GetState();
    base::AutoLock lock(state.lock);
    state.modes[name] = mode;
    if (mode != Mode::kMemory) {
      state.memory.erase(name);
      state.memory.erase(std::string(name) + "-journal");
    }
  } else if (name && (flags & (SQLITE_OPEN_MAIN_JOURNAL | SQLITE_OPEN_WAL))) {
    State& state = GetState();
    base::AutoLock lock(state.lock);
    auto it = state.modes.find(sqlite3_filename_database(name));
    if (it != state.modes.end()) {
      mode = it->second;
    }
  }
  if ((flags & SQLITE_OPEN_WAL) && mode != Mode::kPlain) {
    return SQLITE_CANTOPEN;
  }
  if (mode == Mode::kEncrypted && !(crypto && crypto->key)) {
    // A database left encrypted needs its key; Prepare() saw it.
    return SQLITE_CANTOPEN;
  }

  if (mode == Mode::kMemory || !name) {
    vfs_file->impl = new MemFile(MemoryFileFor(name));
    if (out_flags) {
      *out_flags = flags;
    }
    vfs_file->methods = &kIoMethods;
    return SQLITE_OK;
  }

  sqlite3_vfs* base = BaseOf(vfs);
  auto* base_file = static_cast<sqlite3_file*>(sqlite3_malloc(base->szOsFile));
  if (!base_file) {
    return SQLITE_NOMEM;
  }
  base_file->pMethods = nullptr;
  const int rc = base->xOpen(base, name, base_file, flags, out_flags);
  if (rc != SQLITE_OK) {
    if (base_file->pMethods) {
      base_file->pMethods->xClose(base_file);
    }
    sqlite3_free(base_file);
    return rc;
  }
  if (mode == Mode::kPlain) {
    vfs_file->impl = new BaseFile(base_file);
  } else if (flags & SQLITE_OPEN_MAIN_DB) {
    vfs_file->impl = new PageFile(base_file, *crypto->key);
  } else {
    vfs_file->impl = new StreamFile(base_file, *crypto->key);
  }
  vfs_file->methods = &kIoMethods;
  return SQLITE_OK;
}

int XDelete(sqlite3_vfs* vfs, const char* name, int sync_dir) {
  if (IsInMemory(name)) {
    State& state = GetState();
    base::AutoLock lock(state.lock);
    state.memory.erase(name);
    return SQLITE_OK;
  }
  return BaseOf(vfs)->xDelete(BaseOf(vfs), name, sync_dir);
}

int XAccess(sqlite3_vfs* vfs, const char* name, int flags, int* result) {
  if (IsInMemory(name)) {
    State& state = GetState();
    base::AutoLock lock(state.lock);
    auto it = state.memory.find(name);
    *result = it != state.memory.end() && !it->second->bytes.empty();
    return SQLITE_OK;
  }
  return BaseOf(vfs)->xAccess(BaseOf(vfs), name, flags, result);
}

int XFullPathname(sqlite3_vfs* vfs, const char* name, int size, char* out) {
  return BaseOf(vfs)->xFullPathname(BaseOf(vfs), name, size, out);
}
int XRandomness(sqlite3_vfs* vfs, int size, char* out) {
  return BaseOf(vfs)->xRandomness(BaseOf(vfs), size, out);
}
int XSleep(sqlite3_vfs* vfs, int microseconds) {
  return BaseOf(vfs)->xSleep(BaseOf(vfs), microseconds);
}
int XCurrentTime(sqlite3_vfs* vfs, double* now) {
  return BaseOf(vfs)->xCurrentTime(BaseOf(vfs), now);
}
int XGetLastError(sqlite3_vfs* vfs, int size, char* out) {
  return BaseOf(vfs)->xGetLastError(BaseOf(vfs), size, out);
}
int XCurrentTimeInt64(sqlite3_vfs* vfs, sqlite3_int64* now) {
  return BaseOf(vfs)->xCurrentTimeInt64(BaseOf(vfs), now);
}

void Register(const char* name, sqlite3_vfs* base) {
  CHECK(base);
  CHECK_GE(base->iVersion, 2);
  if (sqlite3_vfs* existing = sqlite3_vfs_find(name)) {
    existing->pAppData = base;
    return;
  }
  auto* vfs = new sqlite3_vfs{};
  vfs->iVersion = 2;
  vfs->szOsFile = sizeof(VfsFile);
  vfs->mxPathname = base->mxPathname;
  vfs->zName = name;
  vfs->pAppData = base;
  vfs->xOpen = XOpen;
  vfs->xDelete = XDelete;
  vfs->xAccess = XAccess;
  vfs->xFullPathname = XFullPathname;
  vfs->xRandomness = XRandomness;
  vfs->xSleep = XSleep;
  vfs->xCurrentTime = XCurrentTime;
  vfs->xGetLastError = XGetLastError;
  vfs->xCurrentTimeInt64 = XCurrentTimeInt64;
  CHECK_EQ(SQLITE_OK, sqlite3_vfs_register(vfs, /*makeDflt=*/0));
  ANNOTATE_LEAKING_OBJECT_PTR(vfs);
}

}  // namespace

const char* SqliteVfsName() {
  [[maybe_unused]] static const bool registered = [] {
    sql::EnsureSqliteInitialized();
    Register(kVfsName, sqlite3_vfs_find(nullptr));
    return true;
  }();
  return kVfsName;
}

bool SqliteDatabaseHasOtherKey(const base::FilePath& path,
                               const std::optional<DataKey>& key) {
  bool torn = false;
  return Classify(path, key, &torn) == Form::kOtherKey;
}

bool PrepareSqliteDatabase(const base::FilePath& path,
                           const StorageCrypto& crypto,
                           bool discard) {
  Prepare(path.AsUTF8Unsafe(), crypto, discard);
  if (base::PathExists(path.AddExtensionASCII("growser-new"))) {
    return false;  // A move's copy that would not go: not settled.
  }
  bool torn = false;
  switch (Classify(path, crypto.key, &torn)) {
    case Form::kEmpty:
    case Form::kUnknown:  // Not ours to judge; SQLite will.
      return true;
    case Form::kPlain:
      return !crypto.encrypt;
    case Form::kOurs:
      return crypto.encrypt;
    case Form::kOtherKey:
      return false;
  }
  NOTREACHED();
}

void RegisterSqliteVfsForTesting(const char* name, sqlite3_vfs* base) {
  sql::EnsureSqliteInitialized();
  Register(name, base);
}

}  // namespace growser_storage_crypto
