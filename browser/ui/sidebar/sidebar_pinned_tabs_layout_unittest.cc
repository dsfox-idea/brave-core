/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/sidebar/sidebar_pinned_tabs_layout.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace sidebar {

namespace {

constexpr int kEntry = 28;
constexpr int kSpacing = 10;
constexpr int kOuterMargins = 8;

int Capacity(int available_height) {
  return CalculatePinnedTabsCapacity(available_height, kEntry, kSpacing,
                                     kOuterMargins);
}

}  // namespace

TEST(SidebarPinnedTabsLayoutTest, NoRoomHostsNothing) {
  EXPECT_EQ(0, Capacity(0));
  EXPECT_EQ(0, Capacity(-100));
  // One pixel short of the first entry.
  EXPECT_EQ(0, Capacity(35));
}

TEST(SidebarPinnedTabsLayoutTest, ExactFit) {
  EXPECT_EQ(1, Capacity(36));
  EXPECT_EQ(2, Capacity(74));
  EXPECT_EQ(10, Capacity(378));
}

TEST(SidebarPinnedTabsLayoutTest, PartialEntryDoesNotCount) {
  // Room for three and most of a fourth: the fourth stays on the tab strip
  // rather than being squeezed in.
  EXPECT_EQ(3, Capacity(112));
  EXPECT_EQ(3, Capacity(149));
  EXPECT_EQ(4, Capacity(150));
}

TEST(SidebarPinnedTabsLayoutTest, GrowsAndShrinksWithHeight) {
  // The number only ever moves with the height, so a window resize can move
  // entries in either direction without any other state.
  int previous = 0;
  for (int height = 0; height < 1000; ++height) {
    const int capacity = Capacity(height);
    EXPECT_GE(capacity, previous);
    EXPECT_LE(capacity - previous, 1);
    previous = capacity;
  }
}

TEST(SidebarPinnedTabsLayoutTest, DegenerateEntryHeight) {
  EXPECT_EQ(0, CalculatePinnedTabsCapacity(1000, 0, kSpacing, kOuterMargins));
  EXPECT_EQ(0, CalculatePinnedTabsCapacity(1000, -1, kSpacing, kOuterMargins));
}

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
