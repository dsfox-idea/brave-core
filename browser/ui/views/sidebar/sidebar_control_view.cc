/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/views/sidebar/sidebar_control_view.h"

#include <algorithm>  // Growser-gh77
#include <limits>  // Growser-gh77
#include <memory>  // Growser-gh77

#include "base/check.h"
#include "brave/app/brave_command_ids.h"
#include "brave/browser/ui/color/brave_color_id.h"
#include "brave/browser/ui/sidebar/sidebar_controller.h"
#include "brave/browser/ui/sidebar/sidebar_service_factory.h"
#include "brave/browser/ui/sidebar/sidebar_utils.h"
// Growser-149: the add button is not created any more, but its code stays in
// the tree - the body below is kept intact behind an early return.
#include "brave/browser/ui/views/sidebar/sidebar_item_add_button.h"
#include "brave/browser/ui/views/sidebar/sidebar_items_scroll_view.h"
#include "brave/browser/ui/views/sidebar/sidebar_pinned_tabs_view.h"
#include "brave/components/sidebar/browser/sidebar_service.h"
#include "brave/components/vector_icons/vector_icons.h"
#include "brave/grit/brave_generated_resources.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_command_controller.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/views/background.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/scroll_view.h"  // Growser-gh77
#include "ui/views/controls/separator.h"
#include "ui/views/layout/flex_layout.h"

namespace {

using ShowSidebarOption = sidebar::SidebarService::ShowSidebarOption;

// To use bold font for title at index 0.
class ControlViewMenuModel : public ui::SimpleMenuModel {
 public:
  using SimpleMenuModel::SimpleMenuModel;
  ~ControlViewMenuModel() override = default;
  ControlViewMenuModel(const ControlViewMenuModel&) = delete;
  ControlViewMenuModel& operator=(const ControlViewMenuModel&) = delete;

  // ui::SimpleMenuModel overrides:
  const gfx::FontList* GetLabelFontListAt(size_t index) const override {
    if (GetTypeAt(index) == ui::MenuModel::TYPE_TITLE) {
      return &ui::ResourceBundle::GetSharedInstance().GetFontList(
          ui::ResourceBundle::BoldFont);
    }
    return SimpleMenuModel::GetLabelFontListAt(index);
  }
};

// Growser-gh77: the pins' scroll view takes what is left, but never less than
// its contents' minimum (one pin). FlexLayout hides a child it sizes to zero,
// and a hidden block hosts no pins, so a short window sent them to the strip.
gfx::Size PinnedTabsFlexRule(const views::View* view,
                             const views::SizeBounds& bounds) {
  const auto* scroll = static_cast<const views::ScrollView*>(view);
  const gfx::Size preferred = scroll->GetPreferredSize();
  const int floor = std::min(preferred.height(),
                             scroll->contents()->GetMinimumSize().height());
  return {preferred.width(),
          std::max(floor, bounds.height().min_of(preferred.height()))};
}

bool IsSidebarOnLeft(BrowserWindowInterface* browser) {
  return !browser->GetProfile()->GetPrefs()->GetBoolean(
      prefs::kSidePanelHorizontalAlignment);
}

}  // namespace

SidebarControlView::SidebarControlView(Delegate* delegate,
                                       BrowserWindowInterface* browser)
    : delegate_(delegate), browser_(browser) {
  // Don't follow RTL layout. Sidebar position is determined by its own setting.
  SetMirrored(false);
  // Growser-149: no context menu on the sidebar's legacy surface.

  AddChildViews();
  UpdateItemAddButtonState();
  UpdateSettingsButtonState();

  sidebar_model_observed_.Observe(
      sidebar::SidebarController::From(browser_)->model());
  SetLayoutManager(std::make_unique<views::FlexLayout>())
      ->SetOrientation(views::LayoutOrientation::kVertical);
  SetBackground(views::CreateSolidBackground(kColorToolbar));
}

void SidebarControlView::OnThemeChanged() {
  View::OnThemeChanged();

  UpdateItemAddButtonState();
  UpdateSettingsButtonState();
}

SidebarControlView::~SidebarControlView() = default;

