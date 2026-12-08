/* Copyright (c) 2023 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/tabs/shared_pinned_tab_service.h"

#include <algorithm>
#include <memory>

#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "base/test/scoped_feature_list.h"
#include "brave/browser/ui/browser_commands.h"
#include "brave/browser/ui/sidebar/sidebar_controller.h"
#include "brave/browser/ui/sidebar/sidebar_pinned_tab_data.h"
#include "brave/browser/ui/tabs/brave_tab_prefs.h"
#include "brave/browser/ui/tabs/test/shared_pinned_tab_service_browsertest.h"
#include "brave/components/sidebar/browser/pref_names.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_web_contents_delegate/browser_web_contents_delegate.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/features.h"
#include "chrome/browser/ui/tabs/pinned_tab_codec.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/toasts/toast_features.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/test/base/platform_browser_test.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/dns/mock_host_resolver.h"
#include "ui/base/accelerators/accelerator.h"

SharedPinnedTabServiceBrowserTest::SharedPinnedTabServiceBrowserTest()
    : feature_list_(tabs::kBraveSharedPinnedTabs) {}

SharedPinnedTabServiceBrowserTest::~SharedPinnedTabServiceBrowserTest() =
    default;

BrowserWindowInterface* SharedPinnedTabServiceBrowserTest::CreateNewBrowser() {
  auto* new_browser =
      chrome::OpenEmptyWindow(browser()->GetProfile(),
                              /*should_trigger_session_restore= */ false);
  browsers_.push_back(new_browser->GetWeakPtr());
  return new_browser;
}

SharedPinnedTabService* SharedPinnedTabServiceBrowserTest::GetForBrowser(
    BrowserWindowInterface* browser) {
  return SharedPinnedTabServiceFactory::GetForProfile(browser->GetProfile());
}

void SharedPinnedTabServiceBrowserTest::WaitUntil(
    base::RepeatingCallback<bool()> condition) {
  if (condition.Run()) {
    return;
  }

  base::RepeatingTimer scheduler;
  scheduler.Start(FROM_HERE, base::Milliseconds(100),
                  base::BindLambdaForTesting([this, &condition] {
                    if (condition.Run()) {
                      run_loop_->Quit();
                    }
                  }));
  Run();
}

void SharedPinnedTabServiceBrowserTest::Run() {
  run_loop_ = std::make_unique<base::RunLoop>();
  run_loop_->Run();
}

// InProcessBrowserTest:
void SharedPinnedTabServiceBrowserTest::TearDownOnMainThread() {
  for (auto& browser : browsers_) {
    if (browser) {
      BrowserWindow::FromBrowser(browser.get())->Close();
    }
  }

  WaitUntil(base::BindLambdaForTesting([&]() {
    return std::ranges::none_of(browsers_, [](const auto& b) { return !!b; });
  }));

  InProcessBrowserTest::TearDownOnMainThread();
}

void SharedPinnedTabServiceBrowserTest::SetUpOnMainThread() {
  PlatformBrowserTest::SetUpOnMainThread();

  host_resolver()->AddRule("*", "127.0.0.1");
  mock_cert_verifier_.mock_cert_verifier()->set_default_result(net::OK);

  https_server_ = std::make_unique<net::EmbeddedTestServer>(
      net::test_server::EmbeddedTestServer::TYPE_HTTPS);
  https_server_->RegisterRequestHandler(base::BindLambdaForTesting(
      [](const net::test_server::HttpRequest& request)
          -> std::unique_ptr<net::test_server::HttpResponse> {
        auto response = std::make_unique<net::test_server::BasicHttpResponse>();
        response->set_code(net::HTTP_OK);
        response->set_content(R"html(
        <html>
          <body>
            Hello World!
          </body>
        </html>
        )html");
        response->set_content_type("text/html; charset=utf-8");
        return response;
      }));
  ASSERT_TRUE(https_server_->Start());

  browser()->GetProfile()->GetPrefs()->SetBoolean(brave_tabs::kSharedPinnedTab,
                                                  true);
}

