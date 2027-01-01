/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_STORES_H_
#define BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_STORES_H_

#include <memory>
#include <utility>
#include <vector>

#include "base/component_export.h"
#include "base/files/file_path.h"
#include "brave/components/growser_storage_crypto/config.h"

namespace growser_storage_crypto {

// The stores of one profile that storage encryption covers, as they exist on
// disk. Each is otherwise brought to the setting only when something opens
// it, which for a site or an extension not used again is never.
struct COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO) CoveredStores {
  CoveredStores();
  CoveredStores(const CoveredStores&);
  CoveredStores& operator=(const CoveredStores&);
  ~CoveredStores();

  // Local and Session Storage, extension storage: ConfigureLevelDB().
  std::vector<base::FilePath> leveldb;
  // IndexedDB buckets: the database and its blob directory.
  std::vector<std::pair<base::FilePath, base::FilePath>> indexed_db;
  // History and the databases beside it: the SQLite VFS.
  std::vector<base::FilePath> sqlite;
  // A move's or a discard's copy is still beside a store: a crash's to put
  // back, or one that would not delete.
  bool leftovers = false;
};

COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
CoveredStores FindCoveredStores(const base::FilePath& profile_dir);

// ConfigureLevelDB() for a value store at `dir`, when it is one
// FindCoveredStores() lists; others open as they would without us. One list
// for both, so nothing is encrypted that the start-up move does not know.
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
void ConfigureValueStore(const base::FilePath& dir,
                         leveldb::Options& options,
                         std::unique_ptr<leveldb::Env>& owned);

// The file in a profile that records the form PrepareStores() last brought
// all of its stores to.
inline constexpr base::FilePath::CharType kFormFileName[] =
    FILE_PATH_LITERAL("Growser Storage Form");

// Brings every covered store of every profile in `user_data_dir` to `crypto`
// now, before any of them opens, so the data moves at this start as the
// setting says. A profile whose stores all reach the form is marked, and
// skipped while the form stays. `discard`: see PrepareLevelDB(). With the
// setting on, the plaintext copies Chromium keeps for a downgrade go too.
// True when some data is left encrypted under a key this run does not have
// (an unreadable store, which no key would help, does not count).
COMPONENT_EXPORT(GROWSER_STORAGE_CRYPTO)
bool PrepareStores(const base::FilePath& user_data_dir,
                   const StorageCrypto& crypto,
                   bool discard);

}  // namespace growser_storage_crypto

#endif  // BRAVE_COMPONENTS_GROWSER_STORAGE_CRYPTO_STORES_H_
