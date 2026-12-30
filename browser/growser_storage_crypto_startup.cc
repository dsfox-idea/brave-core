/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/growser_storage_crypto_startup.h"

#include <utility>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/path_service.h"
#include "base/run_loop.h"
#include "base/task/thread_pool.h"
#include "brave/common/pref_names.h"
#include "brave/components/growser_storage_crypto/storage_key.h"
#include "chrome/browser/browser_process.h"
#include "chrome/common/chrome_paths.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_service.h"

namespace growser {

namespace {

using growser_storage_crypto::StorageCrypto;
using Done = base::OnceCallback<void(StorageCrypto)>;

bool g_encrypt_at_startup = false;

constexpr base::TaskTraits kBlocking = {base::MayBlock(),
                                        base::TaskPriority::USER_BLOCKING};

// Most starts: encryption off and never on. No key, no os_crypt.
bool NeedsKey(bool want, const base::FilePath& key_file) {
  return want || base::PathExists(key_file);
}

void OnEncryptor(bool want,
                 const base::FilePath& key_file,
                 Done done,
                 scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, kBlocking,
      base::BindOnce(&DecideStorageCrypto, want, key_file,
                     std::move(encryptor)),
      std::move(done));
}

void OnNeedsKey(bool want,
                const base::FilePath& key_file,
                Done done,
                bool needs_key) {
  if (!needs_key) {
    std::move(done).Run(StorageCrypto());
    return;
  }
  g_browser_process->os_crypt_async()->GetInstance(
      base::BindOnce(&OnEncryptor, want, key_file, std::move(done)));
}

}  // namespace

StorageCrypto DecideStorageCrypto(
    bool want,
    const base::FilePath& key_file,
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  const bool create =
      want && growser_storage_crypto::ProtectsAtRest(*encryptor);
  if (!create && !base::PathExists(key_file)) {
    return StorageCrypto();
  }
  return StorageCrypto(
      want, growser_storage_crypto::LoadKey(key_file, *encryptor, create));
}

void LoadStorageCrypto() {
  const bool want =
      g_browser_process->local_state()->GetBoolean(kGrowserEncryptStorage);
  g_encrypt_at_startup = want;
  base::FilePath user_data_dir;
  CHECK(base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir));
  const base::FilePath key_file =
      user_data_dir.Append(growser_storage_crypto::kKeyFileName);

  base::RunLoop run_loop;
  Done done = base::BindOnce(
      [](base::OnceClosure quit, StorageCrypto crypto) {
        growser_storage_crypto::SetStorageCrypto(crypto);
        std::move(quit).Run();
      },
      run_loop.QuitClosure());
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, kBlocking, base::BindOnce(&NeedsKey, want, key_file),
      base::BindOnce(&OnNeedsKey, want, key_file, std::move(done)));
  run_loop.Run();
}

bool EncryptStorageAtStartup() {
  return g_encrypt_at_startup;
}

bool StorageKeyMissing() {
  const auto crypto = growser_storage_crypto::GetStorageCrypto();
  return g_encrypt_at_startup && !(crypto && crypto->key);
}

}  // namespace growser