void SharedPinnedTabServiceBrowserTest::SetUpCommandLine(
    base::CommandLine* command_line) {
  PlatformBrowserTest::SetUpCommandLine(command_line);
  mock_cert_verifier_.SetUpCommandLine(command_line);
}

void SharedPinnedTabServiceBrowserTest::SetUpInProcessBrowserTestFixture() {
  PlatformBrowserTest::SetUpInProcessBrowserTestFixture();
  mock_cert_verifier_.SetUpInProcessBrowserTestFixture();
}

void SharedPinnedTabServiceBrowserTest::TearDownInProcessBrowserTestFixture() {
  mock_cert_verifier_.TearDownInProcessBrowserTestFixture();
  PlatformBrowserTest::TearDownInProcessBrowserTestFixture();
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       IncognitoPinsStayInTheirWindow) {
  auto* first = CreateIncognitoBrowser(browser()->GetProfile());
  auto* second = CreateIncognitoBrowser(browser()->GetProfile());
  ASSERT_TRUE(first);
  ASSERT_TRUE(second);
  ASSERT_EQ(first->GetProfile(), second->GetProfile());
  ASSERT_TRUE(first->GetProfile()->GetPrefs()->GetBoolean(
      brave_tabs::kSharedPinnedTab));
  ASSERT_EQ(0, first->tab_strip_model()->IndexOfFirstNonPinnedTab());
  ASSERT_EQ(0, second->tab_strip_model()->IndexOfFirstNonPinnedTab());

  chrome::NewTab(first, NewTabTypes::kNewTabCommand);
  auto* first_model = first->tab_strip_model();
  auto* contents = first_model->GetActiveWebContents();
  ASSERT_TRUE(contents);
  first_model->SetTabPinned(first_model->active_index(), true);
  EXPECT_EQ(1, first_model->IndexOfFirstNonPinnedTab());
  EXPECT_FALSE(GetForBrowser(first)->IsSharedContents(contents));
  EXPECT_EQ(0, second->tab_strip_model()->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(0, browser()->tab_strip_model()->IndexOfFirstNonPinnedTab());

  BrowserWindow::FromBrowser(second)->Activate();
  EXPECT_EQ(contents, first_model->GetWebContentsAt(0));
  EXPECT_EQ(0, second->tab_strip_model()->IndexOfFirstNonPinnedTab());
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest, PinAndUnpinTabs) {
  // Precondition
  auto* browser_1 = browser();
  auto* tab_strip_model_1 = browser_1->tab_strip_model();
  ASSERT_EQ(1, tab_strip_model_1->count());
  ASSERT_FALSE(tab_strip_model_1->IsTabPinned(0));

  auto* browser_2 = CreateNewBrowser();
  auto* tab_strip_model_2 = browser_2->tab_strip_model();
  ASSERT_EQ(1, tab_strip_model_2->count());
  ASSERT_FALSE(tab_strip_model_2->IsTabPinned(0));

  auto* shared_pinned_tab_service = GetForBrowser(browser_1);
  ASSERT_TRUE(shared_pinned_tab_service);

  // Test: set a tab pinned and see if it's synchronized
  tab_strip_model_1->SetTabPinned(0, /* pinned= */ true);
  EXPECT_TRUE(tab_strip_model_1->IsTabPinned(0));
  EXPECT_TRUE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_1->GetWebContentsAt(0)));
  EXPECT_FALSE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_1->GetWebContentsAt(0)));

  EXPECT_EQ(2, tab_strip_model_2->count());
  EXPECT_TRUE(tab_strip_model_2->IsTabPinned(0));
  EXPECT_FALSE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_2->GetWebContentsAt(0)));
  EXPECT_TRUE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_2->GetWebContentsAt(0)));

  // Test: Unpin the tab and see if it's synchronized
  BrowserWindow::FromBrowser(browser_1)->Show();
  tab_strip_model_1->SetTabPinned(0, /* pinned= */ false);
  EXPECT_FALSE(tab_strip_model_1->IsTabPinned(0));
  WaitUntil(base::BindLambdaForTesting([&]() {
    return shared_pinned_tab_service->IsSharedContents(
        tab_strip_model_1->GetWebContentsAt(0));
  }));
  EXPECT_FALSE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_1->GetWebContentsAt(0)));

  WaitUntil(base::BindLambdaForTesting(
      [&]() { return tab_strip_model_2->count() == 1; }));

  EXPECT_FALSE(tab_strip_model_2->IsTabPinned(0));
  EXPECT_FALSE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_2->GetWebContentsAt(0)));
  EXPECT_FALSE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_2->GetWebContentsAt(0)));
}

