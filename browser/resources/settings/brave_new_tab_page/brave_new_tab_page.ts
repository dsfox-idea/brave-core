// Copyright (c) 2020 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

import 'chrome://resources/cr_elements/cr_button/cr_button.js'  // Growser-459
import {sendWithPromise} from 'chrome://resources/js/cr.js'  // Growser-459
import {PrefService} from '/shared/settings/prefs2/pref_service.js'  // Growser-459
import {PolymerElement} from 'chrome://resources/polymer/v3_0/polymer/polymer_bundled.min.js';
import {WebUiListenerMixin, WebUiListenerMixinInterface} from '/shared/settings/web_ui_listener_mixin.js';
import {BaseMixin} from '../base_mixin.js'
import {NewTabOption, BraveNewTabBrowserProxy, BraveNewTabBrowserProxyImpl} from './brave_new_tab_browser_proxy.js'
import '/shared/settings/md_select.css.js'
import {getTemplate} from './brave_new_tab_page.html.js'

/**
 * 'settings-brave-new-tab-page' is the settings page containing
 * brave's new tab features.
 */

const SettingsBraveNewTabPageElementBase =
  WebUiListenerMixin(BaseMixin(PolymerElement)) as {
    new(): PolymerElement & WebUiListenerMixinInterface
  }

export class SettingsBraveNewTabPageElement extends SettingsBraveNewTabPageElementBase {
  static get is() {
    return 'settings-brave-new-tab-page'
  }

  static get template() {
    return getTemplate()
  }

  static get properties() {
    return {
      newTabShowOptions_: Array,
      showNewTabDashboardSettings_: Boolean,
      ownImageSelected_: Boolean,  // Growser-459
      backgroundOn_: Boolean,  // Growser-459
    };
  }

  // Growser-459: whether the new tab shows a background image at all.
  private declare backgroundOn_: boolean;
  private backgroundObserverId_: number|null = null

  private declare newTabShowOptions_: NewTabOption[];
  private declare showNewTabDashboardSettings_: boolean;
  // Growser-459: whether the new tab shows an image the user uploaded.
  private declare ownImageSelected_: boolean;

  browserProxy_: BraveNewTabBrowserProxy = BraveNewTabBrowserProxyImpl.getInstance();

  override ready() {
    super.ready()
    this.openNewTabPage_ = this.openNewTabPage_.bind(this)

    this.browserProxy_.getNewTabShowsOptionsList().then((list: NewTabOption[]) => {
      this.newTabShowOptions_ = list
    })
    this.browserProxy_.shouldShowNewTabDashboardSettings().then((show: boolean) => {
      this.showNewTabDashboardSettings_ = show
    })
    this.addWebUiListener(
      'show-new-tab-dashboard-settings-changed', (show: boolean) => {
        this.showNewTabDashboardSettings_ = show
    })
    // Growser-459
    sendWithPromise<boolean>('growserNewTabBackgroundIsCustom').then(
      (custom: boolean) => {
        this.ownImageSelected_ = custom
      })
    this.addWebUiListener(
      'growser-new-tab-background-changed', (custom: boolean) => {
        this.ownImageSelected_ = custom
    })
  }

  override connectedCallback() {
    super.connectedCallback()
    this.backgroundObserverId_ = PrefService.getInstance().addObserver<boolean>(
      'brave.new_tab_page.show_background_image', pref => {
        this.backgroundOn_ = pref.value
      })
  }

  override disconnectedCallback() {
    super.disconnectedCallback()
    if (this.backgroundObserverId_ !== null) {
      PrefService.getInstance().removeObserver(this.backgroundObserverId_)
      this.backgroundObserverId_ = null
    }
  }

  // Growser-459: the chosen image becomes the background at once.
  onUploadImageClick_() {
    chrome.send('growserChooseNewTabBackground')
  }

  onResetImageClick_() {
    chrome.send('growserResetNewTabBackground')
  }

  openNewTabPage_() {
    window.open("chrome://newTab?openSettings=1", "_self")
  }
}

customElements.define(
  SettingsBraveNewTabPageElement.is, SettingsBraveNewTabPageElement)
