/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <memory>
#include <string>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/synchronization/lock.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/test_navigation_observer.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"

// growser#496: the new tab page's search box searches with the browser's
// default search engine and follows a change of it.

namespace {

// Finds the search box input once the page has drawn it.
constexpr char kFindInput[] = R"js(
  async function findSearchInput() {
    for (let i = 0; i < 200; ++i) {
      const input = document.querySelector('input[type="text"]');
      if (input) {
        return input;
      }
      await new Promise((resolve) => setTimeout(resolve, 50));
    }
    throw new Error('the new tab page drew no search input');
  }
)js";

// Types `query` the way React sees typing, then keeps pressing Enter until
// the page goes away: a submission still resolving ignores an Enter.
std::string TypeAndSubmit(const std::string& query) {
  return base::StrCat({kFindInput, R"js(
    (async () => {
      const input = await findSearchInput();
      input.focus();
      const setValue = Object.getOwnPropertyDescriptor(
          HTMLInputElement.prototype, 'value').set;
      setValue.call(input, )js",
                       "'", query, "'", R"js();
      input.dispatchEvent(new Event('input', { bubbles: true }));
      await new Promise((resolve) => setTimeout(resolve, 100));
      const press = () => input.dispatchEvent(
          new KeyboardEvent('keydown', { key: 'Enter', bubbles: true }));
      press();
      setInterval(press, 200);
      return true;
    })()
  )js"});
}

struct SearchRequest {
  net::test_server::HttpMethod method;
  std::string relative_url;
  std::string content;
};

}  // namespace

class BraveNewTabPageSearchBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    embedded_test_server()->RegisterRequestHandler(
        base::BindRepeating(&BraveNewTabPageSearchBrowserTest::HandleRequest,
                            base::Unretained(this)));
    ASSERT_TRUE(embedded_test_server()->Start());
    service_ =
        TemplateURLServiceFactory::GetForProfile(browser()->GetProfile());
    search_test_utils::WaitForTemplateURLServiceToLoad(service_);
  }

  std::unique_ptr<net::test_server::HttpResponse> HandleRequest(
      const net::test_server::HttpRequest& request) {
    // GetURL() is built on the server's own address; the host the browser
    // asked for is in the Host header.
    const auto host = request.headers.find("Host");
    if (host == request.headers.end() ||
        !host->second.starts_with("search.test:")) {
      return nullptr;
    }
    {
      base::AutoLock lock(lock_);
      requests_.push_back(
          {request.method, request.relative_url, request.content});
    }
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_content_type("text/html");
    response->set_content("<html><body>results</body></html>");
    return response;
  }

  std::vector<SearchRequest> requests() {
    base::AutoLock lock(lock_);
    return requests_;
  }

  // Makes an engine on search.test the browser's default. `post_params`
  // turns it into a POST engine.
  void SetDefaultEngine(const std::u16string& name,
                        const std::string& path,
                        const std::string& post_params = std::string()) {
    TemplateURLData data;
    data.SetShortName(name);
    data.SetKeyword(name + u"-keyword");
    data.SetURL(base::StrCat(
        {"http://search.test:",
         base::NumberToString(embedded_test_server()->port()), path}));
    data.search_url_post_params = post_params;
    auto* engine = service_->Add(std::make_unique<TemplateURL>(data));
    ASSERT_TRUE(engine);
    service_->SetUserSelectedDefaultSearchProvider(engine);
  }

  content::WebContents* OpenNewTabPage() {
    EXPECT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                             GURL(chrome::kChromeUINewTabURL)));
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  // Submits `query` from the page and returns the URL the tab went to.
  GURL Submit(content::WebContents* contents, const std::string& query) {
    content::TestNavigationObserver observer(contents, 1);
    EXPECT_TRUE(content::ExecJs(contents, TypeAndSubmit(query)));
    observer.Wait();
    return observer.last_navigation_url();
  }

  raw_ptr<TemplateURLService> service_ = nullptr;
  base::Lock lock_;
  std::vector<SearchRequest> requests_;
};