class SharedPinnedTreeTabServiceBrowserTest
    : public SharedPinnedTabServiceBrowserTest {
 public:
  SharedPinnedTreeTabServiceBrowserTest() {
    tree_feature_list_.InitAndEnableFeature(tabs::kBraveTreeTab);
  }

 private:
  base::test::ScopedFeatureList tree_feature_list_;
};

IN_PROC_BROWSER_TEST_F(SharedPinnedTreeTabServiceBrowserTest,
                       UnpinSharedTabViaContextMenu_KeepsTabAndRemovesDummy) {
  auto* prefs = browser()->GetProfile()->GetPrefs();
  prefs->SetBoolean(brave_tabs::kVerticalTabsEnabled, true);
  prefs->SetBoolean(brave_tabs::kTreeTabsEnabled, true);

  auto* model = browser()->tab_strip_model();
  auto* other_model = CreateNewBrowser()->GetTabStripModel();
  auto* contents = model->GetWebContentsAt(0);
  auto* service = GetForBrowser(browser());

  // Don't Show() browser() here. On Linux its activation completes late, after
  // a deactivation caused by the other window, so OnBrowserActivated() can run
  // between the unpin below and the service's posted OnTabUnpinned().
  // SynchronizeNewBrowser() then treats the unpinned browser as out of sync and
  // inserts a new dummy tab at index 0.
  model->SetTabPinned(0, true);
  ASSERT_TRUE(service->IsSharedContents(contents));
  ASSERT_EQ(2, other_model->count());

  // The context-menu command moves the tab through a detached tree node.
  model->ExecuteContextMenuCommand(0, TabStripModel::CommandTogglePinned);
  EXPECT_EQ(contents, model->GetWebContentsAt(0));
  EXPECT_FALSE(model->IsTabPinned(0));

  ASSERT_TRUE(
      base::test::RunUntil([&]() { return other_model->count() == 1; }));
  EXPECT_EQ(contents, model->GetWebContentsAt(0));
  EXPECT_FALSE(service->IsSharedContents(contents));
  EXPECT_FALSE(service->IsDummyContents(contents));
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest, ActivatePinnedTab) {
  // Precondition
  auto* browser_1 = browser();
  auto* tab_strip_model_1 = browser_1->tab_strip_model();

  auto* browser_2 = CreateNewBrowser();
  auto* tab_strip_model_2 = browser_2->tab_strip_model();

  auto* shared_pinned_tab_service = GetForBrowser(browser_1);
  ASSERT_TRUE(shared_pinned_tab_service);

  tab_strip_model_1->SetTabPinned(0, /* pinned= */ true);
  ASSERT_TRUE(tab_strip_model_1->IsTabPinned(0));
  ASSERT_TRUE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_1->GetWebContentsAt(0)));
  ASSERT_FALSE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_1->GetWebContentsAt(0)));

  ASSERT_TRUE(tab_strip_model_2->IsTabPinned(0));
  ASSERT_FALSE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_2->GetWebContentsAt(0)));
  ASSERT_TRUE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_2->GetWebContentsAt(0)));

  // Test: Activating a pinned tab in other browser(2) should bring the contents
  // from the browser(1).
  BrowserWindow::FromBrowser(browser_2)->Show();
  ui::ListSelectionModel selection;
  selection.set_active(0);
  selection.SetSelectedIndex(0);
  tab_strip_model_2->SetSelectionFromModel(selection);

  WaitUntil(base::BindLambdaForTesting([&]() {
    return shared_pinned_tab_service->IsSharedContents(
        tab_strip_model_2->GetWebContentsAt(0));
  }));
  EXPECT_FALSE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_2->GetWebContentsAt(0)));

  EXPECT_FALSE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_1->GetWebContentsAt(0)));
  EXPECT_TRUE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_1->GetWebContentsAt(0)));
}

