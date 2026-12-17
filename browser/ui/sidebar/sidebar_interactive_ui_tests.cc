/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <algorithm>

#include "base/strings/strcat.h"  // Growser
#include "base/test/run_until.h"  // Growser-gh61
#include "brave/browser/ui/sidebar/sidebar_browsertest_base.h"
#include "brave/browser/ui/sidebar/sidebar_controller.h"
#include "brave/browser/ui/sidebar/sidebar_model.h"
#include "brave/browser/ui/sidebar/sidebar_service_factory.h"  // Growser-gh61
#include "brave/browser/ui/views/frame/brave_browser_view.h"  // Growser-gh61
#include "brave/browser/ui/views/sidebar/sidebar_container_view.h"  // Growser
#include "brave/browser/ui/views/sidebar/sidebar_control_view.h"  // Growser
#include "brave/browser/ui/views/sidebar/sidebar_pinned_tab_view.h"  // Growser-gh61
#include "brave/browser/ui/views/sidebar/sidebar_pinned_tabs_view.h"  // Growser-gh61
#include "brave/components/brave_wallet/common/buildflags/buildflags.h"
#include "brave/components/sidebar/browser/pref_names.h"  // Growser-gh61
#include "brave/components/sidebar/browser/sidebar_item.h"
#include "brave/components/sidebar/browser/sidebar_service.h"  // Growser-gh61
#include "chrome/app/chrome_command_ids.h"  // Growser-gh61
#include "chrome/browser/profiles/profile.h"  // Growser-gh61
#include "chrome/browser/ui/accelerator_table.h"  // Growser-gh61
#include "chrome/browser/ui/browser_commands.h"  // Growser-gh61
#include "chrome/browser/ui/browser_tabstrip.h"  // Growser-gh61
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/interactive_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "chrome/test/interaction/interactive_browser_test.h"
#include "components/prefs/pref_service.h"  // Growser-gh61
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "ui/base/accelerators/accelerator.h"  // Growser-gh61
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/color/color_id.h"  // Growser
#include "ui/events/base_event_utils.h"  // Growser-gh61
#include "ui/events/event.h"  // Growser-gh61
#include "ui/gfx/text_constants.h"  // Growser
#include "ui/views/accessibility/view_accessibility.h"  // Growser
#include "ui/views/background.h"  // Growser
#include "ui/views/controls/label.h"  // Growser-gh61
#include "ui/views/test/views_test_utils.h"  // Growser-gh61
#include "ui/views/view_utils.h"  // Growser-gh61
#include "ui/views/widget/widget.h"  // Growser-gh61
#include "ui/views/widget/widget_delegate.h"  // Growser-gh61
#include "ui/views/window/non_client_view.h"  // Growser-gh61
#include "url/gurl.h"
#include "url/url_constants.h"  // Growser-gh61

