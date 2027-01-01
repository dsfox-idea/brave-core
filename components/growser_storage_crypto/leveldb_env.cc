/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_storage_crypto/leveldb_env.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/compiler_specific.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "brave/components/growser_storage_crypto/ctr.h"
#include "brave/components/growser_storage_crypto/file_header.h"

namespace growser_storage_crypto {

namespace {

using leveldb::Slice;
using leveldb::Status;

base::span<const uint8_t> ToSpan(const Slice& slice) {
  return base::as_byte_span(std::string_view(slice.data(), slice.size()));
}

Status Refuse(Header header, const std::string& fname) {
  return Status::Corruption(fname, header == Header::kPlain
                                       ? "not encrypted"
                                       : "encrypted with another key");
}

void Decrypt(const DataKey& key,
             const Nonce& nonce,
             uint64_t offset,
             const Slice& in,
             char* scratch,
             Slice* result) {
  // SAFETY: leveldb hands a scratch buffer of at least the requested size,
  // and `in` is no longer than that request.
  auto bytes = UNSAFE_BUFFERS(
      base::span(reinterpret_cast<uint8_t*>(scratch), in.size()));
  if (in.data() != scratch) {
    bytes.copy_from(ToSpan(in));
  }
  CtrXor(key, nonce, offset, bytes);
  *result = Slice(scratch, in.size());
}

class EncryptedWritableFile : public leveldb::WritableFile {
 public:
  EncryptedWritableFile(std::unique_ptr<leveldb::WritableFile> file,
                        const DataKey& key,
                        const Nonce& nonce)
      : file_(std::move(file)), key_(key), nonce_(nonce) {}

  Status Append(const Slice& data) override {
    buffer_.assign(data.data(), data.size());
    CtrXor(key_, nonce_, offset_, base::as_writable_byte_span(buffer_));
    offset_ += data.size();
    return file_->Append(Slice(buffer_));
  }
  Status Close() override { return file_->Close(); }
  Status Flush() override { return file_->Flush(); }
  Status Sync() override { return file_->Sync(); }

 private:
  std::unique_ptr<leveldb::WritableFile> file_;
  const DataKey key_;
  const Nonce nonce_;
  uint64_t offset_ = 0;
  std::string buffer_;
};

class EncryptedSequentialFile : public leveldb::SequentialFile {
 public:
  EncryptedSequentialFile(std::unique_ptr<leveldb::SequentialFile> file,
                          const DataKey& key,
                          const Nonce& nonce)
      : file_(std::move(file)), key_(key), nonce_(nonce) {}

  Status Read(size_t n, Slice* result, char* scratch) override {
    Slice in;
    Status s = file_->Read(n, &in, scratch);
    if (s.ok()) {
      Decrypt(key_, nonce_, offset_, in, scratch, result);
      offset_ += in.size();
    }
    return s;
  }
  Status Skip(uint64_t n) override {
    offset_ += n;
    return file_->Skip(n);
  }

 private:
  std::unique_ptr<leveldb::SequentialFile> file_;
  const DataKey key_;
  const Nonce nonce_;
  uint64_t offset_ = 0;
};

class EncryptedRandomAccessFile : public leveldb::RandomAccessFile {
 public:
  EncryptedRandomAccessFile(std::unique_ptr<leveldb::RandomAccessFile> file,
                            const DataKey& key,
                            const Nonce& nonce)
      : file_(std::move(file)), key_(key), nonce_(nonce) {}

  Status Read(uint64_t offset,
              size_t n,
              Slice* result,
              char* scratch) const override {
    Slice in;
    Status s = file_->Read(offset + kHeaderSize, n, &in, scratch);
    if (s.ok()) {
      Decrypt(key_, nonce_, offset, in, scratch, result);
    }
    return s;
  }

 private:
  std::unique_ptr<leveldb::RandomAccessFile> file_;
  const DataKey key_;
  const Nonce nonce_;
};

class EmptySequentialFile : public leveldb::SequentialFile {
 public:
  Status Read(size_t, Slice* result, char*) override {
    *result = Slice();
    return Status::OK();
  }
  Status Skip(uint64_t) override { return Status::OK(); }
};

class EmptyRandomAccessFile : public leveldb::RandomAccessFile {
 public:
  Status Read(uint64_t, size_t, Slice* result, char*) const override {
    *result = Slice();
    return Status::OK();
  }
};

class EncryptingEnv : public leveldb::EnvWrapper {
 public:
  EncryptingEnv(leveldb::Env* base, const DataKey& key)
      : EnvWrapper(base), key_(key) {}

  Status NewSequentialFile(const std::string& fname,
                           leveldb::SequentialFile** result) override {
    *result = nullptr;
    leveldb::SequentialFile* raw = nullptr;
    Status s = target()->NewSequentialFile(fname, &raw);
    if (!s.ok()) {
      return s;
    }
    std::unique_ptr<leveldb::SequentialFile> file(raw);
    std::array<char, kHeaderSize> scratch;
    Slice bytes;
    s = file->Read(kHeaderSize, &bytes, scratch.data());
    if (!s.ok()) {
      return s;
    }
    Nonce nonce;
    const Header header = ParseHeader(ToSpan(bytes), &key_, &nonce);
    if (header == Header::kEmpty) {
      *result = new EmptySequentialFile();
      return Status::OK();
    }
    if (header != Header::kOurs) {
      return Refuse(header, fname);
    }
    *result = new EncryptedSequentialFile(std::move(file), key_, nonce);
    return Status::OK();
  }