// The box searches with the browser's default engine, not one of its own.
IN_PROC_BROWSER_TEST_F(BraveNewTabPageSearchBrowserTest,
                       SearchesWithTheDefaultEngine) {
  SetDefaultEngine(u"Test Engine", "/search?q={searchTerms}");
  auto* contents = OpenNewTabPage();

  const GURL url = Submit(contents, "growser query");

  EXPECT_EQ("search.test", url.host()) << url;
  EXPECT_EQ("/search", url.path()) << url;
  EXPECT_EQ("q=growser+query", url.query()) << url;
}

// An open page follows a change of the default engine without a reload.
IN_PROC_BROWSER_TEST_F(BraveNewTabPageSearchBrowserTest,
                       OpenPageFollowsTheDefaultEngine) {
  SetDefaultEngine(u"First Engine", "/search?q={searchTerms}");
  auto* contents = OpenNewTabPage();
  ASSERT_TRUE(content::ExecJs(contents,
                              base::StrCat({kFindInput, "findSearchInput()"})));
  ASSERT_TRUE(content::ExecJs(contents, "window.growserPageKept = true"));

  SetDefaultEngine(u"Second Engine", "/second?q={searchTerms}");

  EXPECT_EQ(true, content::EvalJs(contents, base::StrCat({kFindInput, R"js(
    (async () => {
      const input = await findSearchInput();
      for (let i = 0; i < 200; ++i) {
        if (input.placeholder.includes('Second Engine')) {
          return true;
        }
        await new Promise((resolve) => setTimeout(resolve, 50));
      }
      return input.placeholder;
    })()
  )js"})));
  EXPECT_EQ(true, content::EvalJs(contents, "window.growserPageKept"));
  const GURL url = Submit(contents, "after change");
  EXPECT_EQ("/second", url.path()) << url;
}

// A POST engine gets the query in the request body, escaped the way
// TemplateURLRef escapes search terms for the omnibox.
IN_PROC_BROWSER_TEST_F(BraveNewTabPageSearchBrowserTest, PostEngine) {
  SetDefaultEngine(u"Post Engine", "/post_search", "q={searchTerms}");
  auto* contents = OpenNewTabPage();

  const GURL url = Submit(contents, "posted query");

  EXPECT_EQ("/post_search", url.path()) << url;
  const auto received = requests();
  ASSERT_FALSE(received.empty());
  EXPECT_EQ(net::test_server::METHOD_POST, received.front().method);
  EXPECT_NE(std::string::npos, received.front().content.find("posted%20query"))
      << received.front().content;
}

// A local address is neither opened nor sent to the search engine; the next
// query still searches.
IN_PROC_BROWSER_TEST_F(BraveNewTabPageSearchBrowserTest,
                       LocalAddressIsNotOpenedOrSearched) {
  SetDefaultEngine(u"Test Engine", "/search?q={searchTerms}");
  auto* contents = OpenNewTabPage();
  ASSERT_TRUE(content::ExecJs(contents, base::StrCat({kFindInput, R"js(
    (async () => {
      const input = await findSearchInput();
      input.focus();
      const setValue = Object.getOwnPropertyDescriptor(
          HTMLInputElement.prototype, 'value').set;
      setValue.call(input, 'file:///C:/growser-local.txt');
      input.dispatchEvent(new Event('input', { bubbles: true }));
      await new Promise((resolve) => setTimeout(resolve, 100));
      input.dispatchEvent(
          new KeyboardEvent('keydown', { key: 'Enter', bubbles: true }));
      return true;
    })()
  )js"})));

  // Growser-497: the page says why nothing opened.
  EXPECT_EQ(true, content::EvalJs(contents, R"js(
    (async () => {
      for (let i = 0; i < 200; ++i) {
        const hint = document.querySelector('.address-refused');
        if (hint) {
          return hint.getAttribute('role') === 'status' &&
                 hint.textContent.length > 0;
        }
        await new Promise((resolve) => setTimeout(resolve, 50));
      }
      return false;
    })()
  )js"));

  // Requests to the browser go over one pipe in order, so an opened or
  // searched local address would arrive before this query.
  const GURL url = Submit(contents, "next query");

  EXPECT_EQ("search.test", url.host()) << url;
  EXPECT_EQ("q=next+query", url.query()) << url;
  const auto received = requests();
  ASSERT_FALSE(received.empty());
  for (const auto& request : received) {
    EXPECT_EQ(std::string::npos, request.relative_url.find("growser-local"))
        << request.relative_url;
  }
}
