/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "chrome/browser/ui/views/location_bar/location_bar_view.h"

#include <memory>  // Growser-gh80
#include <utility>  // Growser-gh96

// Growser-gh96
#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "brave/browser/ui/color/brave_color_id.h"
#include "brave/browser/ui/color/brave_color_mixer.h"
#include "brave/browser/ui/omnibox/brave_omnibox_client_impl.h"
#include "brave/browser/ui/toolbars_small_icons.h"  // Growser-gh88
#include "brave/browser/ui/views/omnibox/brave_omnibox_popup_view_views.h"
#include "brave/browser/ui/views/omnibox/brave_omnibox_view_views.h"
// Growser-gh80
#include "chrome/browser/ui/content_settings/content_setting_image_model.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/views/location_bar/content_setting_image_view.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/pointer/touch_ui_controller.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/border.h"
// Growser-gh96
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/widget/widget.h"

namespace {

class OmniboxClearButton : public views::ImageButton {
  METADATA_HEADER(OmniboxClearButton, views::ImageButton)

 public:
  explicit OmniboxClearButton(PressedCallback callback)
      : views::ImageButton(std::move(callback)) {
    views::ConfigureVectorImageButton(this);
  }

 private:
  void AddedToWidget() override {
    views::ImageButton::AddedToWidget();
    activation_subscription_ =
        GetWidget()->RegisterPaintAsActiveChangedCallback(base::BindRepeating(
            &OmniboxClearButton::SchedulePaint, base::Unretained(this)));
  }

  void RemovedFromWidget() override {
    activation_subscription_ = {};
    views::ImageButton::RemovedFromWidget();
  }

  gfx::ImageSkia GetImageToPaint() override {
    if (GetWidget() && !GetWidget()->ShouldPaintAsActive() &&
        HasDarkChromeIconColors(GetColorProvider())) {
      return GetImage(STATE_DISABLED);
    }
    return views::ImageButton::GetImageToPaint();
  }

  base::CallbackListSubscription activation_subscription_;
};

BEGIN_METADATA(OmniboxClearButton)
END_METADATA


// Growser-gh88: Keep legacy content-setting buttons as wide as before while their
// desktop glyphs use the 16-DIP omnibox size.
class BraveContentSettingImageView : public ContentSettingImageView {
  METADATA_HEADER(BraveContentSettingImageView, ContentSettingImageView)

 public:
  BraveContentSettingImageView(
      std::unique_ptr<ContentSettingImageModel> image_model,
      IconLabelBubbleView::Delegate* parent_delegate,
      ContentSettingImageViewDelegate* delegate,
      BrowserWindowInterface* browser,
      const gfx::FontList& font_list)
      : ContentSettingImageView(std::move(image_model),
                                parent_delegate,
                                delegate,
                                browser,
                                font_list) {
    UpdateBorder();
  }

 protected:
  void UpdateBorder() override {
    if (ui::TouchUiController::Get()->touch_ui()) {
      ContentSettingImageView::UpdateBorder();
      return;
    }

    const int previous_icon_size =
        brave::GetToolbarsIconSize().value_or(kDefaultIconSizeChromeRefresh);
    const int icon_size =
        GetLayoutConstant(LayoutConstant::kLocationBarTrailingIconSize);
    SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(
        GetLayoutConstant(LayoutConstant::kLocationBarChildInteriorPadding),
        GetLayoutInsets(LOCATION_BAR_ICON_INTERIOR_PADDING).left() +
            (previous_icon_size - icon_size) / 2)));
  }
};

BEGIN_METADATA(BraveContentSettingImageView)
END_METADATA

}  // namespace

#include <chrome/browser/ui/views/location_bar/location_bar_view.cc>

// Growser-gh98
views::View* LocationBarView::GetLeadingLocationDecoration(
    bool /*allow_site_favicon*/) {
  return location_icon_view();
}

views::View* LocationBarView::GetSearchPromotionButton() const {
  return nullptr;
}

std::vector<views::View*> LocationBarView::GetRightMostTrailingViews() {
  return std::vector<views::View*>();
}

std::vector<views::View*> LocationBarView::GetLeftMostTrailingViews() {
  return std::vector<views::View*>();
}
