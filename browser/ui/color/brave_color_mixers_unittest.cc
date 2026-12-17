/* Copyright (c) 2024 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <cmath>

#include "base/test/scoped_feature_list.h"
#include "brave/browser/ui/color/brave_color_id.h"
#include "brave/browser/ui/color/brave_color_mixer.h"
#include "brave/browser/ui/darker_theme/features.h"
#include "brave/ui/color/nala/nala_color_id.h"
#include "brave/ui/color/profile_color_presets.h"
#include "build/build_config.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/color/chrome_color_mixers.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/color/color_mixers.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"

class BraveColorMixersTest : public testing::Test {
 public:
  BraveColorMixersTest() = default;

  ui::ColorProvider& color_provider() { return color_provider_; }

  void AddColorMixers() {
    // AddChromeColorMixers() calls all our mixers.
    AddChromeColorMixers(&color_provider_, color_provider_key_);
  }

  // Nala colors are defined by the ui/ mixers, which run before the Chrome
  // ones.
  void AddUiAndChromeColorMixers() {
    ui::AddColorMixers(&color_provider_, color_provider_key_);
    AddColorMixers();
  }

  void SetDarkMode() {
    color_provider_key_.color_mode = ui::ColorProviderKey::ColorMode::kDark;
  }

  void SetNeutralScheme() {
    color_provider_key_.scheme_variant =
        ui::ColorProviderKey::SchemeVariant::kNeutral;
  }

  void SetDarkerScheme() {
    SetDarkMode();
    color_provider_key_.scheme_variant =
        ui::ColorProviderKey::SchemeVariant::kDarker;
  }

  // TabStyle::GetTabForegroundColor() reads the hover IDs for hovered inactive
  // tabs; Brave doesn't change the text colour on hover.
  void ExpectHoveredInactiveTabForegroundUnchanged() {
    EXPECT_EQ(
        color_provider().GetColor(kColorTabForegroundInactiveHoverFrameActive),
        color_provider().GetColor(kColorTabForegroundInactiveFrameActive));
    EXPECT_EQ(
        color_provider().GetColor(
            kColorTabForegroundInactiveHoverFrameInactive),
        color_provider().GetColor(kColorTabForegroundInactiveFrameInactive));
  }

  void SetAccentUserColor(SkColor color) {
    color_provider_key_.user_color = color;
    color_provider_key_.user_color_source =
        ui::ColorProviderKey::UserColorSource::kAccent;
  }

 private:
  ui::ColorProvider color_provider_;
  ui::ColorProviderKey color_provider_key_;
};

#if BUILDFLAG(IS_MAC)
TEST_F(BraveColorMixersTest, DarkOmniboxAndSidebarIconStates) {
  SetDarkMode();
  AddUiAndChromeColorMixers();

  const SkColor available = SkColorSetRGB(0x83, 0x83, 0x85);
  const SkColor highlighted = SkColorSetRGB(0xF1, 0xF3, 0xF4);
  const SkColor unavailable = SkColorSetRGB(0x67, 0x67, 0x68);
  EXPECT_TRUE(HasDarkChromeIconColors(&color_provider()));
  EXPECT_EQ(color_provider().GetColor(kColorSidebarButtonIcon), available);
  EXPECT_EQ(color_provider().GetColor(kColorSidebarButtonIconHovered),
            highlighted);
  EXPECT_EQ(color_provider().GetColor(kColorSidebarButtonIconHighlighted),
            highlighted);
  EXPECT_EQ(color_provider().GetColor(kColorSidebarButtonIconDisabled),
            unavailable);
  EXPECT_EQ(color_provider().GetColor(kColorOmniboxActionIcon), available);
  EXPECT_EQ(color_provider().GetColor(kColorBraveOmniboxActionIconHighlighted),
            highlighted);
  EXPECT_EQ(color_provider().GetColor(kColorOmniboxActionIconInactive),
            unavailable);
  EXPECT_EQ(color_provider().GetColor(kColorBraveOmniboxAddressText),
            available);
  EXPECT_EQ(color_provider().GetColor(kColorLocationBarBackgroundHovered),
            color_provider().GetColor(kColorOmniboxResultsBackground));
  EXPECT_EQ(color_provider().GetColor(kColorLocationBarBackground),
            color_provider().GetColor(kColorToolbar));
  EXPECT_NE(color_provider().GetColor(kColorLocationBarBackground),
            color_provider().GetColor(kColorLocationBarBackgroundHovered));
}

TEST_F(BraveColorMixersTest, DarkerThemeKeepsItsOwnIconColors) {
  base::test::ScopedFeatureList feature_list(
      darker_theme::features::kBraveDarkerTheme);
  SetDarkerScheme();
  AddUiAndChromeColorMixers();
  EXPECT_FALSE(HasDarkChromeIconColors(&color_provider()));
  EXPECT_NE(color_provider().GetColor(kColorToolbarContentAreaSeparator),
            color_provider().GetColor(kColorToolbar));
}
#endif

TEST_F(BraveColorMixersTest, BlackProfileColorUsesNeutralDarkSurfaces) {
  SetDarkMode();
  SetNeutralScheme();
  SetAccentUserColor(brave::kBlackProfileColorSeed);
  AddUiAndChromeColorMixers();

  auto& provider = color_provider();
  const SkColor frame = provider.GetColor(ui::kColorFrameActive);
  const SkColor toolbar = provider.GetColor(kColorToolbar);
  EXPECT_EQ(SkColorGetR(frame), SkColorGetG(frame));
  EXPECT_EQ(SkColorGetG(frame), SkColorGetB(frame));
  EXPECT_LT(SkColorGetR(frame), SkColorGetR(toolbar));
  EXPECT_EQ(provider.GetColor(ui::kColorFrameInactive), frame);
  EXPECT_EQ(provider.GetColor(kColorTabBackgroundInactiveFrameActive), frame);
  EXPECT_EQ(provider.GetColor(kColorTabBackgroundInactiveFrameInactive), frame);
  EXPECT_EQ(provider.GetColor(kColorTabBackgroundActiveFrameActive), toolbar);
  EXPECT_EQ(provider.GetColor(kColorTabBackgroundActiveFrameInactive), toolbar);
  EXPECT_EQ(provider.GetColor(kColorLocationBarBackground), toolbar);
  EXPECT_NE(provider.GetColor(kColorLocationBarBackgroundHovered), toolbar);
#if BUILDFLAG(IS_MAC)
  EXPECT_EQ(provider.GetColor(kColorBraveOmniboxActionIconHighlighted),
            provider.GetColor(kColorToolbarButtonIcon));
  EXPECT_EQ(provider.GetColor(kColorOmniboxActionIcon),
            provider.GetColor(kColorSidebarButtonIcon));
  EXPECT_NE(provider.GetColor(kColorOmniboxActionIcon),
            provider.GetColor(kColorBraveOmniboxActionIconHighlighted));
#endif
}

TEST_F(BraveColorMixersTest, DefaultDarkUsesBlackProfileSurfaces) {
  ui::ColorProviderKey key;
  key.color_mode = ui::ColorProviderKey::ColorMode::kDark;
  key.user_color_source = ui::ColorProviderKey::UserColorSource::kBaseline;
  ui::ColorProvider baseline;
  ui::AddColorMixers(&baseline, key);
  AddChromeColorMixers(&baseline, key);

  key.user_color_source = ui::ColorProviderKey::UserColorSource::kAccent;
  key.user_color = brave::kBlackProfileColorSeed;
  key.scheme_variant = ui::ColorProviderKey::SchemeVariant::kNeutral;
  ui::ColorProvider black;
  ui::AddColorMixers(&black, key);
  AddChromeColorMixers(&black, key);

  constexpr ui::ColorId kSurfaceColors[] = {
      ui::kColorFrameActive,
      ui::kColorFrameInactive,
      kColorToolbar,
      kColorLocationBarBackground,
      kColorLocationBarBackgroundHovered,
      kColorTabBackgroundInactiveFrameInactive,
      kColorToolbarContentAreaSeparator,
  };
  for (const auto color_id : kSurfaceColors) {
    EXPECT_EQ(baseline.GetColor(color_id), black.GetColor(color_id));
  }
}

TEST_F(BraveColorMixersTest, LightSidebarHoverKeepsItsOriginalColor) {
  AddUiAndChromeColorMixers();
  EXPECT_FALSE(HasDarkChromeIconColors(&color_provider()));
  EXPECT_EQ(color_provider().GetColor(kColorSidebarButtonBase),
            color_provider().GetColor(kColorSidebarButtonIconHovered));
  EXPECT_EQ(color_provider().GetColor(kColorSidebarButtonPressed),
            color_provider().GetColor(kColorSidebarButtonIconHighlighted));
}

TEST_F(BraveColorMixersTest, LightOmniboxBlendsIntoToolbarUntilHovered) {
  AddUiAndChromeColorMixers();

  auto& provider = color_provider();
  EXPECT_EQ(provider.GetColor(kColorLocationBarBackground),
            provider.GetColor(kColorToolbar));
  EXPECT_EQ(
      provider.GetColor(kColorLocationBarBackgroundHovered),
      provider.GetColor(nala::kColorDesktopbrowserOmnibarBackgroundDesktop));
  EXPECT_NE(provider.GetColor(kColorLocationBarBackground),
            provider.GetColor(kColorLocationBarBackgroundHovered));
}

TEST_F(BraveColorMixersTest, LightOmniboxPreservesAccentFillOnHover) {
  SetAccentUserColor(SkColorSetRGB(0x20, 0x70, 0xB0));
  AddUiAndChromeColorMixers();

  auto& provider = color_provider();
  EXPECT_EQ(provider.GetColor(kColorLocationBarBackground),
            provider.GetColor(kColorToolbar));
  EXPECT_EQ(provider.GetColor(kColorLocationBarBackgroundHovered),
            provider.GetColor(ui::kColorSysSurface4));
}

TEST_F(BraveColorMixersTest, ColorOverrideTest) {
  AddColorMixers();

  EXPECT_EQ(color_provider().GetColor(kColorToolbar),
            color_provider().GetColor(kColorInfoBarBackground));
  EXPECT_EQ(color_provider().GetColor(kColorOmniboxIconHover),
            SkColorSetA(color_provider().GetColor(kColorOmniboxText),
                        std::ceil(0.10f * 255.0f)));
  EXPECT_EQ(color_provider().GetColor(kColorOmniboxSecurityChipText),
            color_provider().GetColor(kColorOmniboxSecurityChipDangerous));
}

// The "Grey" theme's user color is achromatic, so tab colors must not be
// tinted - HSLShift() would read its hue as 0 and turn them red.
TEST_F(BraveColorMixersTest, AchromaticUserColorLeavesTabColorsUntintedTest) {
  SetAccentUserColor(SkColorSetRGB(0x88, 0x88, 0x88));
  AddUiAndChromeColorMixers();

  EXPECT_EQ(color_provider().GetColor(kColorBraveVerticalTabActiveBackground),
            color_provider().GetColor(
                nala::kColorDesktopbrowserTabbarActiveTabVertical));
  EXPECT_EQ(color_provider().GetColor(kColorBraveVerticalTabHoveredBackground),
            color_provider().GetColor(
                nala::kColorDesktopbrowserTabbarHoverTabVertical));
  EXPECT_EQ(
      color_provider().GetColor(kColorTabBackgroundInactiveHoverFrameActive),
      color_provider().GetColor(
          nala::kColorDesktopbrowserTabbarHoverTabHorizontal));
}

// The counterpart of AchromaticUserColorLeavesTabColorsUntintedTest: a user
// color with a hue must still be tinted, so that disabling tinting altogether
// can't pass as a fix.
TEST_F(BraveColorMixersTest, ChromaticUserColorTintsTabColorsTest) {
  SetAccentUserColor(SkColorSetRGB(0xFF, 0x00, 0x00));
  AddUiAndChromeColorMixers();

  EXPECT_NE(color_provider().GetColor(kColorBraveVerticalTabActiveBackground),
            color_provider().GetColor(
                nala::kColorDesktopbrowserTabbarActiveTabVertical));
  EXPECT_NE(color_provider().GetColor(kColorBraveVerticalTabHoveredBackground),
            color_provider().GetColor(
                nala::kColorDesktopbrowserTabbarHoverTabVertical));
  EXPECT_NE(
      color_provider().GetColor(kColorTabBackgroundInactiveHoverFrameActive),
      color_provider().GetColor(
          nala::kColorDesktopbrowserTabbarHoverTabHorizontal));
}

TEST_F(BraveColorMixersTest, HoveredInactiveTabForegroundTest) {
  AddUiAndChromeColorMixers();
  ExpectHoveredInactiveTabForegroundUnchanged();
}

TEST_F(BraveColorMixersTest, HoveredInactiveTabForegroundDarkerThemeTest) {
  base::test::ScopedFeatureList feature_list(
      darker_theme::features::kBraveDarkerTheme);
  SetDarkerScheme();
  AddUiAndChromeColorMixers();
  ExpectHoveredInactiveTabForegroundUnchanged();
}
