/* Copyright (c) 2020 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/views/omnibox/brave_omnibox_view_views.h"

#include <memory>
#include <string_view>  // Growser-gh78

#include "base/command_line.h"  // Growser-gh97
#include "base/strings/utf_string_conversions.h"
#include "base/test/run_until.h"  // Growser-gh78
#include "base/test/test_future.h"
#include "brave/browser/brave_browser_features.h"
#include "brave/browser/ui/color/brave_color_mixer.h"  // Growser-gh97
#include "brave/browser/url_sanitizer/url_sanitizer_service_factory.h"
#include "brave/components/brave_component_updater/browser/local_data_files_service.h"  // Growser-400
#include "brave/components/url_sanitizer/core/browser/url_sanitizer_service.h"
#include "brave/ui/base/clipboard/test/privacy_capturing_test_clipboard.h"
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"  // Growser-gh78
#include "chrome/browser/ui/color/chrome_color_id.h"  // Growser-gh97
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "content/public/browser/navigation_controller.h"  // Growser-gh78
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/test_navigation_observer.h"
// Growser-gh78
#include "net/dns/mock_host_resolver.h"
#include "net/http/http_status_code.h"
#include "net/test/embedded_test_server/controllable_http_response.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "ui/base/clipboard/clipboard.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/clipboard/test/clipboard_test_util.h"
#include "ui/base/clipboard/test/test_clipboard.h"  // Growser-156
// Growser-gh78
#include "ui/gfx/canvas.h"
#include "ui/gfx/skia_util.h"
#include "ui/base/ui_base_switches.h"  // Growser-gh97
#include "ui/color/color_provider.h"  // Growser-gh97
#include "ui/gfx/render_text_test_api.h"  // Growser-gh97
#include "ui/strings/grit/ui_strings.h"
#include "ui/views/controls/focus_ring.h"  // Growser-gh97
#include "ui/views/controls/textfield/textfield.h"
// Growser-gh78
#include "ui/views/focus/focus_manager.h"
#include "ui/views/view_test_api.h"
#include "ui/views/controls/textfield/textfield_test_api.h"  // Growser-gh97
#include "url/gurl.h"

namespace {

void SetClipboardText(ui::ClipboardBuffer buffer, const std::u16string& text) {
  ui::ScopedClipboardWriter(buffer).WriteText(text);
}

testing::AssertionResult VerifyTemplateURLServiceLoad(
    TemplateURLService* service) {
  if (service->loaded()) {
    return testing::AssertionSuccess();
  }
  search_test_utils::WaitForTemplateURLServiceToLoad(service);
  if (service->loaded()) {
    return testing::AssertionSuccess();
  }
  return testing::AssertionFailure() << "TemplateURLService isn't loaded";
}

}  // namespace

class BraveOmniboxViewViewsTest : public InProcessBrowserTest {
 public:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    // Growser-gh78
    host_resolver()->AddRule("www.example.com", "127.0.0.1");
    host_resolver()->AddRule("www.com", "127.0.0.1");
    // Use an isolated test clipboard instead of the real OS clipboard so
    // these tests aren't flaky due to contention on the system pasteboard
    // shared across CI processes.
    clipboard_scope_ = std::make_unique<content::BrowserTestClipboardScope>();
  }

  void TearDownOnMainThread() override {
    clipboard_scope_.reset();
    InProcessBrowserTest::TearDownOnMainThread();
  }

  LocationBarView* location_bar_view() {
    auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
    return browser_view->toolbar()->location_bar_view();
  }
  OmniboxViewViews* omnibox_view() {
    return location_bar_view()->omnibox_view();
  }

  void SetSanitizerRules(const std::string& matchers) {
    base::RunLoop loop;

    auto* url_sanitizer_service =
        brave::URLSanitizerServiceFactory::GetForBrowserContext(
            browser()->GetProfile());
    url_sanitizer_service->SetInitializationCallbackForTesting(
        loop.QuitClosure());
    brave::URLSanitizerComponentInstaller::RawConfig config;
    config.matchers = matchers;
    auto* component_intaller =
        static_cast<brave::URLSanitizerComponentInstaller::Observer*>(
            url_sanitizer_service);
    component_intaller->OnConfigReady(config);

    loop.Run();
  }

 private:
  std::unique_ptr<content::BrowserTestClipboardScope> clipboard_scope_;
};

// Growser-gh97
#if BUILDFLAG(IS_MAC)
class BraveDarkOmniboxViewViewsTest : public BraveOmniboxViewViewsTest {
 public:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    BraveOmniboxViewViewsTest::SetUpCommandLine(command_line);
    command_line->AppendSwitch(switches::kForceDarkMode);
  }
};

IN_PROC_BROWSER_TEST_F(BraveDarkOmniboxViewViewsTest,
                       UsesThemeTextColorWhenFocusedOrEditing) {
  net::EmbeddedTestServer https_server(net::EmbeddedTestServer::TYPE_HTTPS);
  https_server.ServeFilesFromSourceDirectory("chrome/test/data");
  ASSERT_TRUE(https_server.Start());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                          https_server.GetURL("/title1.html")));

  auto* view = omnibox_view();
  ASSERT_TRUE(HasDarkChromeIconColors(view->GetColorProvider()));
  view->GetFocusManager()->ClearFocus();
  ASSERT_FALSE(view->GetText().empty());
  views::TextfieldTestApi field(view);
  gfx::test::RenderTextTestApi render_text(field.GetRenderText());
  const auto editing_color =
      view->GetColorProvider()->GetColor(kColorOmniboxText);
  EXPECT_NE(render_text.colors().GetBreak(0)->second, editing_color);

  view->RequestFocus();
  ASSERT_TRUE(base::test::RunUntil([&] { return view->HasFocus(); }));
  ASSERT_FALSE(view->GetText().empty());
  EXPECT_EQ(render_text.colors().GetBreak(0)->second, editing_color);
  EXPECT_EQ(render_text.colors().GetBreak(view->GetText().size() - 1)->second,
            editing_color);
  auto* focus_ring = views::FocusRing::Get(location_bar_view());
  ASSERT_TRUE(focus_ring);
  EXPECT_FLOAT_EQ(focus_ring->GetHaloThickness(), 1.0f);

  view->SetUserText(u"unfinished omnibox input", /*update_popup=*/false);
  view->GetFocusManager()->ClearFocus();
  EXPECT_EQ(view->GetText(), u"unfinished omnibox input");
  EXPECT_EQ(render_text.colors().GetBreak(0)->second, editing_color);
}

