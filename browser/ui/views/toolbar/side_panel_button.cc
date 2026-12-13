/* Copyright (c) 2024 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/views/toolbar/side_panel_button.h"

#include <memory>

#include "base/check_deref.h"
#include "base/i18n/rtl.h"  // Growser-gh105
#include "brave/app/vector_icons/vector_icons.h"
#include "brave/browser/ui/sidebar/sidebar_controller.h"
#include "brave/browser/ui/views/sidebar/sidebar_button_view.h"  // Growser-gh105
#include "brave/components/constants/pref_names.h"
#include "brave/grit/brave_generated_resources.h"
#include "chrome/browser/ui/layout_constants.h"  // Growser-gh88
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
// Growser-gh88
#include "ui/base/pointer/touch_ui_controller.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/controls/button/button_controller.h"
#include "ui/views/view_class_properties.h"  // Growser-gh105

namespace {

class SidePanelMenuModel : public ui::SimpleMenuModel,
                           public ui::SimpleMenuModel::Delegate {
 public:
  explicit SidePanelMenuModel(PrefService* prefs)
      : ui::SimpleMenuModel(this), prefs_(*prefs) {
    Build();
  }

  SidePanelMenuModel(const SidePanelMenuModel&) = delete;
  SidePanelMenuModel& operator=(const SidePanelMenuModel&) = delete;
  ~SidePanelMenuModel() override = default;

 private:
  enum ContextMenuCommand { kHideSideBarButton };

  void Build() {
    AddItemWithStringId(ContextMenuCommand::kHideSideBarButton,
                        IDS_HIDE_SIDE_PANEL_TOOLBAR_BUTTON);
  }

  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override {
    if (command_id == ContextMenuCommand::kHideSideBarButton) {
      prefs_->SetBoolean(kShowSidePanelButton, false);
    }
  }

  raw_ref<PrefService> prefs_;
};

}  // namespace

SidePanelButton::SidePanelButton(sidebar::SidebarController* sidebar_controller,
                                 PrefService* prefs)
    : ToolbarButton(base::BindRepeating(&SidePanelButton::ButtonPressed,
                                        base::Unretained(this))),
      sidebar_controller_(CHECK_DEREF(sidebar_controller)) {
  sidebar_service_observation_.Observe(
      sidebar_controller_->GetSidebarService());
  SetMenuModel(std::make_unique<SidePanelMenuModel>(prefs));

  sidebar_alignment_.Init(
      prefs::kSidePanelHorizontalAlignment, prefs,
      base::BindRepeating(&SidePanelButton::UpdateToolbarButtonIcon,
                          base::Unretained(this)));
  show_side_panel_button_.Init(
      kShowSidePanelButton, prefs,
      base::BindRepeating(&SidePanelButton::UpdateButtonVisibility,
                          base::Unretained(this)));

  UpdateToolbarButtonIcon();
  UpdateButtonVisibility();
  // Growser-gh88
  UpdateButtonLabel();
  SetFocusBehavior(FocusBehavior::ALWAYS);
  set_context_menu_controller(this);
  button_controller()->set_notify_action(
      views::ButtonController::NotifyAction::kOnPress);
  GetViewAccessibility().SetHasPopup(ax::mojom::HasPopup::kMenu);
}

SidePanelButton::~SidePanelButton() = default;

// Growser-gh88: keep the desktop glyph at the address bar icon size.
void SidePanelButton::UpdateIcon() {
  if (!ui::TouchUiController::Get()->touch_ui() &&
      sidebar_alignment_.GetValue() == base::i18n::IsRTL()) {
    // Growser-gh105: the toolbar collapses this margin with its own leading
    // inset.
    // Keep it while the rail is hidden so hover reveals don't move the toolbar.
    const int leading_margin =
        (SidebarButtonView::kSidebarWidth -
         GetLayoutConstant(LayoutConstant::kToolbarButtonHeight)) /
        2;
    SetProperty(views::kMarginsKey,
                gfx::Insets::TLBR(
                    0, leading_margin, 0,
                    GetLayoutConstant(LayoutConstant::kToolbarElementPadding)));
  } else {
    ClearProperty(views::kMarginsKey);
  }
  InvalidateLayout();
  SetLayoutInsetDelta(
      gfx::Insets((ToolbarButton::GetIconSize() - GetIconSize()) / 2));
  ToolbarButton::UpdateIcon();
}

// Growser-gh88
int SidePanelButton::GetIconSize() const {
  return ui::TouchUiController::Get()->touch_ui()
             ? ToolbarButton::GetIconSize()
             : GetLayoutConstant(LayoutConstant::kLocationBarLeadingIconSize);
}

void SidePanelButton::OnShowSidebarOptionChanged(
    sidebar::SidebarService::ShowSidebarOption option) {
  UpdateButtonLabel();  // Growser-gh88
}

void SidePanelButton::ButtonPressed() {
  using ShowSidebarOption = sidebar::SidebarService::ShowSidebarOption;
  auto* service = sidebar_controller_->GetSidebarService();
  // Growser-gh88: toggling Always and Never changes the setting, while a mouseover
  // reveal only affects this window.
  switch (service->GetSidebarShowOption()) {
    case ShowSidebarOption::kShowAlways:
      service->SetSidebarShowOption(ShowSidebarOption::kShowNever);
      break;
    case ShowSidebarOption::kShowOnClick:
    case ShowSidebarOption::kShowNever:
      service->SetSidebarShowOption(ShowSidebarOption::kShowAlways);
      break;
    case ShowSidebarOption::kShowOnMouseOver:
      sidebar_controller_->ShowSidebarTemporarily();
      break;
  }
}

void SidePanelButton::UpdateToolbarButtonIcon() {
  SetVectorIcon(sidebar_alignment_.GetValue() ? kSidebarToolbarButtonRightIcon
                                              : kSidebarToolbarButtonIcon);
}

void SidePanelButton::UpdateButtonVisibility() {
  SetVisible(show_side_panel_button_.GetValue());  // Growser-gh88
}

// Growser-gh88
void SidePanelButton::UpdateButtonLabel() {
  const bool always_visible =
      sidebar_controller_->GetSidebarService()->GetSidebarShowOption() ==
      sidebar::SidebarService::ShowSidebarOption::kShowAlways;
  const auto label = l10n_util::GetStringUTF16(
      always_visible ? IDS_TOOLTIP_SIDEBAR_HIDE : IDS_TOOLTIP_SIDEBAR_SHOW);
  SetTooltipText(label);
  GetViewAccessibility().SetName(label);
}

BEGIN_METADATA(SidePanelButton)
END_METADATA
