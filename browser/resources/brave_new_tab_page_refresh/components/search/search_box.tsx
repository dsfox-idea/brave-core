/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import Icon from '@brave/nala/react/icon'

import { useSearchState } from '../../context/search_context'
import { useSearchInputState } from './search_input_state'
import { getSearchPlaceholder, getString } from '../../lib/strings'
import { Popover } from '../common/popover'
import { EngineIcon } from './engine_icon'
import { SearchResults } from './search_results'
import classNames from '$web-common/classnames'

import { style } from './search_box.style'

// Growser-496: the engine menu became a plain icon of the browser's default
// engine, and the placeholder names that engine (no showSearchSettings prop,
// placeholder, aria-label, engine-decoration).
export function SearchBox() {
  const inputState = useSearchInputState('search-box')
  const searchFeatureEnabled = useSearchState((s) => s.searchFeatureEnabled)
  const showSearchBox = useSearchState(
    (s) => s.showSearchBox && !s.searchBoxSuppressed,
  )
  const [expanded, setExpanded] = React.useState(false)
  const inputRef = React.useRef<HTMLInputElement>(null)

  // Allow document styles to update based on expand state.
  React.useEffect(() => {
    document.body.classList.toggle('search-box-expanded', expanded)
  }, [expanded])

  const placeholder = getSearchPlaceholder(inputState.searchEngine?.name)

  function focusInput() {
    inputRef.current?.focus()
  }

  function onInputContainerClick(event: React.MouseEvent) {
    if (event.target === event.currentTarget) {
      focusInput()
      setExpanded(true)
    }
  }

  if (!searchFeatureEnabled || !showSearchBox) {
    return null
  }

  return (
    <div
      className={classNames({ expanded }, 'allow-background-pointer-events')}
      data-css-scope={style.scope}
    >
      <Popover
        isOpen={expanded}
        className='search-container'
        onClose={() => setExpanded(false)}
      >
        <div
          className='input-container'
          onClick={onInputContainerClick}
          onKeyDown={() => {}}
        >
          <input
            ref={inputRef}
            type='text'
            placeholder={placeholder}
            aria-label={placeholder}
            tabIndex={1}
            value={inputState.query}
            onFocus={() => inputState.setActiveInput()}
            onClick={() => setExpanded(true)}
            onKeyDown={(event) => {
              inputState.handleActionKeyDown(event.nativeEvent)
            }}
            onChange={(event) => {
              setExpanded(true)
              inputState.setQuery(event.target.value)
            }}
          />
          <span className='engine-decoration'>
            <EngineIcon engine={inputState.searchEngine} />
          </span>
          <button
            className='search-button'
            aria-label={placeholder}
            onClick={inputState.openSearch}
          >
            <Icon name='search' />
          </button>
        </div>
        <div className='results-container'>
          {inputState.addressRefused && (
            // Growser-497: Enter did nothing for a refused address, silently.
            <div className='address-refused' role='status'>
              {getString(S.NEW_TAB_SEARCH_BOX_ADDRESS_REFUSED)}
            </div>
          )}
          <SearchResults
            options={inputState.resultOptions}
            selectedOption={inputState.selectedResultOption}
            onOptionClick={inputState.openResultOption}
            onSearchSuggestionsEnabled={focusInput}
          />
        </div>
      </Popover>
    </div>
  )
}