class BraveHighContrastOmniboxViewViewsTest
    : public BraveDarkOmniboxViewViewsTest {
 public:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    BraveDarkOmniboxViewViewsTest::SetUpCommandLine(command_line);
    command_line->AppendSwitch(switches::kForceHighContrast);
  }
};

IN_PROC_BROWSER_TEST_F(BraveHighContrastOmniboxViewViewsTest,
                       KeepsDefaultFocusRingThickness) {
  EXPECT_FALSE(HasDarkChromeIconColors(omnibox_view()->GetColorProvider()));
  auto* focus_ring = views::FocusRing::Get(location_bar_view());
  ASSERT_TRUE(focus_ring);
  EXPECT_FLOAT_EQ(focus_ring->GetHaloThickness(),
                  views::FocusRing::kDefaultHaloThickness);
}
#endif

class BraveOmniboxViewViewsEnabledFeatureTest
    : public BraveOmniboxViewViewsTest {
 public:
  BraveOmniboxViewViewsEnabledFeatureTest() {
    features_.InitWithFeatureState(features::kBraveCopyCleanLinkByDefault,
                                   true);
    // Growser-400: the environment Brave's own tests get - no bundled local
    // data. The bundled clean-urls config (growser#87) and the test's own
    // SetSanitizerRules() each REPLACE the sanitizer's config, so which one
    // was active at the hotkey depended on the startup order (macOS lost it).
    brave_component_updater::LocalDataFilesService::
        SetSkipBundledDataForTesting(true);  // Growser-400
  }

  ~BraveOmniboxViewViewsEnabledFeatureTest() override {
    // Growser-400: see the constructor.
    brave_component_updater::LocalDataFilesService::
        SetSkipBundledDataForTesting(false);  // Growser-400
  }

 private:
  base::test::ScopedFeatureList features_;
};

