/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import { act, renderHook } from '@testing-library/react'

import { SearchContext } from '../../context/search_context'
import {
  AutocompleteMatch,
  braveSearchHost,
  defaultSearchStore,
} from '../../state/search_store'
import { RichMediaFrameHandle } from './rich_media_capabilities'
import { useRichMediaMessageHandler } from './rich_media_capability_provider'

function match(type: string): AutocompleteMatch {
  return {
    allowedToBeDefaultMatch: false,
    destinationUrl: `https://example.test/${type}`,
    iconUrl: '',
    suggestTemplate: null,
    type,
  }
}

// growser#498: a takeover's frame is sponsor content; it gets search
// suggestions for its own box, never the user's history or bookmarks.
describe('rich media search box', () => {
  beforeEach(() => jest.useFakeTimers())
  afterEach(() => jest.useRealTimers())

  it('posts search suggestions only', async () => {
    const store = defaultSearchStore()
    const postMessage = jest.fn()
    const frameHandle: RichMediaFrameHandle = { postMessage }
    await act(async () => {
      store.update({
        defaultSearchEngine: {
          name: 'Brave',
          host: braveSearchHost,
          faviconUrl: '',
          prepopulateId: BigInt(550),
        },
        activeSearchInputKey: 'rich-media-search-box',
        searchMatches: [
          match('search-what-you-typed'),
          match('search-suggest'),
          match('search-history'),
          match('search-suggest-personalized'),
          match('search-suggest-profile'),
          match('search-calculator-answer'),
          match('history-url'),
          match('bookmark-title'),
          match('open-tab'),
        ],
      })
    })

    renderHook(
      () =>
        useRichMediaMessageHandler(frameHandle, {
          onMakeBraveSearchDefault: () => {},
        }),
      {
        wrapper: ({ children }) => (
          <SearchContext.Provider value={store}>
            {children}
          </SearchContext.Provider>
        ),
      },
    )
    act(() => {
      jest.runAllTimers()
    })

    expect(postMessage).toHaveBeenCalled()
    const posted = postMessage.mock.calls.at(-1)![0]
    expect(posted.type).toBe('richMediaSearchMatches')
    expect(posted.value.map((m: AutocompleteMatch) => m.type)).toEqual([
      'search-what-you-typed',
      'search-suggest',
    ])
  })
})
