/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'

import { SearchBox } from './search/search_box'
import { Background } from './background/background'
import { BackgroundSettings } from './background/background_settings'
import { TopSites } from './top_sites/top_sites'
import { Clock } from './common/clock'
import { useSearchLayoutReady } from './app_layout_ready'
import { useBackgroundState } from '../context/background_context' // Growser-392

import { style } from './app.style'

// <if expr="enable_ai_chat">
import { useNewTabState } from '../context/new_tab_context'
import { LazyQueryBox } from './query_box/lazy_query_box'
// </if>

// Growser #136 keeps the new tab page compact. The background button opens
// the wallpaper panel directly.
export function App() {
  const searchLayoutReady = useSearchLayoutReady()
  // Growser-392: no wallpaper means a flat theme colour, and the light one
  // needs dark text (app.style.ts).
  const backgroundsEnabled = useBackgroundState((s) => s.backgroundsEnabled)

  return (
    <div
      data-css-scope={style.scope}
      className={backgroundsEnabled ? undefined : 'solid-background'}>
      <Background />
      <div className='background-filter allow-background-pointer-events' />
      <main className='allow-background-pointer-events'>
        <div className='topsites-container allow-background-pointer-events'>
          <TopSites />
        </div>
        <div className='searchbox-container allow-background-pointer-events'>
          {searchLayoutReady && <Search />}
        </div>
        <div className='clock allow-background-pointer-events'>
          <Clock />
        </div>
        <BackgroundSettings />
      </main>
    </div>
  )
}

function Search() {
  // <if expr="enable_ai_chat">
  const aiChatInputEnabled = useNewTabState((s) => s.aiChatInputEnabled)
  if (aiChatInputEnabled) {
    return <LazyQueryBox />
  }
  // </if>
  return <SearchBox />
}