class BraveOmniboxViewViewsDisabledFeatureTest
    : public BraveOmniboxViewViewsTest {
 public:
  BraveOmniboxViewViewsDisabledFeatureTest() {
    features_.InitWithFeatureState(features::kBraveCopyCleanLinkByDefault,
                                   false);
  }

 private:
  base::test::ScopedFeatureList features_;
};

// Growser-gh78
IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest,
                       RestingAddressShowsHostAndTitle) {
  net::EmbeddedTestServer https_server(net::EmbeddedTestServer::TYPE_HTTPS);
  https_server.ServeFilesFromSourceDirectory("chrome/test/data");
  ASSERT_TRUE(https_server.Start());
  const GURL url = https_server.GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), url));

  auto* view = static_cast<BraveOmniboxViewViews*>(omnibox_view());
  auto* contents = browser()->GetTabStripModel()->GetActiveWebContents();
  view->GetFocusManager()->ClearFocus();

  views::ViewTestApi view_test(view);
  view_test.ClearNeedsPaint();
  contents->UpdateTitleForEntry(
      contents->GetController().GetLastCommittedEntry(),
      u"(3) Updated page title");
  EXPECT_TRUE(view_test.needs_paint());

  const auto resting = view->GetRestingAddress(/*hovered=*/false);
  ASSERT_TRUE(resting);
  EXPECT_EQ(
      base::UTF8ToUTF16(url.host()) + u":" + base::UTF8ToUTF16(url.port()),
      resting->host);
  EXPECT_EQ(u"(3) Updated page title", resting->title);
  const auto native_alignment = view->GetHorizontalAlignment();
  const auto native_size = view->size();
  for (const auto alignment : {gfx::ALIGN_LEFT, gfx::ALIGN_RIGHT}) {
    view->SetHorizontalAlignment(alignment);
    gfx::Canvas with_title(native_size, 1.0f, /*is_opaque=*/false);
    gfx::Canvas host_only(native_size, 1.0f, /*is_opaque=*/false);
    EXPECT_TRUE(view->PaintRestingAddress(&with_title, *resting));
    EXPECT_TRUE(view->PaintRestingAddress(&host_only, {resting->host, {}}));
    EXPECT_FALSE(
        gfx::BitmapsAreEqual(with_title.GetBitmap(), host_only.GetBitmap()));
  }
  view->SetHorizontalAlignment(native_alignment);
  view->SetSize(gfx::Size(1, native_size.height()));
  gfx::Canvas narrow(view->size(), 1.0f, /*is_opaque=*/false);
  EXPECT_FALSE(view->PaintRestingAddress(&narrow, *resting));
  view->SetSize(native_size);
  const auto native_text = view->GetText();
  EXPECT_FALSE(native_text.contains(resting->title));

  EXPECT_FALSE(view->GetRestingAddress(/*hovered=*/true));
  EXPECT_EQ(native_text, view->GetText());

  view->RequestFocus();
  ASSERT_TRUE(base::test::RunUntil([&] { return view->HasFocus(); }));
  EXPECT_FALSE(view->GetRestingAddress(/*hovered=*/false));

  view->GetFocusManager()->ClearFocus();
  ASSERT_TRUE(view->GetRestingAddress(/*hovered=*/false));
  EXPECT_EQ(u"(3) Updated page title",
            view->GetRestingAddress(/*hovered=*/false)->title);

  content::TitleWatcher single_word(contents, u"Inbox");
  ASSERT_TRUE(content::ExecJs(contents, "document.title = 'Inbox'"));
  EXPECT_EQ(u"Inbox", single_word.WaitAndGetTitle());
  const auto single_word_address = view->GetRestingAddress(/*hovered=*/false);
  ASSERT_TRUE(single_word_address);
  EXPECT_EQ(resting->host, single_word_address->host);
  EXPECT_TRUE(single_word_address->title.empty());

  constexpr std::u16string_view kAddressLikeTitles[] = {
      u"Sign in to accounts.example.com",
      u"Open https://example for details",
      u"/ Account sign-in",
      u"Secure / account login",
      u"Open accounts\u3002example\u3002com",
      u"Open accounts\u2024example\uFE52com",
      u"Check account \u2215 login",
      u"Check account \u202Edetails",
  };
  for (const auto title : kAddressLikeTitles) {
    SCOPED_TRACE(base::UTF16ToUTF8(title));
    content::TitleWatcher address_like_title(contents, std::u16string(title));
    ASSERT_TRUE(content::ExecJs(
        contents, content::JsReplace("document.title = $1", title)));
    EXPECT_EQ(title, address_like_title.WaitAndGetTitle());
    const auto address = view->GetRestingAddress(/*hovered=*/false);
    ASSERT_TRUE(address);
    EXPECT_EQ(resting->host, address->host);
    EXPECT_TRUE(address->title.empty());
  }

  view->ExecuteCommand(IDC_SHOW_FULL_URLS, /*event_flags=*/0);
  EXPECT_FALSE(view->GetRestingAddress(/*hovered=*/false));
  view->ExecuteCommand(IDC_SHOW_FULL_URLS, /*event_flags=*/0);
  ASSERT_TRUE(view->GetRestingAddress(/*hovered=*/false));

  content::TitleWatcher homepage_title(contents, u"Example site home");
  ASSERT_TRUE(content::ExecJs(contents,
                              "history.replaceState(null, '', '/');"
                              "document.title = 'Example site home';"));
  EXPECT_EQ(u"Example site home", homepage_title.WaitAndGetTitle());
  ASSERT_TRUE(base::test::RunUntil([&] {
    return contents->GetLastCommittedURL() == https_server.GetURL("/");
  }));
  const auto homepage_address = view->GetRestingAddress(/*hovered=*/false);
  ASSERT_TRUE(homepage_address);
  EXPECT_EQ(resting->host, homepage_address->host);
  EXPECT_TRUE(homepage_address->title.empty());

  // A blur must not replace text the user entered but hasn't submitted.
  const std::u16string draft = u"unfinished omnibox input";
  view->RequestFocus();
  ASSERT_TRUE(base::test::RunUntil([&] { return view->HasFocus(); }));
  view->SetUserText(draft, /*update_popup=*/false);
  view->GetFocusManager()->ClearFocus();
  EXPECT_FALSE(view->GetRestingAddress(/*hovered=*/false));
  EXPECT_EQ(draft, view->GetText());
}