// Growser-gh15
IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       MovingSharedPinPreservesEditedMetadata) {
  auto* source_model = browser()->tab_strip_model();
  auto* contents = source_model->GetActiveWebContents();
  const GURL original_home = https_server()->GetURL("a.com", "/original");
  const GURL edited_home = https_server()->GetURL("a.com", "/edited");
  ASSERT_TRUE(content::NavigateToURL(contents, original_home));
  source_model->SetTabPinned(0, true);

  auto* other_browser = CreateNewBrowser();
  auto* other_model = other_browser->tab_strip_model();
  ASSERT_TRUE(base::test::RunUntil([&] { return other_model->IsTabPinned(0); }));
  auto* placeholder = other_model->GetWebContentsAt(0);
  ASSERT_NE(contents, placeholder);
  ASSERT_EQ(contents, brave_tabs::ResolveSharedPinnedTab(placeholder));
  // The receiving window can have stale metadata from before the live edit.
  sidebar::SetPinnedTabHomeURL(placeholder, original_home);
  sidebar::EditSidebarPin(browser(), contents, u"Renamed pin", edited_home, {});
  ASSERT_TRUE(content::WaitForLoadStop(contents));

  BrowserWindow::FromBrowser(other_browser)->Show();
  ui::ListSelectionModel selection;
  selection.set_active(0);
  selection.SetSelectedIndex(0);
  other_model->SetSelectionFromModel(selection);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return other_model->GetWebContentsAt(0) == contents; }));

  const auto* home = sidebar::GetPinnedTabHomeURL(contents);
  ASSERT_TRUE(home);
  EXPECT_EQ(edited_home, *home);
  const auto* label = sidebar::GetPinnedTabLabel(contents);
  ASSERT_TRUE(label);
  EXPECT_EQ(u"Renamed pin", *label);
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       MovesPlayingVideoBackToOriginalWindow) {
  embedded_test_server()->ServeFilesFromSourceDirectory(
      base::FilePath(FILE_PATH_LITERAL("content/test/data")));
  ASSERT_TRUE(embedded_test_server()->Start());

  auto* first = browser();
  auto* first_model = first->GetTabStripModel();
  auto* contents = first_model->GetActiveWebContents();
  ASSERT_TRUE(content::NavigateToURL(
      contents,
      embedded_test_server()->GetURL("/media/session/media-session.html")));
  first_model->SetTabPinned(first_model->active_index(), true);
  ASSERT_TRUE(content::ExecJs(
      contents, "document.getElementById('long-video-loop').play();"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return contents->GetCurrentlyPlayingVideoCount() > 0; }));

  auto* second = CreateNewBrowser();
  auto* second_model = second->GetTabStripModel();
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return second_model->IndexOfFirstNonPinnedTab() == 1; }));
  BrowserWindow::FromBrowser(second)->Activate();
  second_model->ActivateTabAt(0);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return second_model->GetActiveWebContents() == contents; }));
  ASSERT_GT(contents->GetCurrentlyPlayingVideoCount(), 0);

  BrowserWindow::FromBrowser(first)->Activate();
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return first_model->GetActiveWebContents() == contents; }));
  ASSERT_GT(contents->GetCurrentlyPlayingVideoCount(), 0);

  ASSERT_TRUE(content::ExecJs(
      contents, "document.getElementById('long-video-loop').pause();"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return contents->GetCurrentlyPlayingVideoCount() == 0; }));
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest, NewBrowser) {
  // Precondition
  auto* browser_1 = browser();
  auto* tab_strip_model_1 = browser_1->tab_strip_model();
  tab_strip_model_1->SetTabPinned(0, /* pinned= */ true);
  auto* shared_pinned_tab_service = GetForBrowser(browser_1);
  ASSERT_TRUE(shared_pinned_tab_service);
  ASSERT_TRUE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_1->GetWebContentsAt(0)));

  // Test: Creates a new browser while there are tabs already pinned. The new
  // browser should have pinned tabs.
  auto* browser_2 = CreateNewBrowser();
  auto* tab_strip_model_2 = browser_2->tab_strip_model();
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return tab_strip_model_2->count() > 1; }));
  EXPECT_TRUE(tab_strip_model_2->IsTabPinned(0));

  EXPECT_TRUE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_2->GetWebContentsAt(0)));
  EXPECT_FALSE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_2->GetWebContentsAt(0)));
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       SameUrlPinsInDifferentPartitionsRemainDistinct) {
  auto* model_a = browser()->tab_strip_model();
  const GURL url = https_server()->GetURL("a.com", "/");
  auto* contents_a = model_a->GetActiveWebContents();
  ASSERT_TRUE(content::NavigateToURL(contents_a, url));
  model_a->SetTabPinned(0, true);

  auto* other_browser = CreateNewBrowser();
  auto* model_b = other_browser->GetTabStripModel();
  ASSERT_TRUE(base::test::RunUntil([&] { return model_b->IsTabPinned(0); }));

  auto* profile = other_browser->GetProfile();
  auto config = content::StoragePartitionConfig::Create(
      profile, "shared-pinned-tab-test", "partition-b", /*in_memory=*/true);
  auto site = content::SiteInstance::CreateForFixedStoragePartition(
      profile, url, config);
  auto contents = content::WebContents::Create({profile, site});
  auto* contents_b = contents.get();
  model_b->InsertWebContentsAt(model_b->count(), std::move(contents),
                               ADD_ACTIVE);
  ASSERT_TRUE(content::NavigateToURL(contents_b, url));
  contents = model_b->DetachWebContentsAtForInsertion(
      model_b->GetIndexOfWebContents(contents_b));
  model_b->InsertWebContentsAt(0, std::move(contents),
                               ADD_PINNED | ADD_FORCE_INDEX);

  auto* service = GetForBrowser(browser());
  ASSERT_TRUE(service);
  EXPECT_TRUE(service->IsSharedContents(contents_b));
  EXPECT_FALSE(service->IsDummyContents(contents_b));
  EXPECT_EQ(2, model_a->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(2, model_b->IndexOfFirstNonPinnedTab());

  PinnedTabCodec::WritePinnedTabs(profile);
  const auto saved = PinnedTabCodec::ReadPinnedTabs(profile);
  ASSERT_EQ(2u, saved.size());
  EXPECT_EQ(url, saved.front().url);
  EXPECT_EQ(url, saved.back().url);

  auto replacement = content::WebContents::Create({profile, site});
  auto* fresh = replacement.get();
  model_b->DiscardWebContents(contents_b, std::move(replacement)).reset();

  EXPECT_TRUE(service->IsSharedContents(fresh));
  auto* placeholder =
      model_a->GetWebContentsAt(model_b->GetIndexOfWebContents(fresh));
  EXPECT_TRUE(service->IsDummyContents(placeholder));
  EXPECT_EQ(fresh, brave_tabs::ResolveSharedPinnedTab(placeholder));
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest, SynchronizeURL) {
  // Given that there're multiple windows with shared pinned tabs
  auto* browser_1 = browser();
  auto* tab_strip_model_1 = browser_1->tab_strip_model();
  tab_strip_model_1->SetTabPinned(0, /* pinned= */ true);
  auto* shared_pinned_tab_service = GetForBrowser(browser_1);
  ASSERT_TRUE(shared_pinned_tab_service);
  ASSERT_TRUE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_1->GetWebContentsAt(0)));

  // When new window is open,
  auto* browser_2 = CreateNewBrowser();
  auto* tab_strip_model_2 = browser_2->tab_strip_model();
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return tab_strip_model_2->count() > 1; }));
  ASSERT_TRUE(tab_strip_model_2->IsTabPinned(0));

  // Then a dummy pinned tab in the window should have the same URL as the
  // shared pinned tab.
  EXPECT_EQ(tab_strip_model_1->GetWebContentsAt(0)->GetVisibleURL(),
            tab_strip_model_2->GetWebContentsAt(0)
                ->GetController()
                .GetVisibleEntry()
                ->GetVirtualURL());

  // When navigate to other sites,
  GURL url = https_server()->GetURL("www.example.com", "/index.html");

  ASSERT_TRUE(
      content::NavigateToURL(tab_strip_model_1->GetWebContentsAt(0), url));
  ASSERT_EQ(url, tab_strip_model_1->GetWebContentsAt(0)->GetVisibleURL());

  // Then dummy contents' URL should be synchronized.
  EXPECT_EQ(tab_strip_model_1->GetWebContentsAt(0)->GetVisibleURL(),
            tab_strip_model_2->GetWebContentsAt(0)
                ->GetController()
                .GetVisibleEntry()
                ->GetVirtualURL());
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       SynchronizeBlockedState) {
  // Given that there're multiple windows with shared pinned tabs
  auto* browser_1 = browser();
  auto* tab_strip_model_1 = browser_1->tab_strip_model();
  tab_strip_model_1->SetTabPinned(0, /* pinned= */ true);
  auto* shared_pinned_tab_service = GetForBrowser(browser_1);
  ASSERT_TRUE(shared_pinned_tab_service);

  auto* browser_2 = CreateNewBrowser();
  auto* tab_strip_model_2 = browser_2->tab_strip_model();
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return tab_strip_model_2->count() > 1; }));
  ASSERT_TRUE(tab_strip_model_2->IsTabPinned(0));
  auto* dummy_contents = tab_strip_model_2->GetWebContentsAt(0);
  ASSERT_TRUE(shared_pinned_tab_service->IsDummyContents(dummy_contents));
  EXPECT_FALSE(
      shared_pinned_tab_service->GetTabDataForDummyContents(0, dummy_contents)
          ->blocked);

  // When the shared pinned tab gets blocked, e.g. by a modal dialog,
  tab_strip_model_1->SetTabBlocked(0, /* blocked= */ true);

  // Then the dummy pinned tab should reflect it, so it shows the attention
  // icon.
  EXPECT_TRUE(
      shared_pinned_tab_service->GetTabDataForDummyContents(0, dummy_contents)
          ->blocked);

  // When the shared pinned tab gets unblocked,
  tab_strip_model_1->SetTabBlocked(0, /* blocked= */ false);

  // Then the dummy pinned tab should reflect it too.
  EXPECT_FALSE(
      shared_pinned_tab_service->GetTabDataForDummyContents(0, dummy_contents)
          ->blocked);
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CloseWindowWhenAllTabsAreSharedPinnedTabs) {
  // Given that there're multiple windows with shared pinned tabs
  auto* browser_1 = browser();
  auto* tab_strip_model_1 = browser_1->tab_strip_model();
  tab_strip_model_1->SetTabPinned(0, /* pinned= */ true);
  auto* browser_2 = CreateNewBrowser();

  // When all unpinned tabs are closed in a window,
  while (browser_2->tab_strip_model()->count() >
         browser_2->tab_strip_model()->IndexOfFirstNonPinnedTab()) {
    browser_2->tab_strip_model()->CloseWebContentsAt(
        browser_2->tab_strip_model()->count() - 1, /*close_types*/ 0);
  }

  // Then the window should be closed
  WaitUntil(base::BindRepeating(
      []() { return GlobalBrowserCollection::GetInstance()->GetSize() == 1; }));
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest, PreferenceChanged) {
  // Given that there're multiple windows with shared pinned tabs
  auto* browser_1 = browser();
  auto* tab_strip_model_1 = browser_1->tab_strip_model();
  tab_strip_model_1->SetTabPinned(0, /* pinned= */ true);
  chrome::AddTabAt(browser_1, GURL(), /*index*/ -1, /*foreground*/ true);

  auto* browser_2 = CreateNewBrowser();
  browser_2->tab_strip_model()->SetTabPinned(1, true);
  chrome::AddTabAt(browser_2, GURL(), /*index*/ -1, /*foreground*/ true);

  ASSERT_EQ(3, browser_1->tab_strip_model()->count());
  ASSERT_TRUE(browser_1->tab_strip_model()->IsTabPinned(0));
  ASSERT_TRUE(browser_1->tab_strip_model()->IsTabPinned(1));

  ASSERT_EQ(3, browser_2->tab_strip_model()->count());
  ASSERT_TRUE(browser_2->tab_strip_model()->IsTabPinned(0));
  ASSERT_TRUE(browser_2->tab_strip_model()->IsTabPinned(1));

  // When disabling the shared pinned tab preference
  browser_1->GetProfile()->GetPrefs()->SetBoolean(brave_tabs::kSharedPinnedTab,
                                                  false);

  // Then all dummy contents should be gone.
  EXPECT_EQ(2, browser_1->tab_strip_model()->count());
  EXPECT_TRUE(browser_1->tab_strip_model()->IsTabPinned(0));
  EXPECT_FALSE(browser_1->tab_strip_model()->IsTabPinned(1));

  EXPECT_EQ(2, browser_2->tab_strip_model()->count());
  EXPECT_TRUE(browser_2->tab_strip_model()->IsTabPinned(0));
  EXPECT_FALSE(browser_2->tab_strip_model()->IsTabPinned(1));

  // When enabling the shared pinned tab preference
  browser_1->GetProfile()->GetPrefs()->SetBoolean(brave_tabs::kSharedPinnedTab,
                                                  true);

  // All pinned tabs should be synchronized
  EXPECT_EQ(3, browser_1->tab_strip_model()->count());
  EXPECT_TRUE(browser_1->tab_strip_model()->IsTabPinned(0));
  EXPECT_TRUE(browser_1->tab_strip_model()->IsTabPinned(1));

  EXPECT_EQ(3, browser_2->tab_strip_model()->count());
  EXPECT_TRUE(browser_2->tab_strip_model()->IsTabPinned(0));
  EXPECT_TRUE(browser_2->tab_strip_model()->IsTabPinned(1));
}

