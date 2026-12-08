/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/sidebar/sidebar_pinned_tabs_layout.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace sidebar {

// Growser-183: the active tab's glow is a dark-theme decoration. The rule is
// asked of the sidebar's own colour, so a dark custom theme under a light
// system keeps the glow and a light one loses it whatever the system says.
TEST(SidebarPinnedTabsLayoutTest, GlowBelongsToDarkSurfacesOnly) {
  EXPECT_FALSE(ShouldPaintActiveTabGlow(SK_ColorWHITE));
  EXPECT_FALSE(ShouldPaintActiveTabGlow(SkColorSetRGB(0xF3, 0xF3, 0xF5)));
  EXPECT_TRUE(ShouldPaintActiveTabGlow(SK_ColorBLACK));
  EXPECT_TRUE(ShouldPaintActiveTabGlow(SkColorSetRGB(0x1E, 0x20, 0x29)));
}

}  // namespace sidebar
