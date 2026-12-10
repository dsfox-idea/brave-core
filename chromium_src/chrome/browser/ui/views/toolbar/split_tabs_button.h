/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_CHROMIUM_SRC_CHROME_BROWSER_UI_VIEWS_TOOLBAR_SPLIT_TABS_BUTTON_H_
#define BRAVE_CHROMIUM_SRC_CHROME_BROWSER_UI_VIEWS_TOOLBAR_SPLIT_TABS_BUTTON_H_

#include "ui/menus/simple_menu_model.h"  // Growser-gh92

class SplitTabsToolbarButton;

using BraveSplitTabsToolbarButton = SplitTabsToolbarButton;

#define GetIconsForTesting(...)       \
  GetIconsForTesting(__VA_ARGS__);    \
  friend BraveSplitTabsToolbarButton; \
  FRIEND_TEST_ALL_PREFIXES(BraveToolbarViewTest, SplitTabsToolbarButtonTest)

#define SplitTabsToolbarButton SplitTabsToolbarButton_ChromiumImpl

#include <chrome/browser/ui/views/toolbar/split_tabs_button.h>  // IWYU pragma: export

#undef SplitTabsToolbarButton

#undef GetIconsForTesting

// Growser-gh92
namespace brave {

// Implemented by BraveBrowserView, which owns view-only splits with pins.
std::optional<int> GetPinSplitActiveIndex(BrowserWindowInterface* browser);
void SwapPinSplitViews(BrowserWindowInterface* browser);
void SeparatePinSplitViews(BrowserWindowInterface* browser);

}  // namespace brave

class SplitTabsToolbarButton : public SplitTabsToolbarButton_ChromiumImpl,
                               public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(SplitTabsToolbarButton, SplitTabsToolbarButton_ChromiumImpl)

 public:
  explicit SplitTabsToolbarButton(BrowserWindowInterface* browser);
  ~SplitTabsToolbarButton() override;

  // Growser-gh92
  void UpdateIcon() override;
  void UpdateButtonVisibility() override;

 private:
  int GetIconSize() const override;
  void ButtonPressed(const ui::Event& event) override;
  void ExecuteCommand(int command_id, int event_flags) override;

  ui::SimpleMenuModel pin_split_menu_{this};
};

#endif  // BRAVE_CHROMIUM_SRC_CHROME_BROWSER_UI_VIEWS_TOOLBAR_SPLIT_TABS_BUTTON_H_
