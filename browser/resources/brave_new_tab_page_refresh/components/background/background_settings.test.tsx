/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import {
  fireEvent,
  render,
  screen,
  waitFor,
  within,
} from '@testing-library/react'

import { BackgroundContext } from '../../context/background_context'
import { defaultBackgroundStore } from '../../state/background_store'
import { BackgroundSettings } from './background_settings'

beforeAll(() => {
  HTMLDialogElement.prototype.showModal ??= function () {
    this.open = true
  }
  HTMLDialogElement.prototype.close ??= function () {
    this.open = false
  }
})

describe('BackgroundSettings', () => {
  it('opens the background panel and offers the local image chooser', async () => {
    const store = defaultBackgroundStore()
    const showCustomBackgroundChooser = jest.fn().mockResolvedValue(false)
    store.update({
      actions: { ...store.getState().actions, showCustomBackgroundChooser },
    })

    const { container } = render(
      <BackgroundContext.Provider value={store}>
        <BackgroundSettings />
      </BackgroundContext.Provider>,
    )

    expect(screen.queryByText('NEW_TAB_CUSTOM_BACKGROUND_LABEL')).toBeNull()
    const trigger = container.querySelector('leo-button')!
    await waitFor(() => {
      expect(trigger.shadowRoot?.querySelector('button')).toBeTruthy()
    })
    fireEvent.click(trigger.shadowRoot!.querySelector('button')!)

    const dialog = await screen.findByRole('dialog', {
      name: 'NEW_TAB_BACKGROUND_SETTINGS_TITLE',
    })
    const upload = within(dialog).getByText('NEW_TAB_UPLOAD_BACKGROUND_LABEL')
    fireEvent.click(upload)
    expect(showCustomBackgroundChooser).toHaveBeenCalledTimes(1)
    expect(screen.queryByText('NEW_TAB_SEARCH_SETTINGS_TITLE')).toBeNull()
  })

  it('hides the button when custom backgrounds are managed', () => {
    const store = defaultBackgroundStore()
    store.update({ backgroundsCustomizable: false })

    render(
      <BackgroundContext.Provider value={store}>
        <BackgroundSettings />
      </BackgroundContext.Provider>,
    )

    expect(screen.queryByText('NEW_TAB_BACKGROUND_SETTINGS_TITLE')).toBeNull()
  })
})