namespace sidebar {

using SidebarInteractiveUITest =
    InteractiveBrowserTestMixin<SidebarBrowserTest>;

#if BUILDFLAG(ENABLE_BRAVE_WALLET)

// This test relies on real window activation, which is only reliable in
// interactive UI tests (window focus is not available for the sharded
// browser_tests binary). It therefore lives here rather than in
// sidebar_browsertest.cc.
IN_PROC_BROWSER_TEST_F(SidebarInteractiveUITest, IterateBuiltInWebTypeTest) {
  // Click builtin wallet item and it's loaded at current active tab.
  const auto items = model()->GetAllSidebarItems();
  const auto wallet_item_iter =
      std::ranges::find(items, SidebarItem::BuiltInItemType::kWallet,
                        &SidebarItem::built_in_item_type);
  ASSERT_NE(wallet_item_iter, items.cend());
  const int wallet_item_index = std::distance(items.cbegin(), wallet_item_iter);
  auto wallet_item = model()->GetAllSidebarItems()[wallet_item_index];
  EXPECT_FALSE(controller()->DoesBrowserHaveOpenedTabForItem(wallet_item));
  SimulateSidebarItemClickAt(wallet_item_index);
  EXPECT_TRUE(controller()->DoesBrowserHaveOpenedTabForItem(wallet_item));
  EXPECT_EQ(0, tab_model()->active_index());
  EXPECT_EQ(tab_model()->GetWebContentsAt(0)->GetVisibleURL().host(),
            wallet_item.url.host());

  // Create NTP and click wallet item. Then wallet tab(index 0) is activated.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("brave://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  // NTP is active tab.
  EXPECT_EQ(1, tab_model()->active_index());
  SimulateSidebarItemClickAt(wallet_item_index);
  // Wallet tab is active tab.
  EXPECT_EQ(0, tab_model()->active_index());
  EXPECT_EQ(tab_model()->GetWebContentsAt(0)->GetVisibleURL().host(),
            wallet_item.url.host());

  // Create NTP.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("brave://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  // NTP is active tab and load wallet on it.
  EXPECT_EQ(2, tab_model()->active_index());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), wallet_item.url));

  // Click wallet item and then first wallet tab(tab index 0) is activated.
  SimulateSidebarItemClickAt(wallet_item_index);
  EXPECT_EQ(0, tab_model()->active_index());

  // Click wallet item and then second wallet tab(index 2) is activated.
  SimulateSidebarItemClickAt(wallet_item_index);
  EXPECT_EQ(2, tab_model()->active_index());

  // Click wallet item and then first wallet tab(index 0) is activated.
  SimulateSidebarItemClickAt(wallet_item_index);
  EXPECT_EQ(0, tab_model()->active_index());

  auto* browser2 = CreateBrowser(browser()->GetProfile());
  ui_test_utils::WaitUntilBrowserBecomeActive(browser2);

  // |browser2| doesn't have any wallet tab. So, clicking the wallet sidebar
  // item activates the other browser's first wallet tab and re-activates its
  // window. The activation waiter must be created before the activating call.
  ui_test_utils::BrowserActivationWaiter activation_waiter(browser());
  auto* browser2_controller = sidebar::SidebarController::From(browser2);
  auto browser2_wallet_item_index = browser2_controller->model()->GetIndexOf(
      SidebarItem::BuiltInItemType::kWallet);
  ASSERT_TRUE(browser2_wallet_item_index.has_value());
  browser2_controller->OnItemPressed(browser2_wallet_item_index.value());
  activation_waiter.WaitForActivation();

  EXPECT_TRUE(BrowserWindow::FromBrowser(browser())->IsActive());
  EXPECT_EQ(0, tab_model()->active_index());
}
#endif  // BUILDFLAG(ENABLE_BRAVE_WALLET)