// Growser-gh78
IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest,
                       RestingAddressHidesTitleWhileLoading) {
  net::EmbeddedTestServer https_server(net::EmbeddedTestServer::TYPE_HTTPS);
  net::test_server::ControllableHttpResponse page(&https_server, "/slow-page");
  net::test_server::ControllableHttpResponse frame(&https_server,
                                                   "/slow-frame");
  ASSERT_TRUE(https_server.Start());

  auto* view = static_cast<BraveOmniboxViewViews*>(omnibox_view());
  auto* contents = browser()->GetTabStripModel()->GetActiveWebContents();
  view->GetFocusManager()->ClearFocus();
  content::TitleWatcher title(contents, u"Slow page title");

  const GURL url = https_server.GetURL("/slow-page");
  contents->GetController().LoadURLWithParams(
      content::NavigationController::LoadURLParams(url));
  page.WaitForRequest();
  page.Send(
      net::HTTP_OK, "text/html",
      "<title>Slow page title</title><iframe src='/slow-frame'></iframe>");
  page.Done();
  frame.WaitForRequest();
  EXPECT_EQ(u"Slow page title", title.WaitAndGetTitle());
  ASSERT_TRUE(contents->IsLoading());

  const auto during_load = view->GetRestingAddress(/*hovered=*/false);
  ASSERT_TRUE(during_load);
  EXPECT_TRUE(during_load->title.empty());
  EXPECT_FALSE(view->GetRestingAddress(/*hovered=*/true));

  frame.Send(net::HTTP_OK, "text/html", "<p>Frame loaded</p>");
  frame.Done();
  ASSERT_TRUE(content::WaitForLoadStop(contents));
  const auto loaded = view->GetRestingAddress(/*hovered=*/false);
  ASSERT_TRUE(loaded);
  EXPECT_EQ(during_load->host, loaded->host);
  EXPECT_EQ(u"Slow page title", loaded->title);
}

