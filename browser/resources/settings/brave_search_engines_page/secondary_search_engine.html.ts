// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

import {html, nothing} from 'chrome://resources/lit/v3_0/lit.rollup.js'
import type {SettingsSecondarySearchEngineElement} from './secondary_search_engine.js'

export function getHtml(this: SettingsSecondarySearchEngineElement) {
  return html`<!--_html_template_start_-->
    <div class="cr-row first two-line">
      <div class="flex cr-padded-text">
        <div aria-hidden="true">
          <div>$i18n{secondarySearchEngineLabel}</div>
          <div class="secondary">$i18n{secondarySearchEngineDescription}</div>
        </div>
        ${this.requestFailed_ ? html`
          <div class="secondary" role="alert">
            $i18n{secondarySearchEngineError}
          </div>
        ` : nothing}
      </div>
      <settings-dropdown-menu id="secondarySearchEngine"
          label="$i18n{secondarySearchEngineLabel}"
          sub-label="$i18n{secondarySearchEngineDescription}"
          .value="${this.engineState_?.selectedId ?? ''}"
          .menuOptions="${this.getMenuOptions_()}"
          ?disabled="${!this.engineState_ || this.saving_}"
          @settings-control-change="${this.onEngineSettingsControlChange_}">
      </settings-dropdown-menu>
    </div>
  <!--_html_template_end_-->`
}
