// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

// growser#499: Settings > Privacy and security > Browser protection. Strict
// launch protection and the Russian CA (#500) are read at start-up, so a
// change to them offers a restart; trust in the system's roots applies at
// once.

import '//resources/cr_elements/cr_button/cr_button.js'
import '../controls/settings_toggle_button.js'

import { PolymerElement } from 'chrome://resources/polymer/v3_0/polymer/polymer_bundled.min.js'
import type { SettingsToggleButtonElement } from '../controls/settings_toggle_button.js'
import { loadTimeData } from '../i18n_setup.js'
import { SettingsViewMixin } from '../settings_page/settings_view_mixin.js'

import { getTemplate } from './growser_protection_page.html.js'

const SettingsGrowserProtectionPageElementBase =
  SettingsViewMixin(PolymerElement)

class SettingsGrowserProtectionPageElement
  extends SettingsGrowserProtectionPageElementBase {
  static get is() {
    return 'settings-growser-protection-subpage'
  }

  static get template() {
    return getTemplate()
  }

  static get properties() {
    return {
      showRestart_: Boolean,
      showRuTrustRestart_: Boolean,
    }
  }

  private declare showRestart_: boolean
  private declare showRuTrustRestart_: boolean

  private differsFromStartup_(id: string, atStartup: string): boolean {
    const toggle =
      this.shadowRoot!.querySelector<SettingsToggleButtonElement>(id)!
    return toggle.checked !== loadTimeData.getBoolean(atStartup)
  }

  onStrictLaunchChange_() {
    this.showRestart_ =
      this.differsFromStartup_('#strictLaunch', 'growserStrictLaunchAtStartup')
  }

  // growser#500
  onRuTrustChange_() {
    this.showRuTrustRestart_ =
      this.differsFromStartup_('#ruTrust', 'growserRuTrustAtStartup')
  }

  restartBrowser_(e: Event) {
    e.stopPropagation()
    window.open('chrome://restart', '_self')
  }
}

customElements.define(
  SettingsGrowserProtectionPageElement.is,
  SettingsGrowserProtectionPageElement)
