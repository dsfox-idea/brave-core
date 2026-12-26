/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import { scoped } from '$web-common/scoped_css'

export const style = scoped.css`
  & {
    --leo-icon-size: var(--search-engine-icon-size, 16px);
    display: block;
    flex: none;
    width: var(--leo-icon-size);
    height: var(--leo-icon-size);
  }

  img {
    display: block;
    width: 100%;
    height: 100%;
    object-fit: contain;
  }
`
