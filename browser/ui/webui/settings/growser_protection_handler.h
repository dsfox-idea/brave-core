/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_PROTECTION_HANDLER_H_
#define BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_PROTECTION_HANDLER_H_

#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/ui/webui/settings/settings_page_ui_handler.h"

// growser#501: Settings > Privacy and security > Browser protection sets the
// switch that confirms extensions with the OS through here, not through
// settingsPrivate, so that turning it off asks the OS first.
class GrowserProtectionHandler : public settings::SettingsPageUIHandler {
 public:
  GrowserProtectionHandler();
  GrowserProtectionHandler(const GrowserProtectionHandler&) = delete;
  GrowserProtectionHandler& operator=(const GrowserProtectionHandler&) = delete;
  ~GrowserProtectionHandler() override;

 private:
  // SettingsPageUIHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override {}
  void OnJavascriptDisallowed() override {}

  // [callback id, wanted value]; resolves with the value the switch holds.
  void HandleSetConfirmExtensions(const base::ListValue& args);
  void OnConfirmExtensionsSet(base::Value callback_id, bool value);

  base::WeakPtrFactory<GrowserProtectionHandler> weak_factory_{this};
};

#endif  // BRAVE_BROWSER_UI_WEBUI_SETTINGS_GROWSER_PROTECTION_HANDLER_H_
