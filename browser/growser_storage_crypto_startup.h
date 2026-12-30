/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_GROWSER_STORAGE_CRYPTO_STARTUP_H_
#define BRAVE_BROWSER_GROWSER_STORAGE_CRYPTO_STARTUP_H_

#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"
#include "brave/components/growser_storage_crypto/config.h"

namespace os_crypt_async {
class Encryptor;
}  // namespace os_crypt_async

namespace growser {

// Settles how site data and history are kept on disk (growser#502) before the
// first profile loads: reads the setting, loads the storage key through
// os_crypt when the setting is on or a key exists, and sets the process-wide
// StorageCrypto. Runs the UI loop until that is done.
void LoadStorageCrypto();

// The setting as this run read it.
bool EncryptStorageAtStartup();

// The setting is on, but this run has no key: encrypted stores are in memory.
bool StorageKeyMissing();

// The decision itself, on a blocking sequence. With encryption wanted, a new
// key is made only where os_crypt keeps it secret; elsewhere the data stays
// plaintext. An existing key is always read, so data under it can come back.
growser_storage_crypto::StorageCrypto DecideStorageCrypto(
    bool want,
    const base::FilePath& key_file,
    scoped_refptr<os_crypt_async::Encryptor> encryptor);

}  // namespace growser

#endif  // BRAVE_BROWSER_GROWSER_STORAGE_CRYPTO_STARTUP_H_
