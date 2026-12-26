/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'
import Icon from '@brave/nala/react/icon'

import { SearchEngineInfo } from '../../state/search_store'

import { style } from './engine_icon.style'

interface Props {
  engine: SearchEngineInfo | null
}

// Growser-496: the engine may still be loading (null), and an engine without a
// named icon shows its saved favicon through chrome://favicon2.
export function EngineIcon(props: Props) {
  const { engine } = props
  const iconName = engine && getNamedIcon(engine.host)
  return (
    <span
      aria-hidden='true'
      data-css-scope={style.scope}
    >
      {iconName ? (
        <Icon name={iconName} />
      ) : engine?.faviconUrl ? (
        // Look up the saved icon without contacting a site on each new tab.
        <img
          alt=''
          src={
            'chrome://favicon2/?size=16&iconUrl='
            + encodeURIComponent(engine.faviconUrl)
          }
        />
      ) : (
        <Icon name='search' />
      )}
    </span>
  )
}

function getNamedIcon(engineHost: string) {
  switch (engineHost) {
    case 'www.google.com':
      return 'google-color'
    case 'duckduckgo.com':
      return 'duckduckgo-color'
    case 'search.brave.com':
      return 'social-brave-release-favicon-fullheight-color'
    case 'www.bing.com':
      return 'bing-color'
    case 'www.qwant.com':
      return 'qwant-color'
    case 'www.startpage.com':
      return 'startpage-color'
    case 'search.yahoo.com':
      return 'yahoo-color'
    case 'yandex.com':
      return 'yandex-color'
    case 'www.ecosia.org':
      return 'ecosia-color'
  }
  return ''
}
