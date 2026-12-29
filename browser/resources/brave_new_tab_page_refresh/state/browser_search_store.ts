/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import { InputMethod } from 'chrome://resources/mojo/components/omnibox/browser/searchbox.mojom-webui.js'
import { SuggestInventory } from 'chrome://resources/mojo/components/omnibox/browser/fusebox_action.mojom-webui.js'

import { loadTimeData } from '$web-common/loadTimeData'
import { SearchBoxProxy } from './search_box_proxy'
import { NewTabPageProxy } from './new_tab_page_proxy'
import { debounce } from '$web-common/debounce'

import { SearchActions, defaultSearchStore } from './search_store'

// Growser-496: the store holds the browser's default engine and refreshes it
// on OnDefaultSearchEngineChanged. Gone with the page's engine picker: the
// enabled-engines list in local storage, the last-used engine and the keyword
// prefix on autocomplete queries. Stale autocomplete results are dropped by
// query id. searchFeatureEnabled is set once the default engine is known.
export function createSearchStore() {
  const store = defaultSearchStore()

  if (!loadTimeData.getBoolean('ntpSearchFeatureEnabled')) {
    store.update({ initialized: true })
    return store
  }

  const searchProxy = SearchBoxProxy.getInstance()
  const newTabProxy = NewTabPageProxy.getInstance()

  let nextQueryId = 0
  let activeQueryId: number | null = null
  let latestEngineRequest = 0

  function stopAutocomplete() {
    activeQueryId = null
    searchProxy.handler.stopAutocomplete(true)
    store.update({ searchMatches: [], searchResultSequenceId: 0 })
  }

  // Matches stay while only the engine's icon changes; with no default engine
  // (policy) the search box has nothing to search with and hides.
  async function updateDefaultSearchEngine() {
    const request = ++latestEngineRequest
    const { searchEngine } = await newTabProxy.handler.getDefaultSearchEngine()
    if (request !== latestEngineRequest) {
      return
    }
    const previous = store.getState().defaultSearchEngine
    if (previous && (previous.prepopulateId !== searchEngine?.prepopulateId
        || previous.host !== searchEngine?.host
        || previous.name !== searchEngine?.name)) {
      stopAutocomplete()
    }
    store.update({
      defaultSearchEngine: searchEngine ?? null,
      searchFeatureEnabled: !!searchEngine,
    })
  }

  async function updatePrefs() {
    const [
      { showSearchBox },
      { showChatInput },
      { enabled: searchSuggestionsEnabled },
      { dismissed: searchSuggestionsPromptDismissed },
    ] = await Promise.all([
      newTabProxy.handler.getShowSearchBox(),
      newTabProxy.handler.getShowChatInput(),
      newTabProxy.handler.getSearchSuggestionsEnabled(),
      newTabProxy.handler.getSearchSuggestionsPromptDismissed(),
    ])
    store.update({
      showSearchBox,
      showChatInput,
      searchSuggestionsEnabled,
      searchSuggestionsPromptDismissed,
    })
  }

  searchProxy.addListeners({
    autocompleteResultChanged(result) {
      if (result.queryId !== activeQueryId) {
        return
      }
      store.update({
        searchMatches: result.matches,
        searchResultSequenceId: result.sequenceId,
      })
    },
  })

  newTabProxy.addListeners({
    onSearchStateUpdated: debounce(updatePrefs, 10),
    onDefaultSearchEngineChanged: updateDefaultSearchEngine,
  })

  async function loadData() {
    await Promise.all([updateDefaultSearchEngine(), updatePrefs()])

    store.update({ initialized: true })
  }

  loadData()

  const actions: SearchActions = {
    setShowSearchBox(showSearchBox) {
      store.update({ showSearchBox })
      newTabProxy.handler.setShowSearchBox(showSearchBox)
    },

    setSearchBoxSuppressed(suppressed) {
      store.update({ searchBoxSuppressed: suppressed })
    },

    setShowChatInput(showChatInput) {
      store.update({ showChatInput })
      newTabProxy.handler.setShowChatInput(showChatInput)
    },

    setSearchSuggestionsEnabled(enabled) {
      store.update({ searchSuggestionsEnabled: enabled })
      newTabProxy.handler.setSearchSuggestionsEnabled(enabled)
    },

    setSearchSuggestionsPromptDismissed(dismissed) {
      store.update({ searchSuggestionsPromptDismissed: dismissed })
      newTabProxy.handler.setSearchSuggestionsPromptDismissed(dismissed)
    },

    setActiveSearchInputKey(key) {
      const { activeSearchInputKey } = store.getState()
      if (key !== activeSearchInputKey) {
        stopAutocomplete()
        store.update({ activeSearchInputKey: key })
      }
    },

    queryAutocomplete(query) {
      activeQueryId = nextQueryId++
      searchProxy.handler.queryAutocomplete(
        activeQueryId,
        null,
        query,
        false,
        query.length,
        SuggestInventory.kDefault,
        query.length === 0,
        /*keyword*/ '',
        InputMethod.kKeyboard,
      )
    },

    openAutocompleteMatch(index, event) {
      if (index < 0) {
        return
      }
      const { searchMatches, searchResultSequenceId } = store.getState()
      const match = searchMatches.at(index)
      if (!match) {
        return
      }
      searchProxy.handler.openAutocompleteMatch(
        searchResultSequenceId,
        index,
        match.destinationUrl,
        true,
        event.button,
        {
          altKey: event.altKey,
          ctrlKey: event.ctrlKey,
          metaKey: event.metaKey,
          shiftKey: event.shiftKey,
        },
        /* via_keyboard= */ false,
      )
    },

    stopAutocomplete,

    async getUrlFromSearchInput(query) {
      let { url } = await newTabProxy.handler.getUrlFromSearchInput(query)
      return url ?? null
    },

    async openSearch(query, event) {
      const { opened } = await newTabProxy.handler.openSearch(query, event)
      return opened
    },

    openUrlFromSearch(url, event) {
      newTabProxy.handler.openURLFromSearch(url, event)
    },

    setDefaultSearchEngineAsBraveSearch() {
      newTabProxy.handler.setDefaultSearchEngineAsBraveSearch()
    },

    reportSearchBoxHidden() {
      newTabProxy.handler.reportSearchBoxHidden()
    },

    reportSearchEngineUsage() {
      const { defaultSearchEngine: searchEngine } = store.getState()
      if (searchEngine) {
        newTabProxy.handler.reportSearchEngineUsage(searchEngine.prepopulateId)
      }
    },

    reportSearchResultUsage() {
      const { defaultSearchEngine: searchEngine } = store.getState()
      if (searchEngine) {
        newTabProxy.handler.reportSearchResultUsage(searchEngine.prepopulateId)
      }
    },
  }

  store.update({ actions })

  return store
}
