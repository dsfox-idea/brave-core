/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

import {
  color,
  effect,
  radius,
  spacing,
} from '@brave/nala/tokens/css/variables'
import { scoped } from '$web-common/scoped_css'

export const style = scoped.css`
  & {
    position: fixed;
    inset-block-end: ${spacing['2Xl']};
    inset-inline-end: ${spacing['2Xl']};
  }

  .trigger {
    background: ${color.container.background};
    border-radius: ${radius.full};
    box-shadow: ${effect.elevation['01']};
    --leo-button-color: ${color.text.primary};
  }
`

// The content sits inside the modal's own scope, which scoped rules stop at.
style.passthrough.css`
  .dialog-content {
    box-sizing: border-box;
    inline-size: min(560px, calc(100vw - 2 * ${spacing['2Xl']}));
    padding: ${spacing['2Xl']};
  }
`
