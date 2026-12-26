/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import { getLocale } from '$web-common/locale'
import { formatString } from '$web-common/formatString' // Growser-496
import '$web-common/strings'

import {
  BraveNewsStrings,
  BraveNewTabPageStrings,
  BraveRewardsStrings,
  BraveOmniboxStrings,
} from 'gen/components/grit/brave_components_webui_strings'

declare global {
  interface Strings {
    BraveNewTabPageStrings: typeof BraveNewTabPageStrings
    BraveRewardsStrings: typeof BraveRewardsStrings
    BraveOmniboxStrings: typeof BraveOmniboxStrings
  }
}

export type StringKey =
  | BraveNewTabPageStrings
  | BraveNewsStrings
  | BraveRewardsStrings
  | BraveOmniboxStrings

export function getString(key: StringKey) {
  return getLocale(key)
}

// Growser-496: "Search with <engine>" once the default engine is known.
export function getSearchPlaceholder(engineName?: string) {
  return engineName
    ? formatString(
        getString(S.NEW_TAB_SEARCH_BOX_PLACEHOLDER_TEXT_WITH_ENGINE),
        [engineName],
      )
    : getString(S.NEW_TAB_SEARCH_BOX_PLACEHOLDER_TEXT)
}
