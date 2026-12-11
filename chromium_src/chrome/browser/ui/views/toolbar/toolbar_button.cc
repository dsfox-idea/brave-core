// Copyright (c) 2022 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at http://mozilla.org/MPL/2.0/.

#include "chrome/browser/ui/views/toolbar/toolbar_button.h"

#include <utility>

#include "base/check.h"
#include "brave/browser/ui/color/brave_color_id.h"
// Growser-gh96
#include "brave/browser/ui/color/brave_color_mixer.h"
#include "chrome/browser/ui/view_ids.h"
#include "ui/gfx/geometry/insets.h"  // Growser-gh88
#include "ui/views/controls/highlight_path_generator.h"

#define ToolbarButton ToolbarButton_ChromiumImpl
#include <chrome/browser/ui/views/toolbar/toolbar_button.cc>
#undef ToolbarButton

namespace {

// Growser-gh81: Use compact glyphs in the desktop navigation area.
constexpr int kCompactToolbarIconSize = 16;

bool UsesCompactToolbarIcon(int id) {
  return id == VIEW_ID_BACK_BUTTON || id == VIEW_ID_FORWARD_BUTTON ||
         id == VIEW_ID_RELOAD_BUTTON || id == VIEW_ID_STAR_BUTTON;
}

}  // namespace

void ToolbarButton_ChromiumImpl::SetMenuModel(
    std::unique_ptr<ui::MenuModel> model) {
  model_ = std::move(model);
}

bool ToolbarButton_ChromiumImpl::HasVectorIcons() const {
  return vector_icons_.has_value();
}

const gfx::VectorIcon& ToolbarButton_ChromiumImpl::GetVectorIcon() const {
  CHECK(HasVectorIcons());
  return vector_icons_->icon;
}

const gfx::VectorIcon& ToolbarButton_ChromiumImpl::GetVectorTouchIcon() const {
  CHECK(HasVectorIcons());
  return vector_icons_->touch_icon;
}

ToolbarButton::~ToolbarButton() {
  views::InkDrop::Get(this)->GetInkDrop()->RemoveObserver(this);
}

void ToolbarButton::OnThemeChanged() {
  ToolbarButton_ChromiumImpl::OnThemeChanged();

  // Reset ink drop config as inkdrop has different config per themes.
  // Don't need to remove the observation for previous inkdrop before
  // destroying it as it's unchecked observer list.
  ConfigureInkDrop(this);
  views::InkDrop::Get(this)->GetInkDrop()->AddObserver(this);

  SetHighlighted(activated_);
}

void ToolbarButton::InkDropRippleAnimationEnded(views::InkDropState state) {
  OnInkDropStateChanged(state);
}

// Growser-gh96
bool ToolbarButton::UsesDarkToolbarIconColors() const {
  if (!HasDarkChromeIconColors(GetColorProvider())) {
    return false;
  }
  for (const views::View* view = parent(); view; view = view->parent()) {
    if (view->GetID() == VIEW_ID_TOOLBAR) {
      return true;
    }
  }
  return false;
}

SkColor ToolbarButton::GetForegroundColor(ButtonState state) const {
  if (!UsesDarkToolbarIconColors() ||
      GetProperty(user_education::kHasInProductHelpPromoKey)) {
    return ToolbarButton_ChromiumImpl::GetForegroundColor(state);
  }

  ui::ColorId color_id = kColorOmniboxActionIcon;
  if (state == STATE_DISABLED) {
    color_id = kColorOmniboxActionIconInactive;
  } else if (IsActivated() || state == STATE_HOVERED || state == STATE_PRESSED) {
    color_id = kColorBraveOmniboxActionIconHighlighted;
  }
  return GetColorProvider()->GetColor(color_id);
}

void ToolbarButton::UpdateIcon() {
  if (UsesCompactToolbarIcon(GetID())) {
    // Growser-gh81: Keep the hit target and center the smaller glyph.
    SetLayoutInsetDelta(gfx::Insets(
        (ToolbarButton_ChromiumImpl::GetIconSize() - GetIconSize()) / 2));
  }

  if (HasVectorIcons() && icon_enabled_colors_override_) {
    UpdateIconsWithColors(
        ui::TouchUiController::Get()->touch_ui() ? GetVectorTouchIcon()
                                                 : GetVectorIcon(),
        *icon_enabled_colors_override_, *icon_enabled_colors_override_,
        *icon_enabled_colors_override_,
        GetForegroundColor(ButtonState::STATE_DISABLED));
    return;
  }

  ToolbarButton_ChromiumImpl::UpdateIcon();
}

// Growser-gh88
int ToolbarButton::GetIconSize() const {
  if (UsesCompactToolbarIcon(GetID()) &&
      !ui::TouchUiController::Get()->touch_ui()) {
    return kCompactToolbarIconSize;
  }
  return ToolbarButton_ChromiumImpl::GetIconSize();
}

void ToolbarButton::OnInkDropStateChanged(views::InkDropState state) {
  if (icon_enabled_colors_override_) {
    return UpdateIcon();
  }

  // Use different color for icon when activated.
  activated_ = state == views::InkDropState::ACTIVATED;

  // Growser-gh96
  if (UsesDarkToolbarIconColors()) {
    UpdateIcon();
    return;
  }

  if (!activated_) {
    // Set upstream colors for deactivated state. When called from the button
    // destructor, the color provider may no longer be there.
    if (GetColorProvider()) {
      UpdateIcon();
    }
    return;
  }

  if (!HasVectorIcons()) {
    // Let buttons that set their own images re-apply them for the new state.
    if (GetColorProvider()) {
      UpdateIcon();
    }
    return;
  }

  // Use different icon color when button is activated.
  if (const auto* color_provider = GetColorProvider()) {
    const auto activated_color =
        color_provider->GetColor(kColorToolbarButtonActivated);
    UpdateIconsWithColors(
        ui::TouchUiController::Get()->touch_ui() ? GetVectorTouchIcon()
                                                 : GetVectorIcon(),
        activated_color, activated_color, activated_color, activated_color);
  }
}

BEGIN_METADATA(ToolbarButton)
END_METADATA
