/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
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
  const stopAutocomplete = jest.fn()
  const getUrlFromSearchInput = jest.fn(
    async (_query: string): Promise<string | null> => null,
  )
  const openAutocompleteMatch = jest.fn()
  const openSearch = jest.fn(
    async (_query: string, _event: unknown): Promise<boolean> => true,
  )
  const openUrlFromSearch = jest.fn()
  await act(async () => {
    store.update({
      activeSearchInputKey: 'search-box',
      defaultSearchEngine: engine,
      showSearchBox: true,
      actions: {
        ...store.getState().actions,
        queryAutocomplete,
        stopAutocomplete,
        getUrlFromSearchInput,
        openAutocompleteMatch,
        openSearch,
        openUrlFromSearch,
      },
    })
  })
  const { result } = renderHook(() => useSearchInputState('search-box'), {
    wrapper: ({ children }) => (
      <SearchContext.Provider value={store}>{children}</SearchContext.Provider>
    ),
  })
  return {
    store,
    result,
    queryAutocomplete,
    stopAutocomplete,
    getUrlFromSearchInput,
    openAutocompleteMatch,
    openSearch,
    openUrlFromSearch,
  }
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

  it('does not start or stop autocomplete for another active input', async () => {
    const { store, result, queryAutocomplete, stopAutocomplete } =
      await renderSearchInput()
    await act(async () =>
      store.update({ activeSearchInputKey: 'rich-media-search-box' }),
    )
    stopAutocomplete.mockClear()

    act(() => result.current.setQuery('coffee shops'))
    act(() => result.current.setQuery(''))
    expect(queryAutocomplete).not.toHaveBeenCalled()
    expect(stopAutocomplete).not.toHaveBeenCalled()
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
    const index = result.current.selectedResultOption
    expect(index).toBe(0)
    expect(result.current.resultOptions[index!]).toMatchObject({
      kind: 'match',
      match: { type: 'search-what-you-typed' },
    })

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

  it('waits for URL classification when Enter precedes the suggestion', async () => {
    const { result, getUrlFromSearchInput, openSearch, openUrlFromSearch } =
      await renderSearchInput()
    let resolveUrl!: (url: string) => void
    getUrlFromSearchInput.mockReturnValue(
      new Promise((resolve) => {
        resolveUrl = resolve
      }),
    )
    act(() => result.current.setQuery('example.test/path'))
    expect(result.current.selectedResultOption).toBeNull()

    act(() => {
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter' }),
      )
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter' }),
      )
    })
    expect(openSearch).not.toHaveBeenCalled()
    expect(openUrlFromSearch).not.toHaveBeenCalled()

    await act(async () => resolveUrl('https://example.test/path'))
    expect(openUrlFromSearch).toHaveBeenCalledWith(
      'https://example.test/path',
      expect.objectContaining({ button: 0 }),
    )
    expect(openUrlFromSearch).toHaveBeenCalledTimes(1)
    expect(openSearch).not.toHaveBeenCalled()
  })

  it('checks a typed URL even when a stale verbatim match is selected', async () => {
    const {
      store,
      result,
      getUrlFromSearchInput,
      openAutocompleteMatch,
      openSearch,
      openUrlFromSearch,
    } = await renderSearchInput()
    act(() => result.current.setQuery('coffee shops'))
    await act(async () =>
      store.update({
        searchMatches: [
          {
            allowedToBeDefaultMatch: true,
            destinationUrl: 'https://engine.example/?q=coffee+shops',
            iconUrl: '',
            suggestTemplate: null,
            type: 'search-what-you-typed',
          },
        ],
      }),
    )
    getUrlFromSearchInput.mockResolvedValue('https://example.test/path')
    act(() => result.current.setQuery('example.test/path'))
    expect(result.current.selectedResultOption).toBe(0)

    await act(async () =>
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter' }),
      ),
    )
    expect(openUrlFromSearch).toHaveBeenCalledWith(
      'https://example.test/path',
      expect.objectContaining({ button: 0 }),
    )
    expect(openSearch).not.toHaveBeenCalled()
    expect(openAutocompleteMatch).not.toHaveBeenCalled()
  })

  it('says when the browser refused the address, until the text changes', async () => {
    const { result, openSearch, getUrlFromSearchInput } =
      await renderSearchInput()
    openSearch.mockResolvedValue(false)
    act(() => result.current.setQuery('chrome://settings'))
    expect(result.current.addressRefused).toBe(false)

    await act(async () =>
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter' }),
      ),
    )
    expect(openSearch).toHaveBeenCalledWith(
      'chrome://settings',
      expect.objectContaining({ button: 0 }),
    )
    expect(result.current.addressRefused).toBe(true)

    act(() => result.current.setQuery('chrome://settings/'))
    expect(result.current.addressRefused).toBe(false)
    // Back to the refused text without submitting it: nothing was refused.
    act(() => result.current.setQuery('chrome://settings'))
    expect(result.current.addressRefused).toBe(false)

    // A refusal that arrives after the text was edited is not shown.
    let answer: (opened: boolean) => void = () => {}
    openSearch.mockReturnValue(new Promise((resolve) => (answer = resolve)))
    await act(async () => {
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter' }),
      )
    })
    act(() => result.current.setQuery('chrome://settings/x'))
    await act(async () => answer(false))
    expect(result.current.addressRefused).toBe(false)

    // Nor one for a text edited while its address was still being checked.
    const urlChecks: Array<(url: string | null) => void> = []
    getUrlFromSearchInput.mockImplementation(
      () => new Promise((resolve) => urlChecks.push(resolve)),
    )
    openSearch.mockResolvedValue(false)
    act(() => result.current.setQuery('printer.lan'))
    await act(async () => {
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter' }),
      )
    })
    act(() => result.current.setQuery('printer.lan/x'))
    await act(async () => urlChecks.forEach((resolve) => resolve(null)))
    expect(urlChecks.length).toBeGreaterThan(0)
    expect(openSearch).toHaveBeenLastCalledWith(
      'printer.lan',
      expect.objectContaining({ button: 0 }),
    )
    expect(result.current.addressRefused).toBe(false)
    getUrlFromSearchInput.mockImplementation(async () => null)

    openSearch.mockResolvedValue(true)
    act(() => result.current.setQuery('coffee shops'))
    await act(async () =>
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter' }),
      ),
    )
    expect(result.current.addressRefused).toBe(false)
  })

  it('does not offer a match that opens a local address', async () => {
    const { store, result, openAutocompleteMatch } = await renderSearchInput()
    act(() => result.current.setQuery('file:///C:/secret.txt'))
    await act(async () =>
      store.update({
        searchMatches: [
          {
            allowedToBeDefaultMatch: true,
            destinationUrl: 'file:///C:/secret.txt',
            iconUrl: '',
            suggestTemplate: null,
            type: 'url-what-you-typed',
          },
        ],
      }),
    )
    expect(result.current.resultOptions).toEqual([])

    await act(async () =>
      result.current.handleActionKeyDown(
        new KeyboardEvent('keydown', { key: 'Enter' }),
      ),
    )
    expect(openAutocompleteMatch).not.toHaveBeenCalled()
  })
})
