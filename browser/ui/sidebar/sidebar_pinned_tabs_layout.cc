/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/sidebar/sidebar_pinned_tabs_layout.h"

#include "ui/gfx/color_utils.h"

namespace sidebar {

int CalculatePinnedTabsCapacity(int available_height,
                                int entry_height,
                                int spacing,
                                int outer_margins) {
  const int height_for_entries = available_height - outer_margins;
  if (entry_height <= 0 || height_for_entries < entry_height) {
    return 0;
  }

  // The last entry has no following gap.
  return (height_for_entries + spacing) / (entry_height + spacing);
}

bool ShouldPaintActiveTabGlow(SkColor surface_color) {
  return color_utils::IsDark(surface_color);
}

}  // namespace sidebar
