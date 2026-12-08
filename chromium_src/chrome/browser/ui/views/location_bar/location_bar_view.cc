/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "chrome/browser/ui/views/location_bar/location_bar_view.h"

#include <memory>
#include <utility>

#include "brave/browser/ui/omnibox/brave_omnibox_client_impl.h"
#include "brave/browser/ui/toolbars_small_icons.h"
#include "brave/browser/ui/views/omnibox/brave_omnibox_popup_view_views.h"
#include "brave/browser/ui/views/omnibox/brave_omnibox_view_views.h"
#include "chrome/browser/ui/content_settings/content_setting_image_model.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/views/location_bar/content_setting_image_view.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/pointer/touch_ui_controller.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/border.h"

namespace {

// Growser: Keep legacy content-setting buttons as wide as before while their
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

views::View* LocationBarView::GetSearchPromotionButton() const {
  return nullptr;
}

std::vector<views::View*> LocationBarView::GetRightMostTrailingViews() {
  return std::vector<views::View*>();
}

std::vector<views::View*> LocationBarView::GetLeftMostTrailingViews() {
  return std::vector<views::View*>();
}
