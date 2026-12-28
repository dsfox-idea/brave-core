/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import { StateStore, createStateStore } from '$web-common/state_store'

import * as mojom from 'chrome://resources/mojo/components/omnibox/browser/searchbox.mojom-webui.js'

export const braveSearchHost = 'search.brave.com'

// Growser-496: no keyword. Through this file, the state and actions lose the
// page's own engine choice (searchEngines, enabledSearchEngines,
// lastUsedSearchEngine, the engine arguments) and defaultSearchEngine becomes
// the browser's default engine, null while it loads.
export interface SearchEngineInfo {
  prepopulateId: bigint
  name: string
  host: string
  faviconUrl: string
}

// In order to isolate ourselves from the large number of properties in the
// mojo type for testing/mocking purposes, we pick out only the fields that we
// require.
export type AutocompleteMatch = Pick<
  mojom.AutocompleteMatch,
  | 'allowedToBeDefaultMatch'
  | 'iconUrl'
  | 'suggestTemplate'
  | 'destinationUrl'
  | 'type' // Growser-496: the what-you-typed match searches
  | 'isSearchType' // Growser-498: what a takeover frame may be shown
>

export interface SearchState {
  initialized: boolean
  defaultSearchEngine: SearchEngineInfo | null
  searchFeatureEnabled: boolean
  showSearchBox: boolean
  showChatInput: boolean
  searchSuggestionsEnabled: boolean
  searchSuggestionsPromptDismissed: boolean
  activeSearchInputKey: string
  searchMatches: AutocompleteMatch[]
  searchResultSequenceId: number
  searchBoxSuppressed: boolean
  actions: SearchActions
}

export type SearchStore = StateStore<SearchState>

export function defaultSearchStore(): SearchStore {
  return createStateStore<SearchState>({
    initialized: false,
    defaultSearchEngine: null,
    searchFeatureEnabled: false,
    showSearchBox: false,
    showChatInput: false,
    searchSuggestionsEnabled: true,
    searchSuggestionsPromptDismissed: false,
    activeSearchInputKey: '',
    searchMatches: [],
    searchResultSequenceId: 0,
    searchBoxSuppressed: false,
    actions: {
      setShowSearchBox(showSearchBox) {},
      setSearchBoxSuppressed(suppressed) {},
      setShowChatInput(showChatInput) {},
      setSearchSuggestionsEnabled(enabled) {},
      setSearchSuggestionsPromptDismissed(dismissed) {},
      setActiveSearchInputKey(key) {},
      queryAutocomplete(query) {},
      openAutocompleteMatch(index, event) {},
      stopAutocomplete() {},
      async getUrlFromSearchInput() {
        return null
      },
      async openSearch(query, event) {
        return true
      },
      openUrlFromSearch(url, event) {},
      setDefaultSearchEngineAsBraveSearch() {},
      reportSearchBoxHidden() {},
      reportSearchEngineUsage() {},
      reportSearchResultUsage() {},
    },
  })
}

export interface ClickEvent {
  button: number
  altKey: boolean
  ctrlKey: boolean
  metaKey: boolean
  shiftKey: boolean
}

export interface SearchActions {
  setShowSearchBox: (showSearchBox: boolean) => void
  setSearchBoxSuppressed: (suppressed: boolean) => void
  setShowChatInput: (showChatInput: boolean) => void
  setSearchSuggestionsEnabled: (enabled: boolean) => void
  setSearchSuggestionsPromptDismissed: (dismissed: boolean) => void
  setActiveSearchInputKey: (key: string) => void
  queryAutocomplete: (query: string) => void
  openAutocompleteMatch: (index: number, event: ClickEvent) => void
  stopAutocomplete: () => void
  getUrlFromSearchInput: (query: string) => Promise<string | null>
  // Growser-497: false when the browser refuses the typed address.
  openSearch: (query: string, event: ClickEvent) => Promise<boolean>
  openUrlFromSearch: (url: string, event: ClickEvent) => void
  setDefaultSearchEngineAsBraveSearch: () => void
  reportSearchBoxHidden: () => void
  reportSearchEngineUsage: () => void
  reportSearchResultUsage: () => void
}
