/* Copyright (c) 2024 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/tabs/test/shared_pinned_tab_service_browsertest.h"

#include <AppKit/AppKit.h>
#include <Carbon/Carbon.h>

#include "base/test/run_until.h"
#include "brave/browser/ui/tabs/shared_pinned_tab_service.h"  // Growser-gh77
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/toasts/toast_features.h"
#import "chrome/browser/ui/views/frame/browser_native_widget_mac.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/test/base/interactive_test_utils.h"
#include "content/public/browser/web_contents.h"  // Growser-gh77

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
  // instant, which runs Close Tab on whichever window is key then.
  return [ns_window performKeyEquivalent:event];
}

}  // namespace

// Growser-gh77: Command-W on a shared pin unloads it and keeps the pin.
IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CommandWUnloadsASharedPin) {
  auto* browser = CreateNewBrowser();
  chrome::NewTab(browser, NewTabTypes::kNewTabCommand);
  auto* model = browser->tab_strip_model();

  EXPECT_EQ(model->count(), 2);
  EXPECT_EQ(model->active_index(), 1);

  EXPECT_EQ(model->SetTabPinned(1, true), 0);
  EXPECT_EQ(model->active_index(), 0);

  ASSERT_TRUE(PressCloseTabShortcut(browser));

  // The pin is unloaded in place: still pinned, still there, and the live
  // page behind it is discarded.
  ASSERT_TRUE(base::test::RunUntil([&] {
    return brave_tabs::ResolveSharedPinnedTab(model->GetWebContentsAt(0))
        ->WasDiscarded();
  }));
  EXPECT_EQ(model->count(), 2);
  EXPECT_TRUE(model->IsTabPinned(0));
  EXPECT_EQ(model->active_index(), 1);
}

// Growser-gh77: Incognito pins are window-local, and Command-W unloads them
// like any other pin.
IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CommandWUnloadsAnIncognitoPinnedTab) {
  auto* private_browser = CreateIncognitoBrowser(browser()->GetProfile());
  ASSERT_TRUE(private_browser);
  chrome::NewTab(private_browser, NewTabTypes::kNewTabCommand);
  auto* model = private_browser->tab_strip_model();
  ASSERT_EQ(2, model->count());
  model->SetTabPinned(model->active_index(), true);
  ASSERT_TRUE(model->IsTabPinned(0));
  ASSERT_EQ(0, model->active_index());

  ASSERT_TRUE(PressCloseTabShortcut(private_browser));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return model->GetWebContentsAt(0)->WasDiscarded(); }));
  EXPECT_EQ(2, model->count());
  EXPECT_EQ(1, model->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(1, model->active_index());
}
