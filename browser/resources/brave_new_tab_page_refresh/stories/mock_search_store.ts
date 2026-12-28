/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import {
  IconType,
  SecondaryTextPlacement,
  SuggestStyle,
} from 'chrome://resources/mojo/components/omnibox/browser/suggest_template_info.mojom-webui.js'
import { SearchActions, defaultSearchStore } from '../state/search_store'

function suggestTemplate(primaryText: string, secondaryText: string) {
  return {
    primaryText: { text: primaryText, fragments: [], a11yText: null },
    primaryTextClass: [],
    secondaryText: { text: secondaryText, fragments: [], a11yText: null },
    secondaryTextClass: [],
    secondaryTextPlacement: SecondaryTextPlacement.kUnspecified,
    image: null,
    style: SuggestStyle.kUnspecified,
    typeIcon: IconType.kIconTypeUnspecified,
    typeIconBadge: null,
    fuseboxAction: null,
    actionIcon: null,
  }
}

export function createSearchStore() {
  const store = defaultSearchStore()

  store.update({
    initialized: true,

    searchFeatureEnabled: true,

    showChatInput: true,
    showSearchBox: true,

    searchSuggestionsEnabled: false,

    searchSuggestionsPromptDismissed: false,

    // Growser-496: one engine, the browser default; the engine list and the
    // engine arguments of the actions below are gone.
    defaultSearchEngine: {
      prepopulateId: BigInt(0),
      name: 'Brave',
      host: 'search.brave.com',
      faviconUrl: '',
    },
  })

  const actions: SearchActions = {
    ...store.getState().actions,

    setShowSearchBox(showSearchBox) {
      store.update({ showSearchBox })
    },

    setSearchSuggestionsEnabled(enabled) {
      store.update({ searchSuggestionsEnabled: enabled })
    },

    setSearchSuggestionsPromptDismissed(dismissed) {
      store.update({ searchSuggestionsPromptDismissed: dismissed })
    },

    setActiveSearchInputKey(key) {
      const { activeSearchInputKey } = store.getState()
      if (key !== activeSearchInputKey) {
        store.update({
          activeSearchInputKey: key,
          searchMatches: [],
        })
      }
    },

    queryAutocomplete(query) {
      store.update({
        searchMatches: [
          {
            allowedToBeDefaultMatch: false,
            isSearchType: true,
            iconUrl: '',
            suggestTemplate: suggestTemplate('contents 1', 'description 1'),
            destinationUrl: '',
            type: 'search-suggest',
          },
          {
            allowedToBeDefaultMatch: true,
            isSearchType: true,
            iconUrl: '',
            suggestTemplate: suggestTemplate('contents 2', 'Ask Leo'),
            destinationUrl: '',
            type: 'search-suggest',
          },
          {
            allowedToBeDefaultMatch: true,
            isSearchType: true,
            iconUrl: '',
            suggestTemplate: suggestTemplate(query, 'Brave'),
            destinationUrl: '',
            type: 'search-what-you-typed',
          },
        ],
      })
    },

    setShowChatInput(showChatInput) {
      store.update({ showChatInput })
    },

    stopAutocomplete() {
      store.update({ searchMatches: [] })
    },

    async getUrlFromSearchInput(query) {
      if (query.includes('.') && !/\s/.test(query)) {
        return `https://${query}`
      }
      return null
    },
  }

  store.update({ actions })

  return store
}