// Growser-gh61: a pinned entry's hover popup opens only in an active window
// (SidebarPinnedTabView::ShowHoverPopup), and only this binary can make a
// window active. In the sharded browser_tests on Windows the window was active
// in some runs and not in others, so these tests live here.
class SidebarPinnedTabHoverInteractiveUITest : public SidebarBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    SidebarBrowserTest::SetUpOnMainThread();
    SidebarServiceFactory::GetForProfile(browser()->GetProfile())
        ->SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowAlways);
    for (int i = 0; i < 3; i++) {
      chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
      tab_model()->SetTabPinned(i, true);
    }
    browser()->GetProfile()->GetPrefs()->SetBoolean(kSidebarShowPinnedTabs,
                                                    true);
    views::test::RunScheduledLayout(browser_view());
    browser_view()->DeprecatedLayoutImmediately();
    ASSERT_GE(GetSidebarPinnedTabsView()->hosted_count(), 3);
    ASSERT_TRUE(ui_test_utils::BringBrowserWindowToFront(browser()));
  }

  static ui::MouseEvent MouseEventAt(ui::EventType type, const gfx::Point& p) {
    return ui::MouseEvent(type, p, p, ui::EventTimeForNow(), ui::EF_NONE,
                          ui::EF_NONE);
  }

  // Hovers |entry| and returns the popup once its timer has shown it. A real
  // macOS window reports visible a moment after ShowInactive(), so this waits
  // for the window, not only for the widget to exist.
  const views::Widget* Hover(SidebarPinnedTabView* entry) {
    const gfx::Point center = entry->GetLocalBounds().CenterPoint();
    entry->OnMouseEntered(MouseEventAt(ui::EventType::kMouseEntered, center));
    EXPECT_TRUE(base::test::RunUntil([&] {
      const auto* popup = entry->GetHoverPopupForTesting();
      return popup && popup->IsVisible();
    }));
    return entry->GetHoverPopupForTesting();
  }

  void Unhover(SidebarPinnedTabView* entry) {
    const gfx::Point center = entry->GetLocalBounds().CenterPoint();
    entry->OnMouseExited(MouseEventAt(ui::EventType::kMouseExited, center));
  }

  // Growser: the popup contents are a single label with an optional shortcut.
  static const views::Label* PopupLabel(const views::Widget* popup) {
    return views::AsViewClass<views::Label>(
        popup->widget_delegate()->GetContentsView());
  }

  static std::u16string ShortcutText(int command_id) {
    ui::Accelerator accelerator;
    EXPECT_TRUE(GetAcceleratorForCommandId(command_id, &accelerator));
    return accelerator.GetShortcutText();
  }
};

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabHoverInteractiveUITest,
                       HoverPopupShowsTheTabSelectionShortcut) {
  auto* entry = GetSidebarPinnedTabsView()->GetEntryForTesting(1);
  const auto* popup = Hover(entry);
  ASSERT_TRUE(popup);
  EXPECT_FALSE(popup->IsActive());

  // The drawn bubble, not the window: on Windows the window includes the
  // shadow, which may lie over the entry.
  const views::View* frame = popup->non_client_view()->frame_view();
  gfx::Rect bubble = frame->GetContentsBounds();
  views::View::ConvertRectToScreen(frame, &bubble);
  EXPECT_LE(bubble.bottom(), entry->GetBoundsInScreen().y())
      << "bubble " << bubble.ToString() << ", entry "
      << entry->GetBoundsInScreen().ToString();

  const auto* label = PopupLabel(popup);
  ASSERT_TRUE(label);
  EXPECT_FALSE(label->GetMultiLine());
  EXPECT_EQ(gfx::ELIDE_MIDDLE, label->GetElideBehavior());
  EXPECT_EQ(label->GetText(),
            base::StrCat({entry->GetViewAccessibility().GetCachedName(),
                          u" (", ShortcutText(IDC_SELECT_TAB_1), u")"}));

  chrome::ExecuteCommand(browser(), IDC_SELECT_TAB_1);
  EXPECT_EQ(tab_model()->active_index(), 1);
  Unhover(entry);
  EXPECT_FALSE(entry->GetHoverPopupForTesting());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabHoverInteractiveUITest,
                       HoverPopupShowsLastTabShortcutOnlyForItsTarget) {
  for (int i = tab_model()->IndexOfFirstNonPinnedTab(); i < 9; ++i) {
    chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
    tab_model()->SetTabPinned(tab_model()->count() - 1, true);
  }
  auto* widget = browser_view()->GetWidget();
  gfx::Rect bounds = widget->GetWindowBoundsInScreen();
  bounds.set_height(900);
  widget->SetBounds(bounds);
  views::test::RunScheduledLayout(browser_view());
  ASSERT_GE(GetSidebarPinnedTabsView()->hosted_count(), 9);

  // The ninth entry is not the last tab, so Ctrl+9 would not select it.
  auto* entry = GetSidebarPinnedTabsView()->GetEntryForTesting(8);
  const auto* popup = Hover(entry);
  ASSERT_TRUE(popup);
  const auto* label = PopupLabel(popup);
  ASSERT_TRUE(label);
  EXPECT_EQ(label->GetText(), entry->GetViewAccessibility().GetCachedName());
  Unhover(entry);

  // With the trailing tab gone it is, and the popup says so.
  ASSERT_EQ(tab_model()->count(), 10);
  tab_model()->CloseWebContentsAt(9, TabCloseTypes::CLOSE_NONE);
  popup = Hover(entry);
  ASSERT_TRUE(popup);
  label = PopupLabel(popup);
  ASSERT_TRUE(label);
  EXPECT_EQ(label->GetText(),
            base::StrCat({entry->GetViewAccessibility().GetCachedName(),
                          u" (", ShortcutText(IDC_SELECT_LAST_TAB), u")"}));
}

// Growser: the separate control layer must use the same frame color as its host.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, SidebarBackgroundMatchesWindowFrame) {
  auto* sidebar = GetSidebarContainerView();
  auto* control = GetSidebarControlView();
  ASSERT_TRUE(sidebar->background());
  ASSERT_TRUE(control->background());
  const ui::ColorId expected = sidebar->GetWidget()->ShouldPaintAsActive()
                                  ? ui::kColorFrameActive
                                  : ui::kColorFrameInactive;
  EXPECT_EQ(ui::ColorVariant(expected), sidebar->background()->color());
  EXPECT_EQ(ui::ColorVariant(expected), control->background()->color());
}

}  // namespace sidebar
