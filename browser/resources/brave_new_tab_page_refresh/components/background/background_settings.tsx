/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import Button from '@brave/nala/react/button'
import Icon from '@brave/nala/react/icon'

import { useBackgroundState } from '../../context/background_context'
import { getString } from '../../lib/strings'
import { Modal } from '../common/modal'
import { BackgroundPanel } from '../settings/background_panel'

import { style } from './background_settings.style'

export function BackgroundSettings() {
  const backgroundsCustomizable = useBackgroundState(
    (state) => state.backgroundsCustomizable,
  )
  const [isOpen, setIsOpen] = React.useState(false)

  if (!backgroundsCustomizable) {
    return null
  }

  const title = getString(S.NEW_TAB_BACKGROUND_SETTINGS_TITLE)
  return (
    <div data-css-scope={style.scope}>
      <div className='trigger'>
        <Button
          kind='plain-faint'
          size='small'
          aria-haspopup='dialog'
          aria-expanded={isOpen}
          onClick={() => setIsOpen(true)}
        >
          <Icon
            name='image'
            slot='icon-before'
          />
          {title}
        </Button>
      </div>
      <Modal
        label={title}
        isOpen={isOpen}
        showClose
        onClose={() => setIsOpen(false)}
      >
        {isOpen && (
          <div className='dialog-content'>
            <BackgroundPanel />
          </div>
        )}
      </Modal>
    </div>
  )
}