  Status NewRandomAccessFile(const std::string& fname,
                             leveldb::RandomAccessFile** result) override {
    *result = nullptr;
    leveldb::RandomAccessFile* raw = nullptr;
    Status s = target()->NewRandomAccessFile(fname, &raw);
    if (!s.ok()) {
      return s;
    }
    std::unique_ptr<leveldb::RandomAccessFile> file(raw);
    std::array<char, kHeaderSize> scratch;
    Slice bytes;
    s = file->Read(0, kHeaderSize, &bytes, scratch.data());
    if (!s.ok()) {
      return s;
    }
    Nonce nonce;
    const Header header = ParseHeader(ToSpan(bytes), &key_, &nonce);
    if (header == Header::kEmpty) {
      *result = new EmptyRandomAccessFile();
      return Status::OK();
    }
    if (header != Header::kOurs) {
      return Refuse(header, fname);
    }
    *result = new EncryptedRandomAccessFile(std::move(file), key_, nonce);
    return Status::OK();
  }

  Status NewWritableFile(const std::string& fname,
                         leveldb::WritableFile** result) override {
    *result = nullptr;
    leveldb::WritableFile* raw = nullptr;
    Status s = target()->NewWritableFile(fname, &raw);
    if (!s.ok()) {
      return s;
    }
    std::unique_ptr<leveldb::WritableFile> file(raw);
    const Nonce nonce = NewNonce();
    s = file->Append(MakeHeader(key_, nonce));
    if (!s.ok()) {
      return s;
    }
    *result = new EncryptedWritableFile(std::move(file), key_, nonce);
    return Status::OK();
  }

  // leveldb falls back to a new file when it cannot reopen an old log or
  // MANIFEST for appending.
  Status NewAppendableFile(const std::string& fname,
                           leveldb::WritableFile** result) override {
    *result = nullptr;
    return Status::NotSupported(fname, "appending to an encrypted file");
  }

  Status GetFileSize(const std::string& fname, uint64_t* size) override {
    Status s = target()->GetFileSize(fname, size);
    if (s.ok()) {
      *size = *size > kHeaderSize ? *size - kHeaderSize : 0;
    }
    return s;
  }

  // The info LOG holds file names and errors, not data, but it is plaintext;
  // leveldb runs without one when it cannot be made.
  Status NewLogger(const std::string& fname, leveldb::Logger** result) override {
    *result = nullptr;
    return Status::NotSupported(fname, "no info log for encrypted databases");
  }

