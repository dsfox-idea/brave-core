/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/webui/settings/growser_new_tab_background_handler.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "brave/browser/ntp_background/custom_background_file_manager.h"
#include "brave/browser/ntp_background/ntp_background_prefs.h"
#include "brave/browser/ui/webui/brave_new_tab_page_refresh/background_facade.h"
#include "brave/browser/ui/webui/brave_new_tab_page_refresh/custom_image_chooser.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_ui.h"

namespace {

constexpr char kCustomChangedEvent[] = "growser-new-tab-background-changed";

}  // namespace

GrowserNewTabBackgroundHandler::GrowserNewTabBackgroundHandler() = default;
GrowserNewTabBackgroundHandler::~GrowserNewTabBackgroundHandler() = default;

void GrowserNewTabBackgroundHandler::RegisterMessages() {
  Profile* profile = Profile::FromWebUI(web_ui());
  chooser_ = std::make_unique<brave_new_tab_page_refresh::CustomImageChooser>(
      *web_ui()->GetWebContents(), *profile);
  facade_ = std::make_unique<brave_new_tab_page_refresh::BackgroundFacade>(
      std::make_unique<CustomBackgroundFileManager>(profile),
      *profile->GetPrefs(), /*bg_images_service=*/nullptr,
      /*view_counter_service=*/nullptr);

  web_ui()->RegisterMessageCallback(
      "growserNewTabBackgroundIsCustom",
      base::BindRepeating(&GrowserNewTabBackgroundHandler::HandleIsCustom,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "growserChooseNewTabBackground",
      base::BindRepeating(&GrowserNewTabBackgroundHandler::HandleChoose,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "growserResetNewTabBackground",
      base::BindRepeating(&GrowserNewTabBackgroundHandler::HandleReset,
                          base::Unretained(this)));
}

void GrowserNewTabBackgroundHandler::OnJavascriptAllowed() {
  pref_change_registrar_.Init(Profile::FromWebUI(web_ui())->GetPrefs());
  pref_change_registrar_.Add(
      NTPBackgroundPrefs::kPrefName,
      base::BindRepeating(
          &GrowserNewTabBackgroundHandler::OnBackgroundPrefChanged,
          base::Unretained(this)));
}

void GrowserNewTabBackgroundHandler::OnJavascriptDisallowed() {
  pref_change_registrar_.RemoveAll();
}

void GrowserNewTabBackgroundHandler::HandleIsCustom(
    const base::ListValue& args) {
  CHECK_EQ(args.size(), 1U);
  AllowJavascript();
  ResolveJavascriptCallback(args[0], base::Value(IsCustom()));
}

void GrowserNewTabBackgroundHandler::HandleChoose(const base::ListValue& args) {
  AllowJavascript();
  chooser_->ShowDialog(
      base::BindOnce(&GrowserNewTabBackgroundHandler::OnFilesChosen,
                     weak_factory_.GetWeakPtr()));
}

void GrowserNewTabBackgroundHandler::HandleReset(const base::ListValue& args) {
  AllowJavascript();
  // The default value is the shipped images (NTPBackgroundPrefs::RegisterPref).
  // Uploaded files stay in the profile, as they do when the new tab's own
  // panel switches back.
  Profile::FromWebUI(web_ui())->GetPrefs()->ClearPref(
      NTPBackgroundPrefs::kPrefName);
}

void GrowserNewTabBackgroundHandler::OnFilesChosen(
    std::vector<base::FilePath> paths) {
  if (paths.empty()) {
    return;
  }
  // Saves the image into the profile and selects it.
  facade_->SaveCustomBackgrounds(std::move(paths), base::DoNothing());
}

void GrowserNewTabBackgroundHandler::OnBackgroundPrefChanged() {
  FireWebUIListener(kCustomChangedEvent, base::Value(IsCustom()));
}

bool GrowserNewTabBackgroundHandler::IsCustom() {
  return NTPBackgroundPrefs(Profile::FromWebUI(web_ui())->GetPrefs())
      .IsCustomImageType();
}