// Growser-gh78
IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest,
                       RestingAddressMatchesNativeWwwElision) {
  net::EmbeddedTestServer https_server(net::EmbeddedTestServer::TYPE_HTTPS);
  net::EmbeddedTestServer::ServerCertificateConfig cert;
  cert.dns_names = {"www.example.com", "www.com"};
  https_server.SetSSLConfig(cert);
  https_server.ServeFilesFromSourceDirectory("chrome/test/data");
  ASSERT_TRUE(https_server.Start());

  constexpr struct {
    const char* domain;
    const char* displayed_domain;
  } kCases[] = {{"www.example.com", "example.com"}, {"www.com", "www.com"}};
  auto* view = static_cast<BraveOmniboxViewViews*>(omnibox_view());
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.domain);
    const auto url = https_server.GetURL(test.domain, "/title1.html");
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), url));
    view->GetFocusManager()->ClearFocus();

    const auto resting = view->GetRestingAddress(/*hovered=*/false);
    ASSERT_TRUE(resting);
    EXPECT_EQ(resting->host, base::UTF8ToUTF16(test.displayed_domain) + u":" +
                                 base::UTF8ToUTF16(url.port()));
    EXPECT_TRUE(view->GetText().starts_with(resting->host));
    EXPECT_FALSE(view->GetRestingAddress(/*hovered=*/true));
  }
}

IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest, PasteAndSearchTest) {
  auto* brave_omnibox_view =
      static_cast<BraveOmniboxViewViews*>(omnibox_view());
  SetClipboardText(ui::ClipboardBuffer::kCopyPaste, u"Brave browser");
  {
    base::test::TestFuture<std::u16string> future;
    brave_omnibox_view->GetClipboardTextForPasteAndSearch(future.GetCallback());
    auto clipboard_text = future.Take();
    EXPECT_NE(std::u16string(), clipboard_text);
  }

  auto* service =
      TemplateURLServiceFactory::GetForProfile(browser()->GetProfile());
  EXPECT_TRUE(VerifyTemplateURLServiceLoad(service));

  // Set custom search provider to normal profile.
  TemplateURLData test_data;
  test_data.SetShortName(u"test1");
  test_data.SetKeyword(u"test1.com");
  test_data.SetURL("https://test1.com/search?t={searchTerms}");
  std::unique_ptr<TemplateURL> test_url(new TemplateURL(test_data));
  service->SetUserSelectedDefaultSearchProvider(test_url.get());

  // Paste and search for normal window.
  TabStripModel* tab_strip = browser()->tab_strip_model();
  auto* active_web_contents = tab_strip->GetActiveWebContents();
  {
    content::TestNavigationObserver observer(active_web_contents);
    brave_omnibox_view->ExecuteCommand(IDC_PASTE_AND_GO, ui::EF_NONE);
    observer.Wait();
  }

  // Check loaded url's host and search provider's url host are same in normal
  // window.
  EXPECT_EQ(active_web_contents->GetVisibleURL().host(),
            GURL(service->GetDefaultSearchProvider()->url()).host());

  // Create private window.
  BrowserWindowInterface* private_browser = CreateIncognitoBrowser();
  auto* private_service =
      TemplateURLServiceFactory::GetForProfile(private_browser->GetProfile());
  EXPECT_TRUE(VerifyTemplateURLServiceLoad(private_service));

  // Set custom search provider to private profile.
  TemplateURLData private_test_data;
  private_test_data.SetShortName(u"test2");
  private_test_data.SetKeyword(u"test2.com");
  private_test_data.SetURL("https://test2.com/search?t={searchTerms}");
  std::unique_ptr<TemplateURL> private_test_url(
      new TemplateURL(private_test_data));
  private_service->SetUserSelectedDefaultSearchProvider(private_test_url.get());

  auto* private_browser_view =
      BrowserView::GetBrowserViewForBrowser(private_browser);
  auto* private_brave_omnibox_view = static_cast<BraveOmniboxViewViews*>(
      private_browser_view->toolbar()->location_bar_view()->omnibox_view());

  SetClipboardText(ui::ClipboardBuffer::kCopyPaste, u"Brave browser");
  {
    base::test::TestFuture<std::u16string> future;
    private_brave_omnibox_view->GetClipboardTextForPasteAndSearch(
        future.GetCallback());
    auto clipboard_text = future.Take();
    EXPECT_NE(std::u16string(), clipboard_text);
  }

  // Paste and search for private window
  TabStripModel* private_tab_strip = private_browser->tab_strip_model();
  auto* private_active_web_contents = private_tab_strip->GetActiveWebContents();
  {
    content::TestNavigationObserver observer(private_active_web_contents);
    private_brave_omnibox_view->ExecuteCommand(IDC_PASTE_AND_GO, ui::EF_NONE);
    observer.Wait();
  }

  // Check loaded url's host and search provider's url host are same in private
  // window.
  EXPECT_EQ(private_active_web_contents->GetVisibleURL().host(),
            GURL(private_service->GetDefaultSearchProvider()->url()).host());
}

// Load brave url and check copied url also has brave scheme.
IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest,
                       CopyInternalURLToClipboardTest) {
  const std::string test_url("growser://version/");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(test_url)));

  omnibox_view()->SelectAll(true);
  omnibox_view()->ExecuteCommand(
      std::to_underlying(ui::TouchEditable::MenuCommands::kCopy), 0);
  ui::Clipboard* clipboard = ui::Clipboard::GetForCurrentThread();
  std::string text_from_clipboard = ui::clipboard_test_util::ReadAsciiText(
      clipboard, ui::ClipboardBuffer::kCopyPaste,
      /* data_dst = */ nullptr);
  EXPECT_EQ(test_url, text_from_clipboard);

#if BUILDFLAG(IS_LINUX)
  text_from_clipboard = ui::clipboard_test_util::ReadAsciiText(
      clipboard, ui::ClipboardBuffer::kSelection,
      /* data_dst = */ nullptr);
  EXPECT_EQ(test_url, text_from_clipboard);
#endif
}

IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest, CopyCleanURLToClipboardTest) {
  SetSanitizerRules(R"([
    { "include": [ "*://*/*"], "params": ["utm_content"] }
  ])");
  // Growser-155: this build bundles Brave's published clean-urls data as a
  // floor (docs/components.md), and one of its rules strips brave_testing1
  // and brave_testing2 on exactly this page - upstream never sees that,
  // because the component does not install in its tests. That rule excludes
  // the "exempted" path, so the test keeps its host and its meaning: the
  // only rule that applies is the one it sets itself.
  const std::string test_url(
      "https://dev-pages.bravesoftware.com/clean-urls/exempted/"
      "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&&;b&"
      "d&utm_content=removethis&e=&f=g&=end");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(test_url)));

  omnibox_view()->SelectAll(true);
  omnibox_view()->ExecuteCommand(IDC_COPY_CLEAN_LINK, 0);
  ui::Clipboard* clipboard = ui::Clipboard::GetForCurrentThread();
  std::string text_from_clipboard = ui::clipboard_test_util::ReadAsciiText(
      clipboard, ui::ClipboardBuffer::kCopyPaste,
      /* data_dst = */ nullptr);
  EXPECT_EQ(text_from_clipboard,
            "https://dev-pages.bravesoftware.com/clean-urls/exempted/"
            "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&&;b&d&"
            "e=&f=g&=end");
}

