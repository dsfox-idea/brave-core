// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef COMPONENTS_SERVICES_STORAGE_DOM_STORAGE_LOCAL_STORAGE_ENCRYPTION_H_
#define COMPONENTS_SERVICES_STORAGE_DOM_STORAGE_LOCAL_STORAGE_ENCRYPTION_H_

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/to_vector.h"
#include "base/strings/string_view_util.h"
#include "brave/components/storage_crypto/storage_crypto.h"
#include "components/services/storage/dom_storage/dom_storage_database.h"

namespace storage::local_storage_encryption {

// Both backends persist byte strings. Transform them on the database sequence,
// below quota accounting and above the SQLite/LevelDB backend migration.
inline std::string MapContext(const DomStorageDatabase::MapLocator& locator) {
  // Serialized storage keys contain no NULs. The DOM key following the
  // separator is binary and can contain any number of embedded NULs.
  std::string context = "local-storage:";
  context.append(locator.storage_key().SerializeForLocalStorage());
  context.push_back('\0');
  return context;
}

inline DbStatus SealUpdates(
    std::vector<DomStorageDatabase::MapBatchUpdate>& updates) {
  for (auto& update : updates) {
    if (update.entries_to_add.empty()) {
      continue;
    }
    auto context = MapContext(update.map_locator);
    const size_t prefix_length = context.size();
    for (auto& entry : update.entries_to_add) {
      context.resize(prefix_length);
      context.append(base::as_string_view(entry.key));
      auto encrypted = growser::storage_crypto::Seal(
          base::as_string_view(entry.value), context);
      if (!encrypted) {
        return DbStatus::NotSupported("Local storage key unavailable");
      }
      entry.value = base::ToVector(base::as_byte_span(*encrypted));
    }
  }
  return DbStatus::OK();
}

inline StatusOr<std::map<DomStorageDatabase::Key, DomStorageDatabase::Value>>
ReadMap(DomStorageDatabase* database,
        DomStorageDatabase::MapLocator locator) {
  auto entries = database->ReadMapKeyValues(locator.Clone());
  if (!entries.has_value() || entries->empty()) {
    return entries;
  }

  DomStorageDatabase::MapBatchUpdate migration(locator.Clone());
  auto context = MapContext(locator);
  const size_t prefix_length = context.size();
  for (auto& [key, value] : *entries) {
    const auto bytes = base::as_string_view(value);
    if (!growser::storage_crypto::IsEncrypted(bytes)) {
      // Only accept Blink's original UTF-16 (0) and Latin-1 (1) encodings.
      if (value.empty() || value.front() > 1 ||
          (value.front() == 0 && value.size() % 2 == 0)) {
        return base::unexpected(DbStatus::IOError("Invalid local storage row"));
      }
      migration.entries_to_add.emplace_back(key, value);
      continue;
    }
    context.resize(prefix_length);
    context.append(base::as_string_view(key));
    auto plaintext = growser::storage_crypto::Open(bytes, context);
    if (!plaintext) {
      // StorageAreaImpl falls back to memory on read errors, preserving the
      // authenticated database for a later launch.
      return base::unexpected(DbStatus::IOError("Local storage decrypt failed"));
    }
    value = base::ToVector(base::as_byte_span(*plaintext));
  }

  // Rewrite only legacy rows, atomically, before yielding the sequence to
  // later commits. Leave the map's logical size and timestamps untouched.
  if (!migration.entries_to_add.empty()) {
    std::vector<DomStorageDatabase::MapBatchUpdate> updates;
    updates.push_back(std::move(migration));
    auto status = SealUpdates(updates);
    if (status.ok()) {
      status = database->UpdateMaps(std::move(updates));
    }
    if (!status.ok()) {
      return base::unexpected(std::move(status));
    }
  }
  return entries;
}

}  // namespace storage::local_storage_encryption

#endif  // COMPONENTS_SERVICES_STORAGE_DOM_STORAGE_LOCAL_STORAGE_ENCRYPTION_H_
