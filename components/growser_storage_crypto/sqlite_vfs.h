/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_SQLITE_VFS_H_
#define BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_SQLITE_VFS_H_

#include "base/component_export.h"
#include "base/files/file_path.h"
#include "brave/components/growser_storage_crypto/config.h"

struct sqlite3_vfs;

namespace growser_storage_crypto {

// A SQLite VFS that keeps a database and its journal as storage encryption
// (config.h) says: encrypted with the data key, in memory when the key is
// missing, or plain. When the database opens, its file is moved to the wanted
// form, unless a journal is waiting to be rolled back; then it moves on the
// next open. WAL is refused. Registered on first use; pass the name to
// sql::DatabaseOptions::set_vfs_name_discouraged().
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO) const char* SqliteVfsName();

// Brings the database file at `path` to `crypto` now, as opening it through
// the VFS would. False when it is not in the wanted form afterwards: no key,
// a journal waiting to be rolled back, an error. `discard`: see
// PrepareLevelDB().
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
bool PrepareSqliteDatabase(const base::FilePath& path,
                           const StorageCrypto& crypto,
                           bool discard);

// Whether the database file at `path` is encrypted under a key other than
// `key` (or under any, when there is none).
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
bool SqliteDatabaseHasOtherKey(const base::FilePath& path,
                               const std::optional<DataKey>& key);

// The same VFS under `name` (a string that outlives the process), over
// `base` in place of SQLite's default VFS.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
void RegisterSqliteVfsForTesting(const char* name, sqlite3_vfs* base);

}  // namespace growser_storage_crypto

#endif  // BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_SQLITE_VFS_H_
