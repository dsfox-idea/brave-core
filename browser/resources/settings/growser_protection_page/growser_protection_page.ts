// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

// growser#499: Settings > Privacy and security > Browser protection. Strict
// launch protection and the Russian CA (#500) are read at start-up, so a
// change to them offers a restart; trust in the system's roots applies at
// once, and so does confirming extensions with the OS (#501).

import '//resources/cr_elements/cr_button/cr_button.js'
import '../controls/settings_toggle_button.js'

import { sendWithPromise } from 'chrome://resources/js/cr.js'
import { PrefServiceObserverMixin } from '/shared/settings/prefs2/pref_service_observer_mixin.js'
import { PolymerElement } from 'chrome://resources/polymer/v3_0/polymer/polymer_bundled.min.js'
import { loadTimeData } from '../i18n_setup.js'
import { SettingsViewMixin } from '../settings_page/settings_view_mixin.js'
import type { SettingsToggleButtonElement } from '../controls/settings_toggle_button.js'

import { getTemplate } from './growser_protection_page.html.js'

const SettingsGrowserProtectionPageElementBase =
  PrefServiceObserverMixin(SettingsViewMixin(PolymerElement))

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
      // growser#501
      extensionAuthAvailable_: {
        type: Boolean,
        value: () => loadTimeData.getBoolean('growserExtensionAuthAvailable'),
      },
    }
  }

  private declare showRestart_: boolean
  private declare showRuTrustRestart_: boolean
  private declare extensionAuthAvailable_: boolean

  // growser#509: from the pref as loaded and on every change, so a page
  // opened after the switch was flipped still offers the restart.
  override connectedCallback() {
    super.connectedCallback()
    this.addPrefObserver<boolean>('growser.protection.strict_launch', pref => {
      this.showRestart_ =
        pref.value !== loadTimeData.getBoolean('growserStrictLaunchAtStartup')
    })
    this.addPrefObserver<boolean>('growser.protection.ru_trust', pref => {
      this.showRuTrustRestart_ =
        pref.value !== loadTimeData.getBoolean('growserRuTrustAtStartup')
    })
  }

  // growser#501: turning the switch off asks the OS first, so it goes through
  // the browser; a refused change puts the toggle back.
  onConfirmExtensionsChange_(e: Event) {
    const toggle = e.target as SettingsToggleButtonElement
    sendWithPromise<boolean>('growserSetConfirmExtensions', toggle.checked)
      .then((value: boolean) => {
        if (value !== toggle.checked) {
          toggle.resetToPrefValue()
        }
      })
  }

  restartBrowser_(e: Event) {
    e.stopPropagation()
    window.open('chrome://restart', '_self')
  }
}

customElements.define(
  SettingsGrowserProtectionPageElement.is,
  SettingsGrowserProtectionPageElement)
