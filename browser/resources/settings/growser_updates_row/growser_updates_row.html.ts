// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

import { html } from '//resources/lit/v3_0/lit.rollup.js'

import type { GrowserUpdatesRowElement } from './growser_updates_row.js'

export function getHtml(this: GrowserUpdatesRowElement) {
  return html`
    <settings-toggle-button id="toggle" pref-key="growser.updates_enabled"
        no-set-pref class="${this.updatesOn_ ? '' : 'off'}"
        label="$i18n{growserUpdatesLabel}"
        @settings-boolean-control-change="${
            this.onToggleSettingsBooleanControlChange_}">
      ${!this.updatesOn_ ? html`
        <cr-button id="checkNow" slot="more-actions"
            @click="${this.onCheckNowClick_}">
          $i18n{growserUpdatesCheckNow}
        </cr-button>
      ` : ''}
    </settings-toggle-button>
    ${!this.updatesOn_ ? html`
      <div id="offStatus" class="off-status">${this.offStatus_}</div>
      ${this.checkStatus_ ? html`
        <div id="checkStatus" class="check-status">
          <span>${this.checkStatus_}</span>
          ${this.showRelaunch_ ? html`
            <cr-button id="relaunch" @click="${this.onRelaunchClick_}">
              $i18n{aboutRelaunch}
            </cr-button>
          ` : ''}
        </div>
      ` : ''}
    ` : ''}
    ${this.showConfirm_ ? html`
      <cr-dialog id="confirm" show-on-attach
          @close="${this.onConfirmClose_}" @cancel="${this.onConfirmCancel_}">
        <div slot="body">$i18n{growserUpdatesConfirmBody}</div>
        <div slot="button-container">
          <cr-button id="cancel" class="cancel-button"
              @click="${this.onCancelClick_}">
            $i18n{cancel}
          </cr-button>
          <cr-button id="turnOff" class="action-button"
              @click="${this.onTurnOffClick_}">
            $i18n{growserUpdatesTurnOff}
          </cr-button>
        </div>
      </cr-dialog>
    ` : ''}
  `
}
