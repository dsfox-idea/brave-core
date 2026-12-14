/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <memory>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "base/strings/stringprintf.h"
#include "brave/components/growser_devtools/buildflags/buildflags.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/devtools/devtools_availability_checker.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/devtools/devtools_window_testing.h"
#include "chrome/browser/devtools/remote_debugging_server.h"
#include "chrome/browser/extensions/api/debugger/debugger_api.h"
#include "chrome/browser/extensions/extension_browsertest.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/renderer_context_menu/render_view_context_menu_test_util.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/ui_test_utils.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "extensions/browser/api_test_utils.h"
#include "extensions/common/extension.h"
#include "extensions/test/test_extension_dir.h"

// brave-core#120: the build people install has no DevTools window and no way
// in over the DevTools protocol but the debugging port or pipe on another
// --user-data-dir (#95 keeps those off the main profile); every developer
// build keeps all of it. Each test
// asserts what the build it runs in must do, so the release gate checks the
// closed doors and a developer build checks that the tests can see them open.

namespace {

constexpr bool kDevTools = BUILDFLAG(GROWSER_ENABLE_DEVTOOLS);

class GrowserNoDevToolsTest : public extensions::ExtensionBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    extensions::ExtensionBrowserTest::SetUpOnMainThread();
    ASSERT_TRUE(embedded_test_server()->Start());
    ASSERT_TRUE(ui_test_utils::NavigateToURL(
        browser(), embedded_test_server()->GetURL("/empty.html")));
  }

  content::WebContents* web_contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }
};

IN_PROC_BROWSER_TEST_F(GrowserNoDevToolsTest, CommandsFollowTheBuild) {
  for (int id : {IDC_DEV_TOOLS, IDC_DEV_TOOLS_CONSOLE, IDC_DEV_TOOLS_DEVICES,
                 IDC_DEV_TOOLS_INSPECT, IDC_DEV_TOOLS_TOGGLE}) {
    EXPECT_EQ(kDevTools, chrome::IsCommandEnabled(browser(), id))
        << "command " << id;
  }
}

// Opened directly, past the disabled commands: only the availability answer
// stands between this call and a DevTools window.
IN_PROC_BROWSER_TEST_F(GrowserNoDevToolsTest, WindowOpensOnlyWithDevTools) {
  DevToolsWindow::OpenDevToolsWindow(
      web_contents(), DevToolsOpenedByAction::kMainMenuOrMainShortcut);
  DevToolsWindow* window =
      DevToolsWindow::GetInstanceForInspectedWebContents(web_contents());
  EXPECT_EQ(kDevTools, window != nullptr);
  if (window) {
    DevToolsWindowTesting::CloseDevToolsWindowSync(window);
  }
}

IN_PROC_BROWSER_TEST_F(GrowserNoDevToolsTest, ContextMenuOffersInspect) {
  content::ContextMenuParams params;
  params.page_url = web_contents()->GetLastCommittedURL();
  TestRenderViewContextMenu menu(*web_contents()->GetPrimaryMainFrame(),
                                 params);
  menu.Init();
  EXPECT_EQ(kDevTools,
            menu.IsItemPresent(IDC_CONTENT_CONTEXT_INSPECTELEMENT));
}

// The window is closed by its own check, not by the availability policy,
// which would also hide every page from the debugging port that our release
// checks drive on a throwaway profile.
IN_PROC_BROWSER_TEST_F(GrowserNoDevToolsTest, ProtocolStillSeesPages) {
  EXPECT_TRUE(IsInspectionAllowed(profile(), web_contents()));
  EXPECT_EQ(kDevTools,
            DevToolsWindow::AllowDevToolsFor(profile(), web_contents()));
}

// chrome://inspect's approval mode is the one way in on the main profile.
// With no --remote-debugging-port or pipe, a server exists only for it; it
// listens only once the user switches it on, which this does not do.
IN_PROC_BROWSER_TEST_F(GrowserNoDevToolsTest, ApprovalModeOnlyWithDevTools) {
  const auto server =
      RemoteDebuggingServer::GetInstance(g_browser_process->local_state());
  EXPECT_EQ(kDevTools, server.has_value());
}

IN_PROC_BROWSER_TEST_F(GrowserNoDevToolsTest, ExtensionAttachesTheDebugger) {
  extensions::TestExtensionDir dir;
  dir.WriteManifest(R"({
    "name": "Growser no DevTools test",
    "version": "0.1",
    "manifest_version": 3,
    "permissions": ["debugger"]
  })");
  const extensions::Extension* extension = LoadExtension(dir.UnpackedPath());
  ASSERT_TRUE(extension);

  const std::string debuggee = base::StringPrintf(
      R"({"tabId": %d})",
      extensions::ExtensionTabUtil::GetTabId(web_contents()));
  auto attach = base::MakeRefCounted<extensions::DebuggerAttachFunction>();
  attach->set_extension(extension);
  const bool attached = extensions::api_test_utils::RunFunction(
      attach.get(), "[" + debuggee + R"(, "1.3"])", profile());
  EXPECT_EQ(kDevTools, attached) << attach->GetError();
  if (!attached) {
    EXPECT_EQ("The debugger is not available in this build.",
              attach->GetError());
    return;
  }
  auto detach = base::MakeRefCounted<extensions::DebuggerDetachFunction>();
  detach->set_extension(extension);
  EXPECT_TRUE(extensions::api_test_utils::RunFunction(
      detach.get(), "[" + debuggee + "]", profile()))
      << detach->GetError();
}

}  // namespace
