/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "chrome/browser/ui/views/location_bar/location_bar_view.h"

#include <utility>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "brave/browser/ui/color/brave_color_id.h"
#include "brave/browser/ui/color/brave_color_mixer.h"
#include "brave/browser/ui/omnibox/brave_omnibox_client_impl.h"
#include "brave/browser/ui/views/omnibox/brave_omnibox_popup_view_views.h"
#include "brave/browser/ui/views/omnibox/brave_omnibox_view_views.h"
#include "ui/base/metadata/metadata_impl_macros.h"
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

}  // namespace

#include <chrome/browser/ui/views/location_bar/location_bar_view.cc>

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