#if !BUILDFLAG(IS_MAC)
IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest, BringAllTabs) {
  // Given that there're multiple windows with shared pinned tabs
  auto* browser_1 = browser();
  auto* tab_strip_model_1 = browser_1->tab_strip_model();
  tab_strip_model_1->SetTabPinned(0, /* pinned= */ true);
  auto* shared_pinned_tab_service = GetForBrowser(browser_1);
  ASSERT_TRUE(shared_pinned_tab_service);
  ASSERT_TRUE(shared_pinned_tab_service->IsSharedContents(
      tab_strip_model_1->GetWebContentsAt(0)));

  auto* browser_2 = CreateNewBrowser();
  auto* tab_strip_model_2 = browser_2->tab_strip_model();
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return tab_strip_model_2->count() > 1; }));
  ASSERT_TRUE(tab_strip_model_2->IsTabPinned(0));
  BrowserWebContentsDelegate::From(browser_2)->ActivateContents(
      tab_strip_model_2->GetWebContentsAt(0));
  BrowserWindow::FromBrowser(browser_2)->Show();
  WaitUntil(base::BindLambdaForTesting([&]() {
    return shared_pinned_tab_service->IsSharedContents(
        tab_strip_model_2->GetWebContentsAt(0));
  }));
  ASSERT_TRUE(shared_pinned_tab_service->IsDummyContents(
      tab_strip_model_1->GetWebContentsAt(0)));

  // When running "Bring all tabs to this window".
  brave::BringAllTabs(browser_1);

  // Then only the target browser should be left with shared contents.
  WaitUntil(base::BindLambdaForTesting([&]() {
    return GlobalBrowserCollection::GetInstance()->GetSize() == 1u;
  }));
  BrowserWindow::FromBrowser(browser_1)->Show();
  WaitUntil(base::BindLambdaForTesting([&]() {
    return shared_pinned_tab_service->IsSharedContents(
        tab_strip_model_1->GetWebContentsAt(0));
  }));
}

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CloseTabShortCutShouldBeDisabled) {
  // Growser-gh15: this tests the tab-strip shortcut. Closing a sidebar pin
  // intentionally suspends it in place.
  browser()->GetProfile()->GetPrefs()->SetBoolean(sidebar::kSidebarShowPinnedTabs,
                                                 false);
  auto* browser = CreateNewBrowser();
  chrome::NewTab(browser, NewTabTypes::kNewTabCommand);

  EXPECT_EQ(browser->tab_strip_model()->count(), 2);
  EXPECT_EQ(browser->tab_strip_model()->active_index(), 1);

  EXPECT_EQ(browser->tab_strip_model()->SetTabPinned(1, true), 0);
  EXPECT_EQ(browser->tab_strip_model()->active_index(), 0);

  auto* browser_view =
      static_cast<BrowserView*>(BrowserWindow::FromBrowser(browser));

  // When Command + w is pressed
  browser_view->AcceleratorPressed(
      ui::Accelerator(ui::VKEY_W, ui::EF_CONTROL_DOWN));

  // Then the tab should not be closed.
  EXPECT_EQ(browser->tab_strip_model()->count(), 2);

  // When other ways to close the tab are tried
  chrome::ExecuteCommand(browser, IDC_CLOSE_TAB);

  // Then tab should be closed
  EXPECT_EQ(browser->tab_strip_model()->count(), 1);
}
#endif  // !BUILDFLAG(IS_MAC)