// Growser-149: no context menu on the sidebar's legacy surface. The body is
// kept, unreachable, because nothing sets this view as a context menu
// controller any more.
void SidebarControlView::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  if (context_menu_runner_ && context_menu_runner_->IsRunning()) {
    return;
  }

  context_menu_model_ = std::make_unique<ControlViewMenuModel>(this);
  context_menu_model_->AddTitle(
      l10n_util::GetStringUTF16(IDS_SIDEBAR_SHOW_OPTION_TITLE));
  context_menu_model_->AddCheckItem(
      static_cast<int>(ShowSidebarOption::kShowAlways),
      l10n_util::GetStringUTF16(IDS_SIDEBAR_SHOW_OPTION_ALWAYS));
  context_menu_model_->AddCheckItem(
      static_cast<int>(ShowSidebarOption::kShowOnMouseOver),
      l10n_util::GetStringUTF16(IDS_SIDEBAR_SHOW_OPTION_MOUSEOVER));
  context_menu_model_->AddCheckItem(
      static_cast<int>(ShowSidebarOption::kShowNever),
      l10n_util::GetStringUTF16(IDS_SIDEBAR_SHOW_OPTION_NEVER));
  context_menu_model_->AddSeparator(
      ui::MenuSeparatorType::BOTH_SIDE_PADDED_SEPARATOR);
  context_menu_model_->AddTitle(
      l10n_util::GetStringUTF16(IDS_SIDEBAR_MENU_MODEL_POSITION_OPTION_TITLE));
  context_menu_model_->AddItemWithStringId(
      IDC_SIDEBAR_TOGGLE_POSITION,
      IsSidebarOnLeft(browser_)
          ? IDS_SIDEBAR_MENU_MODEL_POSITION_MOVE_TO_RIGHT_OPTION
          : IDS_SIDEBAR_MENU_MODEL_POSITION_MOVE_TO_LEFT_OPTION);
  context_menu_runner_ = std::make_unique<views::MenuRunner>(
      context_menu_model_.get(), views::MenuRunner::CONTEXT_MENU);
  context_menu_runner_->RunMenuAt(
      source->GetWidget(), nullptr, gfx::Rect(point, gfx::Size()),
      views::MenuAnchorPosition::kTopLeft, source_type);
}

void SidebarControlView::ExecuteCommand(int command_id, int event_flags) {
  if (command_id == IDC_SIDEBAR_TOGGLE_POSITION) {
    chrome::BrowserCommandController::From(browser_)->ExecuteCommand(
        command_id);
    return;
  }
  auto* service =
      sidebar::SidebarServiceFactory::GetForProfile(browser_->GetProfile());
  service->SetSidebarShowOption(static_cast<ShowSidebarOption>(command_id));
}

bool SidebarControlView::IsCommandIdChecked(int command_id) const {
  const auto* service =
      sidebar::SidebarServiceFactory::GetForProfile(browser_->GetProfile());
  return static_cast<ShowSidebarOption>(command_id) ==
         service->GetSidebarShowOption();
}

void SidebarControlView::MenuClosed(ui::SimpleMenuModel* source) {
  delegate_->MenuClosed();
}

void SidebarControlView::OnItemAdded(const sidebar::SidebarItem& item,
                                     size_t index,
                                     bool user_gesture) {
  UpdateItemAddButtonState();
}

void SidebarControlView::OnItemRemoved(size_t index) {
  UpdateItemAddButtonState();
}

