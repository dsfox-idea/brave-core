/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'

import { AutocompleteMatch, ClickEvent } from '../../state/search_store'

import {
  useSearchState,
  useSearchActions,
  useSearchMatches,
} from '../../context/search_context'

import { ResultOption } from './search_results'
import { urlFromInput } from '../../lib/url_input'

// Growser-496: the whole hook works with the browser's default engine. The
// per-page engine choice is gone; autocomplete runs only for the active input;
// a URL typed before its classification arrives is resolved on submit; the
// what-you-typed match searches instead of navigating; usage is reported once
// per engine.
export function useSearchInputState(inputKey: string) {
  const actions = useSearchActions()

  const showSearchBox = useSearchState((s) => s.showSearchBox)
  const searchEngine = useSearchState((s) => s.defaultSearchEngine)
  const isActiveInput = useSearchState((s) => s.activeSearchInputKey === inputKey)
  const prepopulateId = searchEngine?.prepopulateId
  const searchMatches = useSearchMatches(inputKey)
  const searchSuggestionsEnabled = useSearchState(
    (s) => s.searchSuggestionsEnabled,
  )

  const [query, setQuery] = React.useState('')
  const resolvingSubmission = React.useRef(false)
  // Growser-497: the browser refused to open the submitted text; cleared by
  // any edit, and a refusal answering an edited text is ignored.
  const [addressRefused, setAddressRefused] = React.useState(false)
  const edits = React.useRef(0)
  const reportedEngine = React.useRef<typeof prepopulateId>(undefined)
  const [searchInputUrl, setSearchInputUrl] = React.useState<{
    query: string
    url: string
  } | null>(null)
  const [selectedResultOption, setSelectedResultOption] = React.useState<
    number | null
  >(null)
  // Build the list of result options. The result options can contain a direct
  // URL (if the user has typed a URL) or a list of autocomplete options.
  const resultOptions = React.useMemo(
    () =>
      getResultOptions(
        query,
        searchInputUrl?.query === query ? searchInputUrl.url : '',
        searchMatches ?? [],
      ),
    [query, searchInputUrl, searchMatches],
  )

  // When the result option list changes, select the first available option that
  // is allowed to be the default match.
  React.useEffect(() => {
    const optionSelected = resultOptions.some((option, index) => {
      if (option.kind === 'url' || option.match.allowedToBeDefaultMatch) {
        setSelectedResultOption(index)
        return true
      }
      return false
    })
    if (!optionSelected) {
      setSelectedResultOption(null)
    }
  }, [resultOptions])

  // Report usage metrics when the search box is shown or hidden.
  React.useEffect(() => {
    if (!showSearchBox) {
      reportedEngine.current = undefined
      actions.reportSearchBoxHidden()
    } else if (
      prepopulateId !== undefined && prepopulateId !== reportedEngine.current
    ) {
      reportedEngine.current = prepopulateId
      actions.reportSearchEngineUsage()
    }
  }, [actions, showSearchBox, prepopulateId])

  // Begin or cancel autocomplete queries when the query value or selected
  // search engine changes.
  React.useEffect(() => {
    if (!isActiveInput) {
      return
    }
    if (query && searchEngine) {
      actions.queryAutocomplete(query)
    } else {
      actions.stopAutocomplete()
    }
  }, [actions, isActiveInput, query, searchEngine, searchSuggestionsEnabled])

  // When the input query changes, determine whether it is a URL that the user
  // can navigate directly to.
  React.useEffect(() => {
    let cancelled = false
    const callback = (url: string | null) => {
      if (!cancelled) {
        setSearchInputUrl(url ? { query, url } : null)
      }
    }
    if (urlFromInput(query)) {
      actions.getUrlFromSearchInput(query).then(callback)
    } else {
      callback(null)
    }
    return () => {
      cancelled = true
    }
  }, [actions, query])

  async function submitInput(event: ClickEvent) {
    if (!query.trim() || resolvingSubmission.current) {
      return
    }
    const edit = edits.current

    if (!urlFromInput(query)) {
      void search(event, edit)
      return
    }

    resolvingSubmission.current = true
    try {
      // Enter can arrive before the URL suggestion has been resolved.
      const url = searchInputUrl?.query === query
        ? searchInputUrl.url
        : await actions.getUrlFromSearchInput(query)
      if (url) {
        actions.openUrlFromSearch(url, event)
      } else {
        await search(event, edit)
      }
    } finally {
      resolvingSubmission.current = false
    }
  }

  // Growser-497: `edit` is the edit count when the text was submitted.
  async function search(event: ClickEvent, edit: number) {
    if (!(await actions.openSearch(query, event)) && edit === edits.current) {
      setAddressRefused(true)
    }
  }

  function updateQuery(text: string) {
    edits.current++
    setAddressRefused(false)
    setQuery(text)
  }

  function updateSelectedOption(step: number) {
    if (resultOptions.length === 0) {
      setSelectedResultOption(null)
      return
    }
    const defaultIndex = step > 0 ? -1 : 0
    let index = (selectedResultOption ?? defaultIndex) + step
    if (index < 0) {
      index = resultOptions.length - 1
    } else if (index >= resultOptions.length) {
      index = 0
    }
    setSelectedResultOption(index)
  }

  function openResultOption(option: ResultOption, event: ClickEvent) {
    switch (option.kind) {
      case 'url': {
        actions.openUrlFromSearch(option.url, event)
        break
      }
      case 'match': {
        actions.reportSearchResultUsage()
        if (option.match.type === 'search-what-you-typed') {
          // The match can be left over from the previous query, so the
          // current one goes through the same URL check as a bare Enter.
          void submitInput(event)
        } else {
          actions.openAutocompleteMatch(option.matchIndex, event)
        }
        break
      }
    }
  }

  function setActiveInput() {
    actions.setActiveSearchInputKey(inputKey)
  }

  function handleActionKeyDown(event: KeyboardEvent) {
    if (event.key === 'Enter' && !event.isComposing) {
      const clickEvent: ClickEvent = {
        button: 0,
        altKey: event.altKey,
        ctrlKey: event.ctrlKey,
        metaKey: event.metaKey,
        shiftKey: event.shiftKey,
      }
      const option = selectedResultOption === null
        ? undefined : resultOptions[selectedResultOption]
      if (option) {
        openResultOption(option, clickEvent)
      } else {
        void submitInput(clickEvent)
      }
      event.preventDefault()
    } else if (event.key === 'Escape') {
      updateQuery('')
    } else if (event.key === 'ArrowUp') {
      updateSelectedOption(-1)
      event.preventDefault()
    } else if (event.key === 'ArrowDown') {
      updateSelectedOption(1)
      event.preventDefault()
    }
  }

  return {
    query,
    setQuery: updateQuery,
    setActiveInput,
    handleActionKeyDown,
    openSearch: submitInput,
    resultOptions,
    selectedResultOption,
    openResultOption,
    searchEngine,
    addressRefused, // Growser-497
  }
}

// Returns a list of `ResultOptions` for the specified query and corresponding
// autocomplete matches. In addition to the autocomplete matches, the list may
// also contain a URL match if the user typed in what appears to be a URL.
function getResultOptions(
  query: string,
  url: string,
  matches: AutocompleteMatch[],
) {
  const options: ResultOption[] = []
  if (!query) {
    return options
  }
  if (url) {
    // If the URL has a trailing slash but the query input does not, remove it.
    if (url.endsWith('/') && !query.endsWith('/')) {
      url = url.slice(0, -1)
    }
    options.push({ kind: 'url', url })
  }
  matches.forEach((match, matchIndex) => {
    // Growser-496: the search box opens web addresses only, so a typed
    // file: or chrome: address is not offered as a match either.
    if (/^https?:/i.test(match.destinationUrl)) {
      options.push({ kind: 'match', matchIndex, match })
    }
  })
  return options
}
