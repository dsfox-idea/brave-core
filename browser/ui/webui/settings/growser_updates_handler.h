/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_UPDATES_HANDLER_H_
#define BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_UPDATES_HANDLER_H_

#include "base/values.h"
#include "chrome/browser/ui/webui/settings/settings_page_ui_handler.h"

namespace content {
class WebUIDataSource;
}

// brave-core#115: the Settings > System row that turns the browser's own
// updater (Sparkle) off. The row's toggle is a local-state pref; this handler
// only runs the one check the user asks for while updates are off. Its result
// reaches the page through the About handler's "update-status-changed".
class GrowserUpdatesHandler : public settings::SettingsPageUIHandler {
 public:
  GrowserUpdatesHandler() = default;
  GrowserUpdatesHandler(const GrowserUpdatesHandler&) = delete;
  GrowserUpdatesHandler& operator=(const GrowserUpdatesHandler&) = delete;
  ~GrowserUpdatesHandler() override = default;

  // Whether the row is shown, and the warning naming the running version.
  static void AddLoadTimeData(content::WebUIDataSource* source);

 private:
  // SettingsPageUIHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override {}
  void OnJavascriptDisallowed() override {}

  void HandleCheckForUpdateNow(const base::ListValue& args);
};

#endif  // BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_UPDATES_HANDLER_H_
