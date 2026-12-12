/* Copyright (c) 2023 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "chrome/browser/ui/views/toolbar/toolbar_ink_drop_util.h"

#include "chrome/browser/ui/view_ids.h"  // Growser-gh98

#define ConfigureInkDrop ConfigureInkDrop_UnUsed

#include <chrome/browser/ui/views/toolbar/toolbar_ink_drop_util.cc>

#undef ConfigureInkDrop

void ConfigureInkDrop(
    views::Button* host,
    std::unique_ptr<views::HighlightPathGenerator> highlight_generator) {
  // Growser-gh98
  host->SetHasInkDropActionOnClick(true);
  views::InkDrop::Get(host)->SetMode(views::InkDropHost::InkDropMode::ON);

  if (host->GetID() == VIEW_ID_STAR_BUTTON && !highlight_generator) {
    views::InstallRoundRectHighlightPathGenerator(
        host, gfx::Insets(),
        GetLayoutConstant(LayoutConstant::kLocationBarChildCornerRadius));
    ConfigureToolbarInkdropForRefresh2023(host, kColorOmniboxIconHover,
                                          kColorOmniboxIconPressed);
    return;
  }

  if (!highlight_generator) {
    highlight_generator =
        std::make_unique<ToolbarButtonHighlightPathGenerator>();
  }

  views::HighlightPathGenerator::Install(host, std::move(highlight_generator));
  CreateToolbarInkdropCallbacks(host, kColorToolbarInkDropHover,
                                kColorToolbarInkDropRipple);
}