// A clean link copied from a private window must not leak into the OS clipboard
// history or cloud clipboard sync.
IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest,
                       CopyCleanURLToClipboardOffTheRecordTest) {
  brave::ScopedPrivacyCapturingTestClipboard fake_clipboard;

  // The sanitizer service is shared with the original profile, so setting the
  // rules on the normal profile also covers the private window.
  SetSanitizerRules(R"([
    { "include": [ "*://*/*"], "params": ["utm_content"] }
  ])");

  BrowserWindowInterface* private_browser = CreateIncognitoBrowser();
  ASSERT_TRUE(private_browser->GetProfile()->IsOffTheRecord());
  // Growser-155, Growser-352: the "exempted" path, as in the test above - our
  // bundled clean-urls data strips brave_testing1 on the rest of this page.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      private_browser,
      GURL("https://dev-pages.bravesoftware.com/clean-urls/exempted/"
           "?brave_testing1=foo&utm_content=removethis")));

  auto* private_omnibox_view =
      BrowserView::GetBrowserViewForBrowser(private_browser)
          ->toolbar()
          ->location_bar_view()
          ->omnibox_view();
  private_omnibox_view->SelectAll(true);
  private_omnibox_view->ExecuteCommand(IDC_COPY_CLEAN_LINK, 0);

  EXPECT_EQ(
      "https://dev-pages.bravesoftware.com/clean-urls/exempted/"
      "?brave_testing1=foo",
      ui::clipboard_test_util::ReadAsciiText(
          ui::Clipboard::GetForCurrentThread(), ui::ClipboardBuffer::kCopyPaste,
          /*data_dst=*/nullptr));
  EXPECT_EQ(static_cast<uint32_t>(ui::Clipboard::kNoLocalClipboardHistory |
                                  ui::Clipboard::kNoCloudClipboard),
            fake_clipboard.last_privacy_types());
}

IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest, CopyURLToClipboardTest) {
  SetSanitizerRules(R"([
    { "include": [ "*://*/*"], "params": ["utm_content"] }
  ])");
  const std::string test_url(
      "https://dev-pages.bravesoftware.com/clean-urls/"
      "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&"
      "d&utm_content=removethis&e=&f=g&=end");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(test_url)));

  omnibox_view()->SelectAll(true);
  omnibox_view()->ExecuteCommand(
      std::to_underlying(ui::TouchEditable::MenuCommands::kCopy), 0);
  ui::Clipboard* clipboard = ui::Clipboard::GetForCurrentThread();
  std::string text_from_clipboard = ui::clipboard_test_util::ReadAsciiText(
      clipboard, ui::ClipboardBuffer::kCopyPaste,
      /* data_dst = */ nullptr);
  EXPECT_EQ(text_from_clipboard,
            "https://dev-pages.bravesoftware.com/clean-urls/"
            "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&d&"
            "utm_content=removethis&e=&f=g&=end");
}

IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsEnabledFeatureTest,
                       CopyCleanedURLToClipboardByHotkey) {
  SetSanitizerRules(R"([
    { "include": [ "*://*/*"], "params": ["utm_content"] }
  ])");
  const std::string test_url(
      "https://dev-pages.bravesoftware.com/clean-urls/"
      "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&&;b&"
      "d&utm_content=removethis&e=&f=g&=end");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(test_url)));

  omnibox_view()->SelectAll(true);

  auto* textfield = static_cast<views::Textfield*>(omnibox_view());
  textfield->AcceleratorPressed(
      ui::Accelerator(ui::VKEY_C, ui::EF_PLATFORM_ACCELERATOR));
  ui::Clipboard* clipboard = ui::Clipboard::GetForCurrentThread();
  std::string text_from_clipboard = ui::clipboard_test_util::ReadAsciiText(
      clipboard, ui::ClipboardBuffer::kCopyPaste,
      /* data_dst = */ nullptr);
  EXPECT_EQ(text_from_clipboard,
            "https://dev-pages.bravesoftware.com/clean-urls/"
            "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&&;b&d&"
            "e=&f=g&=end");
}

IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest, DoNotSanitizeInternalURLS) {
  const std::string test_url("growser://settings/?utm_ad=1");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(test_url)));
  SetSanitizerRules(R"([
    { "include": [ "*://*/*"], "params": ["utm_ad"] }
  ])");
  base::RunLoop().RunUntilIdle();

  omnibox_view()->SelectAll(true);
  omnibox_view()->ExecuteCommand(
      std::to_underlying(ui::TouchEditable::MenuCommands::kCopy), 0);
  ui::Clipboard* clipboard = ui::Clipboard::GetForCurrentThread();
  std::string text_from_clipboard = ui::clipboard_test_util::ReadAsciiText(
      clipboard, ui::ClipboardBuffer::kCopyPaste,
      /* data_dst = */ nullptr);
  EXPECT_EQ(text_from_clipboard, "growser://settings/?utm_ad=1");
}

IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsDisabledFeatureTest,
                       CopyCleanedURLToClipboardByHotkey) {
  SetSanitizerRules(R"([
    { "include": [ "*://*/*"], "params": ["utm_content"] }
  ])");
  const std::string test_url(
      "https://dev-pages.bravesoftware.com/clean-urls/"
      "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&&;b&"
      "d&utm_content=removethis&e=&f=g&=end");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(test_url)));

  omnibox_view()->SelectAll(true);

  auto* textfield = static_cast<views::Textfield*>(omnibox_view());
  textfield->AcceleratorPressed(
      ui::Accelerator(ui::VKEY_C, ui::EF_PLATFORM_ACCELERATOR));
  ui::Clipboard* clipboard = ui::Clipboard::GetForCurrentThread();
  std::string text_from_clipboard = ui::clipboard_test_util::ReadAsciiText(
      clipboard, ui::ClipboardBuffer::kCopyPaste,
      /* data_dst = */ nullptr);
  EXPECT_EQ(text_from_clipboard,
            "https://dev-pages.bravesoftware.com/clean-urls/"
            "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&&;b&d&"
            "utm_content=removethis&e=&f=g&=end");
}

IN_PROC_BROWSER_TEST_F(BraveOmniboxViewViewsTest, CopyTextToClipboardByHotkey) {
  SetSanitizerRules(R"([
    { "include": [ "*://*/*"], "params": ["utm_content"] }
  ])");
  const std::string test_text(
      "?brave_testing1=foo&brave_testing2=bar&brave_testing3=keep&&;b&"
      "d&utm_content=removethis&e=&f=g&=end");
  auto* textfield = static_cast<views::Textfield*>(omnibox_view());
  textfield->SetText(base::UTF8ToUTF16(test_text));

  omnibox_view()->SelectAll(true);

  textfield->AcceleratorPressed(
      ui::Accelerator(ui::VKEY_C, ui::EF_PLATFORM_ACCELERATOR));
  ui::Clipboard* clipboard = ui::Clipboard::GetForCurrentThread();
  std::string text_from_clipboard = ui::clipboard_test_util::ReadAsciiText(
      clipboard, ui::ClipboardBuffer::kCopyPaste,
      /* data_dst = */ nullptr);
  EXPECT_EQ(text_from_clipboard, test_text);
}