 private:
  const DataKey key_;
};

}  // namespace

std::unique_ptr<leveldb::Env> NewEncryptingEnv(leveldb::Env* base,
                                               const DataKey& key) {
  return std::make_unique<EncryptingEnv>(base, key);
}

LevelDBState GetLevelDBState(leveldb::Env* base,
                             const std::string& dir,
                             const DataKey* key) {
  const std::string current = dir + "/CURRENT";
  if (!base->FileExists(current)) {
    return LevelDBState::kAbsent;
  }
  leveldb::SequentialFile* raw = nullptr;
  if (!base->NewSequentialFile(current, &raw).ok()) {
    return LevelDBState::kUnreadable;
  }
  std::unique_ptr<leveldb::SequentialFile> file(raw);
  std::array<char, kHeaderSize> scratch;
  Slice bytes;
  if (!file->Read(kHeaderSize, &bytes, scratch.data()).ok()) {
    return LevelDBState::kUnreadable;
  }
  Nonce nonce;
  switch (ParseHeader(ToSpan(bytes), key, &nonce)) {
    case Header::kOurs:
      return LevelDBState::kEncrypted;
    case Header::kOtherKey:
      return LevelDBState::kOtherKey;
    case Header::kEmpty:
    case Header::kPlain:
      return LevelDBState::kPlain;
  }
  NOTREACHED();
}

namespace {

// The one directory leveldb makes inside a database: RepairDB() moves the
// files it gave up on there.
constexpr char kLostDir[] = "lost";

// leveldb directories are flat, but for kLostDir.
void RemoveTree(leveldb::Env* env, const std::string& dir) {
  std::vector<std::string> children;
  if (!env->GetChildren(dir, &children).ok()) {
    return;
  }
  for (const std::string& child : children) {
    if (child == kLostDir) {
      RemoveTree(env, dir + "/" + child);
    } else if (child != "." && child != "..") {
      env->RemoveFile(dir + "/" + child);
    }
  }
  env->RemoveDir(dir);
}

// Not part of the database: the lock, the info log our Env does not write,
// and what a repair left behind, which goes with the old copy.
bool Skipped(const std::string& name) {
  return name == "." || name == ".." || name == "LOCK" || name == "LOG" ||
         name == "LOG.old" || name == kLostDir;
}

// Copies every file of the database in `from`, read through `from_env`, into
// `to` through `to_env`: the same bytes in the other form. Nothing opens the
// database, so its comparator does not matter, and a torn tail is carried
// over for leveldb to judge as it did before.
bool CopyFiles(leveldb::Env* from_env,
               const std::string& from,
               leveldb::Env* to_env,
               const std::string& to) {
  std::vector<std::string> children;
  if (!from_env->GetChildren(from, &children).ok() ||
      !to_env->CreateDir(to).ok()) {
    return false;
  }
  std::vector<char> scratch(1024 * 1024);
  for (const std::string& child : children) {
    if (Skipped(child)) {
      continue;
    }
    leveldb::SequentialFile* raw_in = nullptr;
    if (!from_env->NewSequentialFile(from + "/" + child, &raw_in).ok()) {
      return false;
    }
    std::unique_ptr<leveldb::SequentialFile> in(raw_in);
    leveldb::WritableFile* raw_out = nullptr;
    if (!to_env->NewWritableFile(to + "/" + child, &raw_out).ok()) {
      return false;
    }
    std::unique_ptr<leveldb::WritableFile> out(raw_out);
    for (;;) {
      Slice chunk;
      if (!in->Read(scratch.size(), &chunk, scratch.data()).ok()) {
        return false;
      }
      if (chunk.empty()) {
        break;
      }
      if (!out->Append(chunk).ok()) {
        return false;
      }
    }
    if (!out->Sync().ok() || !out->Close().ok()) {
      return false;
    }
  }
  return true;
}

}  // namespace

LevelDBOpen PrepareLevelDB(leveldb::Env* base,
                           const std::string& dir,
                           const DataKey* key,
                           bool want_encrypted,
                           bool discard) {
  const std::string old_dir = base::StrCat({dir, kMovedAsideSuffix});
  const std::string new_dir = base::StrCat({dir, kNewCopySuffix});
  const std::string drop_dir = base::StrCat({dir, kDroppedSuffix});
  RemoveTree(base, drop_dir);  // What a discard could not delete at once.

  // A crash between the two renames below: the copy in `new_dir` is complete.
  // If this rename fails too, both stay for the next try.
  if (!base->FileExists(dir) && base->FileExists(old_dir) &&
      !base->RenameFile(base->FileExists(new_dir) ? new_dir : old_dir, dir)
           .ok()) {
    return LevelDBOpen::kInMemory;
  }
  if (base->FileExists(dir)) {
    RemoveTree(base, old_dir);
    RemoveTree(base, new_dir);  // An unfinished copy.
  }

  const LevelDBState state = GetLevelDBState(base, dir, key);
  switch (state) {
    case LevelDBState::kUnreadable:
      return LevelDBOpen::kInMemory;
    case LevelDBState::kAbsent:
      if (!want_encrypted) {
        return LevelDBOpen::kPlain;
      }
      return key ? LevelDBOpen::kEncrypted : LevelDBOpen::kInMemory;
    case LevelDBState::kOtherKey:
      if (want_encrypted || !discard) {
        return LevelDBOpen::kInMemory;
      }
      // Out of the way in one step: a file something holds open cannot leave
      // half a database here. If the rename fails, the store waits as it was.
      if (!base->RenameFile(dir, drop_dir).ok()) {
        return LevelDBOpen::kInMemory;
      }
      RemoveTree(base, drop_dir);
      // A leftover keeps the profile unsettled, so the next walk deletes it.
      return base->FileExists(drop_dir) ? LevelDBOpen::kInMemory
                                        : LevelDBOpen::kPlain;
    case LevelDBState::kEncrypted:
    case LevelDBState::kPlain:
      break;
  }
  const bool encrypted = state == LevelDBState::kEncrypted;
  if (encrypted == want_encrypted) {
    return encrypted ? LevelDBOpen::kEncrypted : LevelDBOpen::kPlain;
  }
  if (!key) {
    return LevelDBOpen::kInMemory;
  }

  const std::unique_ptr<leveldb::Env> encrypting = NewEncryptingEnv(base, *key);
  leveldb::Env* from = encrypted ? encrypting.get() : base;
  leveldb::Env* to = encrypted ? base : encrypting.get();
  if (!CopyFiles(from, dir, to, new_dir)) {
    RemoveTree(base, new_dir);
    return LevelDBOpen::kInMemory;
  }
  if (!base->RenameFile(dir, old_dir).ok()) {
    RemoveTree(base, new_dir);
    return LevelDBOpen::kInMemory;
  }
  if (!base->RenameFile(new_dir, dir).ok()) {
    base->RenameFile(old_dir, dir);
    RemoveTree(base, new_dir);
    return LevelDBOpen::kInMemory;
  }
  RemoveTree(base, old_dir);
  return want_encrypted ? LevelDBOpen::kEncrypted : LevelDBOpen::kPlain;
}

}  // namespace growser_storage_crypto
