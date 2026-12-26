/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import Icon from '@brave/nala/react/icon'
import Toggle from '@brave/nala/react/toggle'

import { useSearchState, useSearchActions } from '../../context/search_context'
import { useNewTabState } from '../../context/new_tab_context'
import { getString } from '../../lib/strings'
import { SettingsPanel } from './settings_panel'
import { Link } from '../common/link'

import { style } from './search_panel.style'

export function SearchPanel() {
  const actions = useSearchActions()

  const showSearchBox = useSearchState((s) => s.showSearchBox)
  const showChatInput = useSearchState((s) => s.showChatInput)
  const aiChatInputEnabled = useNewTabState((s) => s.aiChatInputEnabled)

  return (
    <SettingsPanel
      cssScope={style.scope}
      title={
        aiChatInputEnabled
          ? getString(S.NEW_TAB_SEARCH_AND_CHAT_SETTINGS_TITLE)
          : getString(S.NEW_TAB_SEARCH_SETTINGS_TITLE)
      }
    >
      <Toggle
        className='toggle-row'
        size='small'
        checked={showSearchBox}
        onChange={({ checked }) => {
          actions.setShowSearchBox(checked)
        }}
      >
        <span className='label'>
          <Icon name='search' />
          {getString(S.NEW_TAB_SHOW_SEARCH_BOX_LABEL)}
        </span>
      </Toggle>
      {aiChatInputEnabled && (
        <Toggle
          className='toggle-row'
          size='small'
          checked={showChatInput}
          onChange={({ checked }) => {
            actions.setShowChatInput(checked)
          }}
        >
          <span className='label'>
            <Icon name='product-brave-leo' />
            {getString(S.NEW_TAB_SHOW_CHAT_INPUT_LABEL)}
          </span>
        </Toggle>
      )}
      {/* Growser-496: no enabled-engines list; the box uses the browser
          default, which the browser's own settings choose. */}
      {showSearchBox && (
        <Link
          className='customize-link'
          url='chrome://settings/searchEngines'
        >
          {getString(S.NEW_TAB_CUSTOMIZE_SEARCH_ENGINES_LINK)}
          <Icon name='launch' />
        </Link>
      )}
    </SettingsPanel>
  )
}
