/* Copyright (c) 2024 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/tabs/test/shared_pinned_tab_service_browsertest.h"

#include <AppKit/AppKit.h>
#include <Carbon/Carbon.h>

#include "base/test/run_until.h"
#include "brave/components/sidebar/browser/pref_names.h"  // Growser-gh12
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/profiles/profile.h"  // Growser-gh12
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/toasts/toast_features.h"
#import "chrome/browser/ui/views/frame/browser_native_widget_mac.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/test/base/interactive_test_utils.h"
#include "components/prefs/pref_service.h"  // Growser-gh12

// Growser-gh12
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

  // When Command + w is pressed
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

// Growser-gh12
IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CloseTabShortCutShouldBeDisabled) {
  auto* browser = CreateNewBrowser();
  // Test shared pin behavior separately from sidebar pins, which are discarded
  // and kept in the tab strip by the Close Tab command.
  browser->GetProfile()->GetPrefs()->SetBoolean(
      sidebar::kSidebarShowPinnedTabs, false);
  chrome::NewTab(browser, NewTabTypes::kNewTabCommand);

  EXPECT_EQ(browser->tab_strip_model()->count(), 2);
  EXPECT_EQ(browser->tab_strip_model()->active_index(), 1);

  EXPECT_EQ(browser->tab_strip_model()->SetTabPinned(1, true), 0);
  EXPECT_EQ(browser->tab_strip_model()->active_index(), 0);

  const int original_browser_tab_count = browser->tab_strip_model()->count();
  ASSERT_TRUE(PressCloseTabShortcut(browser));

  // Then the tab should not be closed.
  EXPECT_EQ(browser->tab_strip_model()->count(), 2);
  EXPECT_EQ(browser->tab_strip_model()->count(), original_browser_tab_count);

  // When other ways to close the tab are tried
  chrome::ExecuteCommand(browser, IDC_CLOSE_TAB);

  // Then tab should be closed
  EXPECT_EQ(browser->tab_strip_model()->count(), 1);
}

// Growser-gh12
IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CommandWClosesAnIncognitoPinnedTab) {
  auto* private_browser = CreateIncognitoBrowser(browser()->GetProfile());
  ASSERT_TRUE(private_browser);
  chrome::NewTab(private_browser, NewTabTypes::kNewTabCommand);
  auto* model = private_browser->tab_strip_model();
  ASSERT_EQ(2, model->count());
  model->SetTabPinned(model->active_index(), true);
  ASSERT_TRUE(model->IsTabPinned(model->active_index()));

  ASSERT_TRUE(PressCloseTabShortcut(private_browser));
  ASSERT_TRUE(base::test::RunUntil([&] { return model->count() == 1; }));
  EXPECT_EQ(0, model->IndexOfFirstNonPinnedTab());
}
