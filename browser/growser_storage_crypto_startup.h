/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_GROWSER_STORAGE_CRYPTO_STARTUP_H_
#define BRAVE_BROWSER_GROWSER_STORAGE_CRYPTO_STARTUP_H_

#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"
#include "brave/components/growser_storage_crypto/config.h"

class PrefService;

namespace os_crypt_async {
class Encryptor;
}  // namespace os_crypt_async

namespace growser {

// Settles how site data and history are kept on disk (growser#502) before the
// first profile loads: reads the setting, loads the storage key through
// os_crypt when the setting is on or a key exists, sets the process-wide
// StorageCrypto, and brings every profile's stores to it
// (growser_storage_crypto::PrepareStores()). Runs the UI loop until that is
// done.
void LoadStorageCrypto();

// The setting as this run read it.
bool EncryptStorageAtStartup();

// The setting is on, but this run has no key: encrypted stores are in memory.
bool StorageKeyMissing();

// Encrypted data waits for a key this run does not have.
bool StorageDataWaitsForKey();

// The decision itself, on a blocking sequence. With encryption wanted, a new
// key is made only where os_crypt keeps it secret; elsewhere the data stays
// plaintext. An existing key is always read, so data under it can come back.
growser_storage_crypto::StorageCrypto DecideStorageCrypto(
    bool want,
    const base::FilePath& key_file,
    scoped_refptr<os_crypt_async::Encryptor> encryptor);

// Records that the setting (`want`) is on at this start, and says whether it
// ever was: a session may then exist only encrypted.
bool RecordWasOn(bool want, PrefService& local_state);

// Whether this start deletes encrypted data no key here can read: once the
// setting (`want`) is off and the last start with it on left such data
// waiting, so the row had said what turning it off costs; and after that,
// the setting on or off, until such a discard has deleted all of it - but
// not while a key file made since (`key_unreadable`) cannot be read: without
// it, the data under it would look like the data the user dropped. Data
// whose key is merely late, with the setting off all along, keeps waiting.
bool DecideDiscard(bool want,
                   bool key_unreadable,
                   const PrefService& local_state);

// After the stores moved (`waits`: what PrepareStores() returned): records
// for the next start whether this one, with the setting on, left data
// waiting, and whether a discard left some to go on with; and for the
// settings row whether data waits now.
void RecordStores(bool want,
                  bool discard,
                  bool waits,
                  PrefService& local_state);

}  // namespace growser

#endif  // BRAVE_BROWSER_GROWSER_STORAGE_CRYPTO_STARTUP_H_
