/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_NEW_TAB_BACKGROUND_HANDLER_H_
#define BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_NEW_TAB_BACKGROUND_HANDLER_H_

#include <memory>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/ui/webui/settings/settings_page_ui_handler.h"
#include "components/prefs/pref_change_registrar.h"

namespace base {
class FilePath;
}

namespace brave_new_tab_page_refresh {
class BackgroundFacade;
class CustomImageChooser;
}  // namespace brave_new_tab_page_refresh

// growser#459: the user's own new tab image, chosen from Settings > Get
// started under "Show background image". The new tab's own customize panel
// is gone (#136); this reuses its file chooser and its save path, so an image
// picked here is stored and selected exactly as one picked there.
class GrowserNewTabBackgroundHandler : public settings::SettingsPageUIHandler {
 public:
  GrowserNewTabBackgroundHandler();
  GrowserNewTabBackgroundHandler(const GrowserNewTabBackgroundHandler&) =
      delete;
  GrowserNewTabBackgroundHandler& operator=(
      const GrowserNewTabBackgroundHandler&) = delete;
  ~GrowserNewTabBackgroundHandler() override;

 private:
  // SettingsPageUIHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

  // Resolves whether the new tab shows an uploaded image.
  void HandleIsCustom(const base::ListValue& args);
  // Opens the file chooser; the chosen image becomes the background.
  void HandleChoose(const base::ListValue& args);
  // Back to the images the browser ships.
  void HandleReset(const base::ListValue& args);

  void OnFilesChosen(std::vector<base::FilePath> paths);
  void OnBackgroundPrefChanged();
  bool IsCustom();

  std::unique_ptr<brave_new_tab_page_refresh::CustomImageChooser> chooser_;
  std::unique_ptr<brave_new_tab_page_refresh::BackgroundFacade> facade_;
  PrefChangeRegistrar pref_change_registrar_;
  base::WeakPtrFactory<GrowserNewTabBackgroundHandler> weak_factory_{this};
};

#endif  // BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_NEW_TAB_BACKGROUND_HANDLER_H_
