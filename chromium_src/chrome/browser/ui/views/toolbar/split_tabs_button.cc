/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "chrome/browser/ui/views/toolbar/split_tabs_button.h"

#define SplitTabsToolbarButton SplitTabsToolbarButton_ChromiumImpl

#include <chrome/browser/ui/views/toolbar/split_tabs_button.cc>

#undef SplitTabsToolbarButton

// Growser-gh92
namespace {

constexpr int kSwapViews = 1;
constexpr int kSeparateViews = 2;

}  // namespace

// defined at brave_split_tab_menu_model.cc to avoid BraveSplitTabMenuModel
// dependency here.
std::unique_ptr<SplitTabMenuModel> CreateBraveSplitTabMenuModel(
    TabStripModel* tab_strip_model,
    SplitTabMenuModel::MenuSource source);

SplitTabsToolbarButton::SplitTabsToolbarButton(BrowserWindowInterface* browser)
    : SplitTabsToolbarButton_ChromiumImpl(browser) {
  split_tab_menu_ = CreateBraveSplitTabMenuModel(
      browser_->tab_strip_model(),
      SplitTabMenuModel::MenuSource::kToolbarButton);
  // Growser-gh92
  pin_split_menu_.AddItemWithStringId(kSwapViews, IDS_SPLIT_TAB_REVERSE_VIEWS);
  pin_split_menu_.AddItemWithStringId(kSeparateViews,
                                      IDS_SPLIT_TAB_SEPARATE_VIEWS);
}

SplitTabsToolbarButton::~SplitTabsToolbarButton() {
  menu_runner_.reset();
  menu_model_adapter_.reset();
}

int SplitTabsToolbarButton::GetIconSize() const {
  // Keep the glyph at 16 DIP in every state of the Split View control.
  return 16;
}

void SplitTabsToolbarButton::UpdateIcon() {
  if (!brave::GetPinSplitActiveIndex(browser_)) {
    SplitTabsToolbarButton_ChromiumImpl::UpdateIcon();
    return;
  }
  const auto& icons = GetVectorIcons();
  if (!icons || !GetColorProvider()) {
    return;
  }
  const auto& icon = ui::TouchUiController::Get()->touch_ui()
                         ? icons->touch_icon
                         : icons->icon;
  const SkColor color =
      GetColorProvider()->GetColor(kColorToolbarActionItemEngaged);
  UpdateIconsWithColors(icon, color, color, color,
                        GetForegroundColor(ButtonState::STATE_DISABLED));
}

// Growser-gh92
void SplitTabsToolbarButton::UpdateButtonVisibility() {
  const auto active_index = brave::GetPinSplitActiveIndex(browser_);
  if (!active_index) {
    SplitTabsToolbarButton_ChromiumImpl::UpdateButtonVisibility();
    return;
  }

  if (menu_runner_ && menu_runner_->IsRunning()) {
    menu_runner_->Cancel();
  }
  const bool start_is_active = *active_index == 0;
  const bool rounded = features::IsRoundedIconsEnabled();
  SetVectorIcon(
      start_is_active
          ? (rounded ? kSplitSceneLeftIcon : kSplitSceneLeftOldIcon)
          : (rounded ? kSplitSceneRightIcon : kSplitSceneRightOldIcon));
  UpdateStatusIndicator(true);
  SetVisible(true);
  UpdateAccessibilityRole(true);
  const bool left_is_active = start_is_active != base::i18n::IsRTL();
  const auto label = l10n_util::GetStringUTF16(
      left_is_active
          ? IDS_ACCNAME_SPLIT_TABS_TOOLBAR_BUTTON_ENABLED_LEFT_ACTIVE
          : IDS_ACCNAME_SPLIT_TABS_TOOLBAR_BUTTON_ENABLED_RIGHT_ACTIVE);
  GetViewAccessibility().SetName(label);
  SetTooltipText(label);
  MaybeAbortIndirectAccessIPH();
}

void SplitTabsToolbarButton::ButtonPressed(const ui::Event& event) {
  if (!brave::GetPinSplitActiveIndex(browser_)) {
    SplitTabsToolbarButton_ChromiumImpl::ButtonPressed(event);
    return;
  }

  if (menu_runner_ && menu_runner_->IsRunning()) {
    menu_runner_->Cancel();
    return;
  }

  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser_);
  if (browser_view && browser_view->toolbar() &&
      browser_view->toolbar()->toolbar_controller()) {
    browser_view->toolbar()->toolbar_controller()->PopOut(
        kToolbarSplitTabsToolbarButtonElementId, /*show_synchronously=*/true);
  }

  menu_runner_.reset();
  menu_model_adapter_ =
      std::make_unique<views::MenuModelAdapter>(&pin_split_menu_);
  auto root = menu_model_adapter_->CreateMenu();
  root->SetSubmenuId(menu_identifier());
  menu_runner_ = std::make_unique<views::MenuRunner>(
      std::move(root), views::MenuRunner::HAS_MNEMONICS);
  menu_runner_->RunMenuAt(
      GetWidget(),
      static_cast<views::MenuButtonController*>(button_controller()),
      GetAnchorBoundsInScreen(), views::MenuAnchorPosition::kTopLeft,
      ui::GetMenuSourceTypeForEvent(event));
}

void SplitTabsToolbarButton::ExecuteCommand(int command_id, int event_flags) {
  if (command_id == kSwapViews) {
    brave::SwapPinSplitViews(browser_);
  } else if (command_id == kSeparateViews) {
    brave::SeparatePinSplitViews(browser_);
  }
}

BEGIN_METADATA(SplitTabsToolbarButton)
END_METADATA
