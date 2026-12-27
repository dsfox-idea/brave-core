/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import { color, icon, spacing } from '@brave/nala/tokens/css/variables'

import { scoped } from '$web-common/scoped_css'

export const style = scoped.css`
  & {
    display: flex;
    flex-direction: column;
  }

  /* Growser-496: the engine list styles went with the list. */
  .customize-link {
    --leo-icon-size: ${icon.m};

    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: ${spacing.m};
    width: 100%;
    padding: ${spacing.xl} ${spacing['2Xl']};
    text-decoration: none;
    color: ${color.text.primary};
  }
`
