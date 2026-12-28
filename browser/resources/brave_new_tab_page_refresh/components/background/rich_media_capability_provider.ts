/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'

import { useBackgroundActions } from '../../context/background_context'
import { AutocompleteMatch, braveSearchHost } from '../../state/search_store'
import {
  useSearchMatches,
  useSearchActions,
  useSearchState, // Growser-496
} from '../../context/search_context'
import { openLink } from '../common/link'
import { useWidgetLayoutReady } from '../app_layout_ready'
import { debounce } from '$web-common/debounce'

import {
  RichMediaFrameHandle,
  handleIncomingMessage,
} from './rich_media_capabilities'

interface MessageHandlerOptions {
  destinationUrl?: string
  onMakeBraveSearchDefault: () => void
}

// Returns a callback that will handle messages received from the rich media
// background iframe.
export function useRichMediaMessageHandler(
  frameHandle: RichMediaFrameHandle | undefined,
  options: MessageHandlerOptions,
) {
  const { destinationUrl, onMakeBraveSearchDefault } = options
  const actions = useBackgroundActions()
  const searchActions = useSearchActions()
  const queryAutocomplete = useBraveSearchAutocomplete(frameHandle)

  return React.useCallback(
    (data: unknown) => {
      handleIncomingMessage(data, {
        notifyAdEvent(eventType) {
          actions.notifyNewTabTakeoverRichMediaEvent(eventType)
        },
        openDestinationUrl() {
          if (destinationUrl) {
            openLink(destinationUrl)
          }
        },
        openBraveSearch(pathAndQuery) {
          openLink(`https://${braveSearchHost}/${pathAndQuery}`)
        },
        queryBraveSearchAutocomplete(query) {
          queryAutocomplete(query)
        },
        hideBraveSearchBox() {
          searchActions.setSearchBoxSuppressed(true)
        },
        makeBraveSearchDefault() {
          onMakeBraveSearchDefault()
        },
      })
    },
    // Growser-496: frameHandle reaches the handler through queryAutocomplete.
    [
      actions,
      destinationUrl,
      onMakeBraveSearchDefault,
      queryAutocomplete,
      searchActions,
    ],
  )
}

// Growser-498: the takeover frame's content comes from a sponsor, so it sees
// what the user typed and the engine's suggestions for it - nothing from the
// profile: no history, bookmarks, tabs, past searches or cached calculator
// answers. A list of what may pass, so a new match type stays out.
const richMediaMatchTypes = new Set([
  'search-what-you-typed',
  'search-suggest',
  'search-suggest-entity',
  'search-suggest-infinite',
])

export function matchesForRichMedia(matches: AutocompleteMatch[]) {
  return matches.filter((match) => richMediaMatchTypes.has(match.type))
}

// Posts a message to the rich media background iframe containing the current
// list of search matches.
function useBraveSearchAutocomplete(frameHandle?: RichMediaFrameHandle) {
  const inputKey = 'rich-media-search-box'
  const searchActions = useSearchActions()
  const searchMatches = useSearchMatches(inputKey)
  // Growser-496: autocomplete follows the default engine, so the takeover's
  // Brave Search box is served only while Brave Search is the default.
  const braveSearchIsDefault = useSearchState(
    (state) => state.defaultSearchEngine?.host === braveSearchHost,
  )

  React.useEffect(() => {
    if (!frameHandle || !searchMatches || !braveSearchIsDefault) {
      return
    }

    const postSearchMatches = debounce(() => {
      frameHandle.postMessage({
        type: 'richMediaSearchMatches',
        value: matchesForRichMedia(searchMatches), // Growser-498
      })
    }, 120)

    postSearchMatches()
  }, [frameHandle, searchMatches, braveSearchIsDefault])

  return React.useCallback(
    (query: string) => {
      // A takeover's Brave Search iframe must not get another engine's results.
      if (!braveSearchIsDefault) {
        return
      }
      searchActions.setActiveSearchInputKey(inputKey)
      searchActions.queryAutocomplete(query)
    },
    [braveSearchIsDefault, searchActions],
  )
}

// Posts a message to the rich media background iframe containing a rectangle
// that is empty of content and can be used to display interactive elements.
export function useSafeAreaReporter(frameHandle?: RichMediaFrameHandle) {
  const widgetLayoutReady = useWidgetLayoutReady()

  React.useEffect(() => {
    if (!widgetLayoutReady || !frameHandle) {
      return
    }

    const selector = '.sponsored-background-safe-area'
    const safeArea = document.querySelector<HTMLDivElement>(selector)
    if (!safeArea) {
      return
    }

    const postSafeArea = debounce(() => {
      if (!safeArea) {
        return
      }
      const rect = safeArea.getBoundingClientRect()
      frameHandle.postMessage({
        type: 'richMediaSafeRect',
        value: {
          x: rect.x + window.scrollX,
          y: rect.y + window.scrollY,
          width: rect.width,
          height: rect.height,
        },
      })
    }, 120)

    postSafeArea()

    const resizeObserver = new ResizeObserver(postSafeArea)
    resizeObserver.observe(safeArea)
    return () => {
      resizeObserver.disconnect()
    }
  }, [widgetLayoutReady, frameHandle])
}
