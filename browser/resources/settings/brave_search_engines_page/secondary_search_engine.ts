// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

import '../controls/settings_dropdown_menu.js'

import {I18nMixinLit} from 'chrome://resources/cr_elements/i18n_mixin_lit.js'
import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js'
import {CrLitElement, nothing} from 'chrome://resources/lit/v3_0/lit.rollup.js'
import type {
  DropdownMenuOptionList,
  SettingsDropdownMenuElement,
} from '../controls/settings_dropdown_menu.js'
import {loadTimeData} from '../i18n_setup.js'
import {getCss} from '../settings_shared_lit.css.js'
import {BraveSearchEnginesPageBrowserProxyImpl} from './brave_search_engines_page_browser_proxy.js'
import type {SecondarySearchEngines} from './brave_search_engines_page_browser_proxy.js'
import {getHtml} from './secondary_search_engine.html.js'

const SecondarySearchEngineBase =
  WebUiListenerMixinLit(I18nMixinLit(CrLitElement))

export class SettingsSecondarySearchEngineElement extends
    SecondarySearchEngineBase {
  static get is() {
    return 'settings-secondary-search-engine'
  }

  static override get styles() {
    return getCss()
  }

  override render() {
    return this.isGuest_ ? nothing : getHtml.bind(this)()
  }

  static override get properties() {
    return {
      engineState_: {type: Object, state: true},
      saving_: {type: Boolean, state: true},
      requestFailed_: {type: Boolean, state: true},
    }
  }

  protected accessor engineState_: SecondarySearchEngines|null = null
  protected accessor saving_ = false
  protected accessor requestFailed_ = false
  private readonly isGuest_ = loadTimeData.getBoolean('isGuest')
  private browserProxy_ = BraveSearchEnginesPageBrowserProxyImpl.getInstance()

  override connectedCallback() {
    super.connectedCallback()
    if (this.isGuest_) {
      return
    }
    this.addWebUiListener(
      'secondary-search-engines-changed',
      (state: SecondarySearchEngines) => {
        this.engineState_ = state
        this.requestFailed_ = false
      },
    )
    void this.loadEngines_()
  }

  private async loadEngines_() {
    try {
      this.engineState_ = await this.browserProxy_.getSecondarySearchEngines()
    } catch {
      this.requestFailed_ = true
    }
  }

  protected getMenuOptions_(): DropdownMenuOptionList {
    return [
      {value: '', name: this.i18n('secondarySearchEngineNone')},
      ...(this.engineState_?.engines ?? []).map(
        ({id, name}) => ({value: id, name}),
      ),
    ]
  }

  protected async onEngineSettingsControlChange_(event: Event) {
    const menu = event.currentTarget as SettingsDropdownMenuElement
    this.saving_ = true
    this.requestFailed_ = false
    try {
      this.engineState_ = await this.browserProxy_.setSecondarySearchEngine(
        menu.getSelectedValue(),
      )
    } catch {
      this.requestFailed_ = true
    } finally {
      this.saving_ = false
    }
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-secondary-search-engine': SettingsSecondarySearchEngineElement
  }
}

customElements.define(
  SettingsSecondarySearchEngineElement.is,
  SettingsSecondarySearchEngineElement,
)
