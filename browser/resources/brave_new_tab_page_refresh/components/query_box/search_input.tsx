/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import Button from '@brave/nala/react/button'
import Icon from '@brave/nala/react/icon'

import { getSearchPlaceholder } from '../../lib/strings'
import { EngineIcon } from '../search/engine_icon'
import { SearchResults } from '../search/search_results'
import { useSearchInputState } from '../search/search_input_state'

import { style } from './search_input.style'

interface Props {
  renderInputToggle?: () => React.ReactNode
}

// Search box for the new tab page. Renders the input and controls in two rows
// when an input toggle is provided, and in a single row otherwise.
// Growser-496: the engine menu became a plain icon of the browser's default
// engine, and the placeholder names that engine (placeholder, engineIcon,
// aria-label, the two row layouts).
export function SearchInput(props: Props) {
  const inputState = useSearchInputState('search-box')
  const placeholder = getSearchPlaceholder(inputState.searchEngine?.name)
  const inputRef = React.useRef<HTMLInputElement>(null)
  const singleLine = !props.renderInputToggle

  function focusInput() {
    inputRef.current?.focus()
  }

  const input = (
    <input
      ref={inputRef}
      autoFocus
      type='text'
      placeholder={placeholder}
      aria-label={placeholder}
      value={inputState.query}
      onFocus={() => inputState.setActiveInput()}
      onKeyDown={(event) => {
        inputState.handleActionKeyDown(event.nativeEvent)
      }}
      onChange={(event) => {
        inputState.setQuery(event.target.value)
      }}
    />
  )

  const engineIcon = (
    <span className='engine-decoration'>
      <EngineIcon engine={inputState.searchEngine} />
    </span>
  )

  const searchButton = (
    <Button
      fab
      kind='filled'
      className='search-button'
      aria-label={placeholder}
      isDisabled={!inputState.query}
      onClick={inputState.openSearch}
    >
      <Icon name='arrow-up' />
    </Button>
  )

  return (
    <div
      data-css-scope={style.scope}
      data-testid='ntp-search-input'
      className={singleLine ? 'single-line' : undefined}
    >
      {singleLine ? (
        <div className='input-row'>
          {engineIcon}
          {input}
          {searchButton}
        </div>
      ) : (
        <div className='input-row'>
          {input}
          <div className='search-actions'>
            {engineIcon}
            <div className='toggle'>{props.renderInputToggle?.()}</div>
            {searchButton}
          </div>
        </div>
      )}
      <div className='results-container'>
        <SearchResults
          options={inputState.resultOptions}
          selectedOption={inputState.selectedResultOption}
          onOptionClick={inputState.openResultOption}
          onSearchSuggestionsEnabled={focusInput}
        />
      </div>
    </div>
  )
}
