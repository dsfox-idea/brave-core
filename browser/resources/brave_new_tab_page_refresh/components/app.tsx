/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'

import { SearchBox } from './search/search_box'
import { Background } from './background/background'
import { BackgroundSettings } from './background/background_settings' // Growser-496
import { TopSites } from './top_sites/top_sites'
import { Clock } from './common/clock'
import { useSearchLayoutReady } from './app_layout_ready'
import { useBackgroundState } from '../context/background_context' // Growser-392

import { style } from './app.style'

// <if expr="enable_ai_chat">
import { useNewTabState } from '../context/new_tab_context'
import { LazyQueryBox } from './query_box/lazy_query_box'
// </if>

// growser (#136): the page is the board, the search row and the clock. The
// ways into this page's settings went away: the gear, the clock's own click,
// the search box's "customize" entry, the widget stacks, the news feed, the
// encryption promo, the photo caption and the ?openSettings= deep link.
//
// What is gone is the WAY IN, not the feature. SettingsModal, the widgets, the
// news feed and the background service are all still compiled and still work;
// putting an element back here restores its screen. That keeps the diff small,
// keeps the conflict surface with upstream low on every Chromium bump, and
// makes the whole thing revertible.
//
// Growser-496: the one way back in is the Background button, which opens the
// wallpaper panel alone. The other surface deliberately left room for is the
// informational widget the mac side is building (#118).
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
        {/* Growser-496 */}
        <BackgroundSettings />
      </main>
    </div>
  )
}

function Search() {
  // <if expr="enable_ai_chat">
  const aiChatInputEnabled = useNewTabState((s) => s.aiChatInputEnabled)
  if (aiChatInputEnabled) {
    // Growser-496: no engine menu, so no settings callback to pass. AI chat is
    // compiled out of this build; webpack still type-checks this branch.
    return <LazyQueryBox />
  }
  // </if>
  return <SearchBox />
}