IN_PROC_BROWSER_TEST_F(SharedPinnedTabServiceBrowserTest,
                       CloseShortcutProtectsSelectedTabStripPin) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(
      sidebar::kSidebarShowPinnedTabs, true);
  auto* model = browser()->GetTabStripModel();
  chrome::NewTab(browser(), NewTabTypes::kNewTabCommand);
  ASSERT_TRUE(content::NavigateToURL(model->GetActiveWebContents(),
                                     https_server()->GetURL("/sidebar-pin")));
  const int sidebar_index = model->SetTabPinned(model->active_index(), true);
  const auto sidebar_pin = model->GetActiveTab()->GetHandle();
  chrome::NewTab(browser(), NewTabTypes::kNewTabCommand);
  const int strip_index = model->SetTabPinned(model->active_index(), true);
  const auto strip_pin = model->GetActiveTab()->GetHandle();
  ASSERT_EQ(sidebar_index + 1, strip_index);

  model->ExtendSelectionTo(sidebar_index);
  ASSERT_EQ(sidebar_index, model->active_index());
  ASSERT_TRUE(model->selection_model().IsSelected(strip_pin.Get()));

  // Model a sidebar with room for the first pin but not the next one.
  auto* controller = sidebar::SidebarController::From(browser());
  ASSERT_TRUE(controller);
  controller->SetPinnedTabCountHostedBySidebar(strip_index);
  EXPECT_FALSE(
      sidebar::CanCloseSidebarPinWithShortcut(browser(), sidebar_pin.Get()));

