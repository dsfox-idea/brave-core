// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

import { mangle } from 'lit_mangler'

mangle((root) => {
  const shortcutsHeading = root.getElementById('keyboardShortcutsTitle')
  const shortcutsRow = shortcutsHeading?.closest('.cr-row')
  if (!shortcutsRow) {
    throw new Error(
      "[Settings] Search engines: couldn't find the keyboard shortcuts row")
  }
  shortcutsRow.insertAdjacentHTML(
    'beforebegin',
    '<settings-secondary-search-engine></settings-secondary-search-engine>')
}, (template) => template.text.includes('keyboardShortcutsTitle'))
