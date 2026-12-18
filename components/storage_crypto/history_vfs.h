// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_STORAGE_CRYPTO_HISTORY_VFS_H_
#define BRAVE_COMPONENTS_STORAGE_CRYPTO_HISTORY_VFS_H_

#include "base/files/file_path.h"

namespace growser::history_vfs {

inline constexpr char kName[] = "growser_history_v1";
bool Enabled();
// Register the VFS and migrate a legacy database before History opens it.
// Failure must not be reported to SQLite as a corrupt database.
bool Prepare(const base::FilePath& path);

}  // namespace growser::history_vfs

#endif  // BRAVE_COMPONENTS_STORAGE_CRYPTO_HISTORY_VFS_H_