#if !BUILDFLAG(IS_MAC)
  auto* view = BrowserView::GetBrowserViewForBrowser(browser());
  const ui::Accelerator close_tab(ui::VKEY_W, ui::EF_PLATFORM_ACCELERATOR);
  const int tab_count = model->count();
  EXPECT_TRUE(view->AcceleratorPressed(close_tab));
  base::RunLoop().RunUntilIdle();
  ASSERT_TRUE(strip_pin.Get());
  ASSERT_TRUE(sidebar_pin.Get());
  EXPECT_FALSE(sidebar_pin.Get()->GetContents()->WasDiscarded());
  EXPECT_EQ(tab_count, model->count());
#endif

  model->ActivateTabAt(sidebar_index);
  controller->SetPinnedTabCountHostedBySidebar(strip_index);
  EXPECT_TRUE(
      sidebar::CanCloseSidebarPinWithShortcut(browser(), sidebar_pin.Get()));

#if !BUILDFLAG(IS_MAC)
  EXPECT_TRUE(view->AcceleratorPressed(close_tab));
  ASSERT_TRUE(base::test::RunUntil([&] {
    auto* tab = sidebar_pin.Get();
    return tab && tab->GetContents()->WasDiscarded();
  }));
  EXPECT_TRUE(sidebar_pin.Get()->IsPinned());
  EXPECT_EQ(tab_count, model->count());
#endif
}
