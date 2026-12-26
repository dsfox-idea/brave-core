/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import { createSearchStore } from './browser_search_store'
import { NewTabPageProxy } from './new_tab_page_proxy'
import { SearchBoxProxy } from './search_box_proxy'

jest.mock('./new_tab_page_proxy')
jest.mock('./search_box_proxy')
jest.mock('$web-common/loadTimeData', () => ({
  loadTimeData: { getBoolean: () => true },
}))

const engine = {
  name: 'Engine',
  host: 'engine.test',
  faviconUrl: 'https://engine.test/a.ico',
  prepopulateId: BigInt(0),
}

function setUp() {
  let onDefaultSearchEngineChanged = () => {}
  const newTabProxy = {
    handler: {
      getDefaultSearchEngine: jest
        .fn()
        .mockResolvedValue({ searchEngine: engine }),
      getShowSearchBox: jest.fn().mockResolvedValue({ showSearchBox: true }),
      getShowChatInput: jest.fn().mockResolvedValue({ showChatInput: false }),
      getSearchSuggestionsEnabled: jest
        .fn()
        .mockResolvedValue({ enabled: false }),
      getSearchSuggestionsPromptDismissed: jest
        .fn()
        .mockResolvedValue({ dismissed: true }),
    },
    addListeners: jest.fn((listeners: any) => {
      onDefaultSearchEngineChanged = listeners.onDefaultSearchEngineChanged
      return () => {}
    }),
  }
  const searchProxy = {
    handler: { stopAutocomplete: jest.fn(), queryAutocomplete: jest.fn() },
    addListeners: jest.fn(() => () => {}),
  }
  ;(NewTabPageProxy.getInstance as jest.Mock).mockReturnValue(newTabProxy)
  ;(SearchBoxProxy.getInstance as jest.Mock).mockReturnValue(searchProxy)
  const store = createSearchStore()
  return {
    store,
    newTabProxy,
    searchProxy,
    engineChanged: async () => {
      onDefaultSearchEngineChanged()
      await new Promise(process.nextTick)
    },
  }
}

async function initialized(store: ReturnType<typeof createSearchStore>) {
  while (!store.getState().initialized) {
    await new Promise(process.nextTick)
  }
}

describe('createSearchStore', () => {
  it('keeps the matches when only the engine icon changes', async () => {
    const { store, newTabProxy, searchProxy, engineChanged } = setUp()
    await initialized(store)
    const matches = [{ type: 'search-suggest' }] as any
    store.update({ searchMatches: matches })
    searchProxy.handler.stopAutocomplete.mockClear()

    const iconChanged = { ...engine, faviconUrl: 'https://engine.test/b.ico' }
    newTabProxy.handler.getDefaultSearchEngine.mockResolvedValue({
      searchEngine: iconChanged,
    })
    await engineChanged()
    expect(store.getState().defaultSearchEngine).toEqual(iconChanged)
    expect(store.getState().searchMatches).toBe(matches)
    expect(searchProxy.handler.stopAutocomplete).not.toHaveBeenCalled()

    newTabProxy.handler.getDefaultSearchEngine.mockResolvedValue({
      searchEngine: { ...engine, name: 'Other', host: 'other.test' },
    })
    await engineChanged()
    expect(store.getState().searchMatches).toEqual([])
    expect(searchProxy.handler.stopAutocomplete).toHaveBeenCalled()
  })

  it('hides the search box while there is no default engine', async () => {
    const { store, newTabProxy, engineChanged } = setUp()
    await initialized(store)
    expect(store.getState().searchFeatureEnabled).toBe(true)

    newTabProxy.handler.getDefaultSearchEngine.mockResolvedValue({
      searchEngine: null,
    })
    await engineChanged()
    expect(store.getState().searchFeatureEnabled).toBe(false)

    newTabProxy.handler.getDefaultSearchEngine.mockResolvedValue({
      searchEngine: engine,
    })
    await engineChanged()
    expect(store.getState().searchFeatureEnabled).toBe(true)
  })
})