void SidebarControlView::AddChildViews() {
  // Growser-149: pinned tabs first, at the very top of the sidebar. What is
  // left of the legacy sidebar - bookmarks, reading list - sits at the bottom
  // with the settings gear, behind a separator.
  // Growser-gh77: every pin lives here. When they do not fit, they scroll;
  // the add button below them and the block at the bottom stay put.
  auto pinned_tabs = std::make_unique<SidebarPinnedTabsView>(browser_);
  sidebar_pinned_tabs_view_ = pinned_tabs.get();
  auto add_pin_button = pinned_tabs->TakeAddPinButton();
  auto* pinned_tabs_scroll = AddChildView(std::make_unique<views::ScrollView>(
      views::ScrollView::ScrollWithLayers::kEnabled));
  pinned_tabs_scroll->SetHorizontalScrollBarMode(
      views::ScrollView::ScrollBarMode::kDisabled);
  pinned_tabs_scroll->SetVerticalScrollBarMode(
      views::ScrollView::ScrollBarMode::kHiddenButEnabled);
  pinned_tabs_scroll->SetBackgroundColor(std::nullopt);
  pinned_tabs_scroll->SetDrawOverflowIndicator(false);
  pinned_tabs_scroll->ClipHeightTo(0, std::numeric_limits<int>::max());
  pinned_tabs_scroll->SetContents(std::move(pinned_tabs));
  pinned_tabs_scroll->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(
          base::BindRepeating(&PinnedTabsFlexRule))
          .WithOrder(2));
  AddChildView(std::move(add_pin_button));

  // Pushes the bottom block down. Everything in that block is inflexible, so
  // it always keeps its space and the pinned tabs take whatever is left.
  auto* spacer = AddChildView(std::make_unique<views::View>());
  spacer->SetEnabled(false);
  spacer->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::MinimumFlexSizeRule::kScaleToZero,
                               views::MaximumFlexSizeRule::kUnbounded)
          .WithOrder(1));

  // Growser-149: the divider the pinned block used to draw above itself now
  // belongs here - it separates the pinned tabs from what is below them.
  bottom_separator_ = AddChildView(std::make_unique<views::Separator>());
  bottom_separator_->SetColorId(kColorSidebarSeparator);
  bottom_separator_->SetProperty(
      views::kMarginsKey,
      gfx::Insets::VH(SidebarButtonView::kMargin, SidebarButtonView::kMargin));

  // Growser-182: no flex specification, deliberately. A child without one is
  // inflexible in FlexLayout: it always gets its preferred size, which for
  // SidebarItemsScrollView is its whole contents, so the block neither shrinks
  // nor scrolls and its arrows never appear. With a flex rule it was served
  // after the pinned tabs (order 3 against 2) and took what was left, which a
  // scroll view turns into scrolling - so on a short window the legacy block
  // slid under its own chevrons while every pinned tab stayed put. The pinned
  // block is the one that gives way now: it is the only flexible child left,
  // and it scrolls (Growser-gh77).
  sidebar_items_view_ =
      AddChildView(std::make_unique<SidebarItemsScrollView>(browser_));

  // Growser-149: the add button is gone. Nothing creates it any more, and
  // SidebarItemAddButton stays in the tree switched off rather than deleted -
  // a Chromium bump should not turn this into a merge conflict, and putting it
  // back is then a one-line change.

  sidebar_settings_view_ = AddChildView(std::make_unique<SidebarButtonView>(
      l10n_util::GetStringUTF16(IDS_SIDEBAR_SETTINGS_BUTTON_TOOLTIP)));

  sidebar_settings_view_->SetCallback(
      base::BindRepeating(&SidebarControlView::OnButtonPressed,
                          base::Unretained(this), sidebar_settings_view_));
}

void SidebarControlView::OnButtonPressed(views::View* view) {
  if (view == sidebar_settings_view_) {
    ShowSingletonTabOverwritingNTP(
        browser_,
        GURL("chrome://settings?search=" +
             l10n_util::GetStringUTF8(
                 IDS_SETTINGS_APPEARNCE_SETTINGS_SIDEBAR_PART_TITLE)));
  }
}

void SidebarControlView::Update() {
  UpdateItemAddButtonState();
  sidebar_items_view_->Update();
}

void SidebarControlView::UpdateItemAddButtonState() {
  // Growser-149: there is no add button any more. Kept as a no-op so the call
  // sites (item added/removed, theme changes) stay untouched.
  if (!sidebar_item_add_view_) {
    return;
  }

  // Determine add button enabled state.
  bool should_enable = true;
  if (sidebar::SidebarController::From(browser_)
          ->model()
          ->IsSidebarHasAllBuiltInItems() &&
      !sidebar::CanAddCurrentActiveTabToSidebar(browser_)) {
    should_enable = false;
  }
  sidebar_item_add_view_->SetEnabled(should_enable);
}

void SidebarControlView::UpdateSettingsButtonState() {
  DCHECK(sidebar_settings_view_);
  sidebar_settings_view_->SetImageModel(
      views::Button::STATE_NORMAL,
      ui::ImageModel::FromVectorIcon(kLeoSettingsIcon, kColorSidebarButtonBase,
                                     SidebarButtonView::GetDefaultIconSize()));
  sidebar_settings_view_->SetImageModel(
      views::Button::STATE_PRESSED,
      ui::ImageModel::FromVectorIcon(kLeoSettingsIcon,
                                     kColorSidebarButtonPressed,
                                     SidebarButtonView::GetDefaultIconSize()));
  sidebar_settings_view_->SetImageModel(
      views::Button::STATE_DISABLED,
      ui::ImageModel::FromVectorIcon(kLeoSettingsIcon,
                                     kColorToolbarButtonIconInactive,
                                     SidebarButtonView::GetDefaultIconSize()));
}

bool SidebarControlView::IsItemReorderingInProgress() const {
  return sidebar_items_view_->IsItemReorderingInProgress();
}

bool SidebarControlView::IsBubbleWidgetVisible() const {
  if (context_menu_runner_ && context_menu_runner_->IsRunning()) {
    return true;
  }

  // Growser-gh61
  if (sidebar_pinned_tabs_view_->IsEditPinBubbleVisible() ||
      sidebar_items_view_->IsBubbleVisible()) {
    return true;
  }

  return false;
}

BEGIN_METADATA(SidebarControlView)
END_METADATA
