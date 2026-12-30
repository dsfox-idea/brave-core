/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/webui/settings/growser_protection_handler.h"

#include "base/check_op.h"
#include "base/functional/bind.h"
#include "brave/browser/extensions/growser_install_auth.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/web_ui.h"

GrowserProtectionHandler::GrowserProtectionHandler() = default;
GrowserProtectionHandler::~GrowserProtectionHandler() = default;

void GrowserProtectionHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "growserSetConfirmExtensions",
      base::BindRepeating(
          &GrowserProtectionHandler::HandleSetConfirmExtensions,
          base::Unretained(this)));
}

void GrowserProtectionHandler::HandleSetConfirmExtensions(
    const base::ListValue& args) {
  CHECK_EQ(args.size(), 2U);
  AllowJavascript();
  growser::SetConfirmExtensions(
      Profile::FromWebUI(web_ui()), args[1].GetBool(),
      base::BindOnce(&GrowserProtectionHandler::OnConfirmExtensionsSet,
                     weak_factory_.GetWeakPtr(), args[0].Clone()));
}

void GrowserProtectionHandler::OnConfirmExtensionsSet(base::Value callback_id,
                                                      bool value) {
  if (IsJavascriptAllowed()) {
    ResolveJavascriptCallback(callback_id, base::Value(value));
  }
}
