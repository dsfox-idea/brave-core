/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import { act, renderHook } from '@testing-library/react'

import { SearchContext } from '../../context/search_context'
import { defaultSearchStore } from '../../state/search_store'
import { useSearchInputState } from './search_input_state'

const engine = {
  name: 'DuckDuckGo',
  host: 'duckduckgo.com',
  faviconUrl: '',
  prepopulateId: BigInt(1),
}

async function renderSearchInput() {
  const store = defaultSearchStore()
  const queryAutocomplete = jest.fn()
  const openAutocompleteMatch = jest.fn()
  const openSearch = jest.fn()
  await act(async () => {
    store.update({
      activeSearchInputKey: 'search-box',
      defaultSearchEngine: engine,
      showSearchBox: true,
      actions: {
        ...store.getState().actions,
        queryAutocomplete,
        openAutocompleteMatch,
        openSearch,
      },
    })
  })
  const { result } = renderHook(() => useSearchInputState('search-box'), {
    wrapper: ({ children }) => (
      <SearchContext.Provider value={store}>{children}</SearchContext.Provider>
    ),
  })
  return { store, result, queryAutocomplete, openAutocompleteMatch, openSearch }
}

describe('New Tab search input', () => {
  it('uses the updated browser engine without adding an engine keyword', async () => {
    const { store, result, queryAutocomplete } = await renderSearchInput()
    expect(result.current.searchEngine).toEqual(engine)
    act(() => result.current.setQuery('coffee shops'))
    expect(queryAutocomplete).toHaveBeenLastCalledWith('coffee shops')

    const custom = {
      ...engine,
      name: 'Example',
      host: 'example.com',
      prepopulateId: BigInt(0),
    }
    await act(async () => store.update({ defaultSearchEngine: custom }))
    expect(result.current.searchEngine).toEqual(custom)
    expect(queryAutocomplete.mock.calls).toEqual([
      ['coffee shops'],
      ['coffee shops'],
    ])
  })

  it('submits a verbatim match through the current browser default', async () => {
    const { store, result, openAutocompleteMatch, openSearch } =
      await renderSearchInput()
    act(() => result.current.setQuery('coffee shops'))
    await act(async () =>
      store.update({
        searchMatches: [
          {
            allowedToBeDefaultMatch: true,
            destinationUrl: 'https://previous-engine.example/',
            iconUrl: '',
            suggestTemplate: null,
            type: 'search-what-you-typed',
          },
        ],
      }),
    )

    act(() =>
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter', metaKey: true }),
      ),
    )
    expect(openSearch).toHaveBeenCalledWith('coffee shops', {
      button: 0,
      altKey: false,
      ctrlKey: false,
      metaKey: true,
      shiftKey: false,
    })
    expect(openAutocompleteMatch).not.toHaveBeenCalled()
  })
})
