// Copyright (c) 2021 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

import '../settings_shared.css.js'
import '../settings_vars.css.js'

import {PolymerElement} from 'chrome://resources/polymer/v3_0/polymer/polymer_bundled.min.js'

import {getTemplate} from './sidebar.html.js'

/**
 * 'settings-brave-appearance-sidebar' is the settings page area containing
 * brave's sidebar settings in appearance settings.
 * This is separated from 'settings-brave-appearance-toolbar' because sidebar
 * option is located below the home button option.
 *
 * Growser-gh77: the sidebar is always shown and pins live only in it, so the
 * show option and the pinned tabs toggle are gone; only the side remains.
 */
export class SettingsBraveAppearanceSidebarElement extends PolymerElement {
  static get is() {
    return 'settings-brave-appearance-sidebar'
  }

  static get template() {
    return getTemplate()
  }
}

customElements.define(SettingsBraveAppearanceSidebarElement.is, SettingsBraveAppearanceSidebarElement)
