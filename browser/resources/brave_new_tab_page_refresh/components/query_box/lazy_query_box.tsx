/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import * as React from 'react'

const QueryBox = React.lazy(() => import('./query_box'))

// Growser-496: no showSearchSettings - the engine menu that used it is gone.
export function LazyQueryBox() {
  return (
    <React.Suspense>
      <QueryBox />
    </React.Suspense>
  )
}
