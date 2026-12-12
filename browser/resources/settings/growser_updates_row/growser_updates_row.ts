// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

// brave-core#115: Settings > System, "Update the browser" (macOS, Sparkle).
// Unchecking asks first; while off the row is red, names the version the
// user stays on, and offers one check on demand.

import '//resources/cr_elements/cr_button/cr_button.js'
import '//resources/cr_elements/cr_dialog/cr_dialog.js'
import '../controls/settings_toggle_button.js'

import { WebUiListenerMixinLit } from '//resources/cr_elements/web_ui_listener_mixin_lit.js'
import { CrLitElement } from '//resources/lit/v3_0/lit.rollup.js'
import { LifetimeBrowserProxyImpl } from '/shared/settings/lifetime_browser_proxy.js'
import { PrefService } from '/shared/settings/prefs2/pref_service.js'

import { AboutPageBrowserProxyImpl, UpdateStatus } from '../about_page/about_page_browser_proxy.js'
import type { UpdateStatusChangedEvent } from '../about_page/about_page_browser_proxy.js'
import { loadTimeData } from '../i18n_setup.js'

import { getCss } from './growser_updates_row.css.js'
import { getHtml } from './growser_updates_row.html.js'

export const UPDATES_PREF = 'growser.updates_enabled'

export interface GrowserUpdatesRowElement {
  $: {
    toggle: HTMLElement & {
      checked: boolean,
      sendPrefChange(): void,
      resetToPrefValue(): void,
    },
  }
}

const GrowserUpdatesRowElementBase = WebUiListenerMixinLit(CrLitElement)

export class GrowserUpdatesRowElement extends GrowserUpdatesRowElementBase {
  static get is() {
    return 'growser-updates-row'
  }

  static override get styles() {
    return getCss()
  }

  override render() {
    return getHtml.bind(this)()
  }

  static override get properties() {
    return {
      updatesOn_: { type: Boolean },
      showConfirm_: { type: Boolean },
      checkStatus_: { type: String },
      showRelaunch_: { type: Boolean },
      offStatus_: { type: String },
    }
  }

  protected accessor updatesOn_: boolean = true
  protected accessor showConfirm_: boolean = false
  protected accessor checkStatus_: string = ''
  protected accessor showRelaunch_: boolean = false
  protected accessor offStatus_: string =
      loadTimeData.getString('growserUpdatesOffStatus')
  private observerId_: number|null = null

  override connectedCallback() {
    super.connectedCallback()
    this.observerId_ = PrefService.getInstance().addObserver<boolean>(
        UPDATES_PREF, pref => {
          // A status line belongs to the "off" spell it was shown in.
          if (this.updatesOn_ !== pref.value) {
            this.checkStatus_ = ''
            this.showRelaunch_ = false
          }
          this.updatesOn_ = pref.value
        })
    this.addWebUiListener(
        'update-status-changed',
        (event: UpdateStatusChangedEvent) => this.onUpdateStatus_(event))
  }

  override disconnectedCallback() {
    super.disconnectedCallback()
    if (this.observerId_ !== null) {
      PrefService.getInstance().removeObserver(this.observerId_)
      this.observerId_ = null
    }
  }

  // Unchecking waits for the dialog; checking needs no confirmation.
  protected onToggleSettingsBooleanControlChange_() {
    if (this.$.toggle.checked) {
      this.$.toggle.sendPrefChange()
      return
    }
    this.showConfirm_ = true
  }

  protected onTurnOffClick_() {
    this.showConfirm_ = false
    this.$.toggle.sendPrefChange()
  }

  // Cancel, Escape and closing the dialog any other way keep updates on.
  protected onConfirmClose_() {
    if (!this.showConfirm_) {
      return
    }
    this.showConfirm_ = false
    this.$.toggle.resetToPrefValue()
  }

  protected onConfirmCancel_() {
    this.onConfirmClose_()
  }

  protected onCancelClick_() {
    this.onConfirmClose_()
  }

  protected onCheckNowClick_(e: Event) {
    // The button sits inside the toggle row; without this the click also
    // flips the toggle and turns updates back on.
    e.stopPropagation()
    this.checkStatus_ = loadTimeData.getString('aboutUpgradeCheckStarted')
    this.showRelaunch_ = false
    chrome.send('growserCheckForUpdateNow')
    // Attaches to the check just started; its progress arrives as
    // update-status-changed.
    AboutPageBrowserProxyImpl.getInstance().refreshUpdateStatus()
  }

  protected onRelaunchClick_() {
    LifetimeBrowserProxyImpl.getInstance().relaunch()
  }

  private onUpdateStatus_(event: UpdateStatusChangedEvent) {
    if (this.updatesOn_ || !this.checkStatus_) {
      return
    }
    this.showRelaunch_ = event.status === UpdateStatus.NEARLY_UPDATED
    switch (event.status) {
      case UpdateStatus.CHECKING:
        this.checkStatus_ = loadTimeData.getString('aboutUpgradeCheckStarted')
        break
      case UpdateStatus.UPDATING:
        this.checkStatus_ = loadTimeData.getString('aboutUpgradeUpdating')
        break
      case UpdateStatus.UPDATED:
        this.checkStatus_ = loadTimeData.getString('aboutUpgradeUpToDate')
        break
      case UpdateStatus.NEARLY_UPDATED:
        this.checkStatus_ = loadTimeData.getString('aboutUpgradeRelaunch')
        break
      default:
        // FAILED: the reason, or "updates are off" once the check is over.
        this.checkStatus_ = event.message || ''
    }
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'growser-updates-row': GrowserUpdatesRowElement
  }
}

customElements.define(GrowserUpdatesRowElement.is, GrowserUpdatesRowElement)
