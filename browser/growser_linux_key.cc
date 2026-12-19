// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/growser_linux_key.h"

#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/values.h"
#include "brave/common/pref_names.h"
#include "chrome/common/chrome_constants.h"
#include "chrome/common/chrome_paths_internal.h"
#include "components/prefs/pref_service.h"

namespace growser {

namespace {

// The key is one for all user data directories, so a new directory beside an
// older default one belongs to someone who already uses Growser.
bool HasOlderDefaultDirectory() {
  base::FilePath default_dir;
  std::string local_state;
  if (chrome::IsUsingDefaultDataDirectory().value_or(true) ||
      !chrome::GetDefaultUserDataDirectory(&default_dir) ||
      !base::ReadFileToString(default_dir.Append(chrome::kLocalStateFilename),
                              &local_state)) {
    return false;
  }
  const std::optional<base::DictValue> prefs =
      base::JSONReader::ReadDict(local_state, base::JSON_PARSE_RFC);
  return !prefs ||
         !prefs->FindBoolByDottedPath(kGrowserLinuxOwnKeyOnly).value_or(false);
}

}  // namespace

bool MayUseOldLinuxKey(PrefService& local_state) {
  if (local_state.GetInitializationStatus() ==
          PrefService::INITIALIZATION_STATUS_CREATED_NEW_PREF_STORE &&
      !HasOlderDefaultDirectory()) {
    local_state.SetBoolean(kGrowserLinuxOwnKeyOnly, true);
  }
  return !local_state.GetBoolean(kGrowserLinuxOwnKeyOnly);
}

}  // namespace growser
