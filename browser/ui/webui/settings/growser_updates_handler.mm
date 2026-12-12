/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/webui/settings/growser_updates_handler.h"

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#import "brave/browser/mac/sparkle_glue.h"
#include "brave/grit/brave_generated_resources.h"
#include "components/version_info/version_info.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/base/l10n/l10n_util.h"

// static
void GrowserUpdatesHandler::AddLoadTimeData(
    content::WebUIDataSource* source) {
  // No Sparkle (a development build, --disable-brave-update, a disk image):
  // no updater to turn off, so no row.
  source->AddBoolean("growserUpdatesRowVisible", sparkle_glue::SparkleEnabled());
  source->AddString(
      "growserUpdatesOffStatus",
      l10n_util::GetStringFUTF16(
          IDS_SETTINGS_GROWSER_UPDATES_OFF_STATUS,
          base::UTF8ToUTF16(version_info::GetVersionNumber())));
}

void GrowserUpdatesHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "growserCheckForUpdateNow",
      base::BindRepeating(&GrowserUpdatesHandler::HandleCheckForUpdateNow,
                          base::Unretained(this)));
}

void GrowserUpdatesHandler::HandleCheckForUpdateNow(
    const base::ListValue& args) {
  [[SparkleGlue sharedSparkleGlue] checkForUpdatesNow];
}
