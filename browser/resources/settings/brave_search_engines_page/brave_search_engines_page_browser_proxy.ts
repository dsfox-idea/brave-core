// Copyright (c) 2022 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

import {sendWithPromise} from 'chrome://resources/js/cr.js'
import type {SearchEngine} from '../search_page/search_engines_browser_proxy.js'

export interface SecondarySearchEngines {
  engines: Array<{id: string, name: string}>
  selectedId: string
}

export interface BraveSearchEnginesPageBrowserProxy {
  getPrivateSearchEnginesList(): Promise<SearchEngine[]>
  setDefaultPrivateSearchEngine(id: string): void
  getSecondarySearchEngines(): Promise<SecondarySearchEngines>
  setSecondarySearchEngine(id: string): Promise<SecondarySearchEngines>
}

export class BraveSearchEnginesPageBrowserProxyImpl implements BraveSearchEnginesPageBrowserProxy {
  getPrivateSearchEnginesList() {
    return sendWithPromise<SearchEngine[]>('getPrivateSearchEnginesList')
  }
  setDefaultPrivateSearchEngine(id: string) {
    chrome.send('setDefaultPrivateSearchEngine', [id])
  }
  getSecondarySearchEngines() {
    return sendWithPromise<SecondarySearchEngines>('getSecondarySearchEngines')
  }
  setSecondarySearchEngine(id: string) {
    return sendWithPromise<SecondarySearchEngines>('setSecondarySearchEngine', id)
  }
  static getInstance() {
    return instance || (instance = new BraveSearchEnginesPageBrowserProxyImpl())
  }
}

let instance: BraveSearchEnginesPageBrowserProxy|null = null
