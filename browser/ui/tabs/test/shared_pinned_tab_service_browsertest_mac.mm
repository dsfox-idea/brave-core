/* Copyright (c) 2024 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/tabs/test/shared_pinned_tab_service_browsertest.h"

#include <AppKit/AppKit.h>
#include <Carbon/Carbon.h>

#include "base/run_loop.h"
#include "base/test/run_until.h"
#include "brave/browser/ui/sidebar/sidebar_controller.h"
#include "brave/components/sidebar/browser/pref_names.h"
#include "brave/components/sidebar/browser/sidebar_service.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#import "chrome/browser/ui/views/frame/browser_native_widget_mac.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/test/base/interactive_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"

namespace {

bool PressCloseTabShortcut(BrowserWindowInterface* browser) {
  auto* browser_view =
      static_cast<BrowserView*>(BrowserWindow::FromBrowser(browser));

  // Make the window key so the "Close Tab" menu item is validated against it.
  if (!ui_test_utils::ShowAndFocusNativeWindow(
          browser_view->GetWidget()->GetNativeWindow())) {
    return false;
  }

  auto* ns_window =
      browser_view->GetWidget()->GetNativeWindow().GetNativeNSWindow();
  // Activation is async on Mac; otherwise Cmd+W can still reach browser().
  if (!base::test::RunUntil([&] { return [ns_window isKeyWindow]; })) {
    return false;
  }

  NSEvent* event = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                    location:NSMakePoint(0, 0)
                               modifierFlags:NSEventModifierFlagCommand
                                   timestamp:0
                                windowNumber:[ns_window windowNumber]
                                     context:nil
                                  characters:@"w"
                 charactersIgnoringModifiers:@"w"
                                   isARepeat:NO
                                     keyCode:kVK_ANSI_W];
  // Dispatch to the window directly instead of via -[NSApplication sendEvent:].
  // The latter falls through to the main menu when the window isn't key at that
  // instant, which runs Close Tab without `is_before_first_responder` and so
  // bypasses the guard under test.
  return [ns_window performKeyEquivalent:event];
}

}  // namespace

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CloseTabShortCutShouldBeDisabled) {
  auto* browser = CreateNewBrowser();
  browser->GetProfile()->GetPrefs()->SetBoolean(sidebar::kSidebarShowPinnedTabs,
                                                false);
  chrome::NewTab(browser, NewTabTypes::kNewTabCommand);

  auto* model = browser->GetTabStripModel();
  ASSERT_EQ(2, model->count());
  ASSERT_EQ(1, model->active_index());
  ASSERT_EQ(0, model->SetTabPinned(1, true));
  ASSERT_EQ(0, model->active_index());
  auto* controller = sidebar::SidebarController::From(browser);
  ASSERT_TRUE(controller);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return controller->pinned_tab_count_hosted_by_sidebar() == 0; }));
  const auto pinned_tab = model->GetActiveTab()->GetHandle();

  ASSERT_TRUE(PressCloseTabShortcut(browser));
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(2, model->count());
  EXPECT_EQ(pinned_tab, model->GetActiveTab()->GetHandle());
  ASSERT_TRUE(pinned_tab.Get());
  EXPECT_FALSE(pinned_tab.Get()->GetContents()->WasDiscarded());

  chrome::ExecuteCommand(browser, IDC_CLOSE_TAB);
  EXPECT_EQ(1, model->count());
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CommandWDiscardsSidebarPin) {
  auto* prefs = browser()->GetProfile()->GetPrefs();
  prefs->SetBoolean(sidebar::kSidebarShowPinnedTabs, true);
  constexpr auto show_always =
      sidebar::SidebarService::ShowSidebarOption::kShowAlways;
  prefs->SetInteger(sidebar::kSidebarShowOption, static_cast<int>(show_always));
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), https_server()->GetURL("/sidebar-pin"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));

  auto* model = browser()->GetTabStripModel();
  const auto pinned_tab = model->GetActiveTab()->GetHandle();
  const int pin_index = model->SetTabPinned(model->active_index(), true);
  ASSERT_GE(pin_index, 0);
  ASSERT_EQ(pin_index, model->active_index());
  auto* controller = sidebar::SidebarController::From(browser());
  ASSERT_TRUE(controller);
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  browser_view->DeprecatedLayoutImmediately();
  ASSERT_TRUE(base::test::RunUntil([&] {
    return pin_index < controller->pinned_tab_count_hosted_by_sidebar();
  }));
  ASSERT_FALSE(pinned_tab.Get()->GetContents()->WasDiscarded());
  const int tab_count = model->count();

  ASSERT_TRUE(PressCloseTabShortcut(browser()));
  ASSERT_TRUE(base::test::RunUntil([&] {
    auto* tab = pinned_tab.Get();
    return tab && tab->GetContents()->WasDiscarded();
  }));
  EXPECT_NE(pinned_tab, model->GetActiveTab()->GetHandle());
  EXPECT_TRUE(pinned_tab.Get()->IsPinned());
  EXPECT_EQ(tab_count, model->count());
  const int retained_pin_index = model->GetIndexOfTab(pinned_tab.Get());
  EXPECT_GE(retained_pin_index, 0);
  EXPECT_LT(retained_pin_index,
            controller->pinned_tab_count_hosted_by_sidebar());
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CommandWClosesAnIncognitoPinnedTab) {
  auto* private_browser = CreateIncognitoBrowser(browser()->GetProfile());
  ASSERT_TRUE(private_browser);
  // Use a tab-strip pin to isolate the Incognito sharing guard.
  private_browser->GetProfile()->GetPrefs()->SetBoolean(
      sidebar::kSidebarShowPinnedTabs, false);
  chrome::NewTab(private_browser, NewTabTypes::kNewTabCommand);
  auto* model = private_browser->tab_strip_model();
  ASSERT_EQ(2, model->count());
  model->SetTabPinned(model->active_index(), true);
  ASSERT_TRUE(model->IsTabPinned(model->active_index()));
  if (auto* controller = sidebar::SidebarController::From(private_browser)) {
    ASSERT_TRUE(base::test::RunUntil(
        [&] { return controller->pinned_tab_count_hosted_by_sidebar() == 0; }));
  }

  ASSERT_TRUE(PressCloseTabShortcut(private_browser));
  ASSERT_TRUE(base::test::RunUntil([&] { return model->count() == 1; }));
  EXPECT_EQ(0, model->IndexOfFirstNonPinnedTab());
}
